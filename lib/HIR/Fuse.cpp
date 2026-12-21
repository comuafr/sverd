//===----------------------------------------------------------------------===//
// Fusion of two loop nests (plan §3.6, §9 M7, D109; docs/MLIR.md).
//
// Two array assignments in a row are two nests of loops:
//
//   let t = a + b;      for j, i { t[i, j] = a[i, j] + b[i, j]; }
//   c = t * d;          for j, i { c[i, j] = t[i, j] * d[i, j]; }
//
// The second reads `t` again once the first has gone through all of it,
// out of the cache when the arrays are large. Fused, each element of `t`
// is read right after it is written:
//
//   for j, i { t[i, j] = a[i, j] + b[i, j]; c[i, j] = t[i, j] * d[i, j]; }
//
// Legal when the two nests run over the same iterations and every element
// that one of them writes and the other one touches is touched by both at
// the same iteration, and at no other: then the iterations of the second
// nest that came after those of the first one only moved before the
// iterations of the first one that touch other elements. That is what is
// checked, without a dependence analysis:
//
// - the nests are perfect, of the same depth, at constant steps; their
//   bodies compute on elements and on variables of their own, without a
//   call nor a debug check (those of Interchange.cpp);
// - for each element written in one nest, each element of the other nest
//   that may be the same memory is of the same array, taken through views
//   of all of it, at the same indices: the variables of the loops, each
//   once, at the same depth in both nests. Two arrays are known apart when
//   each one is a parameter or an array made in the function: the
//   parameters of a function do not overlap where it writes (D10). Any
//   other view, a section for one, may be anything;
// - what lies between the nests only declares variables from views and
//   extents, in the same block or the blocks the second nest is in: the
//   first nest moves down to the second one, past them.
//
// The bounds are compared when the nests are run: the fused nest runs if
// they are the same, the two nests as they were otherwise. Both share
// their bodies with the fused nest, whose body declares the variables of
// the loops of the second nest from those of the first one. Each element
// is computed as in the source: the result is the same to the bit.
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

class Fuser {
  ASTContext &Ctx;
  /// The parameters of the function do not overlap where it writes: no
  /// `[[may_alias]]`, and the contract assumed (`-fno-noalias` is not).
  bool ParamsApart;
  /// The value each variable of the function is declared with.
  llvm::DenseMap<const Local *, const Expr *> Inits;
  /// The statements made here: the nests in them are not fused again.
  llvm::SmallPtrSet<const Stmt *, 8> Made;
  /// The blocks around the one being looked at, up to the body of a loop
  /// or a branch, with the place of the inner one in each.
  std::vector<std::pair<BlockStmt *, size_t>> Path;

  using VarSet = llvm::SmallPtrSet<const Local *, 8>;

  /// An element read or written in the body of a nest.
  struct Access {
    /// The parameter, or the variable an array was made in, whose memory
    /// the element is in, through views of all of it. Null when unknown.
    const Local *Origin;
    bool Write;
    /// For each index, the depth of the loop whose variable it is, or -1.
    std::vector<int> Levels;
  };

  struct Nest {
    std::vector<ForStmt *> Loops;
    /// The variables of the loops.
    VarSet Vars;
    /// The variables declared in the body.
    VarSet Own;
    /// Every variable the nest reads, its bounds included.
    VarSet Reads;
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

  /// The memory a view or an array is in, through views of all of it.
  const Local *originOf(const Expr *E, unsigned Depth = 0) {
    if (Depth > 16)
      return nullptr;
    for (;;) {
      E = strip(E);
      if (const auto *V = dyn_cast<ViewOfExpr>(E))
        E = V->Array;
      else
        break;
    }
    const auto *LE = dyn_cast<LocalExpr>(E);
    if (!LE)
      return nullptr;
    const Local *L = LE->L;
    if (L->IsParam)
      return ParamsApart && (isa<ViewType>(L->Ty) || isa<HeapArrayType>(L->Ty))
                 ? L
                 : nullptr;
    auto It = Inits.find(L);
    if (It == Inits.end() || !It->second)
      return nullptr;
    // An array made here: its memory is its own, whatever is assigned to
    // the variable later (the views of the old array die with it, §3.4).
    if (isa<ArrayNewExpr>(It->second))
      return L;
    if (L->Mutable)
      return nullptr;
    return originOf(It->second, Depth + 1);
  }

