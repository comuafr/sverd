//===----------------------------------------------------------------------===//
// Inlining in the HIR (plan §9 M7, D109).
//
// LLVM inlines anyway; this is for the passes on the HIR, which see one
// function at a time. A generic stencil applied by a function then copied
// back by its caller is two nests in two functions:
//
//   fn apply(src, dst, w) { for j, i { let mut acc = T::zero(); ... } }
//   fn iterate(a, b, w)   { apply(a, b, w); a[1.., 1..] = b[1.., 1..]; }
//
// With `zero` in `apply` and `apply` in `iterate`, the fusion of nests
// (Fuse.cpp) sees both nests.
//
// A function is inlined when it calls none (a leaf), its body only
// computes (the nodes of `clonable`: no destruction, panic, address taken
// nor call), and it is small. Rounds repeat this, a function whose calls
// are all inlined becoming a leaf. Two forms of calls:
//
// - a statement `f(args);` of a function without a result: a block that
//   declares the parameters from the arguments, then the body;
// - an expression `f(args)` of a function whose body is `return e;`: `e`,
//   each parameter standing for its argument, which must be read without
//   effect (it may be read several times, or not at all).
//
// The locals of the callee are new locals of the caller.
//
// The parameters of the callee do not overlap where it writes (D10), and
// CodeGen tells LLVM so: inlined, that is lost unless the caller knows it
// too. A callee that takes views or references is inlined only where each
// such argument is, in the caller, a parameter (under the same contract)
// or an array the caller made, and two of them, one written, are not the
// same. Its other parameters are numbers, or structs of numbers.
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

/// The most nodes a body inlined may have.
constexpr unsigned MaxNodes = 400;

/// Whether an expression only computes: counts its nodes in \p N.
bool clonable(const Expr *E, unsigned &N) {
  if (!E)
    return true;
  if (++N > MaxNodes)
    return false;
  switch (E->getKind()) {
  case Expr::EK_Local:
  case Expr::EK_IntLit:
  case Expr::EK_FloatLit:
  case Expr::EK_BoolLit:
    return true;
  case Expr::EK_Field:
    return clonable(cast<FieldExpr>(E)->Base, N);
  case Expr::EK_Index: {
    const auto *I = cast<IndexExpr>(E);
    return clonable(I->Base, N) && clonable(I->Index, N);
  }
  case Expr::EK_Element: {
    const auto *El = cast<ElementExpr>(E);
    return !El->NestIndices && clonable(El->Base, N) &&
           llvm::all_of(El->Indices,
                        [&](const Expr *X) { return clonable(X, N); });
  }
  case Expr::EK_Deref:
    return clonable(cast<DerefExpr>(E)->Ref, N);
  case Expr::EK_Materialize:
    return clonable(cast<MaterializeExpr>(E)->Value, N);
  case Expr::EK_Copy:
    return !cast<CopyExpr>(E)->IsMove && !cast<CopyExpr>(E)->Raw &&
           clonable(cast<CopyExpr>(E)->Place, N);
  case Expr::EK_Unary:
    return clonable(cast<UnaryExpr>(E)->Sub, N);
  case Expr::EK_Binary:
    return clonable(cast<BinaryExpr>(E)->LHS, N) &&
           clonable(cast<BinaryExpr>(E)->RHS, N);
  case Expr::EK_Cast:
    return clonable(cast<CastExpr>(E)->Sub, N);
  case Expr::EK_Coerce:
    return clonable(cast<CoerceExpr>(E)->Sub, N);
  case Expr::EK_Select: {
    const auto *S = cast<SelectExpr>(E);
    return clonable(S->Cond, N) && clonable(S->Then, N) && clonable(S->Else, N);
  }
  case Expr::EK_StructLit:
    return llvm::all_of(cast<StructLitExpr>(E)->Fields,
                        [&](const Expr *X) { return clonable(X, N); });
  case Expr::EK_Math:
    return llvm::all_of(cast<MathExpr>(E)->Args,
                        [&](const Expr *X) { return clonable(X, N); });
  case Expr::EK_Extent: {
    const auto *X = cast<ExtentExpr>(E);
    return !X->NestDim && clonable(X->Base, N) && clonable(X->Dim, N);
  }
  case Expr::EK_ViewOf:
    return clonable(cast<ViewOfExpr>(E)->Array, N);
  case Expr::EK_Subview: {
    const auto *S = cast<SubviewExpr>(E);
    return clonable(S->Base, N) &&
           llvm::all_of(S->Dims, [&](const SubviewExpr::Dim &D) {
             return clonable(D.Lo, N) && clonable(D.Hi, N);
           });
  }
  default:
    return false;
  }
}

