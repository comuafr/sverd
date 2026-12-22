//===- SemaArray.cpp - Array expressions ----------------------------------===//
//
// Array expressions (plan §3.6): element-wise operations, `[[fused]]`
// arguments, array values, and array assignment with its traversal plan.
//
//===----------------------------------------------------------------------===//

#include "SemaInternal.h"
#include "llvm/Support/SaveAndRestore.h"
#include <cmath>
#include <set>

using namespace sverd;
using llvm::cast;
using llvm::cast_or_null;
using llvm::dyn_cast;
using llvm::dyn_cast_or_null;
using llvm::isa;
using llvm::Twine;

/// Whether \p E applies to the elements of arrays when it is in the
/// right-hand side of an array assignment: `+ - * /`, `-x`, the functions
/// of `math` (plan §3.6).
bool Sema::isElementwiseOp(const Expr *E) {
  switch (E->getKind()) {
  case Expr::EK_Paren:
    return true;
  case Expr::EK_Unary:
  case Expr::EK_Binary:
  case Expr::EK_Ternary:
    return true;
  case Expr::EK_Call: {
    auto *N = dyn_cast<NameExpr>(cast<CallExpr>(E)->Callee);
    // A function of the program that is `[[elemental]]` (D74), also as
    // `a.f()` and with its type arguments written.
    auto Elemental = [&](llvm::StringRef Name, bool InImpl = true) {
      if (InImpl && ElementalInImpls.count(Name))
        return true;
      // An `[[elemental]]` requirement of a concept, on a parameter or on
      // a known type (D66).
      for (const ConceptDecl *C : Unit->Concepts)
        if (!C->GenericOf || C->takesArgs())
          for (const FunctionDecl *R : C->Requirements)
            if (R->IsElemental && R->Name == Name &&
                findConcept(C->Name, E->Loc) == C)
              return true;
      auto It = Functions.find(Name);
      return It != Functions.end() &&
             llvm::any_of(It->second,
                          [](const FunctionDecl *F) { return F->IsElemental; });
    };
    if (auto *P = dyn_cast<PathExpr>(cast<CallExpr>(E)->Callee))
      return ElementalInImpls.count(P->Name) != 0;
    if (auto *F = dyn_cast<FieldExpr>(cast<CallExpr>(E)->Callee);
        F && !isa<ParenExpr>(cast<CallExpr>(E)->Callee))
      return F->Name != "len" && F->Name != "extent" && F->Name != "view" &&
             F->Name != "view_mut" && F->Name != "split_at" &&
             F->Name != "stride" && F->Name != "as_ptr" &&
             F->Name != "as_mut_ptr" && Elemental(F->Name);
    if (N && !lookupVar(N->Name) && Elemental(N->Name, false))
      return true;
    if (N && N->TypeArgs.empty() && !lookupVar(N->Name) &&
        Functions.count(N->Name))
      return false;
    if (!N || !N->TypeArgs.empty() || lookupVar(N->Name) ||
        Functions.count(N->Name) ||
        !slotsNamed(N->Name, nullptr, false).empty())
      return false;
    return Ctx.getMathFn(N->Name).has_value();
  }
  default:
    return false;
  }
}

/// Whether \p E, the value of a `let` or of a `return`, is checked as an
/// expression on arrays (D71): operations that apply element by element,
/// none of them an operator the program defines on arrays or views.
bool Sema::mayMakeArray(const Expr *E) {
  const Expr *Root = ignoreParens(E);
  if (isa<ParenExpr>(Root) || !isElementwiseOp(Root))
    return false;
  auto OnArrays = [&](llvm::StringRef Op) {
    for (const FunctionDecl *F :
         visibleFunctions(Ctx.intern(("operator" + Op).str())))
      for (const VarDecl *P : F->Params)
        if (P->Ty && isa<DescriptorType>(stripReferences(P->Ty)))
          return true;
    return false;
  };
  std::function<bool(const Expr *)> Plain = [&](const Expr *X) {
    if (!isElementwiseOp(X))
      return true;
    if (const auto *P = dyn_cast<ParenExpr>(X))
      return Plain(P->Sub);
    if (const auto *U = dyn_cast<UnaryExpr>(X))
      return !OnArrays(getSpelling(U->Op)) && Plain(U->Sub);
    if (const auto *B = dyn_cast<BinaryExpr>(X))
      return !OnArrays(getSpelling(B->Op)) && Plain(B->LHS) && Plain(B->RHS);
    if (const auto *T = dyn_cast<TernaryExpr>(X))
      return Plain(T->Cond) && Plain(T->Then) && Plain(T->Else);
    for (const Expr *A : cast<CallExpr>(X)->Args)
      if (!Plain(A))
        return false;
    return true;
  };
  return Plain(Root);
}

