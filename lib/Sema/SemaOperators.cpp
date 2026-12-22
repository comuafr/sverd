//===- SemaOperators.cpp - Places and operators ---------------------------===//
//
// Places (what may be assigned or borrowed) and operators, of the
// language and of the program.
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

Sema::PlaceKind Sema::classifyPlace(const Expr *E) const {
  E = ignoreParens(E);
  if (const auto *N = dyn_cast<NameExpr>(E)) {
    if (!N->Var)
      return PlaceKind::NotPlace;
    return N->Var->Mutable ? PlaceKind::Mutable : PlaceKind::Immutable;
  }
  if (const auto *D = dyn_cast<DerefExpr>(E)) {
    bool Mut = false;
    if (auto *R = dyn_cast_or_null<ReferenceType>(D->Sub->Ty))
      Mut = R->isMut();
    else if (auto *P = dyn_cast_or_null<PointerType>(D->Sub->Ty))
      Mut = P->isMut();
    return Mut ? PlaceKind::Mutable : PlaceKind::Immutable;
  }
  const Expr *Base = nullptr;
  if (const auto *F = dyn_cast<FieldExpr>(E)) {
    Base = F->Base;
  } else if (const auto *I = dyn_cast<IndexExpr>(E)) {
    // A user `operator[]` designates a place when it returns a reference.
    if (I->OpTarget) {
      auto *R = dyn_cast<ReferenceType>(I->OpTarget->Ty->getResult());
      return !R           ? PlaceKind::NotPlace
             : R->isMut() ? PlaceKind::Mutable
                          : PlaceKind::Immutable;
    }
    if (I->isSubview())
      return PlaceKind::NotPlace; // a view value
    Base = I->Base;
    // The elements of a view are writable when its type says so, whatever
    // the binding (plan §3.3).
    if (Base->Ty)
      if (auto *V = dyn_cast<ViewType>(stripReferences(Base->Ty)))
        return V->isMut() ? PlaceKind::Mutable : PlaceKind::Immutable;
  }
  if (!Base || !Base->Ty)
    return PlaceKind::NotPlace;
  // Through references, the innermost-reached target is writable only if
  // every reference on the way is `&mut`.
  if (isa<ReferenceType>(Base->Ty)) {
    for (Type *T = Base->Ty; auto *R = dyn_cast<ReferenceType>(T);
         T = R->getPointee())
      if (!R->isMut())
        return PlaceKind::Immutable;
    return PlaceKind::Mutable;
  }
  return classifyPlace(Base);
}

/// If the place \p E is an element of a read-only view, or a part of one,
/// returns the type of the view.
static Type *readOnlyView(const Expr *E) {
  for (;;) {
    E = ignoreParens(E);
    if (const auto *F = dyn_cast<FieldExpr>(E)) {
      E = F->Base;
    } else if (const auto *I = dyn_cast<IndexExpr>(E); I && !I->OpTarget) {
      if (I->Base->Ty)
        if (auto *V = dyn_cast<ViewType>(stripReferences(I->Base->Ty)))
          return V->isMut() ? nullptr : V;
      E = I->Base;
    } else {
      return nullptr;
    }
  }
}

/// If the immutable place \p E is reached through a `&` reference or a `*`
/// pointer, as opposed to being part of an immutable variable, returns "&"
/// or "*"; else null.
static const char *sharedIndirection(const Expr *E) {
  for (;;) {
    E = ignoreParens(E);
    const Expr *Base;
    if (const auto *D = dyn_cast<DerefExpr>(E))
      return D->Sub->Ty && D->Sub->Ty->isPointer() ? "*" : "&";
    else if (const auto *F = dyn_cast<FieldExpr>(E))
      Base = F->Base;
    else if (const auto *I = dyn_cast<IndexExpr>(E); I && I->OpTarget)
      return "&";
    else if (const auto *I = dyn_cast<IndexExpr>(E))
      Base = I->Base;
    else
      return nullptr;
    if (Base->Ty && isa<ReferenceType>(Base->Ty))
      return "&";
    E = Base;
  }
}

