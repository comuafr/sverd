//===- SemaTry.cpp - try --------------------------------------------------===//
//
// `try` (plan §3.12): its checks and the evaluation order of the
// operands that precede it in its statement.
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

/// Whether \p E has a `try` where `tryOrder` looks for them.
static bool hasTry(const Expr *E) {
  if (!E)
    return false;
  // A temporary array used in place is made ahead of the statement too.
  if (E->HeldTemp)
    return true;
  switch (E->getKind()) {
  case Expr::EK_Ternary:
    return hasTry(cast<TernaryExpr>(E)->Cond) ||
           hasTry(cast<TernaryExpr>(E)->Then) ||
           hasTry(cast<TernaryExpr>(E)->Else);
  case Expr::EK_Index:
    return hasTry(cast<IndexExpr>(E)->Base) ||
           llvm::any_of(cast<IndexExpr>(E)->Indices, hasTry);
  case Expr::EK_Range:
    return hasTry(cast<RangeExpr>(E)->Lo) || hasTry(cast<RangeExpr>(E)->Hi);
  case Expr::EK_Try:
    return true;
  case Expr::EK_Paren:
    return hasTry(cast<ParenExpr>(E)->Sub);
  case Expr::EK_AddrOf:
    // A borrowed temporary is made ahead of the statement, as a `try` is.
    return cast<AddrOfExpr>(E)->Temp || hasTry(cast<AddrOfExpr>(E)->Sub);
  case Expr::EK_Unary:
    return hasTry(cast<UnaryExpr>(E)->Sub);
  case Expr::EK_Cast:
    return hasTry(cast<CastExpr>(E)->Sub);
  case Expr::EK_Deref:
    return hasTry(cast<DerefExpr>(E)->Sub);
  case Expr::EK_Field:
    return hasTry(cast<FieldExpr>(E)->Base);
  case Expr::EK_Binary:
    return hasTry(cast<BinaryExpr>(E)->LHS) || hasTry(cast<BinaryExpr>(E)->RHS);
  case Expr::EK_Assign:
    return hasTry(cast<AssignExpr>(E)->RHS) || hasTry(cast<AssignExpr>(E)->LHS);
  case Expr::EK_Call:
    return hasTry(cast<CallExpr>(E)->Callee) ||
           llvm::any_of(cast<CallExpr>(E)->Args, hasTry);
  case Expr::EK_StructLit:
    return llvm::any_of(cast<StructLitExpr>(E)->Fields,
                        [](const auto &F) { return hasTry(F.Value); });
  default:
    return false;
  }
}

/// \p E has an effect, or reads what can change, and \p After is what is
/// evaluated after it: when a `try` is there, the value of \p E goes to a
/// variable ahead of the statement, and the `try` can still be tested
/// ahead. Returns whether the order is kept.
bool Sema::spillBefore(Expr *E, llvm::ArrayRef<Expr *> After) {
  if (!llvm::any_of(After, hasTry))
    return false;
  if (SawElementwise || E->Elementwise || !E->Ty || E->Ty->isError() ||
      E->Ty->isVoid())
    return false;
  E->Spill = true;
  Spills.push_back(E);
  return true;
}