/// The arguments of \p E for the `[[fused]]` parameters of \p Candidates
/// (D100): an expression on arrays there stands for a view of what it gives
/// for each element. False when one is wrong, which is said.
bool Sema::fusedArgs(CallExpr *E, llvm::StringRef Name,
                     std::vector<FunctionDecl *> &Candidates,
                     std::vector<FusedArg> &Out) {
  for (size_t I = E->IsMethodCall ? 1 : 0; I != E->Args.size(); ++I) {
    auto Fuses = [&](const FunctionDecl *F) {
      return I < F->Params.size() && F->Params[I]->Fused;
    };
    if (llvm::none_of(Candidates, Fuses))
      continue;
    bool All = llvm::all_of(Candidates, Fuses);
    Expr *Arg = E->Args[I];
    auto Saved = std::move(Elementwise);
    Elementwise = {};
    Elementwise.Infer = true;
    Type *RT = check(Arg, nullptr);
    auto Mine = std::move(Elementwise);
    Elementwise = std::move(Saved);
    for (auto &[Leaf, ArrayTy] : llvm::reverse(Mine.Leaves))
      Leaf->Ty = ArrayTy;
    if (RT->isError())
      return false;
    if (!Mine.Any) {
      if (!All)
        continue;
      Diags.error(Arg->Loc, "'" + Name +
                                "' expects an array, a view or an expression "
                                "on them, found " +
                                quote(RT));
      return false;
    }
    SawElementwise = true;
    if (RT->isVoid() || RT->isReference() || isa<DescriptorType>(RT)) {
      Diags.error(Arg->Loc, "'" + Name +
                                "' expects an expression on arrays that gives "
                                "a value for each element, found " +
                                quote(RT));
      return false;
    }
    FusedArg F;
    F.Index = I;
    F.Root = ignoreParens(Arg);
    F.Elem = RT;
    F.Rank = Mine.Rank;
    for (Expr *X = Arg; X != F.Root; X = cast<ParenExpr>(X)->Sub)
      F.Types.push_back({X, X->Ty});
    F.Types.push_back({F.Root, F.Root->Ty});
    // An array or a view alone is also what any other function takes.
    if (F.Root->Elementwise && !All) {
      for (auto &[X, T] : F.Types)
        X->Ty = F.Root->Ty;
    } else {
      llvm::erase_if(Candidates,
                     [&](const FunctionDecl *C) { return !Fuses(C); });
      Type *View =
          Ctx.getViewOf(RT, /*Mut=*/false, Mine.Rank, ViewLayout::ColMajor);
      for (auto &[X, T] : F.Types)
        X->Ty = View;
    }
    Out.push_back(std::move(F));
  }
  return true;
}

/// Says to the lowering which arguments of \p E are computed element by
/// element, once the function is chosen.
void Sema::finishFused(CallExpr *E, llvm::ArrayRef<FusedArg> Args) {
  for (const FusedArg &F : Args) {
    for (const auto &[X, T] : F.Types)
      X->Ty = T;
    if (!E->Target || !E->Target->Params[F.Index]->Fused) {
      F.Root->Elementwise = false;
      continue;
    }
    auto *Dst = Ctx.make<NameExpr>(E->Loc, "fused");
    Dst->Ty = Ctx.getHeapArrayOf(F.Elem, F.Rank);
    auto *A = Ctx.make<AssignExpr>(E->Loc, Dst, E->Args[F.Index]);
    A->Ty = Ctx.getVoid();
    A->Array = AssignExpr::AK_Forward;
    E->Fused.resize(E->Args.size());
    E->Fused[F.Index] = A;
  }
}