/// Whether a statement only computes; \p Last: the last one of the body,
/// which may be `return;`.
bool clonable(const Stmt *S, unsigned &N, bool Last = false) {
  if (++N > MaxNodes)
    return false;
  switch (S->getKind()) {
  case Stmt::SK_Block: {
    const auto *B = cast<BlockStmt>(S);
    if (B->PerDim)
      return false;
    for (size_t I = 0; I != B->Stmts.size(); ++I)
      if (!clonable(B->Stmts[I], N, Last && I + 1 == B->Stmts.size()))
        return false;
    return true;
  }
  case Stmt::SK_Let: {
    const auto *L = cast<LetStmt>(S);
    return !L->L->DropFlag && !L->L->Ty->isMoveOnly() && clonable(L->Init, N);
  }
  case Stmt::SK_Assign: {
    const auto *A = cast<AssignStmt>(S);
    return A->DropOld == AssignStmt::DO_No && !A->Raw &&
           clonable(A->Place, N) && clonable(A->Value, N);
  }
  case Stmt::SK_If: {
    const auto *If = cast<IfStmt>(S);
    return !If->OnParam && clonable(If->Cond, N) && clonable(If->Then, N) &&
           (!If->Else || clonable(If->Else, N));
  }
  case Stmt::SK_While: {
    const auto *W = cast<WhileStmt>(S);
    return clonable(W->Cond, N) && clonable(W->Body, N);
  }
  case Stmt::SK_For: {
    const auto *F = cast<ForStmt>(S);
    return !F->NestRank && !F->NestStop && F->Reductions.empty() &&
           clonable(F->Lo, N) && clonable(F->Hi, N) && clonable(F->Step, N) &&
           clonable(F->Body, N);
  }
  case Stmt::SK_Break:
  case Stmt::SK_Continue:
    return true;
  case Stmt::SK_Return:
    return Last && !cast<ReturnStmt>(S)->Value;
  default:
    return false;
  }
}

/// What a callee is to its callers.
struct Callee {
  /// Its calls can be statements: no result.
  bool AsStmt = false;
  /// Its body is `return e;`: the expression.
  const Expr *Value = nullptr;
};

/// The kinds of the parameters of a callee: holding no address, or a
/// view or reference (written through, or not).
enum class Param { Plain, Reads, Writes, Other };

Param paramOf(Type *T, unsigned Depth = 0) {
  if (T->isNumeric() || T->isBool())
    return Param::Plain;
  if (const auto *V = dyn_cast<ViewType>(T))
    return V->isMut() ? Param::Writes : Param::Reads;
  if (isa<HeapArrayType>(T))
    return Param::Writes;
  if (const auto *R = dyn_cast<ReferenceType>(T))
    return R->isMut() ? Param::Writes : Param::Reads;
  if (const auto *S = dyn_cast<StructType>(T); S && Depth < 4) {
    for (const FieldDecl *Fd : S->getDecl()->Fields)
      if (!Fd->Ty || paramOf(Fd->Ty, Depth + 1) != Param::Plain)
        return Param::Other;
    return Param::Plain;
  }
  return Param::Other;
}