bool Sema::requireMutablePlace(const Expr *E, bool IsAssignment) {
  if (const NameExpr *Root = Ctx.Indexing ? rootName(E) : nullptr;
      Root && Root->Var && Root->Var->Mutable) {
    Root->Var->Mutable = false;
    if (classifyPlace(E) != PlaceKind::Mutable)
      Changes.insert(Root->Loc.Offset);
    Root->Var->Mutable = true;
  }
  const char *Verb = IsAssignment ? "assign" : "take a mutable reference";
  switch (classifyPlace(E)) {
  case PlaceKind::Mutable:
    return true;
  case PlaceKind::NotPlace:
    if (const NameExpr *Root = rootName(E); Root && Root->Const) {
      Diags.error(E->Loc, Twine("cannot ") + Verb + " to '" + Root->Name +
                              "', a constant");
      Diags.note(Root->Const->Loc, "declared here");
      return false;
    }
    Diags.error(E->Loc, Twine("cannot ") + Verb +
                            " to an expression that is not a place");
    return false;
  case PlaceKind::Immutable: {
    if (Type *View = readOnlyView(E)) {
      Diags.error(E->Loc, Twine("cannot ") + Verb + " to an element of a " +
                              quote(View) + "; it needs a 'View<mut " +
                              cast<ViewType>(View)->getElement()->str() + ", " +
                              Twine(cast<ViewType>(View)->getRank()) + ">'");
      return false;
    }
    if (const char *Sigil = sharedIndirection(E)) {
      Diags.error(E->Loc, Twine("cannot ") + Verb + " through a '" + Sigil +
                              (Sigil[0] == '&' ? "' reference" : "' pointer") +
                              "; it needs '" + Sigil + "mut'");
      return false;
    }
    const NameExpr *Root = rootName(E);
    const char *Why = Root->Var->IsLoopVar ? "', a loop variable"
                      : Root->Var->IsParam ? "', a parameter"
                                           : "', which is not declared 'mut'";
    Diags.error(E->Loc, Twine("cannot ") + Verb + " to '" + Root->Name + Why);
    Diags.note(Root->Var->Loc, "declared here");
    return false;
  }
  }
  return false;
}

Type *Sema::checkBinaryOperands(SourceLoc Loc, BinaryOp Op, Type *LT,
                                Type *RT) {
  if (LT->isError() || RT->isError())
    return Ctx.getError();
  if (LT != RT) {
    Diags.error(Loc, Twine("operands of '") + getSpelling(Op) +
                         "' have different types " + quote(LT) + " and " +
                         quote(RT));
    return Ctx.getError();
  }
  if (!isBuiltinBinary(Op, LT)) {
    Diags.error(Loc, Twine("operator '") + getSpelling(Op) +
                         "' does not apply to " + quote(LT));
    return Ctx.getError();
  }
  return isComparison(Op) ? Ctx.getBool() : LT;
}