/// What a function with a `[[fused]]` parameter may be: its body is copied
/// where it is called, and the parameter has no memory.
void Sema::checkFusedDecl(FunctionDecl *F) {
  if (!F->fuses() || F->Unsupported)
    return;
  for (const VarDecl *P : F->Params) {
    auto *V = dyn_cast<ViewType>(P->Ty);
    if (P->Fused && !P->Ty->isError() &&
        (!V || V->isMut() || V->getLayout() != ViewLayout::ColMajor))
      Diags.error(P->Loc, "'fused' applies to a parameter 'View<T, R>'");
    auto *R = dyn_cast<ReferenceType>(P->Ty);
    if (!P->Fused && ((V && V->isMut()) || (R && R->isMut())))
      Diags.error(P->Loc, "a function with a '[[fused]]' parameter that "
                          "writes through another is not supported yet");
  }
  Type *Ret = F->Ty->getResult();
  if (F->IsConst || F->IsExternC || F->IsDestructor || F->IsOperator)
    Diags.error(F->Loc, "a '[[fused]]' parameter of this kind of function is "
                        "not supported yet");
  else if (!Ret->isError() && (Ret->isVoid() || Ret->isReference() ||
                               Ret->isMoveOnly() || isa<DescriptorType>(Ret)))
    Diags.error(F->Loc, "a function with a '[[fused]]' parameter returns a "
                        "value that is copied; it returns " +
                            quote(Ret));
}

/// `let r = a + 2.0 * b;`, `return a + b;` (plan §3.6, D71): the
/// operands that are arrays count for their elements, and the value is a
/// new array of what the expression gives, with their rank. With no array
/// among the operands, the expression is the one it is anywhere else.
Type *Sema::checkArrayValue(Expr *E, Type *Hint) {
  auto Saved = std::move(Elementwise);
  Elementwise = {};
  Elementwise.Infer = true;
  auto *HA = Hint ? dyn_cast<HeapArrayType>(Hint) : nullptr;
  Type *RT = check(E, HA ? HA->getElement() : Hint);
  auto Mine = std::move(Elementwise);
  Elementwise = std::move(Saved);
  SawElementwise |= Mine.Any;
  for (auto &[Leaf, ArrayTy] : llvm::reverse(Mine.Leaves))
    Leaf->Ty = ArrayTy;
  if (!Mine.Any || RT->isError())
    return RT;
  // A choice made once between two arrays is one of them, not a new one.
  if (Expr *Root = ignoreParens(E); Root->Elementwise) {
    Root->Elementwise = false;
    for (Expr *X = E; X != Root; X = cast<ParenExpr>(X)->Sub)
      X->Ty = Root->Ty;
    return Root->Ty;
  }
  if (inConst()) {
    Diags.error(E->Loc, Twine("an expression on arrays is not supported in ") +
                            constContext());
    return E->Ty = Ctx.getError();
  }
  if (RT->isVoid() || RT->isMoveOnly() || RT->isReference() ||
      isa<DescriptorType>(RT)) {
    Diags.error(E->Loc, "an expression on arrays makes an array of what it "
                        "gives for each element, and a " +
                            quote(RT) + " is not copied");
    return E->Ty = Ctx.getError();
  }
  Type *ArrayTy = Ctx.getHeapArrayOf(RT, Mine.Rank);
  // What the lowering reads: the assignment of the expression to the
  // array it makes.
  auto *Dst = Ctx.make<NameExpr>(E->Loc, "array");
  Dst->Ty = ArrayTy;
  auto *A = Ctx.make<AssignExpr>(E->Loc, Dst, E);
  A->Ty = Ctx.getVoid();
  A->Array = AssignExpr::AK_Forward;
  E->MakesArray = A;
  return E->Ty = ArrayTy;
}

namespace {
/// A whole variable, or a section of one: `x`, `x[1..n]`, `a[.., k]`.
struct Section {
  const VarDecl *Var = nullptr;
  const IndexExpr *Index = nullptr;
};
} // namespace

static bool getSection(const Expr *E, Section &S) {
  E = ignoreParens(E);
  if (const auto *I = dyn_cast<IndexExpr>(E); I && I->isSubview()) {
    S.Index = I;
    E = ignoreParens(I->Base);
  }
  const auto *N = dyn_cast<NameExpr>(E);
  S.Var = N ? N->Var : nullptr;
  return S.Var;
}