  void collectInits(const Stmt *St) {
    if (!St)
      return;
    if (const auto *Blk = dyn_cast<BlockStmt>(St)) {
      for (const Stmt *X : Blk->Stmts)
        collectInits(X);
    } else if (const auto *Let = dyn_cast<LetStmt>(St)) {
      Inits[Let->L] = Let->Init;
    } else if (const auto *If = dyn_cast<IfStmt>(St)) {
      collectInits(If->Then);
      collectInits(If->Else);
    } else if (const auto *W = dyn_cast<WhileStmt>(St)) {
      collectInits(W->Body);
    } else if (const auto *Fo = dyn_cast<ForStmt>(St)) {
      collectInits(Fo->Body);
    }
  }

  /// A bound of a loop of the nest: plain arithmetic on variables from
  /// before the nest and on extents.
  static bool bound(const Expr *E, Nest &N) {
    switch (E->getKind()) {
    case Expr::EK_IntLit:
      return true;
    case Expr::EK_Local: {
      const Local *L = cast<LocalExpr>(E)->L;
      N.Reads.insert(L);
      return !N.Vars.count(L) && !N.Own.count(L);
    }
    case Expr::EK_Copy:
      return !cast<CopyExpr>(E)->IsMove && bound(cast<CopyExpr>(E)->Place, N);
    case Expr::EK_Coerce:
      return bound(cast<CoerceExpr>(E)->Sub, N);
    case Expr::EK_Extent: {
      const auto *X = cast<ExtentExpr>(E);
      return X->What == ExtentExpr::Extent && bound(X->Base, N) &&
             (!X->Dim || bound(X->Dim, N));
    }
    case Expr::EK_Binary: {
      const auto *Bin = cast<BinaryExpr>(E);
      return !Bin->Checked && bound(Bin->LHS, N) && bound(Bin->RHS, N);
    }
    default:
      return false;
    }
  }

  int levelOf(const Expr *E, const Nest &N) {
    const auto *L = dyn_cast<LocalExpr>(strip(E));
    if (!L)
      return -1;
    for (size_t K = 0; K != N.Loops.size(); ++K)
      if (N.Loops[K]->Var == L->L)
        return int(K);
    return -1;
  }

  bool element(const ElementExpr *El, bool Write, Nest &N) {
    if (El->Checked || El->NestIndices || !expr(El->Base, N))
      return false;
    Access A{originOf(El->Base), Write, {}};
    for (const Expr *I : El->Indices) {
      if (!expr(I, N))
        return false;
      A.Levels.push_back(levelOf(I, N));
    }
    N.Accesses.push_back(std::move(A));
    return true;
  }

  /// Whether \p E only reads variables and elements and computes on them,
  /// without a call nor a debug check.
  bool expr(const Expr *E, Nest &N) {
    if (!E)
      return true;
    switch (E->getKind()) {
    case Expr::EK_Local:
      N.Reads.insert(cast<LocalExpr>(E)->L);
      return true;
    case Expr::EK_IntLit:
    case Expr::EK_FloatLit:
    case Expr::EK_BoolLit:
      return true;
    case Expr::EK_Element:
      return element(cast<ElementExpr>(E), false, N);
    case Expr::EK_Field:
      return expr(cast<FieldExpr>(E)->Base, N);
    case Expr::EK_Deref:
      return expr(cast<DerefExpr>(E)->Ref, N);
    case Expr::EK_Copy:
      return !cast<CopyExpr>(E)->IsMove && expr(cast<CopyExpr>(E)->Place, N);
    case Expr::EK_Materialize:
      return expr(cast<MaterializeExpr>(E)->Value, N);
    case Expr::EK_Unary:
      return expr(cast<UnaryExpr>(E)->Sub, N);
    case Expr::EK_Binary:
      return !cast<BinaryExpr>(E)->Checked &&
             expr(cast<BinaryExpr>(E)->LHS, N) &&
             expr(cast<BinaryExpr>(E)->RHS, N);
    case Expr::EK_Cast:
      return !cast<CastExpr>(E)->Checked && expr(cast<CastExpr>(E)->Sub, N);
    case Expr::EK_Coerce:
      return expr(cast<CoerceExpr>(E)->Sub, N);
    case Expr::EK_Select: {
      const auto *Sel = cast<SelectExpr>(E);
      return expr(Sel->Cond, N) && expr(Sel->Then, N) && expr(Sel->Else, N);
    }
    case Expr::EK_Extent: {
      const auto *X = cast<ExtentExpr>(E);
      return X->What == ExtentExpr::Extent && expr(X->Base, N) &&
             expr(X->Dim, N);
    }
    case Expr::EK_Math:
      return llvm::all_of(cast<MathExpr>(E)->Args,
                          [&](const Expr *A) { return expr(A, N); });
    default:
      return false;
    }
  }