/// Marks the `try` of \p E that nothing with an effect comes before, in the
/// order of evaluation, once what comes before is spilled. Returns whether
/// \p E itself has no effect and reads nothing that can change, once its
/// `try` are made ahead.
bool Sema::tryOrder(Expr *E) {
  // A temporary array used in place (D88): what it is made of is ordered
  // first, then it goes to a variable ahead of the statement.
  if (E->HeldTemp && !E->Spill && !Holding.count(E)) {
    Holding.insert(E);
    tryOrder(E);
    Holding.erase(E);
    if (SawElementwise || E->Elementwise)
      return false;
    E->Spill = true;
    Spills.push_back(E);
    return true;
  }
  switch (E->getKind()) {
  case Expr::EK_IntLit:
  case Expr::EK_FloatLit:
  case Expr::EK_BoolLit:
  case Expr::EK_StringLit:
    return true;
  case Expr::EK_Name: {
    auto *N = cast<NameExpr>(E);
    return N->Const || N->Fn || (N->Var && !N->Var->Mutable);
  }
  case Expr::EK_Path:
    return true;
  case Expr::EK_TypeQuery:
    return true;
  case Expr::EK_Paren:
    return tryOrder(cast<ParenExpr>(E)->Sub);
  case Expr::EK_AddrOf: {
    // A temporary (D88): its value goes to a variable ahead of the
    // statement, whose address is then always the same.
    if (auto *A = cast<AddrOfExpr>(E); A->Temp) {
      tryOrder(A->Sub);
      if (SawElementwise || A->Sub->Elementwise)
        return false;
      A->Hoisted = true;
      // `&make().a`: the whole value is kept, and its field borrowed.
      Expr *Root = ignoreParens(A->Sub);
      while (auto *F = dyn_cast<FieldExpr>(Root))
        Root = ignoreParens(F->Base);
      Root->Spill = true;
      Spills.push_back(Root);
      return true;
    }
    // The address of a variable, or of a field of one, is always the same.
    Expr *P = ignoreParens(cast<AddrOfExpr>(E)->Sub);
    while (auto *F = dyn_cast<FieldExpr>(P))
      P = ignoreParens(F->Base);
    if (auto *N = dyn_cast<NameExpr>(P); N && N->Var)
      return true;
    return tryOrder(cast<AddrOfExpr>(E)->Sub);
  }
  case Expr::EK_Try: {
    auto *T = cast<TryExpr>(E);
    T->Hoisted = true;
    T->Before = Spills;
    tryOrder(T->Sub);
    return true;
  }
  case Expr::EK_Unary:
    tryOrder(cast<UnaryExpr>(E)->Sub);
    return false;
  case Expr::EK_Cast:
    tryOrder(cast<CastExpr>(E)->Sub);
    return false;
  case Expr::EK_Deref:
    tryOrder(cast<DerefExpr>(E)->Sub);
    return false;
  case Expr::EK_Field:
    tryOrder(cast<FieldExpr>(E)->Base);
    return false;
  case Expr::EK_Binary: {
    auto *B = cast<BinaryExpr>(E);
    // The right of `&&` and `||` is not always evaluated: with a `try`
    // there, the whole is made ahead, the right side under a test.
    if (B->Op == BinaryOp::LogAnd || B->Op == BinaryOp::LogOr) {
      tryOrder(B->LHS);
      if (!hasTry(B->RHS) || B->OpTarget || SawElementwise || !E->Ty ||
          !E->Ty->isBool())
        return false;
      E->LazyTry = true;
      size_t Mark = Spills.size();
      tryOrder(B->RHS);
      Spills.resize(Mark);
      return true;
    }
    if (tryOrder(B->LHS) || (!B->OpTarget && spillBefore(B->LHS, {B->RHS})))
      tryOrder(B->RHS);
    return false;
  }
  case Expr::EK_Ternary: {
    auto *T = cast<TernaryExpr>(E);
    tryOrder(T->Cond);
    // A `try` in a branch: the choice is made ahead, each branch with
    // its own tests.
    if ((!hasTry(T->Then) && !hasTry(T->Else)) || T->PerElement ||
        SawElementwise || E->Elementwise || !E->Ty || E->Ty->isError() ||
        E->Ty->isVoid())
      return false;
    E->LazyTry = true;
    size_t Mark = Spills.size();
    tryOrder(T->Then);
    Spills.resize(Mark);
    tryOrder(T->Else);
    Spills.resize(Mark);
    return true;
  }
  case Expr::EK_Index: {
    // The indices in order, then the element, which can change.
    auto *I = cast<IndexExpr>(E);
    if (I->OpTarget)
      return false;
    Expr *Base = ignoreParens(I->Base);
    while (auto *F = dyn_cast<FieldExpr>(Base))
      Base = ignoreParens(F->Base);
    if (!isa<NameExpr>(Base) && !tryOrder(I->Base))
      return false;
    // The bounds of a range are two values.
    std::vector<Expr *> Parts;
    for (Expr *X : I->Indices) {
      if (auto *R = dyn_cast<RangeExpr>(X)) {
        if (R->Lo)
          Parts.push_back(R->Lo);
        if (R->Hi)
          Parts.push_back(R->Hi);
      } else {
        Parts.push_back(X);
      }
    }
    for (size_t J = 0; J != Parts.size(); ++J)
      if (!tryOrder(Parts[J]) &&
          !spillBefore(Parts[J],
                       llvm::ArrayRef<Expr *>(Parts).drop_front(J + 1)))
        return false;
    return false;
  }
  case Expr::EK_Assign: {
    auto *A = cast<AssignExpr>(E);
    // Naming a variable or its field evaluates nothing. The indices of
    // `a[i] = e` and of `a[i] += e` are evaluated after `e` (D39).
    Expr *L = ignoreParens(A->LHS);
    std::vector<Expr *> Indices;
    for (;;) {
      if (auto *F = dyn_cast<FieldExpr>(L)) {
        L = ignoreParens(F->Base);
      } else if (auto *I = dyn_cast<IndexExpr>(L);
                 I && !I->OpTarget && !I->isSubview()) {
        Indices.insert(Indices.begin(), I->Indices.begin(), I->Indices.end());
        L = ignoreParens(I->Base);
      } else {
        break;
      }
    }
    if (!isa<NameExpr>(L) || A->OpTarget)
      return false;
    if (!tryOrder(A->RHS) && !spillBefore(A->RHS, Indices) &&
        llvm::any_of(Indices, hasTry))
      return false;
    for (size_t J = 0; J != Indices.size(); ++J)
      if (!tryOrder(Indices[J]) &&
          !spillBefore(Indices[J],
                       llvm::ArrayRef<Expr *>(Indices).drop_front(J + 1)))
        return false;
    return false;
  }
  case Expr::EK_Call: {
    auto *C = cast<CallExpr>(E);
    Expr *Callee = ignoreParens(C->Callee);
    if (!isa<NameExpr>(Callee) && !isa<PathExpr>(Callee) && !C->IsMethodCall &&
        !tryOrder(Callee))
      return false;
    // The arguments of a function of the program, or of `min`, `sqrt`
    // and the like, are values.
    bool Plain =
        (C->Builtin == BuiltinFn::None || C->Builtin == BuiltinFn::Math) &&
        !C->PerElement && C->Fused.empty();
    for (size_t I = 0; I != C->Args.size(); ++I)
      if (!tryOrder(C->Args[I]) &&
          !(Plain &&
            spillBefore(C->Args[I],
                        llvm::ArrayRef<Expr *>(C->Args).drop_front(I + 1))))
        return false;
    return false;
  }
  case Expr::EK_StructLit: {
    auto &Fields = cast<StructLitExpr>(E)->Fields;
    for (size_t I = 0; I != Fields.size(); ++I) {
      if (tryOrder(Fields[I].Value))
        continue;
      std::vector<Expr *> After;
      for (size_t J = I + 1; J != Fields.size(); ++J)
        After.push_back(Fields[J].Value);
      if (!spillBefore(Fields[I].Value, After))
        return false;
    }
    return false;
  }
  default:
    return false;
  }
}