/// Whether two expressions without calls are written the same, and so
/// have the same value within a statement.
static bool sameExpr(const Expr *A, const Expr *B) {
  if (!A || !B)
    return A == B;
  A = ignoreParens(A);
  B = ignoreParens(B);
  if (A->getKind() != B->getKind())
    return false;
  switch (A->getKind()) {
  case Expr::EK_IntLit:
    return cast<IntLitExpr>(A)->Value == cast<IntLitExpr>(B)->Value;
  case Expr::EK_Name: {
    const auto *NA = cast<NameExpr>(A), *NB = cast<NameExpr>(B);
    return (NA->Var && NA->Var == NB->Var) ||
           (NA->Const && NA->Const == NB->Const);
  }
  case Expr::EK_Unary:
    return cast<UnaryExpr>(A)->Op == cast<UnaryExpr>(B)->Op &&
           sameExpr(cast<UnaryExpr>(A)->Sub, cast<UnaryExpr>(B)->Sub);
  case Expr::EK_Binary: {
    const auto *BA = cast<BinaryExpr>(A), *BB = cast<BinaryExpr>(B);
    return BA->Op == BB->Op && !BA->OpTarget && !BB->OpTarget &&
           sameExpr(BA->LHS, BB->LHS) && sameExpr(BA->RHS, BB->RHS);
  }
  case Expr::EK_Field:
    return cast<FieldExpr>(A)->Name == cast<FieldExpr>(B)->Name &&
           sameExpr(cast<FieldExpr>(A)->Base, cast<FieldExpr>(B)->Base);
  default:
    return false;
  }
}

/// \p E as `Base + C`; a missing bound is 0.
static void splitOffset(const Expr *E, const Expr *&Base, int64_t &C) {
  Base = nullptr;
  C = 0;
  if (!E)
    return;
  E = ignoreParens(E);
  if (const auto *L = dyn_cast<IntLitExpr>(E)) {
    C = int64_t(L->Value);
    return;
  }
  Base = E;
  const auto *B = dyn_cast<BinaryExpr>(E);
  if (!B || B->OpTarget || (B->Op != BinaryOp::Add && B->Op != BinaryOp::Sub))
    return;
  if (const auto *R = dyn_cast<IntLitExpr>(ignoreParens(B->RHS))) {
    Base = B->LHS;
    C = B->Op == BinaryOp::Add ? int64_t(R->Value) : -int64_t(R->Value);
  } else if (const auto *L = dyn_cast<IntLitExpr>(ignoreParens(B->LHS));
             L && B->Op == BinaryOp::Add) {
    Base = B->RHS;
    C = int64_t(L->Value);
  }
}