  /// Lets, `if`, and writes to elements and to variables of the body.
  bool stmt(const Stmt *St, Nest &N) {
    if (const auto *Blk = dyn_cast<BlockStmt>(St))
      return llvm::all_of(Blk->Stmts,
                          [&](const Stmt *X) { return stmt(X, N); });
    if (const auto *Let = dyn_cast<LetStmt>(St)) {
      N.Own.insert(Let->L);
      return (Let->L->Ty->isNumeric() || Let->L->Ty->isBool()) && Let->Init &&
             expr(Let->Init, N);
    }
    if (const auto *If = dyn_cast<IfStmt>(St))
      return !If->OnParam && expr(If->Cond, N) && stmt(If->Then, N) &&
             (!If->Else || stmt(If->Else, N));
    const auto *As = dyn_cast<AssignStmt>(St);
    if (!As || As->DropOld != AssignStmt::DO_No || As->Checked || As->Raw ||
        As->Reduce || !expr(As->Value, N))
      return false;
    if (const auto *L = dyn_cast<LocalExpr>(As->Place))
      return N.Own.count(L->L) != 0;
    const auto *El = dyn_cast<ElementExpr>(As->Place);
    return El && element(El, true, N);
  }

  /// The nest that starts at \p Top, if it is one to fuse.
  bool nestAt(ForStmt *Top, Nest &N) {
    N.Loops.push_back(Top);
    while (N.Loops.back()->Body->Stmts.size() == 1)
      if (auto *Next = dyn_cast<ForStmt>(N.Loops.back()->Body->Stmts[0]))
        N.Loops.push_back(Next);
      else
        break;
    for (const ForStmt *L : N.Loops) {
      if (L->HasReduce || !L->Reductions.empty() || L->NestRank ||
          L->NestStop || L->CheckStep || L->CheckRange ||
          !isa<IntLitExpr>(L->Step))
        return false;
      N.Vars.insert(L->Var);
    }
    if (!stmt(N.Loops.back()->Body, N))
      return false;
    for (const ForStmt *L : N.Loops)
      if (!bound(L->Lo, N) || !bound(L->Hi, N))
        return false;
    return true;
  }

  /// What may lie between the nests: the declaration of a variable from
  /// views, extents and new arrays, which touches no element. Notes the
  /// variables it moves.
  static bool between(const Expr *E, VarSet &Moved) {
    if (!E)
      return false;
    switch (E->getKind()) {
    case Expr::EK_IntLit:
    case Expr::EK_Local:
      return true;
    case Expr::EK_Copy: {
      const auto *C = cast<CopyExpr>(E);
      if (C->IsMove)
        if (const auto *L = dyn_cast<LocalExpr>(C->Place))
          Moved.insert(L->L);
      return isa<LocalExpr>(C->Place);
    }
    case Expr::EK_Coerce:
      return between(cast<CoerceExpr>(E)->Sub, Moved);
    case Expr::EK_ViewOf:
      return isa<LocalExpr>(cast<ViewOfExpr>(E)->Array);
    case Expr::EK_Extent: {
      const auto *X = cast<ExtentExpr>(E);
      return X->What == ExtentExpr::Extent && between(X->Base, Moved) &&
             (!X->Dim || between(X->Dim, Moved));
    }
    case Expr::EK_Binary: {
      const auto *Bin = cast<BinaryExpr>(E);
      return !Bin->Checked && between(Bin->LHS, Moved) &&
             between(Bin->RHS, Moved);
    }
    case Expr::EK_ArrayNew:
      return llvm::all_of(cast<ArrayNewExpr>(E)->Extents,
                          [&](const Expr *X) { return between(X, Moved); });
    default:
      return false;
    }
  }

  enum class Found { Loop, Stop, End };