/// Checks a use of operator \p Op on \p Args as a call to a user-defined
/// `operator Op`, and returns its result type. With \p Diagnose unset, an
/// operator that is not defined gives null instead of an error.
Type *Sema::checkOperator(SourceLoc Loc, llvm::StringRef Op,
                          std::vector<Expr *> Args, FunctionDecl *&Target,
                          std::vector<Type *> &TypeArgs, bool Diagnose) {
  llvm::StringRef Name = Ctx.intern(("operator" + Op).str());
  std::vector<FunctionDecl *> Candidates = visibleFunctions(Name);
  // The operators of the library that the operands cannot be for are not
  // candidates (D86): a type without the operator is told so, not shown
  // those of `str` or of `complex`.
  prunePrelude(Candidates, Args, nullptr, /*Always=*/true);
  // A type parameter has the operators its concepts require, and no other.
  if (slotsNamed(Name, nullptr, false).empty())
    for (const Expr *A : Args)
      if (Type *T = A->Ty ? stripReferences(A->Ty) : nullptr;
          T && (isa<TypeParamType>(T) || isa<AssocType>(T))) {
        if (!Diagnose)
          return nullptr;
        auto *AT = dyn_cast<AssocType>(T);
        auto *TP = AT ? AT->getRoot() : cast<TypeParamType>(T);
        Diags.error(Loc, "operator '" + Op + "' does not apply to " + quote(T) +
                             (Env.concepts(TP).empty() ? ""
                              : AT ? ": no concept in the declaration of "
                                     "the associated type requires it"
                                   : ": none of its concepts requires it"));
        return Ctx.getError();
      }
  auto NotDefined = [&]() -> Type * {
    if (!Diagnose)
      return nullptr;
    std::string Types;
    for (size_t I = 0; I != Args.size(); ++I)
      Types += (I ? " and " : "") +
               quote(Args[I]->Ty ? Args[I]->Ty : check(Args[I], nullptr));
    Diags.error(Loc, "operator '" + Op + "' is not defined for " + Types);
    return Ctx.getError();
  };
  if (Candidates.empty())
    return NotDefined();
  // The operators of the prelude (`==` of two `str`) are not those of the
  // program: when none fits, the operator is not defined, as without them.
  bool OnlyPrelude = llvm::all_of(Candidates, [](const FunctionDecl *F) {
    return F->Loc.isPrelude() && !F->SlotConcept;
  });
  // A function that is not generic first, as for a call (plan §3.7).
  std::vector<FunctionDecl *> Plain, Generic;
  for (FunctionDecl *F : Candidates)
    (F->isGeneric() ? Generic : Plain).push_back(F);
  if (!Plain.empty() || Generic.empty()) {
    unsigned Before = Diags.getNumErrors();
    Target = resolveOverload(Loc, Name, Plain, Args, /*AutoRef=*/true,
                             Diagnose && Generic.empty() && !OnlyPrelude);
    if (Target) {
      requireConstCallee(Loc, Target);
      return Target->Ty->getResult();
    }
    if (Generic.empty() && OnlyPrelude && Diags.getNumErrors() == Before)
      return NotDefined();
    if (Generic.empty() || Diags.getNumErrors() != Before)
      return Diagnose ? Ctx.getError() : nullptr;
  }
  // Else the generic operators whose parameters the operands give, an
  // operand being borrowed as for the others (D64).
  std::vector<LitClass> Classes;
  for (Expr *A : Args) {
    Classes.push_back(literalClass(A));
    if (Classes.back() == LitClass::None) {
      if (!A->Ty)
        check(A, nullptr);
      if (A->Ty->isError())
        return Diagnose ? Ctx.getError() : nullptr;
    }
  }
  FunctionDecl *Best = nullptr, *Unmet = nullptr;
  std::vector<Type *> BestArgs;
  Deduction UnmetArgs;
  bool Ambiguous = false;
  for (FunctionDecl *F : Generic) {
    if (F->Unsupported || F->Params.size() != Args.size())
      continue;
    Deduction D;
    for (const GenericParam &P : F->Generics)
      D.Params.push_back(P.Ty);
    D.Bound.assign(D.Params.size(), nullptr);
    bool Viable = !llvm::is_contained(D.Params, nullptr);
    for (size_t I = 0; Viable && I != Args.size(); ++I) {
      if (Classes[I] != LitClass::None)
        continue;
      Type *P = F->Params[I]->Ty;
      if (auto *R = dyn_cast<ReferenceType>(P);
          R && !isa<ReferenceType>(Args[I]->Ty))
        P = R->getPointee();
      Viable = unify(P, Args[I]->Ty, D);
    }
    // What a callable takes and returns says the parameters its
    // constraint mentions, as at a call; then a literal has its default.
    for (size_t I = 0; Viable && I != D.Params.size(); ++I) {
      FunctionType *Wanted = Env.callable(D.Params[I]);
      Type *B = D.Bound[I];
      if (!Wanted || !B)
        continue;
      FunctionType *Sig = dyn_cast<FunctionType>(B);
      if (auto *S = dyn_cast<StructType>(B))
        if (const LambdaExpr *L = S->getDecl()->ClosureOf)
          Sig = L->Fn->Ty;
      if (auto *TP = dyn_cast<TypeParamType>(B))
        Sig = Env.callable(TP);
      if (Sig)
        unify(Wanted, Sig, D);
    }
    for (size_t I = 0; Viable && I != Args.size(); ++I)
      if (auto *TP = dyn_cast<TypeParamType>(F->Params[I]->Ty);
          TP && Classes[I] != LitClass::None &&
          llvm::is_contained(D.Params, TP) && !D.Bound[TP->getIndex()])
        D.Bound[TP->getIndex()] = literalDefault(Classes[I]);
    if (!Viable || llvm::is_contained(D.Bound, nullptr))
      continue;
    TypeMap Map = D.map();
    for (size_t I = 0; Viable && I != Args.size(); ++I) {
      Type *P = Ctx.substitute(F->Params[I]->Ty, Map);
      bool NeedsMut;
      if (Classes[I] != LitClass::None)
        Viable = literalFits(Classes[I], P);
      else
        Viable = isCoercible(Args[I]->Ty, P) ||
                 canViewArg(Args[I], P, NeedsMut) || canAutoRef(Args[I], P);
    }
    // Its `where` clause: `Copy`, how a value is called, and concepts.
    for (size_t I = 0; Viable && I != D.Params.size(); ++I) {
      Viable = !(D.Params[I]->isCopy() && D.Bound[I]->isMoveOnly());
      if (FunctionType *Wanted = Env.callable(D.Params[I]); Viable && Wanted)
        Viable = isCallableAs(D.Bound[I],
                              cast<FunctionType>(Ctx.substitute(Wanted, Map)));
      for (const ConstraintEnv::Bound &B : Env.concepts(D.Params[I])) {
        std::string Why;
        SourceLoc WhyLoc;
        Viable =
            Viable && satisfies(D.Bound[I], B.Concept, D.map(), Why, WhyLoc);
      }
    }
    if (!Viable)
      continue;
    // And its conditions on values, computed for these arguments.
    if (!checkPredicates(Loc, F, D, /*Diagnose=*/false)) {
      Unmet = F;
      UnmetArgs = D;
      continue;
    }
    Ambiguous = Best != nullptr;
    Best = F;
    BestArgs = D.Bound;
  }
  if (!Best && !Diagnose)
    return nullptr;
  // The one that fits but for a condition says which.
  if (!Best && Unmet) {
    checkPredicates(Loc, Unmet, UnmetArgs, /*Diagnose=*/true);
    return Ctx.getError();
  }
  if (!Best || Ambiguous) {
    std::string Types;
    for (size_t I = 0; I != Args.size(); ++I)
      Types += (I ? ", " : "") +
               (Args[I]->Ty ? Args[I]->Ty : check(Args[I], nullptr))->str();
    Diags.error(Loc, Twine(Best ? "ambiguous call to '" : "no overload of '") +
                         Name + (Best ? "' with" : "' accepts") +
                         " arguments (" + Types + ")");
    for (FunctionDecl *F : Candidates)
      Diags.note(F->Loc, "candidate: " + F->Ty->str());
    return Ctx.getError();
  }
  TypeMap Map = ASTContext::makeTypeMap(Best->Generics, BestArgs);
  for (size_t I = 0; I != Args.size(); ++I)
    if (Classes[I] != LitClass::None)
      check(Args[I], Ctx.substitute(Best->Params[I]->Ty, Map));
  Target = Best;
  TypeArgs = std::move(BestArgs);
  requireConstCallee(Loc, Target);
  return Ctx.substitute(Target->Ty->getResult(), Map);
}