/// Chooses how the elements are visited so that no element of the
/// right-hand side is written before it is read (plan §3.6, D19).
void Sema::planArrayAssign(AssignExpr *A) {
  A->Array = AssignExpr::AK_Forward;
  std::vector<const Expr *> Leaves;
  std::function<void(const Expr *)> Collect = [&](const Expr *E) {
    if (E->Elementwise) {
      Leaves.push_back(E);
      return;
    }
    switch (E->getKind()) {
    case Expr::EK_Paren:
      return Collect(cast<ParenExpr>(E)->Sub);
    case Expr::EK_Unary:
      return Collect(cast<UnaryExpr>(E)->Sub);
    case Expr::EK_Binary:
      Collect(cast<BinaryExpr>(E)->LHS);
      return Collect(cast<BinaryExpr>(E)->RHS);
    case Expr::EK_Ternary:
      if (!cast<TernaryExpr>(E)->PerElement)
        return;
      Collect(cast<TernaryExpr>(E)->Cond);
      Collect(cast<TernaryExpr>(E)->Then);
      return Collect(cast<TernaryExpr>(E)->Else);
    case Expr::EK_Call:
      if (cast<CallExpr>(E)->Builtin == BuiltinFn::Math ||
          cast<CallExpr>(E)->PerElement)
        for (const Expr *Arg : cast<CallExpr>(E)->Args)
          Collect(Arg);
      return;
    default:
      return;
    }
  };
  Collect(A->RHS);
  Section Dst;
  bool DstKnown = getSection(A->LHS, Dst);
  // A parameter overlaps no other parameter (plan §3.4), and an array owns
  // its elements. A view kept in a local variable may be of anything.
  auto Apart = [](const VarDecl *V) {
    return (V->IsParam && !V->MayAlias) || isa<HeapArrayType>(V->Ty);
  };
  // The mask of a `where` is read while the elements are written: it
  // has nothing in common with them, which only `bool` elements question.
  if (A->Mask && cast<DescriptorType>(stripReferences(A->LHS->Ty))
                     ->getElement()
                     ->isBool()) {
    Section M;
    bool Known = DstKnown && getSection(A->Mask, M);
    if (Known && M.Var == Dst.Var)
      Diags.error(A->Loc, "the mask of a 'where' is not assigned in it");
    else if (!Known || !Apart(M.Var) || !Apart(Dst.Var))
      Diags.error(A->Loc, "the mask of the 'where' may overlap the left-hand "
                          "side: copy it to an array first");
  }
  const Expr *Why = nullptr;
  int Sign = 0;
  for (const Expr *L : Leaves) {
    Section Src;
    // An array a call has just made is in no variable.
    if (isa<CallExpr>(ignoreParens(L)) && isa<HeapArrayType>(L->Ty))
      continue;
    if (!DstKnown || !getSection(L, Src)) {
      Why = L;
      break;
    }
    if (Src.Var != Dst.Var) {
      if (Apart(Src.Var) && Apart(Dst.Var))
        continue;
      Why = L;
      break;
    }
    // The same variable: compare the two sections, dimension by dimension.
    unsigned Rank =
        cast<DescriptorType>(stripReferences(Dst.Var->Ty))->getRank();
    unsigned ViewDim = 0;
    for (unsigned D = 0; D != Rank && !Why; ++D) {
      const Expr *DI = Dst.Index ? Dst.Index->Indices[D] : nullptr;
      const Expr *SI = Src.Index ? Src.Index->Indices[D] : nullptr;
      bool DRange = !DI || isa<RangeExpr>(DI);
      bool SRange = !SI || isa<RangeExpr>(SI);
      if (DRange != SRange) {
        Why = L;
        break;
      }
      // Two scalar indices: the same element of the dimension, or two
      // that have nothing in common. The other dimensions tell.
      if (!DRange)
        continue;
      const Expr *DB, *SB;
      int64_t DC, SC;
      splitOffset(DI ? cast<RangeExpr>(DI)->Lo : nullptr, DB, DC);
      splitOffset(SI ? cast<RangeExpr>(SI)->Lo : nullptr, SB, SC);
      if (!sameExpr(DB, SB)) {
        Why = L;
      } else if (DC != SC) {
        int S = DC > SC ? 1 : -1;
        // One direction serves one dimension, and one sign.
        if (Sign && (Sign != S || A->ArrayDim != ViewDim))
          Why = L;
        Sign = S;
        A->ArrayDim = ViewDim;
      }
      ++ViewDim;
    }
    if (Why)
      break;
  }
  if (Why) {
    A->Array = AssignExpr::AK_Temporary;
    if (WarnTemporary)
      Diags.warning(Why->Loc, "this array assignment goes through a "
                              "temporary: this operand may overlap the "
                              "left-hand side");
  } else if (Sign > 0) {
    A->Array = AssignExpr::AK_Backward;
  }
}