class Inliner {
  ASTContext &Ctx;
  Function &F;
  /// The parameters of the caller do not overlap where it writes.
  bool ParamsApart;
  /// The value each local of the caller is declared with.
  llvm::DenseMap<const Local *, const Expr *> Inits;
  const llvm::DenseMap<const Function *, Callee> &Leaves;
  /// The locals of the callee being cloned, as locals of the caller.
  llvm::DenseMap<const Local *, Local *> Locals;
  /// The parameters of a callee inlined as an expression: the place of
  /// the argument each one stands for, or its value (`copy p` is then the
  /// value, another use a temporary that holds it).
  llvm::DenseMap<const Local *, const Expr *> Places, Values;

public:
  bool Changed = false;

  Inliner(ASTContext &Ctx, Function &F,
          const llvm::DenseMap<const Function *, Callee> &Leaves, bool NoAlias)
      : Ctx(Ctx), F(F), Leaves(Leaves) {
    ParamsApart = NoAlias && llvm::none_of(F.Params, [](const Local *P) {
                    return P->MayAlias;
                  });
    collectInits(F.Body);
  }

private:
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

  /// The memory an argument is in, in the caller: one of its parameters,
  /// or an array it made. Null when unknown.
  const Local *originOf(const Expr *E, unsigned Depth = 0) const {
    if (Depth > 16)
      return nullptr;
    for (;;) {
      if (const auto *C = dyn_cast<CopyExpr>(E))
        E = C->Place;
      else if (const auto *C = dyn_cast<CoerceExpr>(E))
        E = C->Sub;
      else if (const auto *V = dyn_cast<ViewOfExpr>(E))
        E = V->Array;
      else if (const auto *Sub = dyn_cast<SubviewExpr>(E))
        E = Sub->Base;
      else if (const auto *A = dyn_cast<AddrOfExpr>(E))
        E = A->Place;
      else if (const auto *D = dyn_cast<DerefExpr>(E))
        E = D->Ref;
      else
        break;
    }
    const auto *LE = dyn_cast<LocalExpr>(E);
    if (!LE)
      return nullptr;
    const Local *L = LE->L;
    if (L->IsParam)
      return ParamsApart && paramOf(L->Ty) != Param::Other ? L : nullptr;
    auto It = Inits.find(L);
    if (It == Inits.end() || !It->second)
      return nullptr;
    if (isa<ArrayNewExpr>(It->second))
      return L;
    if (L->Mutable)
      return nullptr;
    return originOf(It->second, Depth + 1);
  }

  /// Whether the caller knows of the arguments of \p Call what the callee
  /// assumes of its parameters.
  bool apart(const CallExpr *Call) const {
    const Function &G = *Call->Callee;
    std::vector<std::pair<const Local *, bool>> Seen;
    for (size_t I = 0; I != G.Params.size(); ++I) {
      Param K = paramOf(G.Params[I]->Ty);
      if (K == Param::Other)
        return false;
      if (K == Param::Plain)
        continue;
      const Local *O = originOf(Call->Args[I]);
      if (!O)
        return false;
      bool Writes = K == Param::Writes && !G.Params[I]->MayAlias;
      for (auto [P, W] : Seen)
        if (P == O && (W || Writes))
          return false;
      Seen.push_back({O, Writes});
    }
    return true;
  }

  Local *local(const Local *L) {
    auto It = Locals.find(L);
    if (It != Locals.end())
      return It->second;
    auto *N = Ctx.make<Local>(*L);
    N->Id = F.Locals.size();
    N->IsParam = false;
    N->MayAlias = false;
    N->Replaces = false;
    N->ReadsThrough.clear();
    F.Locals.push_back(N);
    Locals[L] = N;
    return N;
  }

  template <class T> T *copy(const T *E) { return Ctx.make<T>(*E); }