Type *Sema::checkBinary(BinaryExpr *E, Type *Hint) {
  if (isLogical(E->Op)) {
    expectType(E->LHS, Ctx.getBool());
    expectType(E->RHS, Ctx.getBool());
    return Ctx.getBool();
  }
  if (isComparison(E->Op))
    Hint = nullptr;
  llvm::SaveAndRestore<unsigned> Free(Elementwise.Free,
                                      Elementwise.Free + isComparison(E->Op));
  // An unsuffixed literal takes the type of the other operand.
  Type *LT, *RT;
  if (literalClass(E->LHS) != LitClass::None &&
      literalClass(E->RHS) == LitClass::None) {
    RT = check(E->RHS, Hint);
    LT = check(E->LHS, RT);
  } else {
    LT = check(E->LHS, Hint);
    RT = check(E->RHS, LT);
  }
  if (isElementOp(E->Op) && !LT->isError() && !RT->isError() &&
      (misplacedArrayExpr(E, getSpelling(E->Op), LT) ||
       misplacedArrayExpr(E, getSpelling(E->Op), RT)))
    return Ctx.getError();
  if (needsOperatorFn(E->Op, LT, RT))
    return checkOperator(E->Loc, getSpelling(E->Op), {E->LHS, E->RHS},
                         E->OpTarget, E->OpTypeArgs);
  return checkBinaryOperands(E->Loc, E->Op, LT, RT);
}

/// An operation on an array or a view where no array can be made (D71):
/// an argument, an operand of something else. Unless the program has
/// that operator on arrays.
bool Sema::misplacedArrayExpr(const Expr *E, llvm::StringRef Op, Type *T) {
  if (!isa<DescriptorType>(stripReferences(T)))
    return false;
  for (const FunctionDecl *F :
       visibleFunctions(Ctx.intern(("operator" + Op).str())))
    for (const VarDecl *P : F->Params)
      if (P->Ty && isa<DescriptorType>(stripReferences(P->Ty)))
        return false;
  Diags.error(E->Loc, "an expression on arrays makes a new array, which "
                      "needs a name: it is the value of a 'let' or of a "
                      "'return', or the right-hand side of an assignment "
                      "to an array");
  return true;
}
