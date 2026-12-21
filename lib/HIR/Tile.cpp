//===----------------------------------------------------------------------===//
// Cache blocking of loop nests (plan §7, M7; docs/MLIR.md).
//
// A perfect nest whose body only computes on elements, and that reads a
// block of an array again at each turn of a loop around it (`a[i, k]` under
// `j` in a product of matrices), is tiled: the loops of the block are cut
// into tiles, and the loops over the tiles go around the nest.
//
//   for j { for k { for i { c[i, j] += a[i, k] * b[k, j] } } }
//
// becomes
//
//   for kt step 64 { for it step 256 {
//     for j { for k in kt..min(kt + 64, K) { for i in it..min(...) { } } } } }
//
// (the end of a tile is a variable of the loop over the tiles).
//
// Legality without a dependence analysis: two iterations are run in
// another order only if they are in different tiles of a tiled loop `t` and
// differ in a loop `f` before it in the nest. They touch the same written
// element only if they agree on every variable that is a subscript, with
// one offset, of every access to that array (its key). So no array written
// may have both a tiled loop and a loop before it outside its key.
//===----------------------------------------------------------------------===//

#include "sverd/AST/ASTContext.h"
#include "sverd/HIR/HIR.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/SmallPtrSet.h"

using namespace sverd;
using llvm::cast;
using llvm::dyn_cast;
using llvm::isa;

namespace sverd {
namespace hir {
namespace {

class Tiler {
  ASTContext &Ctx;
  Function &F;
  bool Threads;
  TileSizes Sizes;

  using VarSet = llvm::SmallPtrSet<const Local *, 4>;

  /// One access to an element of an array.
  struct Access {
    const Local *Array;
    const ElementExpr *E;
    bool Write;
  };

  /// What is known of a nest being looked at.
  struct Scan {
    VarSet Vars;
    /// The variables declared in the body.
    llvm::SmallPtrSet<const Local *, 8> Own;
    std::vector<Access> Accesses;
  };

  static const Expr *strip(const Expr *E) {
    for (;;) {
      if (const auto *C = dyn_cast<CopyExpr>(E))
        E = C->Place;
      else if (const auto *C = dyn_cast<CoerceExpr>(E))
        E = C->Sub;
      else
        return E;
    }
  }

  /// The array of an element: a variable, or what a reference in a
  /// variable refers to. One that may alias another is no array to reason
  /// about.
  static const Local *arrayOf(const Expr *Base) {
    Base = strip(Base);
    if (const auto *D = dyn_cast<DerefExpr>(Base)) {
      if (!D->Ref->Ty->isReference())
        return nullptr;
      Base = strip(D->Ref);
    }
    const auto *L = dyn_cast<LocalExpr>(Base);
    return L && !L->L->MayAlias ? L->L : nullptr;
  }

  /// `v + c` or `v - c` for a variable \p V of the nest: sets \p V and
  /// \p Off.
  static bool plain(const Expr *E, const VarSet &Vars, const Local *&V,
                    int64_t &Off) {
    E = strip(E);
    Off = 0;
    if (const auto *Bin = dyn_cast<BinaryExpr>(E)) {
      const auto *C = dyn_cast<IntLitExpr>(Bin->RHS);
      if (!C || (Bin->Op != BinaryOp::Add && Bin->Op != BinaryOp::Sub))
        return false;
      Off = Bin->Op == BinaryOp::Add ? int64_t(C->Value) : -int64_t(C->Value);
      E = strip(Bin->LHS);
    }
    const auto *L = dyn_cast<LocalExpr>(E);
    if (!L || !Vars.count(L->L))
      return false;
    V = L->L;
    return true;
  }

  /// A bound of a loop that can be computed once, ahead of the nest: a
  /// number, a variable or an extent that the nest does not change, their
  /// sums, differences and products without a debug check.
  static bool bound(const Expr *E, const Scan &S) {
    if (isa<IntLitExpr>(E))
      return true;
    if (const auto *C = dyn_cast<CopyExpr>(E)) {
      const auto *L = dyn_cast<LocalExpr>(C->Place);
      return L && !S.Vars.count(L->L) && L->L->Ty->isInteger();
    }
    if (const auto *C = dyn_cast<CoerceExpr>(E))
      return bound(C->Sub, S);
    if (const auto *X = dyn_cast<ExtentExpr>(E))
      return X->What == ExtentExpr::Extent && arrayOf(X->Base) &&
             (!X->Dim || isa<IntLitExpr>(X->Dim));
    const auto *Bin = dyn_cast<BinaryExpr>(E);
    return Bin && !Bin->Checked &&
           (Bin->Op == BinaryOp::Add || Bin->Op == BinaryOp::Sub ||
            Bin->Op == BinaryOp::Mul) &&
           bound(Bin->LHS, S) && bound(Bin->RHS, S);
  }