/// `try e` (plan §3.12).
Type *Sema::checkTry(TryExpr *T) {
  if (!ParallelFrames.empty())
    Diags.error(T->Loc, "'try' is not allowed in a 'parallel for'");
  if (CurFn && CurFn->fuses())
    Diags.error(T->Loc, "'try' in a function with a '[[fused]]' parameter is "
                        "not supported yet");
  Type *Ty = check(T->Sub, nullptr);
  if (Ty->isError())
    return Ctx.getError();
  auto *ET = dyn_cast<EnumType>(Ty);
  EnumDecl *D = ET ? ET->getDecl() : nullptr;
  const EnumDecl *G = D ? D->origin() : nullptr;
  bool IsOption = G && G->Loc.isPrelude() && G->Name == "Option";
  bool IsResult = G && G->Loc.isPrelude() && G->Name == "Result";
  if (!IsOption && !IsResult) {
    Diags.error(T->Sub->Loc,
                "'try' needs an 'Option' or a 'Result', found " + quote(Ty));
    return Ctx.getError();
  }
  if (inConst() || !CurFn) {
    Diags.error(T->Loc, Twine("'try' is not allowed in ") + constContext());
    return Ctx.getError();
  }
  Type *Ret = CurFn->Ty->getResult();
  if (Ret->isError())
    return Ctx.getError();
  auto *RT = dyn_cast<EnumType>(Ret);
  EnumDecl *RD = RT ? RT->getDecl() : nullptr;
  if (!RD || RD->origin() != G) {
    Diags.error(T->Loc, Twine("'try' on ") +
                            (IsOption ? "an 'Option'" : "a 'Result'") +
                            " returns from a function that returns " +
                            (IsOption ? "an 'Option'" : "a 'Result'") + "; '" +
                            CurFn->Name + "' returns " + quote(Ret));
    return Ctx.getError();
  }
  if (IsResult && RD->TypeArgs[1] != D->TypeArgs[1]) {
    Diags.error(T->Loc, "'try' returns the error as it is: " + quote(Ty) +
                            " has the error " + quote(D->TypeArgs[1]) + ", '" +
                            CurFn->Name + "' returns " + quote(Ret) +
                            ", whose error is " + quote(RD->TypeArgs[1]));
    return Ctx.getError();
  }
  T->Enum = D;
  T->OkVariant = IsOption ? 1 : 0;
  T->RetTy = Ret;
  if (!TryList)
    Diags.error(T->Loc, "'try' in the range of an inner index of a 'for' "
                        "is not supported yet: the range is evaluated at "
                        "each turn of the loops around it");
  else
    TryList->push_back(T);
  return D->Variants[T->OkVariant].Payload[0];
}