/// `x[1..n] = x[0..n-1]`, `c = a + 2.0 * b`, `a[.., k] *= 2.0`: the
/// elements of the left-hand side take, one by one, the values the
/// right-hand side had before the assignment (plan §3.6, D19).
Type *Sema::checkArrayAssign(AssignExpr *A, Type *LT, bool IsSection) {
  SawElementwise = true;
  auto *LD = cast<DescriptorType>(LT);
  Type *Elem = LD->getElement();
  if (A == WhereAssign) {
    auto *MD = cast<DescriptorType>(stripReferences(WhereMask->Ty));
    if (Ctx.rankValue(MD) != Ctx.rankValue(LD))
      Diags.error(A->Loc, "the mask of the 'where', " + quote(WhereMask->Ty) +
                              ", and the left-hand side, " + quote(LT) +
                              ", have different ranks");
    A->Mask = WhereMask;
    A->MaskNot = WhereNot;
  }
  if (inConst()) {
    Diags.error(A->Loc, Twine("an array assignment is not supported in ") +
                            constContext());
    check(A->RHS, nullptr);
    return Ctx.getVoid();
  }
  // Each element is copied; on elements that are not numbers, the
  // operators are those of the program.
  if (Elem->isError() || Elem->isMoveOnly()) {
    if (!Elem->isError())
      Diags.error(A->Loc, "an array assignment of elements of type " +
                              quote(Elem) +
                              ", whose values are moved, is not supported");
    check(A->RHS, nullptr);
    return Ctx.getVoid();
  }
  if (auto *V = dyn_cast<ViewType>(LT)) {
    if (!V->isMut())
      Diags.error(A->LHS->Loc, "cannot assign to the elements of a " +
                                   quote(LT) + "; it needs a 'View<mut " +
                                   Elem->str() + ", " +
                                   Ctx.rankValue(V)->str() + ">'");
  } else {
    requireMutablePlace(A->LHS, /*IsAssignment=*/true);
  }
  Elementwise.Elem = Elem;
  Elementwise.Rank = Ctx.rankValue(LD);
  Elementwise.Any = false;
  auto SavedLeaves = std::move(Elementwise.Leaves);
  Elementwise.Leaves.clear();
  Type *RT = check(A->RHS, Elem);
  Elementwise.Elem = nullptr;
  // `a op= b` on elements that have no such operator in the language:
  // `operator op=` when there is one, else `a = a op b` (plan §3.7).
  Type *OpResult = nullptr;
  bool UserOp = A->HasOp && !RT->isError() && needsOperatorFn(A->Op, Elem, RT);
  if (UserOp) {
    Type *ArrayTy = A->LHS->Ty;
    A->LHS->Ty = Elem;
    std::string Op = getSpelling(A->Op);
    // The elements are written: that was checked above.
    ElementPlace = A->LHS;
    if (checkOperator(A->Loc, Op + "=", {A->LHS, A->RHS}, A->OpTarget,
                      A->OpTypeArgs, /*Diagnose=*/false))
      A->OpIsCompound = true;
    ElementPlace = nullptr;
    if (!A->OpIsCompound)
      OpResult = checkOperator(A->Loc, Op, {A->LHS, A->RHS}, A->OpTarget,
                               A->OpTypeArgs);
    A->LHS->Ty = ArrayTy;
  }
  for (auto &[Leaf, ArrayTy] : llvm::reverse(Elementwise.Leaves))
    Leaf->Ty = ArrayTy;
  Elementwise.Leaves = std::move(SavedLeaves);
  if (RT->isError() || (OpResult && OpResult->isError()))
    return Ctx.getVoid();
  if (UserOp) {
    if (OpResult && OpResult != Elem)
      Diags.error(A->Loc, "'operator" + Twine(getSpelling(A->Op)) +
                              "' gives a " + quote(OpResult) +
                              ", which cannot be assigned to an element of "
                              "type " +
                              quote(Elem));
    planArrayAssign(A);
    return Ctx.getVoid();
  }
  // `a = b` reads like the assignment of a reference in other languages.
  if (WarnArrayCopy && !IsSection && !A->HasOp &&
      ignoreParens(A->RHS)->Elementwise) {
    Diags.warning(A->Loc, "this assignment copies every element of the "
                          "right-hand side");
    Diags.note(A->Loc, isa<ViewType>(LT)
                           ? "write the left-hand side with '[..]' to say "
                             "so, or use '=>' for the view to designate "
                             "the same elements"
                           : "write the left-hand side with '[..]' to say so");
  }
  if (RT != Elem) {
    Diags.error(A->RHS->Loc, "expected " + quote(Elem) +
                                 ", the type of the elements, found " +
                                 quote(RT));
    return Ctx.getVoid();
  }
  if (A->HasOp && !isBuiltinBinary(A->Op, Elem)) {
    Diags.error(A->Loc, Twine("operator '") + getSpelling(A->Op) +
                            "=' does not apply to " + quote(Elem));
    return Ctx.getVoid();
  }
  planArrayAssign(A);
  return Ctx.getVoid();
}

