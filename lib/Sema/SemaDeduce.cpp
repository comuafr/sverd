//===- SemaDeduce.cpp - Deduction -----------------------------------------===//
//
// Unification and deduction of generic arguments, and the choice among
// generic candidates (plan §3.7, §3.9).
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

/// Finds what the parameters of \p D stand for so that the pattern \p P,
/// the type of a parameter, takes a value of type \p A. False when the
/// two have different shapes. Two bindings that disagree are left to the
/// check of the argument against the type they give.
bool Sema::unify(Type *P, Type *A, Deduction &D) {
  if (auto *TP = dyn_cast<TypeParamType>(P)) {
    unsigned I = TP->getIndex();
    if (I >= D.Params.size() || D.Params[I] != TP)
      return true; // a parameter of the function around: a type as another
    if (A->isVoid() || A->isError() || A->isValue() != TP->isValueParam())
      return false;
    if (!D.Bound[I])
      D.Bound[I] = A;
    return true;
  }
  // A value: the same one, or an expression on parameters, which tells
  // nothing about them and is compared once they are known.
  if (P->isValue())
    return P->isDependent() ? A->isValue() : P == A;
  if (!P->isDependent())
    return true;
  switch (P->getKind()) {
  case Type::TK_Reference: {
    auto *AR = dyn_cast<ReferenceType>(A);
    return AR &&
           unify(cast<ReferenceType>(P)->getPointee(), AR->getPointee(), D);
  }
  case Type::TK_Pointer: {
    auto *AP = dyn_cast<PointerType>(A);
    return AP && unify(cast<PointerType>(P)->getPointee(), AP->getPointee(), D);
  }
  case Type::TK_Array: {
    auto *PA = cast<ArrayType>(P);
    auto *AA = dyn_cast<ArrayType>(A);
    return AA && unify(PA->getSizeValue(), AA->getSizeValue(), D) &&
           unify(PA->getElement(), AA->getElement(), D);
  }
  case Type::TK_HeapArray: {
    auto *PA = cast<HeapArrayType>(P);
    auto *AA = dyn_cast<HeapArrayType>(A);
    return AA && unify(Ctx.rankValue(PA), Ctx.rankValue(AA), D) &&
           unify(PA->getElement(), AA->getElement(), D);
  }
  case Type::TK_View: {
    // A view, or an array passed for it (plan §3.6). A type parameter
    // never stands for `mut U` (plan §3.2): it is the element type.
    auto *PV = cast<ViewType>(P);
    auto *AD =
        dyn_cast<DescriptorType>(isa<ViewType>(A) ? A : stripReferences(A));
    return AD && unify(Ctx.rankValue(PV), Ctx.rankValue(AD), D) &&
           unify(PV->getElement(), AD->getElement(), D);
  }
  case Type::TK_Function: {
    auto *PF = cast<FunctionType>(P);
    auto *AF = dyn_cast<FunctionType>(A);
    // A lambda without captures is as good as a function.
    if (auto *AS = dyn_cast<StructType>(A))
      if (const LambdaExpr *L = AS->getDecl()->ClosureOf;
          L && L->Captures.empty())
        AF = L->Fn->Ty;
    if (!AF || AF->getParams().size() != PF->getParams().size() ||
        AF->isVariadic() != PF->isVariadic())
      return false;
    for (size_t I = 0; I != PF->getParams().size(); ++I)
      if (!unify(PF->getParams()[I], AF->getParams()[I], D))
        return false;
    if (AF->getResult()->isVoid())
      return !PF->getResult()->isDependent();
    return unify(PF->getResult(), AF->getResult(), D);
  }
  case Type::TK_Struct: {
    const StructDecl *PD = cast<StructType>(P)->getDecl();
    auto *AS = dyn_cast<StructType>(A);
    if (!AS)
      return false;
    const StructDecl *AD = AS->getDecl();
    if (PD->SplitOf)
      return AD->SplitOf && unify(PD->SplitOf, AD->SplitOf, D);
    if (AD->origin() != PD->origin() ||
        AD->TypeArgs.size() != PD->TypeArgs.size())
      return false;
    for (size_t I = 0; I != PD->TypeArgs.size(); ++I)
      if (!unify(PD->TypeArgs[I], AD->TypeArgs[I], D))
        return false;
    return true;
  }
  case Type::TK_Enum: {
    const EnumDecl *PD = cast<EnumType>(P)->getDecl();
    auto *AE = dyn_cast<EnumType>(A);
    if (!AE || AE->getDecl()->origin() != PD->origin())
      return false;
    for (size_t I = 0; I != PD->TypeArgs.size(); ++I)
      if (!unify(PD->TypeArgs[I], AE->getDecl()->TypeArgs[I], D))
        return false;
    return true;
  }
  case Type::TK_Assoc:
    // Tells nothing of the parameter: compared once it is known.
    return true;
  default:
    return false;
  }
}