  /// A copy of \p E, with the locals of the callee replaced; those of the
  /// caller (in an argument) stay.
  Expr *clone(const Expr *E) {
    if (!E)
      return nullptr;
    switch (E->getKind()) {
    case Expr::EK_Local: {
      const Local *L = cast<LocalExpr>(E)->L;
      auto P = Places.find(L);
      if (P != Places.end())
        return clone(P->second);
      auto *N = copy(cast<LocalExpr>(E));
      // A local of the caller, read by an argument, stays.
      auto It = Locals.find(L);
      if (It != Locals.end())
        N->L = It->second;
      return N;
    }
    case Expr::EK_IntLit:
      return copy(cast<IntLitExpr>(E));
    case Expr::EK_FloatLit:
      return copy(cast<FloatLitExpr>(E));
    case Expr::EK_BoolLit:
      return copy(cast<BoolLitExpr>(E));
    case Expr::EK_Field: {
      auto *N = copy(cast<FieldExpr>(E));
      N->Base = clone(N->Base);
      return N;
    }
    case Expr::EK_Index: {
      auto *N = copy(cast<IndexExpr>(E));
      N->Base = clone(N->Base);
      N->Index = clone(N->Index);
      return N;
    }
    case Expr::EK_Element: {
      auto *N = copy(cast<ElementExpr>(E));
      N->Base = clone(N->Base);
      for (Expr *&X : N->Indices)
        X = clone(X);
      return N;
    }
    case Expr::EK_Deref: {
      auto *N = copy(cast<DerefExpr>(E));
      N->Ref = clone(N->Ref);
      return N;
    }
    case Expr::EK_Materialize: {
      auto *N = copy(cast<MaterializeExpr>(E));
      N->Value = clone(N->Value);
      return N;
    }
    case Expr::EK_Copy: {
      if (const auto *L = dyn_cast<LocalExpr>(cast<CopyExpr>(E)->Place)) {
        auto V = Values.find(L->L);
        if (V != Values.end())
          return clone(V->second);
      }
      auto *N = copy(cast<CopyExpr>(E));
      N->Place = clone(N->Place);
      return N;
    }
    case Expr::EK_Unary: {
      auto *N = copy(cast<UnaryExpr>(E));
      N->Sub = clone(N->Sub);
      return N;
    }
    case Expr::EK_Binary: {
      auto *N = copy(cast<BinaryExpr>(E));
      N->LHS = clone(N->LHS);
      N->RHS = clone(N->RHS);
      return N;
    }
    case Expr::EK_Cast: {
      auto *N = copy(cast<CastExpr>(E));
      N->Sub = clone(N->Sub);
      return N;
    }
    case Expr::EK_Coerce: {
      auto *N = copy(cast<CoerceExpr>(E));
      N->Sub = clone(N->Sub);
      return N;
    }
    case Expr::EK_Select: {
      auto *N = copy(cast<SelectExpr>(E));
      N->Cond = clone(N->Cond);
      N->Then = clone(N->Then);
      N->Else = clone(N->Else);
      return N;
    }
    case Expr::EK_StructLit: {
      auto *N = copy(cast<StructLitExpr>(E));
      for (Expr *&X : N->Fields)
        X = clone(X);
      return N;
    }
    case Expr::EK_Math: {
      auto *N = copy(cast<MathExpr>(E));
      for (Expr *&X : N->Args)
        X = clone(X);
      return N;
    }
    case Expr::EK_Extent: {
      auto *N = copy(cast<ExtentExpr>(E));
      N->Base = clone(N->Base);
      N->Dim = clone(N->Dim);
      return N;
    }
    case Expr::EK_ViewOf: {
      auto *N = copy(cast<ViewOfExpr>(E));
      N->Array = clone(N->Array);
      return N;
    }
    case Expr::EK_Subview: {
      auto *N = copy(cast<SubviewExpr>(E));
      N->Base = clone(N->Base);
      for (SubviewExpr::Dim &D : N->Dims) {
        D.Lo = clone(D.Lo);
        D.Hi = clone(D.Hi);
      }
      return N;
    }
    default:
      llvm_unreachable("not a node `clonable` admits");
    }
  }