Type *Sema::checkAssign(AssignExpr *A) {
  Type *LT = check(A->LHS, nullptr);
  auto *SubI = dyn_cast<IndexExpr>(ignoreParens(A->LHS));
  bool IsSection = SubI && SubI->isSubview();
  if (IsSection && LT->isError()) {
    check(A->RHS, nullptr);
    return Ctx.getVoid();
  }
  // The elements, one by one: a section on the left, or an operation on
  // arrays on the right.
  // `v => w`: the view itself is assigned, not its elements.
  if (A->Rebind && !LT->isError() && !isa<ViewType>(LT)) {
    check(A->RHS, nullptr);
    Diags.error(A->Loc, "'=>' changes what a view designates: the left-hand "
                        "side is a " +
                            quote(LT));
    return Ctx.getVoid();
  }
  // An array a call has just made is moved into an `Array`, which takes
  // its extents, as an allocatable does in Fortran.
  // A function of `math` makes no array: it applies to the elements.
  // Nor does a function that none of its declarations has return one
  // (`a = complex(0.0, 1.0)`): its value is given to every element.
  auto MakesNoArray = [&](const Expr *E) {
    auto *N = dyn_cast<NameExpr>(ignoreParens(cast<CallExpr>(E)->Callee));
    if (!N || lookupVar(N->Name))
      return false;
    // What a concept requires is the function of each type: `clone` of
    // an array makes one.
    if (N->Name == "clone")
      return false;
    for (const ConceptDecl *C : Unit->Concepts)
      for (const FunctionDecl *R : C->Requirements)
        if (R->Name == N->Name)
          return false;
    std::vector<FunctionDecl *> Fns = visibleFunctions(N->Name);
    return !Fns.empty() && llvm::all_of(Fns, [](const FunctionDecl *F) {
      Type *R = F->Ty ? F->Ty->getResult() : nullptr;
      // A type parameter may stand for an array.
      return R && !R->isError() && !isa<TypeParamType>(R) &&
             !isa<AssocType>(R) && !isa<HeapArrayType>(R);
    });
  };
  if (const NameExpr *Root =
          Ctx.Indexing && A->Rebind ? rootName(A->LHS) : nullptr)
    Changes.insert(Root->Loc.Offset);
  bool Moves = A->Rebind || (isa<HeapArrayType>(LT) && !A->HasOp &&
                             isa<CallExpr>(ignoreParens(A->RHS)) &&
                             !isElementwiseOp(ignoreParens(A->RHS)) &&
                             !MakesNoArray(ignoreParens(A->RHS)));
  if (isa<DescriptorType>(LT) && !Moves)
    return checkArrayAssign(A, LT, IsSection);
  bool Writable =
      LT->isError() || requireMutablePlace(A->LHS, /*IsAssignment=*/true);
  if (Writable && !LT->isError())
    checkParallelWrite(A->LHS, /*IsAssignment=*/true);
  if (!A->HasOp) {
    expectType(A->RHS, LT);
    return Ctx.getVoid();
  }
  Type *RT = check(A->RHS, LT);
  if (!needsOperatorFn(A->Op, LT, RT)) {
    checkBinaryOperands(A->Loc, A->Op, LT, RT);
    return Ctx.getVoid();
  }
  if (!Writable)
    return Ctx.getVoid();
  // `a op= b` is `operator op=` when there is one, else `a = a op b`
  // (plan §3.7).
  std::string Op = getSpelling(A->Op);
  if (checkOperator(A->Loc, Op + "=", {A->LHS, A->RHS}, A->OpTarget,
                    A->OpTypeArgs, /*Diagnose=*/false)) {
    A->OpIsCompound = true;
    return Ctx.getVoid();
  }
  Type *Result =
      checkOperator(A->Loc, Op, {A->LHS, A->RHS}, A->OpTarget, A->OpTypeArgs);
  if (!Result->isError() && Result != LT)
    Diags.error(A->Loc, "'operator" + Op + "' gives a " + quote(Result) +
                            ", which cannot be assigned to a " + quote(LT));
  return Ctx.getVoid();
}