  /// Looks for a loop in \p B from \p From on, past declarations and
  /// into the blocks.
  static Found scan(BlockStmt *B, size_t From, BlockStmt *&At, size_t &Index,
                    VarSet &Moved) {
    for (size_t K = From; K < B->Stmts.size(); ++K) {
      Stmt *St = B->Stmts[K];
      if (const auto *Let = dyn_cast<LetStmt>(St)) {
        if (!between(Let->Init, Moved))
          return Found::Stop;
      } else if (auto *Blk = dyn_cast<BlockStmt>(St)) {
        if (Blk->PerDim)
          return Found::Stop;
        Found R = scan(Blk, 0, At, Index, Moved);
        if (R != Found::End)
          return R;
      } else if (isa<ForStmt>(St)) {
        At = B;
        Index = K;
        return Found::Loop;
      } else {
        return Found::Stop;
      }
    }
    return Found::End;
  }

  /// The next statement after \p From in \p B, or in the blocks around
  /// that come next, if it is a loop and only declarations lie between.
  bool nextLoop(BlockStmt *B, size_t From, BlockStmt *&At, size_t &Index,
                VarSet &Moved) {
    Found R = scan(B, From, At, Index, Moved);
    for (size_t Up = Path.size(); R == Found::End && Up-- != 0;)
      R = scan(Path[Up].first, Path[Up].second + 1, At, Index, Moved);
    return R == Found::Loop;
  }

  static bool permutation(const std::vector<int> &Levels, size_t Depth) {
    if (Levels.size() != Depth)
      return false;
    std::vector<bool> Seen(Depth);
    for (int K : Levels) {
      if (K < 0 || Seen[K])
        return false;
      Seen[K] = true;
    }
    return true;
  }

  /// Whether the two nests can be fused, and are worth it: they touch some
  /// of the same memory.
  bool fusible(const Nest &A, const Nest &B, const VarSet &Moved) {
    size_t Depth = A.Loops.size();
    if (B.Loops.size() != Depth)
      return false;
    for (size_t K = 0; K != Depth; ++K) {
      const ForStmt *X = A.Loops[K], *Y = B.Loops[K];
      if (X->Inclusive != Y->Inclusive || X->Var->Ty != Y->Var->Ty ||
          cast<IntLitExpr>(X->Step)->Value != cast<IntLitExpr>(Y->Step)->Value)
        return false;
    }
    // The first nest runs where the second one was: what it reads is still
    // there.
    for (const Local *L : A.Reads)
      if (Moved.count(L))
        return false;
    bool Shared = false;
    for (const Access &X : A.Accesses)
      for (const Access &Y : B.Accesses) {
        if (X.Origin && X.Origin == Y.Origin)
          Shared = true;
        if (!X.Write && !Y.Write)
          continue;
        if (X.Origin && Y.Origin && X.Origin != Y.Origin)
          continue;
        if (!X.Origin || X.Levels != Y.Levels || !permutation(X.Levels, Depth))
          return false;
      }
    return Shared;
  }

  /// Whether two bounds are written alike: they have the same value, the
  /// variables they read being the same and changed by nothing between.
  static bool same(const Expr *A, const Expr *B) {
    if (A == B)
      return true;
    if (A->getKind() != B->getKind())
      return false;
    switch (A->getKind()) {
    case Expr::EK_IntLit:
      return cast<IntLitExpr>(A)->Value == cast<IntLitExpr>(B)->Value;
    case Expr::EK_Local:
      return cast<LocalExpr>(A)->L == cast<LocalExpr>(B)->L;
    case Expr::EK_Copy:
      return same(cast<CopyExpr>(A)->Place, cast<CopyExpr>(B)->Place);
    case Expr::EK_Coerce:
      return same(cast<CoerceExpr>(A)->Sub, cast<CoerceExpr>(B)->Sub);
    case Expr::EK_Extent: {
      const auto *X = cast<ExtentExpr>(A), *Y = cast<ExtentExpr>(B);
      return X->What == Y->What && same(X->Base, Y->Base) &&
             (X->Dim && Y->Dim ? same(X->Dim, Y->Dim) : X->Dim == Y->Dim);
    }
    case Expr::EK_Binary: {
      const auto *X = cast<BinaryExpr>(A), *Y = cast<BinaryExpr>(B);
      return X->Op == Y->Op && same(X->LHS, Y->LHS) && same(X->RHS, Y->RHS);
    }
    default:
      return false;
    }
  }

  Expr *equal(Expr *A, Expr *B, SourceLoc Loc) {
    if (same(A, B))
      return nullptr;
    return Ctx.make<BinaryExpr>(BinaryOp::Eq, A, B, Ctx.getBool(), Loc);
  }