  /// Whether \p E is made of reads of variables and of elements and of
  /// arithmetic without a debug check, whose panic would come at another
  /// iteration. Records the elements.
  bool expr(const Expr *E, Scan &S, bool Write = false) {
    if (!E)
      return true;
    switch (E->getKind()) {
    case Expr::EK_Local:
    case Expr::EK_IntLit:
    case Expr::EK_FloatLit:
    case Expr::EK_BoolLit:
      return true;
    case Expr::EK_Element: {
      const auto *El = cast<ElementExpr>(E);
      const Local *A = arrayOf(El->Base);
      if (!A || El->Checked || El->NestIndices)
        return false;
      for (const Expr *I : El->Indices)
        if (!expr(I, S))
          return false;
      S.Accesses.push_back({A, El, Write});
      return true;
    }
    case Expr::EK_Field:
      return expr(cast<FieldExpr>(E)->Base, S, Write);
    case Expr::EK_Copy:
      return !cast<CopyExpr>(E)->IsMove && expr(cast<CopyExpr>(E)->Place, S);
    case Expr::EK_Materialize:
      return expr(cast<MaterializeExpr>(E)->Value, S);
    case Expr::EK_Unary:
      return expr(cast<UnaryExpr>(E)->Sub, S);
    case Expr::EK_Binary:
      return !cast<BinaryExpr>(E)->Checked &&
             expr(cast<BinaryExpr>(E)->LHS, S) &&
             expr(cast<BinaryExpr>(E)->RHS, S);
    case Expr::EK_Cast:
      return !cast<CastExpr>(E)->Checked && expr(cast<CastExpr>(E)->Sub, S);
    case Expr::EK_Coerce:
      return expr(cast<CoerceExpr>(E)->Sub, S);
    case Expr::EK_Select: {
      const auto *Sel = cast<SelectExpr>(E);
      return expr(Sel->Cond, S) && expr(Sel->Then, S) && expr(Sel->Else, S);
    }
    case Expr::EK_Math:
      return llvm::all_of(cast<MathExpr>(E)->Args,
                          [&](const Expr *A) { return expr(A, S); });
    default:
      return false;
    }
  }

  bool stmt(const Stmt *St, Scan &S) {
    if (const auto *Blk = dyn_cast<BlockStmt>(St))
      return llvm::all_of(Blk->Stmts,
                          [&](const Stmt *X) { return stmt(X, S); });
    if (const auto *Let = dyn_cast<LetStmt>(St)) {
      S.Own.insert(Let->L);
      return (Let->L->Ty->isNumeric() || Let->L->Ty->isBool()) && Let->Init &&
             expr(Let->Init, S);
    }
    if (const auto *If = dyn_cast<IfStmt>(St))
      return !If->OnParam && expr(If->Cond, S) && stmt(If->Then, S) &&
             (!If->Else || stmt(If->Else, S));
    const auto *As = dyn_cast<AssignStmt>(St);
    if (!As || As->DropOld != AssignStmt::DO_No || As->Checked || As->Raw ||
        As->Reduce || !expr(As->Value, S))
      return false;
    // Written: a variable of the body, or an element.
    const Expr *Place = As->Place;
    while (const auto *Fd = dyn_cast<FieldExpr>(Place))
      Place = Fd->Base;
    if (const auto *L = dyn_cast<LocalExpr>(Place))
      return S.Own.count(L->L) != 0;
    return isa<ElementExpr>(Place) && expr(Place, S, /*Write=*/true);
  }

  /// The variables of the nest that every access to \p A has as a
  /// subscript of one dimension, with one offset.
  static VarSet keyOf(const Local *A, const Scan &S) {
    VarSet Key;
    const ElementExpr *First = nullptr;
    for (const Access &Ac : S.Accesses) {
      if (Ac.Array != A)
        continue;
      if (!First) {
        First = Ac.E;
        continue;
      }
      if (Ac.E->Indices.size() != First->Indices.size())
        return Key;
    }
    for (size_t D = 0; D != First->Indices.size(); ++D) {
      const Local *V = nullptr;
      int64_t Off = 0;
      if (!plain(First->Indices[D], S.Vars, V, Off))
        continue;
      bool All = llvm::all_of(S.Accesses, [&](const Access &Ac) {
        const Local *W = nullptr;
        int64_t O = 0;
        return Ac.Array != A ||
               (plain(Ac.E->Indices[D], S.Vars, W, O) && W == V && O == Off);
      });
      if (All)
        Key.insert(V);
    }
    return Key;
  }