  BlockStmt *clone(const BlockStmt *B) {
    if (!B)
      return nullptr;
    auto *N = copy(B);
    N->Stmts.clear();
    for (const Stmt *S : B->Stmts)
      if (!isa<ReturnStmt>(S))
        N->Stmts.push_back(clone(S));
    return N;
  }

  Stmt *clone(const Stmt *S) {
    switch (S->getKind()) {
    case Stmt::SK_Block:
      return clone(cast<BlockStmt>(S));
    case Stmt::SK_Let: {
      auto *N = copy(cast<LetStmt>(S));
      N->Init = clone(N->Init);
      N->L = local(N->L);
      return N;
    }
    case Stmt::SK_Assign: {
      auto *N = copy(cast<AssignStmt>(S));
      N->Place = clone(N->Place);
      N->Value = clone(N->Value);
      return N;
    }
    case Stmt::SK_If: {
      auto *N = copy(cast<IfStmt>(S));
      N->Cond = clone(N->Cond);
      N->Then = clone(N->Then);
      N->Else = clone(N->Else);
      return N;
    }
    case Stmt::SK_While: {
      auto *N = copy(cast<WhileStmt>(S));
      N->Cond = clone(N->Cond);
      N->Body = clone(N->Body);
      return N;
    }
    case Stmt::SK_For: {
      auto *N = copy(cast<ForStmt>(S));
      N->Lo = clone(N->Lo);
      N->Hi = clone(N->Hi);
      N->Step = clone(N->Step);
      N->Var = local(N->Var);
      N->Body = clone(N->Body);
      return N;
    }
    case Stmt::SK_Break:
      return copy(cast<BreakStmt>(S));
    case Stmt::SK_Continue:
      return copy(cast<ContinueStmt>(S));
    default:
      llvm_unreachable("not a statement `clonable` admits");
    }
  }

  /// An argument that can stand for its parameter wherever the body reads
  /// it: read without effect. Gives the place it reads, or null for a
  /// value (put in a temporary place).
  static bool readOnly(const Expr *E) {
    unsigned N = 0;
    if (!clonable(E, N))
      return false;
    // Nothing that may panic nor be undefined twice: no debug check.
    switch (E->getKind()) {
    case Expr::EK_Binary:
      return !cast<BinaryExpr>(E)->Checked &&
             readOnly(cast<BinaryExpr>(E)->LHS) &&
             readOnly(cast<BinaryExpr>(E)->RHS);
    case Expr::EK_Unary:
      return !cast<UnaryExpr>(E)->Checked && readOnly(cast<UnaryExpr>(E)->Sub);
    case Expr::EK_Cast:
      return !cast<CastExpr>(E)->Checked && readOnly(cast<CastExpr>(E)->Sub);
    case Expr::EK_Element: {
      const auto *El = cast<ElementExpr>(E);
      return !El->Checked && readOnly(El->Base) &&
             llvm::all_of(El->Indices, readOnly);
    }
    case Expr::EK_Math:
      return !cast<MathExpr>(E)->Checked &&
             llvm::all_of(cast<MathExpr>(E)->Args, readOnly);
    case Expr::EK_Copy:
      return readOnly(cast<CopyExpr>(E)->Place);
    case Expr::EK_Coerce:
      return readOnly(cast<CoerceExpr>(E)->Sub);
    case Expr::EK_Field:
      return readOnly(cast<FieldExpr>(E)->Base);
    case Expr::EK_Index:
      return readOnly(cast<IndexExpr>(E)->Base) &&
             readOnly(cast<IndexExpr>(E)->Index);
    case Expr::EK_Deref:
      return readOnly(cast<DerefExpr>(E)->Ref);
    case Expr::EK_Local:
    case Expr::EK_IntLit:
    case Expr::EK_FloatLit:
    case Expr::EK_BoolLit:
      return true;
    default:
      return false;
    }
  }

