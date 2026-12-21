//===----------------------------------------------------------------------===//
// Interchange of the loops of a `parallel for` (plan §3.13, §9 M7;
// docs/MLIR.md).
//
// Arrays are in column-major order: the first index is the one that walks
// memory with a step of one element. A nest written in the order of C,
//
//   parallel for i in 0..m, j in 0..n { c[i, j] = a[i, j] + b[i, j]; }
//
// has its innermost loop on the second index, a step of a whole column:
// LLVM gathers the elements, or does not vectorize. Here each variable of
// the nest goes with the dimension it is the index of most often, and the
// loops are sorted from the last dimension, outermost, to the first,
// innermost; a variable that is no index of a dimension stays outside:
//
//   parallel for j in 0..n, i in 0..m { ... }
//
// The sort is stable: loops that go with the same dimension keep their
// order.
//
// Legal without a dependence analysis: a `parallel for` asserts that its
// iterations run in any order (D20). Each element is computed as in the
// source: the result is the same to the bit. A nest with `reduce` is left
// alone, its sum would be made in another order.
//===----------------------------------------------------------------------===//

#include "sverd/AST/ASTContext.h"
#include "sverd/HIR/HIR.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/SmallPtrSet.h"
#include <algorithm>

using namespace sverd;
using llvm::cast;
using llvm::dyn_cast;
using llvm::isa;

namespace sverd {
namespace hir {
namespace {

class Interchanger {
  using VarSet = llvm::SmallPtrSet<const Local *, 4>;

  /// What is known of the body of a nest being looked at.
  struct Scan {
    /// The variables of the loops of the nest.
    VarSet Vars;
    /// The variables declared in the body, loops written there included.
    llvm::SmallPtrSet<const Local *, 8> Own;
    /// For each variable of the nest, the number of elements it is the
    /// index of, by dimension, in arrays laid out in column-major order.
    llvm::DenseMap<const Local *, std::vector<unsigned>> Dims;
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

  /// Whether the array or view an element is taken from is laid out in
  /// column-major order, its first dimension with a step of one element:
  /// an `Array`, or a view that is not `Strided`, possibly behind a
  /// reference.
  static bool columnMajor(const Expr *Base) {
    const Type *T = strip(Base)->Ty;
    if (const auto *R = dyn_cast<ReferenceType>(T))
      T = R->getPointee();
    if (isa<HeapArrayType>(T))
      return true;
    const auto *V = dyn_cast<ViewType>(T);
    return V && !V->isStrided();
  }

  /// The variable of the nest that \p E is, plus or minus a constant.
  static const Local *plain(const Expr *E, const VarSet &Vars) {
    E = strip(E);
    if (const auto *Bin = dyn_cast<BinaryExpr>(E))
      if (isa<IntLitExpr>(Bin->RHS) &&
          (Bin->Op == BinaryOp::Add || Bin->Op == BinaryOp::Sub))
        E = strip(Bin->LHS);
    const auto *L = dyn_cast<LocalExpr>(E);
    return L && Vars.count(L->L) ? L->L : nullptr;
  }

  /// A bound of a loop of the nest: it may not read a variable of the nest
  /// nor one of the body, so that the loops can be put in any order.
  static bool bound(const Expr *E, const Scan &S) {
    if (!E)
      return true;
    switch (E->getKind()) {
    case Expr::EK_IntLit:
      return true;
    case Expr::EK_Local: {
      const Local *L = cast<LocalExpr>(E)->L;
      return !S.Vars.count(L) && !S.Own.count(L);
    }
    case Expr::EK_Copy:
      return !cast<CopyExpr>(E)->IsMove && bound(cast<CopyExpr>(E)->Place, S);
    case Expr::EK_Coerce:
      return bound(cast<CoerceExpr>(E)->Sub, S);
    case Expr::EK_Deref:
      return bound(cast<DerefExpr>(E)->Ref, S);
    case Expr::EK_Field:
      return bound(cast<FieldExpr>(E)->Base, S);
    case Expr::EK_Extent: {
      const auto *X = cast<ExtentExpr>(E);
      return X->What == ExtentExpr::Extent && bound(X->Base, S) &&
             bound(X->Dim, S);
    }
    case Expr::EK_Binary: {
      const auto *Bin = cast<BinaryExpr>(E);
      return !Bin->Checked && bound(Bin->LHS, S) && bound(Bin->RHS, S);
    }
    default:
      return false;
    }
  }

  /// Whether \p E only reads variables and elements and computes on them,
  /// without a call nor a debug check. Counts the first indices.
  bool expr(const Expr *E, Scan &S) {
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
      if (El->Checked || El->NestIndices || !expr(El->Base, S))
        return false;
      for (const Expr *I : El->Indices)
        if (!expr(I, S))
          return false;
      if (columnMajor(El->Base))
        for (size_t D = 0; D != El->Indices.size(); ++D)
          if (const Local *V = plain(El->Indices[D], S.Vars)) {
            std::vector<unsigned> &Count = S.Dims[V];
            if (Count.size() <= D)
              Count.resize(D + 1);
            ++Count[D];
          }
      return true;
    }
    case Expr::EK_Field:
      return expr(cast<FieldExpr>(E)->Base, S);
    case Expr::EK_Deref:
      return expr(cast<DerefExpr>(E)->Ref, S);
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
    case Expr::EK_Extent: {
      const auto *X = cast<ExtentExpr>(E);
      return X->What == ExtentExpr::Extent && expr(X->Base, S) &&
             expr(X->Dim, S);
    }
    case Expr::EK_Math:
      return llvm::all_of(cast<MathExpr>(E)->Args,
                          [&](const Expr *A) { return expr(A, S); });
    default:
      return false;
    }
  }