  static bool mentions(const Expr *E, const Local *V) {
    E = strip(E);
    if (const auto *L = dyn_cast<LocalExpr>(E))
      return L->L == V;
    if (const auto *Bin = dyn_cast<BinaryExpr>(E))
      return mentions(Bin->LHS, V) || mentions(Bin->RHS, V);
    if (const auto *C = dyn_cast<CastExpr>(E))
      return mentions(C->Sub, V);
    if (const auto *U = dyn_cast<UnaryExpr>(E))
      return mentions(U->Sub, V);
    return false;
  }
  static bool mentions(const ElementExpr *E, const Local *V) {
    return llvm::any_of(E->Indices,
                        [&](const Expr *I) { return mentions(I, V); });
  }

  Local *makeLocal(llvm::StringRef Name, Type *Ty) {
    auto *L = Ctx.make<Local>();
    L->Id = F.Locals.size();
    L->Name = Name;
    L->Ty = Ty;
    L->Mutable = false;
    L->IsParam = false;
    L->MayAlias = false;
    F.Locals.push_back(L);
    return L;
  }
  Expr *read(Local *L, SourceLoc Loc) {
    return Ctx.make<CopyExpr>(Ctx.make<LocalExpr>(L, Loc), Loc);
  }

  /// How many times each statement is reached: the fusion of nests
  /// (Fuse.cpp) shares bodies between a fused nest and the nests as they
  /// were. What is reached more than once is not changed, here: a loop
  /// tiled in place would read, from the other place, variables declared
  /// in this one.
  llvm::DenseMap<const Stmt *, unsigned> Reached;
  void count(const Stmt *S) {
    if (!S)
      return;
    ++Reached[S];
    if (const auto *B = dyn_cast<BlockStmt>(S)) {
      for (const Stmt *X : B->Stmts)
        count(X);
    } else if (const auto *Fo = dyn_cast<ForStmt>(S)) {
      count(Fo->Body);
    } else if (const auto *If = dyn_cast<IfStmt>(S)) {
      count(If->Then);
      count(If->Else);
    } else if (const auto *W = dyn_cast<WhileStmt>(S)) {
      count(W->Body);
    }
  }
  bool shared(const Stmt *S) const {
    auto It = Reached.find(S);
    return It != Reached.end() && It->second > 1;
  }