  /// The expression a call is replaced with, or null.
  Expr *inlineValue(CallExpr *Call) {
    auto It = Leaves.find(Call->Callee);
    if (It == Leaves.end() || !It->second.Value || Call->Callee == &F)
      return nullptr;
    const Function &G = *Call->Callee;
    if (G.Params.size() != Call->Args.size() ||
        !llvm::all_of(Call->Args, readOnly) || !apart(Call))
      return nullptr;
    Locals.clear();
    Places.clear();
    Values.clear();
    for (size_t I = 0; I != G.Params.size(); ++I) {
      Expr *A = Call->Args[I];
      // The parameter is a place: that the argument copies, or a
      // temporary that holds its value.
      if (auto *C = dyn_cast<CopyExpr>(A)) {
        Places[G.Params[I]] = C->Place;
      } else {
        Values[G.Params[I]] = A;
        Places[G.Params[I]] = Ctx.make<MaterializeExpr>(A, A->Loc);
      }
    }
    Expr *R = clone(It->second.Value);
    Places.clear();
    Values.clear();
    Changed = true;
    return R;
  }

  /// The block a statement call is replaced with, or null.
  Stmt *inlineStmt(CallExpr *Call, SourceLoc Loc) {
    auto It = Leaves.find(Call->Callee);
    if (It == Leaves.end() || !It->second.AsStmt || Call->Callee == &F)
      return nullptr;
    const Function &G = *Call->Callee;
    if (G.Params.size() != Call->Args.size() || !apart(Call))
      return nullptr;
    Locals.clear();
    Places.clear();
    std::vector<Stmt *> Out;
    for (size_t I = 0; I != G.Params.size(); ++I)
      Out.push_back(
          Ctx.make<LetStmt>(local(G.Params[I]), rewrite(Call->Args[I]), Loc));
    Out.push_back(clone(G.Body));
    Changed = true;
    return Ctx.make<BlockStmt>(std::move(Out), Loc);
  }

public:
  /// Inlines the calls in \p E: the expression that replaces it.
  Expr *rewrite(Expr *E) {
    if (!E)
      return nullptr;
    switch (E->getKind()) {
    case Expr::EK_Call: {
      auto *Call = cast<CallExpr>(E);
      for (Expr *&A : Call->Args)
        A = rewrite(A);
      if (Expr *R = inlineValue(Call))
        return R;
      return E;
    }
    case Expr::EK_Field:
      cast<FieldExpr>(E)->Base = rewrite(cast<FieldExpr>(E)->Base);
      return E;
    case Expr::EK_Index: {
      auto *I = cast<IndexExpr>(E);
      I->Base = rewrite(I->Base);
      I->Index = rewrite(I->Index);
      return E;
    }
    case Expr::EK_Element: {
      auto *El = cast<ElementExpr>(E);
      El->Base = rewrite(El->Base);
      for (Expr *&X : El->Indices)
        X = rewrite(X);
      return E;
    }
    case Expr::EK_Deref:
      cast<DerefExpr>(E)->Ref = rewrite(cast<DerefExpr>(E)->Ref);
      return E;
    case Expr::EK_Materialize:
      cast<MaterializeExpr>(E)->Value =
          rewrite(cast<MaterializeExpr>(E)->Value);
      return E;
    case Expr::EK_Copy:
      cast<CopyExpr>(E)->Place = rewrite(cast<CopyExpr>(E)->Place);
      return E;
    case Expr::EK_Unary:
      cast<UnaryExpr>(E)->Sub = rewrite(cast<UnaryExpr>(E)->Sub);
      return E;
    case Expr::EK_Binary: {
      auto *B = cast<BinaryExpr>(E);
      B->LHS = rewrite(B->LHS);
      // The right operand of `&&` and `||` is not always computed: a call
      // there stays.
      if (B->Op != BinaryOp::LogAnd && B->Op != BinaryOp::LogOr)
        B->RHS = rewrite(B->RHS);
      return E;
    }
    case Expr::EK_Cast:
      cast<CastExpr>(E)->Sub = rewrite(cast<CastExpr>(E)->Sub);
      return E;
    case Expr::EK_Coerce:
      cast<CoerceExpr>(E)->Sub = rewrite(cast<CoerceExpr>(E)->Sub);
      return E;
    case Expr::EK_StructLit:
      for (Expr *&X : cast<StructLitExpr>(E)->Fields)
        X = rewrite(X);
      return E;
    case Expr::EK_Math:
      for (Expr *&X : cast<MathExpr>(E)->Args)
        X = rewrite(X);
      return E;
    default:
      // Anything else keeps its calls: a branch of a choice, a value
      // computed only sometimes, nodes with statements in them.
      return E;
    }
  }