/// Whether a value of type \p T is called with the signature \p Sig, as
/// `where F: fn(...)` asks: a function of that type, a closure with that
/// signature, or a type parameter constrained the same way (plan §3.8).
bool Sema::isCallableAs(Type *T, FunctionType *Sig) const {
  if (T == Sig)
    return true;
  if (auto *S = dyn_cast<StructType>(T))
    if (const LambdaExpr *L = S->getDecl()->ClosureOf)
      return L->Fn->Ty == Sig;
  if (auto *TP = dyn_cast<TypeParamType>(T))
    return Env.callable(TP) == Sig;
  return false;
}

/// Finds the type arguments of a call of the generic \p F with the
/// arguments of \p E: those written (\p Explicit), those the qualifying
/// type \p QualTy gives to the parameters of an `impl<T>` block, the others
/// deduced from the arguments. Then checks the constraints and the
/// arguments against the signature they give. The expected type \p Hint
/// only tells the type of a literal argument, as it does everywhere. With
/// \p Diagnose, checks the arguments itself and reports what fails;
/// without, they are checked already, except the literals, which are left
/// alone.
bool Sema::deduce(CallExpr *E, llvm::StringRef Name, FunctionDecl *F,
                  Type *QualTy, llvm::ArrayRef<Type *> Explicit, Type *Hint,
                  bool Diagnose, std::vector<Type *> &Out, bool AsValue) {
  auto Fail = [&] {
    if (Diagnose)
      for (Expr *A : E->Args)
        if (!A->Ty)
          check(A, nullptr);
    return false;
  };
  if (F->Unsupported)
    return Fail(); // reported with the declaration
  Deduction D;
  for (const GenericParam &P : F->Generics)
    D.Params.push_back(P.Ty);
  D.Bound.assign(D.Params.size(), nullptr);
  size_t Own = F->Generics.size() - F->NumImplGenerics;
  if (!Explicit.empty()) {
    // The first ones may be written and the others deduced.
    if (Explicit.size() > Own) {
      if (Diagnose) {
        Diags.error(E->Loc, "'" + Name + "' takes " + Twine(Own) +
                                " type argument" + (Own == 1 ? "" : "s") +
                                ", " + Twine(Explicit.size()) + " given");
        Diags.note(F->Loc, "declared here");
      }
      return Fail();
    }
    for (size_t I = 0; I != Explicit.size(); ++I) {
      Type *Arg = Explicit[I];
      if (!checkArgKind(E->Loc, F->Generics[F->NumImplGenerics + I], Arg,
                        Diagnose))
        return Fail();
      D.Bound[F->NumImplGenerics + I] = Arg;
    }
  }
  if (QualTy && F->NumImplGenerics && !unify(F->ImplTy, QualTy, D)) {
    if (Diagnose) {
      Diags.error(E->Loc, "'" + Name + "' belongs to the impl of " +
                              quote(F->ImplTy) + ", which " + quote(QualTy) +
                              " is not");
      Diags.note(F->Loc, "declared here");
    }
    return Fail();
  }
  // The function as a value: nothing is passed, the function type the
  // context expects says the parameters that are not written.
  size_t N = AsValue ? 0 : F->Params.size();
  if (AsValue && Hint)
    unify(F->Ty, Hint, D);
  if (E->Args.size() != N) {
    if (Diagnose) {
      Diags.error(E->Loc, "function '" + F->Name + "' expects " + Twine(N) +
                              (N == 1 ? " argument, " : " arguments, ") +
                              Twine(E->Args.size()) + " given");
      Diags.note(F->Loc, "declared here");
    }
    return Fail();
  }

  // What the arguments say; a literal follows the others.
  std::vector<LitClass> Classes;
  for (size_t I = 0; I != N; ++I) {
    Expr *A = E->Args[I];
    Type *P = F->Params[I]->Ty;
    Classes.push_back(literalClass(A));
    if (Classes.back() != LitClass::None)
      continue;
    if (Diagnose && !A->Ty)
      check(A, argumentHint(P));
    if (A->Ty->isError())
      return Fail();
    if (!unify(P, A->Ty, D)) {
      if (Diagnose) {
        mismatch(A, Ctx.substitute(P, D.map()), A->Ty);
        Diags.note(F->Loc,
                   "in this call of '" + F->Name + "', a " + quote(F->Ty));
      }
      return Fail();
    }
  }
  // A literal for a parameter still free: the type the context expects of
  // the result says, as in `let x: i32 = id(1);`, else the default one.
  Deduction FromHint = D;
  FromHint.Bound.assign(D.Params.size(), nullptr);
  if (Hint && !Hint->isError())
    unify(F->Ty->getResult(), Hint, FromHint);
  for (size_t I = 0; I != N; ++I) {
    auto *TP = dyn_cast<TypeParamType>(F->Params[I]->Ty);
    if (Classes[I] == LitClass::None || !TP ||
        TP->getIndex() >= D.Params.size() || D.Params[TP->getIndex()] != TP ||
        D.Bound[TP->getIndex()])
      continue;
    Type *H = FromHint.Bound[TP->getIndex()];
    D.Bound[TP->getIndex()] =
        H && literalFits(Classes[I], H) ? H : literalDefault(Classes[I]);
  }
  // What a callable takes and returns says the parameters its constraint
  // mentions: `where F: fn(&[N]f64) -> f64` and a lambda on `&[9]f64`.
  for (size_t I = 0; I != D.Params.size(); ++I) {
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
  for (size_t I = 0; I != D.Params.size(); ++I)
    if (!D.Bound[I]) {
      if (Diagnose) {
        Diags.error(
            E->Loc,
            Twine("cannot deduce the ") +
                (D.Params[I]->isValueParam() ? "value" : "type") +
                " parameter '" + D.Params[I]->getName() + "' of '" + F->Name +
                "'; write it, as in '" +
                (AsValue && I < F->NumImplGenerics
                     ? "Type::<...>::" + F->Name.str() + "'"
                     : Name.str() + (AsValue ? "::<...>'" : "::<...>(...)'")));
        Diags.note(F->Generics[I].Loc, "declared here");
      }
      return Fail();
    }
  TypeMap Map = D.map();

  // The constraints (plan §3.9): checked here, at the call.
  for (size_t I = 0; I != D.Params.size(); ++I) {
    FunctionType *Wanted = Env.callable(D.Params[I]);
    if (!Wanted)
      continue;
    auto *Sig = cast<FunctionType>(Ctx.substitute(Wanted, Map));
    if (isCallableAs(D.Bound[I], Sig))
      continue;
    if (Diagnose) {
      Diags.error(E->Loc, quote(D.Bound[I]) + " does not satisfy '" +
                              D.Params[I]->getName() + ": " + Sig->str() +
                              "', which '" + F->Name + "' requires");
      Diags.note(F->Generics[I].ConstraintLoc, "the constraint is here");
      if (auto *S = dyn_cast<StructType>(D.Bound[I]))
        if (const LambdaExpr *L = S->getDecl()->ClosureOf)
          Diags.note(L->Loc, "the lambda is a " + quote(L->Fn->Ty));
    }
    return Fail();
  }

  for (size_t I = 0; I != D.Params.size(); ++I) {
    if (!D.Params[I]->isCopy() || !D.Bound[I]->isMoveOnly())
      continue;
    if (Diagnose) {
      Diags.error(E->Loc, quote(D.Bound[I]) + " does not satisfy '" +
                              D.Params[I]->getName() + ": Copy', which '" +
                              F->Name + "' requires");
      Diags.note(F->Generics[I].CopyLoc, "the constraint is here");
      if (isa<TypeParamType>(D.Bound[I]))
        Diags.note(E->Loc, "a type parameter is 'Copy' with a constraint such "
                           "as 'where " +
                               D.Bound[I]->str() + ": Copy'");
      else if (isa<AssocType>(D.Bound[I]))
        Diags.note(E->Loc, "an associated type is 'Copy' when its concept "
                           "declares it so: 'type " +
                               cast<AssocType>(D.Bound[I])->getName() +
                               ": Copy;'");
      else
        Diags.note(E->Loc, "a value of this type is moved: the type has a "
                           "destructor, or holds a value that has one");
    }
    return Fail();
  }
  for (size_t I = 0; I != D.Params.size(); ++I)
    for (const ConstraintEnv::Bound &B : Env.concepts(D.Params[I])) {
      std::string Why;
      SourceLoc WhyLoc = E->Loc;
      if (satisfies(D.Bound[I], B.Concept, D.map(), Why, WhyLoc))
        continue;
      if (Diagnose) {
        Diags.error(E->Loc, quote(D.Bound[I]) + " does not satisfy '" +
                                D.Params[I]->getName() + ": " +
                                B.Concept->str() + "', which '" + F->Name +
                                "' requires");
        Diags.note(B.Loc, "the constraint is here");
        Diags.note(WhyLoc, Why);
      }
      return Fail();
    }
  if (!checkPredicates(E->Loc, F, D, Diagnose))
    return Fail();

  // The arguments against the signature the type arguments give.
  bool Ok = true;
  for (size_t I = 0; I != N; ++I) {
    Expr *A = E->Args[I];
    Type *P = Ctx.substitute(F->Params[I]->Ty, Map);
    if (Classes[I] != LitClass::None) {
      if (Diagnose)
        Ok &= expectArg(A, P);
      else
        Ok &= literalFits(Classes[I], P);
      continue;
    }
    bool NeedsMut = false;
    if (isCoercible(A->Ty, P) || canViewArg(A, P, NeedsMut))
      continue;
    Ok = false;
    if (!Diagnose)
      continue;
    if (NeedsMut)
      Diags.error(A->Loc, "passing this " + quote(stripReferences(A->Ty)) +
                              " as a " + quote(P) + " needs a mutable array");
    else
      mismatch(A, P, A->Ty);
  }
  if (!Ok)
    return Fail();

  // A type the instantiation would make and the language has not; one the
  // signature has whatever the arguments was reported with it.
  std::vector<Type *> Made = D.Bound;
  if (Ctx.findInvalidType(F->Ty).empty())
    Made.push_back(Ctx.substitute(F->Ty, Map));
  for (Type *T : Made)
    if (std::string Why = Ctx.findInvalidType(T); !Why.empty()) {
      if (Diagnose)
        Diags.error(E->Loc, Why);
      return false;
    }
  Out = D.Bound;
  return true;
}

/// For the call of \p F with the type arguments \p Bound, what its
/// constraints say: this type satisfies this concept (those it requires
/// included), is `Copy`, is called with this signature. The conditions on
/// values are opaque and are not here.
Sema::Facts Sema::constraintFacts(const FunctionDecl *F,
                                  const std::vector<Type *> &Bound) {
  static const char CopyTag = 0;
  Facts Result;
  TypeMap Map = ASTContext::makeTypeMap(F->Generics, Bound);
  for (size_t I = 0; I != F->Generics.size() && I != Bound.size(); ++I) {
    const TypeParamType *P = F->Generics[I].Ty;
    if (!P || !Bound[I])
      continue;
    std::vector<ConceptDecl *> All;
    bool Copy = P->isCopy();
    for (const ConstraintEnv::Bound &B : Env.concepts(P))
      conceptClosure(Ctx.substituteConcept(B.Concept, Map), All, Copy,
                     Bound[I]);
    for (ConceptDecl *C : All)
      Result.insert({Bound[I], C});
    if (Copy)
      Result.insert({Bound[I], &CopyTag});
    if (FunctionType *Sig = Env.callable(P))
      Result.insert({Bound[I], Ctx.substitute(Sig, Map)});
  }
  return Result;
}

/// Chooses among \p Candidates the function that \p E calls and checks the
/// arguments (plan §3.7): a function that is not generic first, else the
/// generic ones whose type arguments can be found and whose constraints
/// hold.
Type *Sema::resolveCall(CallExpr *E, llvm::StringRef Name,
                        llvm::ArrayRef<FunctionDecl *> Candidates, Type *QualTy,
                        const std::vector<TypeRepr *> &TypeArgs, Type *Hint) {
  if (llvm::none_of(Candidates,
                    [](const FunctionDecl *F) { return F->fuses(); }))
    return resolveAmong(E, Name, Candidates, QualTy, TypeArgs, Hint);
  std::vector<FunctionDecl *> Left = Candidates;
  std::vector<FusedArg> Fused;
  if (!fusedArgs(E, Name, Left, Fused)) {
    for (Expr *A : E->Args)
      if (!A->Ty)
        check(A, nullptr);
    return Ctx.getError();
  }
  if (!Fused.empty())
    PreChecked = E;
  Type *T = resolveAmong(E, Name, Left, QualTy, TypeArgs, Hint);
  finishFused(E, Fused);
  return T;
}

Type *Sema::resolveAmong(CallExpr *E, llvm::StringRef Name,
                         llvm::ArrayRef<FunctionDecl *> Candidates,
                         Type *QualTy, const std::vector<TypeRepr *> &TypeArgs,
                         Type *Hint) {
  auto CheckArgsOnly = [&] {
    for (Expr *A : E->Args)
      if (!A->Ty || literalClass(A) != LitClass::None)
        check(A, nullptr);
    return Ctx.getError();
  };
  std::vector<FunctionDecl *> Plain, Generic;
  for (FunctionDecl *F : Candidates)
    (F->isGeneric() ? Generic : Plain).push_back(F);
  std::vector<Type *> Explicit;
  if (!TypeArgs.empty()) {
    bool Ok = true;
    for (const TypeRepr *R : TypeArgs) {
      Explicit.push_back(resolveGenericArg(R));
      Ok &= !Explicit.back()->isError();
    }
    // Type arguments belong to the function, not to the impl block: those
    // are with the type, `Pair::<i32>::new`.
    std::vector<FunctionDecl *> Taking;
    for (FunctionDecl *F : Generic)
      if (F->Generics.size() > F->NumImplGenerics)
        Taking.push_back(F);
    if (Taking.empty()) {
      Diags.error(E->Loc, "'" + Name +
                              "' is not a generic function: it takes no type "
                              "arguments");
      return CheckArgsOnly();
    }
    if (!Ok)
      return CheckArgsOnly();
    Plain.clear();
    Generic = Taking;
  }

  FunctionDecl *Target = nullptr;
  std::vector<Type *> Bound;
  if (Generic.empty()) {
    // An argument already checked (requirementsFor) is not checked again.
    bool Typed = PreChecked == E;
    if (Plain.size() == 1 && !Typed) {
      Target = Plain[0];
      checkArgs(E, Target);
    } else {
      Target = resolveOverload(E->Loc, Name, Plain, E->Args,
                               /*AutoRef=*/false, /*Diagnose=*/true);
      if (!Target)
        return Ctx.getError();
    }
  } else if (Generic.size() == 1 && Plain.empty()) {
    Target = Generic[0];
    if (!deduce(E, Name, Target, QualTy, Explicit, Hint, /*Diagnose=*/true,
                Bound))
      return Ctx.getError();
  } else {
    if (!Plain.empty()) {
      unsigned Before = Diags.getNumErrors();
      Target = resolveOverload(E->Loc, Name, Plain, E->Args,
                               /*AutoRef=*/false, /*Diagnose=*/false);
      if (Diags.getNumErrors() != Before)
        return Ctx.getError(); // ambiguous
    }
    if (!Target) {
      bool AnyError = false;
      for (Expr *A : E->Args)
        if (literalClass(A) == LitClass::None) {
          if (!A->Ty)
            check(A, nullptr);
          AnyError |= A->Ty->isError();
        }
      if (AnyError)
        return CheckArgsOnly();
      std::vector<FunctionDecl *> Viable;
      std::vector<std::vector<Type *>> Bounds;
      for (FunctionDecl *F : Generic) {
        std::vector<Type *> B;
        if (deduce(E, Name, F, QualTy, Explicit, Hint, /*Diagnose=*/false, B)) {
          Viable.push_back(F);
          Bounds.push_back(std::move(B));
        }
      }
      // The reductions of the library are one function in several forms: the
      // first that accepts the type, unless another asks for more.
      bool Forms = llvm::all_of(Viable, [](const FunctionDecl *F) {
        return F->Loc.isPrelude() && F->fuses();
      });
      // Among several, the most constrained: its constraints imply those
      // of each other one (plan §3.7). A condition on values is opaque:
      // nothing implies it, and it makes no function more constrained.
      if (Viable.size() > 1) {
        std::vector<Facts> Said;
        for (size_t I = 0; I != Viable.size(); ++I)
          Said.push_back(constraintFacts(Viable[I], Bounds[I]));
        auto HasCond = [](const FunctionDecl *F) {
          return llvm::any_of(F->Where, [](const WherePredicate &W) {
            return W.Cond != nullptr;
          });
        };
        for (size_t I = 0; I != Viable.size(); ++I) {
          bool Wins = true;
          for (size_t J = 0; J != Viable.size() && Wins; ++J)
            Wins = I == J || (Said[I] != Said[J] && !HasCond(Viable[J]) &&
                              std::includes(Said[I].begin(), Said[I].end(),
                                            Said[J].begin(), Said[J].end()));
          if (Wins) {
            Viable = {Viable[I]};
            Bounds = {Bounds[I]};
            break;
          }
        }
      }
      if (Forms && Viable.size() > 1)
        Viable.resize(1);
      if (Viable.size() == 1)
        Bound = Bounds[0];
      // A reduction of the library: what its first form asks says more.
      if (Viable.empty() && Plain.empty() &&
          llvm::all_of(Generic, [](const FunctionDecl *F) {
            return F->Loc.isPrelude() && F->fuses();
          })) {
        deduce(E, Name, Generic[0], QualTy, Explicit, Hint, /*Diagnose=*/true,
               Bound);
        return Ctx.getError();
      }
      if (Viable.size() != 1) {
        CheckArgsOnly();
        std::string Types;
        for (size_t I = 0; I != E->Args.size(); ++I)
          Types += (I ? ", " : "") + E->Args[I]->Ty->str();
        Diags.error(
            E->Loc,
            Twine(Viable.empty() ? "no overload of '" : "ambiguous call to '") +
                Name + (Viable.empty() ? "' accepts" : "' with") +
                " arguments (" + Types + ")");
        for (FunctionDecl *F :
             Viable.empty() ? Candidates : llvm::ArrayRef(Viable))
          Diags.note(F->Loc, "candidate: " + F->Ty->str());
        return Ctx.getError();
      }
      Target = Viable[0];
      TypeMap Map = ASTContext::makeTypeMap(Target->Generics, Bound);
      for (size_t I = 0; I != E->Args.size(); ++I)
        if (literalClass(E->Args[I]) != LitClass::None)
          check(E->Args[I], Ctx.substitute(Target->Params[I]->Ty, Map));
    }
  }

  E->Target = Target;
  E->TypeArgs = Bound;
  requireConstCallee(E->Loc, Target);
  if (Target->IsDestructor)
    Diags.error(E->Loc, "a destructor cannot be called directly; use "
                        "'std::drop(x)' to destroy a value early");
  if (Target->IsExternC && !Target->Body && !Target->IsImported)
    requireUnsafe(E->Loc, "calling the extern function '" + Name + "'");
  // A character argument comes with its length, which only a literal has.
  if (Target->IsFortran)
    for (size_t I = 0; I != E->Args.size() && I != Target->Params.size(); ++I)
      if (Target->Params[I]->Ty == Ctx.getPointer(Ctx.getU8(), false) &&
          !isa<StringLitExpr>(ignoreParens(E->Args[I])))
        Diags.error(E->Args[I]->Loc,
                    "a '*u8' argument of a Fortran procedure is a character "
                    "string, passed with its length: only a string literal "
                    "is supported yet");
  if (Target->IsCWrapper && CurFn != Target)
    requireUnsafe(E->Loc, "calling the C function '" + Name + "'");
  if (Bound.empty())
    return Target->Ty->getResult();
  return Ctx.substitute(Target->Ty->getResult(),
                        ASTContext::makeTypeMap(Target->Generics, Bound));
}