  /// Tiles the nest that starts at \p Top if it is one to tile: gives the
  /// statements that replace it. Otherwise sets \p Inner to the body of
  /// the innermost loop of the chain, which the caller goes on into.
  bool tile(ForStmt *Top, std::vector<Stmt *> &Out, BlockStmt *&Inner) {
    std::vector<ForStmt *> Chain{Top};
    while (Chain.back()->Body->Stmts.size() == 1 &&
           isa<ForStmt>(Chain.back()->Body->Stmts[0]))
      Chain.push_back(cast<ForStmt>(Chain.back()->Body->Stmts[0]));
    Inner = Chain.back()->Body;
    // A loop of the chain shared with another place (a nest left alone by
    // the fusion): changed in place, it would change there too.
    if (llvm::any_of(Chain, [&](const ForStmt *L) {
          return shared(L) || shared(L->Body);
        }))
      return false;
    // With threads, the loop that is shared out stays the outermost.
    size_t Begin = 0;
    if (Threads)
      for (size_t I = 0; I != Chain.size(); ++I)
        if (Chain[I]->Parallel)
          Begin = I + 1;
    if (Chain.size() < Begin + 3)
      return false;
    std::vector<ForStmt *> Nest(Chain.begin() + Begin, Chain.end());
    Scan S;
    Type *ISize = Ctx.getISize();
    for (const ForStmt *L : Nest)
      S.Vars.insert(L->Var);
    for (const ForStmt *L : Nest) {
      const auto *Step = dyn_cast<IntLitExpr>(L->Step);
      if (!Step || Step->Value != 1 || L->CheckRange || L->HasReduce ||
          L->NestRank || L->NestStop || L->Var->Ty != ISize ||
          !bound(L->Lo, S) || !bound(L->Hi, S))
        return false;
    }
    if (!stmt(Inner, S))
      return false;

    // The block read again and again: an access of two dimensions or more
    // whose subscripts are variables of loops of the nest, none of them
    // the first: the loops of those variables are the ones to tile.
    std::vector<size_t> Tiled;
    uint64_t ElemBytes = 8;
    for (const Access &Ac : S.Accesses) {
      if (Ac.E->Indices.size() < 2 || mentions(Ac.E, Nest[0]->Var))
        continue;
      std::vector<size_t> Mine;
      bool Plain = true;
      for (const Expr *I : Ac.E->Indices) {
        const Local *V = nullptr;
        int64_t Off = 0;
        if (!plain(I, S.Vars, V, Off)) {
          Plain = false;
          break;
        }
        for (size_t K = 1; K != Nest.size(); ++K)
          if (Nest[K]->Var == V && !llvm::is_contained(Mine, K))
            Mine.push_back(K);
      }
      if (!Plain || Mine.size() < 2 || Mine.size() <= Tiled.size())
        continue;
      Tiled = Mine;
      ElemBytes = std::max<uint64_t>(Ctx.layoutOf(Ac.E->Ty).Size, 1);
    }
    if (Tiled.empty())
      return false;
    llvm::sort(Tiled);

    // No array written has a tiled loop and a loop before it outside its
    // key.
    llvm::SmallPtrSet<const Local *, 4> Written;
    for (const Access &Ac : S.Accesses)
      if (Ac.Write)
        Written.insert(Ac.Array);
    for (const Local *A : Written) {
      VarSet Key = keyOf(A, S);
      for (size_t T : Tiled) {
        if (Key.count(Nest[T]->Var))
          continue;
        for (size_t Fi = 0; Fi != T; ++Fi)
          if (!Key.count(Nest[Fi]->Var))
            return false;
      }
    }

    // The bounds of the tiled loops, once, ahead of the nest; then a loop
    // over the tiles of each, around the nest, and each loop inside its
    // tile.
    //
    // The innermost loop has tiles of one length, and what is left after
    // the last whole one is done by a second nest, the same but for that
    // loop: LLVM proves that two tiles have no element in common only
    // when it knows their length, and without it refuses to fuse two
    // passes of the loop around (unroll-and-jam, D54).
    Stmt *Body = Nest[0];
    std::vector<Stmt *> Lets;
    std::vector<ForStmt *> TileLoops;
    std::vector<Stmt *> Ends;
    Local *RestLo = nullptr, *RestHi = nullptr;
    for (size_t T : Tiled) {
      ForStmt *L = Nest[T];
      SourceLoc Loc = L->Loc;
      bool Last = T + 1 == Nest.size();
      uint64_t Size = Last
                          ? std::max<uint64_t>(Sizes.InnerBytes / ElemBytes, 16)
                          : Sizes.Outer;
      auto Lit = [&](uint64_t V) {
        return Ctx.make<IntLitExpr>(V, ISize, Loc);
      };
      auto Bin = [&](BinaryOp Op, Expr *A, Expr *B) {
        return Ctx.make<BinaryExpr>(Op, A, B, ISize, Loc);
      };
      Local *Hi = makeLocal("tile.hi", ISize);
      Lets.push_back(Ctx.make<LetStmt>(Hi, L->Hi, Loc));
      Local *Tv = makeLocal("tile", ISize);
      Local *EndV = makeLocal("tile.end", ISize);
      if (Last && !L->Inclusive) {
        // `lo + (hi - lo) / size * size`: where the whole tiles end.
        Local *Lo = makeLocal("tile.lo", ISize);
        Lets.push_back(Ctx.make<LetStmt>(Lo, L->Lo, Loc));
        Local *Full = makeLocal("tile.full", ISize);
        Expr *Len = Bin(BinaryOp::Sub, read(Hi, Loc), read(Lo, Loc));
        Lets.push_back(Ctx.make<LetStmt>(
            Full,
            Bin(BinaryOp::Add, read(Lo, Loc),
                Bin(BinaryOp::Mul, Bin(BinaryOp::Div, Len, Lit(Size)),
                    Lit(Size))),
            Loc));
        TileLoops.push_back(Ctx.make<ForStmt>(Tv, read(Lo, Loc),
                                              read(Full, Loc), Lit(Size), false,
                                              nullptr, Loc));
        Ends.push_back(Ctx.make<LetStmt>(
            EndV, Bin(BinaryOp::Add, read(Tv, Loc), Lit(Size)), Loc));
        RestLo = Full;
        RestHi = Hi;
      } else {
        TileLoops.push_back(Ctx.make<ForStmt>(
            Tv, L->Lo, read(Hi, Loc), Lit(Size), L->Inclusive, nullptr, Loc));
        // `tile..min(tile + size, hi)`, or
        // `tile..=min(tile + size - 1, hi)`; the sum is only made when it
        // is under `hi`. Computed once a tile, not once a turn of the
        // loops between: the loop inside keeps bounds as plain as it had.
        Expr *Left = Bin(BinaryOp::Sub, read(Hi, Loc), read(Tv, Loc));
        Expr *More =
            Ctx.make<BinaryExpr>(L->Inclusive ? BinaryOp::Ge : BinaryOp::Gt,
                                 Left, Lit(Size), Ctx.getBool(), Loc);
        Expr *End = Bin(BinaryOp::Add, read(Tv, Loc),
                        Lit(L->Inclusive ? Size - 1 : Size));
        Ends.push_back(Ctx.make<LetStmt>(
            EndV, Ctx.make<SelectExpr>(More, End, read(Hi, Loc), Loc), Loc));
      }
      L->Lo = read(Tv, Loc);
      L->Hi = read(EndV, Loc);
    }
    // The nest for what the whole tiles of the innermost loop leave: new
    // loops on the same variables and the same body.
    Stmt *Rest = nullptr;
    if (RestLo) {
      BlockStmt *Shared = Nest.back()->Body;
      for (size_t I = Nest.size(); I-- != 0;) {
        ForStmt *O = Nest[I];
        bool Last = I + 1 == Nest.size();
        auto *N = Ctx.make<ForStmt>(
            O->Var, Last ? read(RestLo, O->Loc) : O->Lo,
            Last ? read(RestHi, O->Loc) : O->Hi, O->Step, O->Inclusive,
            Last ? Shared
                 : Ctx.make<BlockStmt>(std::vector<Stmt *>{Rest}, O->Loc),
            O->Loc);
        N->Parallel = O->Parallel;
        Rest = N;
      }
    }
    for (size_t I = TileLoops.size(); I-- != 0;) {
      ForStmt *TL = TileLoops[I];
      TL->Body =
          Ctx.make<BlockStmt>(std::vector<Stmt *>{Ends[I], Body}, TL->Loc);
      Body = TL;
      // After the loop over the whole tiles of the innermost loop, in the
      // tile of the loop around.
      if (Rest && I + 1 == TileLoops.size() && I != 0) {
        TileLoops[I - 1]->Body = Ctx.make<BlockStmt>(
            std::vector<Stmt *>{Ends[I - 1], Body, Rest}, TL->Loc);
        Body = TileLoops[I - 1];
        --I;
      }
    }
    Lets.push_back(Body);
    if (Begin == 0) {
      Out = std::move(Lets);
    } else {
      Chain[Begin - 1]->Body->Stmts = std::move(Lets);
      Out = {Top};
    }
    return true;
  }

public:
  Tiler(ASTContext &Ctx, Function &F, bool Threads, TileSizes Sizes)
      : Ctx(Ctx), F(F), Threads(Threads), Sizes(Sizes) {
    count(F.Body);
  }

  void block(BlockStmt *B) {
    if (!B || shared(B))
      return;
    std::vector<Stmt *> New;
    for (Stmt *St : B->Stmts) {
      if (shared(St)) {
        New.push_back(St);
        continue;
      }
      if (auto *Fo = dyn_cast<ForStmt>(St)) {
        std::vector<Stmt *> Out;
        BlockStmt *Inner = nullptr;
        if (tile(Fo, Out, Inner)) {
          New.insert(New.end(), Out.begin(), Out.end());
          continue;
        }
        block(Inner);
      } else if (auto *Blk = dyn_cast<BlockStmt>(St)) {
        block(Blk);
      } else if (auto *If = dyn_cast<IfStmt>(St)) {
        block(If->Then);
        block(If->Else);
      } else if (auto *W = dyn_cast<WhileStmt>(St)) {
        block(W->Body);
      }
      New.push_back(St);
    }
    B->Stmts = std::move(New);
  }
};

} // namespace

void tileLoops(Module &M, ASTContext &Ctx, bool Threads, TileSizes Sizes) {
  for (Function *F : M.Functions)
    if (F->Body)
      Tiler(Ctx, *F, Threads, Sizes).block(F->Body);
}

} // namespace hir
} // namespace sverd