  void block(BlockStmt *B) {
    if (!B)
      return;
    for (Stmt *&S : B->Stmts)
      stmt(S);
  }

  void stmt(Stmt *&S) {
    switch (S->getKind()) {
    case Stmt::SK_Block:
      block(cast<BlockStmt>(S));
      return;
    case Stmt::SK_Let:
      cast<LetStmt>(S)->Init = rewrite(cast<LetStmt>(S)->Init);
      return;
    case Stmt::SK_Assign: {
      auto *A = cast<AssignStmt>(S);
      A->Value = rewrite(A->Value);
      A->Place = rewrite(A->Place);
      return;
    }
    case Stmt::SK_Expr: {
      auto *ES = cast<ExprStmt>(S);
      if (auto *Call = dyn_cast<CallExpr>(ES->E)) {
        for (Expr *&A : Call->Args)
          A = rewrite(A);
        if (Stmt *R = inlineStmt(Call, S->Loc)) {
          S = R;
          return;
        }
        return;
      }
      ES->E = rewrite(ES->E);
      return;
    }
    case Stmt::SK_If: {
      auto *If = cast<IfStmt>(S);
      If->Cond = rewrite(If->Cond);
      block(If->Then);
      block(If->Else);
      return;
    }
    case Stmt::SK_While:
      // The condition is computed at each turn: its calls stay.
      block(cast<WhileStmt>(S)->Body);
      return;
    case Stmt::SK_For: {
      auto *Fo = cast<ForStmt>(S);
      Fo->Lo = rewrite(Fo->Lo);
      Fo->Hi = rewrite(Fo->Hi);
      Fo->Step = rewrite(Fo->Step);
      block(Fo->Body);
      return;
    }
    case Stmt::SK_Return:
      cast<ReturnStmt>(S)->Value = rewrite(cast<ReturnStmt>(S)->Value);
      return;
    default:
      return;
    }
  }
};

/// Whether a body can be inlined: `clonable` admits no call, so a body it
/// admits calls none.
bool inlinable(const Stmt *S) {
  unsigned N = 0;
  return clonable(S, N, true);
}

} // namespace

void inlineCalls(Module &M, ASTContext &Ctx, bool NoAlias) {
  for (unsigned Round = 0; Round != 4; ++Round) {
    llvm::DenseMap<const Function *, Callee> Leaves;
    for (const Function *G : M.Functions) {
      if (!G->Body || G->IsExternC || G->Inline == InlineKind::Never ||
          G->PanicsAtCaller || llvm::any_of(G->Params, [](const Local *P) {
            return P->Ty->isMoveOnly() || paramOf(P->Ty) == Param::Other;
          }))
        continue;
      Callee C;
      if (G->Body->Stmts.size() == 1)
        if (const auto *R = dyn_cast<ReturnStmt>(G->Body->Stmts[0]);
            R && R->Value) {
          unsigned N = 0;
          if (clonable(R->Value, N))
            C.Value = R->Value;
        }
      if (G->Ty && G->Ty->getResult()->isVoid() && inlinable(G->Body))
        C.AsStmt = true;
      if (C.Value || C.AsStmt)
        Leaves[G] = C;
    }
    bool Changed = false;
    for (Function *G : M.Functions) {
      if (!G->Body)
        continue;
      Inliner In(Ctx, *G, Leaves, NoAlias);
      In.block(G->Body);
      Changed |= In.Changed;
    }
    if (!Changed)
      return;
  }
}

} // namespace hir
} // namespace sverd