  /// Fuses the nest at \p B[I] with the next one, if they are to be fused.
  bool tryFuse(BlockStmt *B, size_t I) {
    auto *Top1 = cast<ForStmt>(B->Stmts[I]);
    Nest A;
    if (!nestAt(Top1, A))
      return false;
    BlockStmt *At = nullptr;
    size_t Index = 0;
    VarSet Moved;
    if (!nextLoop(B, I + 1, At, Index, Moved))
      return false;
    auto *Top2 = cast<ForStmt>(At->Stmts[Index]);
    Nest N2;
    if (!nestAt(Top2, N2) || !fusible(A, N2, Moved))
      return false;

    SourceLoc Loc = Top2->Loc;
    Expr *Cond = nullptr;
    for (size_t K = 0; K != A.Loops.size(); ++K)
      for (auto [X, Y] : {std::pair{A.Loops[K]->Lo, N2.Loops[K]->Lo},
                          std::pair{A.Loops[K]->Hi, N2.Loops[K]->Hi}})
        if (Expr *Eq = equal(X, Y, Loc))
          Cond = Cond ? Ctx.make<BinaryExpr>(BinaryOp::LogAnd, Cond, Eq,
                                             Ctx.getBool(), Loc)
                      : Eq;

    // The fused nest: the loops of the first one, the bodies of both.
    std::vector<Stmt *> Inner{A.Loops.back()->Body};
    for (size_t K = 0; K != A.Loops.size(); ++K) {
      ForStmt *L1 = A.Loops[K];
      Inner.push_back(Ctx.make<LetStmt>(
          N2.Loops[K]->Var,
          Ctx.make<CopyExpr>(Ctx.make<LocalExpr>(L1->Var, Loc), Loc), Loc));
    }
    Inner.push_back(N2.Loops.back()->Body);
    Stmt *Fused = nullptr;
    for (size_t K = A.Loops.size(); K-- != 0;) {
      ForStmt *L1 = A.Loops[K];
      auto *Body = Fused ? Ctx.make<BlockStmt>(std::vector<Stmt *>{Fused}, Loc)
                         : Ctx.make<BlockStmt>(std::move(Inner), Loc);
      auto *L = Ctx.make<ForStmt>(L1->Var, L1->Lo, L1->Hi, L1->Step,
                                  L1->Inclusive, Body, L1->Loc);
      L->Parallel = L1->Parallel && N2.Loops[K]->Parallel;
      Fused = L;
    }
    Stmt *Out = Fused;
    if (Cond)
      Out = Ctx.make<IfStmt>(
          Cond, Ctx.make<BlockStmt>(std::vector<Stmt *>{Fused}, Loc),
          Ctx.make<BlockStmt>(std::vector<Stmt *>{Top1, Top2}, Loc), Loc);
    Made.insert(Out);
    At->Stmts[Index] = Out;
    B->Stmts.erase(B->Stmts.begin() + I);
    return true;
  }

public:
  Fuser(ASTContext &Ctx, Function &F, bool NoAlias) : Ctx(Ctx) {
    ParamsApart = NoAlias && llvm::none_of(F.Params, [](const Local *P) {
                    return P->MayAlias;
                  });
    collectInits(F.Body);
  }

  void block(BlockStmt *B) {
    if (!B)
      return;
    for (size_t I = 0; I < B->Stmts.size(); ++I) {
      Stmt *St = B->Stmts[I];
      if (Made.count(St))
        continue;
      if (isa<ForStmt>(St) && !B->PerDim && tryFuse(B, I)) {
        // The fused nest is where the second one was; what came after the
        // first one is now at I.
        --I;
        continue;
      }
      if (auto *Blk = dyn_cast<BlockStmt>(St)) {
        Path.push_back({B, I});
        block(Blk);
        Path.pop_back();
        continue;
      }
      // A nest does not leave the body of a loop or a branch.
      std::vector<std::pair<BlockStmt *, size_t>> Around;
      std::swap(Around, Path);
      if (auto *Fo = dyn_cast<ForStmt>(St))
        block(Fo->Body);
      else if (auto *If = dyn_cast<IfStmt>(St)) {
        block(If->Then);
        block(If->Else);
      } else if (auto *W = dyn_cast<WhileStmt>(St))
        block(W->Body);
      std::swap(Around, Path);
    }
  }
};

} // namespace

void fuseLoops(Module &M, ASTContext &Ctx, bool NoAlias) {
  for (Function *F : M.Functions)
    if (F->Body)
      Fuser(Ctx, *F, NoAlias).block(F->Body);
}

} // namespace hir
} // namespace sverd