  /// Whether the statements of the body are ones whose iterations can be
  /// reordered as they are: lets, `if`, writes to elements and to
  /// variables of the body, and ordinary loops.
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
    if (const auto *Fo = dyn_cast<ForStmt>(St)) {
      S.Own.insert(Fo->Var);
      return !Fo->Parallel && !Fo->HasReduce && !Fo->NestRank &&
             !Fo->NestStop && !Fo->CheckStep && !Fo->CheckRange &&
             expr(Fo->Lo, S) && expr(Fo->Hi, S) && expr(Fo->Step, S) &&
             stmt(Fo->Body, S);
    }
    const auto *As = dyn_cast<AssignStmt>(St);
    if (!As || As->DropOld != AssignStmt::DO_No || As->Checked || As->Raw ||
        As->Reduce || !expr(As->Value, S))
      return false;
    const Expr *Place = As->Place;
    while (const auto *Fd = dyn_cast<FieldExpr>(Place))
      Place = Fd->Base;
    if (const auto *L = dyn_cast<LocalExpr>(Place))
      return S.Own.count(L->L) != 0;
    return isa<ElementExpr>(Place) && expr(Place, S);
  }

  /// The header of a loop: what moves when two loops are exchanged. The
  /// body, and the statement itself, stay where they are.
  struct Header {
    Local *Var;
    Expr *Lo, *Hi, *Step;
    bool Inclusive;
    SourceLoc Loc;
  };
  static Header headerOf(const ForStmt *L) {
    return {L->Var, L->Lo, L->Hi, L->Step, L->Inclusive, L->Loc};
  }
  static void setHeader(ForStmt *L, const Header &H) {
    L->Var = H.Var;
    L->Lo = H.Lo;
    L->Hi = H.Hi;
    L->Step = H.Step;
    L->Inclusive = H.Inclusive;
    L->Loc = H.Loc;
  }

  /// Reorders the nest that starts at \p Top if it is one to reorder.
  /// Sets \p Inner to the body of its innermost loop, which the caller
  /// goes on into.
  void interchange(ForStmt *Top, BlockStmt *&Inner) {
    std::vector<ForStmt *> Nest{Top};
    while (Nest.back()->Body->Stmts.size() == 1) {
      auto *Next = dyn_cast<ForStmt>(Nest.back()->Body->Stmts[0]);
      if (!Next || !Next->Parallel)
        break;
      Nest.push_back(Next);
    }
    Inner = Nest.back()->Body;
    if (Nest.size() < 2)
      return;
    Scan S;
    for (const ForStmt *L : Nest) {
      if (L->HasReduce || !L->Reductions.empty() || L->NestRank ||
          L->NestStop || L->CheckStep || L->CheckRange)
        return;
      S.Vars.insert(L->Var);
    }
    if (!stmt(Inner, S))
      return;
    for (const ForStmt *L : Nest)
      if (!bound(L->Lo, S) || !bound(L->Hi, S) || !bound(L->Step, S))
        return;

    // The dimension of each loop: the one its variable is the index of most
    // often, the first on a tie; none for a variable that indexes nothing,
    // which sorts outermost.
    constexpr size_t None = ~size_t(0);
    auto dimOf = [&](const ForStmt *L) {
      auto It = S.Dims.find(L->Var);
      if (It == S.Dims.end())
        return None;
      const std::vector<unsigned> &Count = It->second;
      return size_t(std::max_element(Count.begin(), Count.end()) -
                    Count.begin());
    };
    std::vector<std::pair<size_t, Header>> Order;
    for (const ForStmt *L : Nest)
      Order.push_back({dimOf(L), headerOf(L)});
    std::stable_sort(Order.begin(), Order.end(),
                     [](const auto &A, const auto &B) {
                       // `None` first: the largest dimension is outermost.
                       return A.first > B.first;
                     });
    for (size_t I = 0; I != Nest.size(); ++I)
      setHeader(Nest[I], Order[I].second);
  }

public:
  void block(BlockStmt *B) {
    if (!B)
      return;
    for (Stmt *St : B->Stmts) {
      if (auto *Fo = dyn_cast<ForStmt>(St)) {
        BlockStmt *Inner = Fo->Body;
        if (Fo->Parallel)
          interchange(Fo, Inner);
        block(Inner);
      } else if (auto *Blk = dyn_cast<BlockStmt>(St)) {
        block(Blk);
      } else if (auto *If = dyn_cast<IfStmt>(St)) {
        block(If->Then);
        block(If->Else);
      } else if (auto *W = dyn_cast<WhileStmt>(St)) {
        block(W->Body);
      }
    }
  }
};

} // namespace

void interchangeLoops(Module &M) {
  for (Function *F : M.Functions)
    if (F->Body)
      Interchanger().block(F->Body);
}

} // namespace hir
} // namespace sverd
