//===- SemaSlots.cpp - Requirements ---------------------------------------===//
//
// Requirements of concepts: concept bounds, slots that stand for the
// witnesses in a generic body, and the requirements a call may name.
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

/// \p C and every concept it requires, each once, and whether one of them
/// requires `Copy`.
void Sema::conceptClosure(ConceptDecl *C, std::vector<ConceptDecl *> &Out,
                          bool &Copy, Type *Self) const {
  if (llvm::is_contained(Out, C))
    return;
  Out.push_back(C);
  for (const ConceptDecl::Required &R : C->Requires) {
    Copy |= R.IsCopy;
    if (R.Concept)
      conceptClosure(requiredOf(C, R, Self), Out, Copy, Self);
  }
}

/// The concept that the declaration of an associated type of \p C asks
/// of it by \p B, for the type \p Self that satisfies \p C: `type S:
/// Scaled<T>;` is `Scaled<Self>` (D67).
ConceptDecl *Sema::boundOf(const ConceptDecl *C,
                           const ConceptDecl::Associated::Bound &B,
                           Type *Self) const {
  if (!Self || !B.Concept->GenericOf)
    return B.Concept;
  TypeMap Map;
  Map[C->Generics[0].Ty] = Self;
  return Ctx.substituteConcept(B.Concept, Map);
}

/// The concept that \p R, among those \p C requires, asks of the type
/// \p Self: `requires Mul<T, T>` is `Mul<Self>` (D67). Without \p Self,
/// as it is written, on the parameter of \p C.
ConceptDecl *Sema::requiredOf(const ConceptDecl *C,
                              const ConceptDecl::Required &R,
                              Type *Self) const {
  if (!Self || !R.Concept->GenericOf)
    return R.Concept;
  TypeMap Map;
  Map[C->Generics[0].Ty] = Self;
  return Ctx.substituteConcept(R.Concept, Map);
}

/// Whether all that the constraints of \p Mine ask, those of \p Req ask
/// too: a function on \p Mine then does for a requirement on \p Req.
bool Sema::asksNoMore(const TypeParamType *Mine,
                      const TypeParamType *Req) const {
  if (Env.callable(Mine))
    return false;
  std::vector<ConceptDecl *> Its, Asked;
  bool ItsCopy = Mine->isCopy(), AskedCopy = Req->isCopy();
  for (const ConstraintEnv::Bound &B : Env.concepts(Mine))
    conceptClosure(B.Concept, Its, ItsCopy);
  for (const ConstraintEnv::Bound &B : Env.concepts(Req))
    conceptClosure(B.Concept, Asked, AskedCopy);
  if (ItsCopy && !AskedCopy)
    return false;
  return llvm::all_of(
      Its, [&](ConceptDecl *C) { return llvm::is_contained(Asked, C); });
}

/// `where T: C`: the type parameter of \p GP gets, for each requirement of
/// \p C and of the concepts it requires, a function on itself that the body
/// of the generic can call, a slot (plan §3.9).
void Sema::bindConcept(GenericParam &GP, ConceptDecl *C, SourceLoc Loc) {
  TypeParamType *Self = GP.Ty;
  std::vector<ConceptDecl *> Before, All;
  bool Copy = false, Ignored = false;
  for (const ConstraintEnv::Bound &B : Env.concepts(Self))
    conceptClosure(B.Concept, Before, Ignored, Self);
  Env.addConcept(Self, C, Loc);
  Self->setHasConcept();
  conceptClosure(C, All, Copy, Self);
  if (Copy && !Self->isCopy()) {
    Self->setCopy();
    GP.CopyLoc = Loc;
  }
  for (ConceptDecl *D : All) {
    if (llvm::is_contained(Before, D))
      continue;
    makeSlots(Self, Self, D, Loc);
    // `T::Real` has what the concepts of `type Real: ...;` require.
    for (size_t I = 0; I != D->AssocTypes.size(); ++I) {
      std::vector<ConceptDecl *> Of;
      bool AlsoCopy = false;
      for (const ConceptDecl::Associated::Bound &B : D->AssocTypes[I].Bounds)
        if (B.Concept)
          conceptClosure(boundOf(D, B, Self), Of, AlsoCopy,
                         Ctx.getAssoc(Self, D, I, D->AssocTypes[I].Name));
      for (ConceptDecl *E : Of)
        makeSlots(Self, Ctx.getAssoc(Self, D, I, D->AssocTypes[I].Name), E,
                  Loc);
    }
  }
}

/// The slots of the concept \p D for the type \p Self, the type parameter
/// \p Owner or one of its associated types.
void Sema::makeSlots(TypeParamType *Owner, Type *Self, ConceptDecl *D,
                     SourceLoc Loc) {
  {
    // What stands for the parameter of the concept: `substitute` only
    // maps a parameter to a parameter or to a concrete type, and the
    // concepts here have no associated type when Self is one.
    auto Subst = [&](Type *T, auto &&Rec) -> Type * {
      if (T == D->Generics[0].Ty)
        return Self;
      if (isa<TypeParamType>(Self) || !T->isDependent())
        return T;
      // `T::Real` of the concept, for the associated type Self.
      if (auto *A = dyn_cast<AssocType>(T)) {
        Type *Base = Rec(A->getBase(), Rec);
        return Base == A->getBase() ? T
                                    : Ctx.getAssoc(Base, A->getConcept(),
                                                   A->getIndex(), A->getName());
      }
      if (auto *R = dyn_cast<ReferenceType>(T))
        return Ctx.getReference(Rec(R->getPointee(), Rec), R->isMut());
      if (auto *P = dyn_cast<PointerType>(T))
        return Ctx.getPointer(Rec(P->getPointee(), Rec), P->isMut());
      if (auto *A = dyn_cast<ArrayType>(T))
        return Ctx.getArrayOfSize(Rec(A->getElement(), Rec), A->getSizeValue());
      if (auto *H = dyn_cast<HeapArrayType>(T))
        return Ctx.getHeapArrayOf(Rec(H->getElement(), Rec), Ctx.rankValue(H));
      if (auto *V = dyn_cast<ViewType>(T))
        return Ctx.getViewOf(Rec(V->getElement(), Rec), V->isMut(),
                             Ctx.rankValue(V), V->getLayout());
      if (auto *F = dyn_cast<FunctionType>(T)) {
        std::vector<Type *> Ps;
        for (Type *P : F->getParams())
          Ps.push_back(Rec(P, Rec));
        return Ctx.getFunction(std::move(Ps), Rec(F->getResult(), Rec),
                               F->isVariadic());
      }
      if (auto *ET = dyn_cast<EnumType>(T)) {
        EnumDecl *ED = ET->getDecl();
        std::vector<Type *> Args;
        for (Type *A : ED->TypeArgs)
          Args.push_back(Rec(A, Rec));
        return Ctx
            .getEnumInstance(ED->GenericOf ? ED->GenericOf : ED,
                             std::move(Args))
            ->Ty;
      }
      if (auto *S = dyn_cast<StructType>(T)) {
        const StructDecl *SD = S->getDecl();
        if (SD->SplitOf)
          return Ctx.getSplit(cast<ViewType>(Rec(SD->SplitOf, Rec)));
        std::vector<Type *> Args;
        for (Type *A : SD->TypeArgs)
          Args.push_back(Rec(A, Rec));
        return Ctx
            .getStructInstance(SD->GenericOf ? SD->GenericOf
                                             : const_cast<StructDecl *>(SD),
                               std::move(Args))
            ->Ty;
      }
      return T;
    };
    TypeMap Map;
    if (auto *TP = dyn_cast<TypeParamType>(Self))
      Map[D->Generics[0].Ty] = TP;
    auto Apply = [&](Type *T) {
      return isa<TypeParamType>(Self) ? Ctx.substitute(T, Map)
                                      : Subst(T, Subst);
    };
    for (size_t I = 0; I != D->Requirements.size(); ++I) {
      const FunctionDecl *R = D->Requirements[I];
      // What `Clone` requires is declared nowhere: the constraint stands
      // for it in a diagnostic.
      auto *S =
          Ctx.make<FunctionDecl>(R->Loc.isValid() ? R->Loc : Loc, R->Name);
      S->IsOperator = R->IsOperator;
      S->IsConst = R->IsConst;
      S->IsElemental = R->IsElemental;
      S->IsPure = R->IsPure;
      for (const VarDecl *P : R->Params) {
        auto *V = Ctx.make<VarDecl>(P->Loc, P->Name, P->TyRepr, nullptr);
        V->IsParam = true;
        V->Ty = Apply(P->Ty);
        S->Params.push_back(V);
      }
      S->RetRepr = R->RetRepr;
      S->Body = nullptr;
      S->Ty = cast<FunctionType>(Apply(R->Ty));
      // A generic requirement: the slot has parameters of its own.
      if (R->isGeneric()) {
        S->Generics = R->Generics;
        bool Unused = false;
        declareGenerics(S->Generics, Unused);
        TypeMap Own;
        for (size_t G = 0; G != R->Generics.size(); ++G)
          Own[R->Generics[G].Ty] = S->Generics[G].Ty;
        for (VarDecl *V : S->Params)
          V->Ty = Ctx.substitute(V->Ty, Own);
        S->Ty = cast<FunctionType>(Ctx.substitute(S->Ty, Own));
        // And what the requirement asks of them: a call checks it.
        for (size_t G = 0; G != R->Generics.size(); ++G) {
          if (!R->Generics[G].Ty || !S->Generics[G].Ty)
            continue;
          if (R->Generics[G].Ty->isCopy())
            S->Generics[G].Ty->setCopy();
          for (const ConstraintEnv::Bound &B :
               std::vector<ConstraintEnv::Bound>(
                   Env.concepts(R->Generics[G].Ty)))
            bindConcept(S->Generics[G], B.Concept, B.Loc);
        }
      }
      S->SlotConcept = D;
      S->SlotIndex = I;
      S->SlotSelf = Self;
      Unit->Slots.push_back(S);
      Env.addSlot(Owner, S);
    }
  }
}

/// The requirement \p I of \p C as a function on the type \p X, which
/// satisfies the concept: what a call names when it is not on a type
/// parameter (D66). Null when the signature cannot be written for \p X.
FunctionDecl *Sema::slotFor(ConceptDecl *C, Type *X, size_t I) {
  auto Key = std::make_tuple(static_cast<const ConceptDecl *>(C), X, I);
  if (auto It = TypeSlots.find(Key); It != TypeSlots.end())
    return It->second;
  FunctionDecl *&Slot = TypeSlots[Key];
  const FunctionDecl *R = C->Requirements[I];
  TypeMap Map;
  Map[C->Generics[0].Ty] = X;
  Type *Ty = Ctx.substitute(R->Ty, Map);
  if (Ctx.findInvalidType(Ty) != "" || Ty->isError())
    return nullptr;
  for (Type *P : cast<FunctionType>(Ty)->getParams())
    if (P->isError())
      return nullptr;
  if (cast<FunctionType>(Ty)->getResult()->isError())
    return nullptr;
  auto *S = Ctx.make<FunctionDecl>(R->Loc, R->Name);
  S->IsOperator = R->IsOperator;
  S->IsConst = R->IsConst;
  S->IsElemental = R->IsElemental;
  S->IsPure = R->IsPure;
  for (const VarDecl *P : R->Params) {
    auto *V = Ctx.make<VarDecl>(P->Loc, P->Name, P->TyRepr, nullptr);
    V->IsParam = true;
    V->Ty = Ctx.substitute(P->Ty, Map);
    S->Params.push_back(V);
  }
  S->RetRepr = R->RetRepr;
  S->Body = nullptr;
  S->Ty = cast<FunctionType>(Ty);
  // A generic requirement: the slot has parameters of its own, with what
  // the requirement asks of them (as in makeSlots).
  if (R->isGeneric()) {
    S->Generics = R->Generics;
    bool Unused = false;
    declareGenerics(S->Generics, Unused);
    TypeMap Own;
    for (size_t G = 0; G != R->Generics.size(); ++G)
      Own[R->Generics[G].Ty] = S->Generics[G].Ty;
    for (VarDecl *V : S->Params)
      V->Ty = Ctx.substitute(V->Ty, Own);
    S->Ty = cast<FunctionType>(Ctx.substitute(S->Ty, Own));
    for (size_t G = 0; G != R->Generics.size(); ++G) {
      if (!R->Generics[G].Ty || !S->Generics[G].Ty)
        continue;
      if (R->Generics[G].Ty->isCopy())
        S->Generics[G].Ty->setCopy();
      for (const ConstraintEnv::Bound &B :
           std::vector<ConstraintEnv::Bound>(Env.concepts(R->Generics[G].Ty)))
        bindConcept(S->Generics[G], B.Concept, B.Loc);
    }
  }
  S->TakesSelf = R->TakesSelf;
  S->SlotConcept = C;
  S->SlotIndex = I;
  S->SlotSelf = X;
  Unit->Slots.push_back(S);
  Slot = S;
  return S;
}

/// Whether the witness of the requirement \p I of \p C for \p X, which
/// satisfies it, is something a call cannot name otherwise: the function
/// of an impl of the concept, or not known before the instances.
bool Sema::witnessNeedsSlot(const ConceptDecl *C, Type *X, size_t I) const {
  if (X->isDependent())
    return true;
  auto It = Ctx.Witnesses.find({C, X});
  return It != Ctx.Witnesses.end() && I < It->second.size() &&
         It->second[I].Fn && It->second[I].Fn->ConceptImpl;
}

/// `total(&v)`: the requirements named \p Name that the types of the
/// arguments of \p E satisfy through an impl (D66).
std::vector<FunctionDecl *> Sema::requirementsFor(CallExpr *E,
                                                  llvm::StringRef Name,
                                                  bool &Failed, bool All,
                                                  const ModuleInfo *Of) {
  std::vector<FunctionDecl *> Result;
  // Only an argument whose type no expected type changes tells which type
  // it is: a variable, a field, an element, behind `&` or `*`.
  auto Plain = [](auto &&Self, const Expr *A) -> bool {
    if (isa<NameExpr>(A))
      return true;
    if (const auto *P = dyn_cast<ParenExpr>(A))
      return Self(Self, P->Sub);
    if (const auto *R = dyn_cast<AddrOfExpr>(A))
      return Self(Self, R->Sub);
    if (const auto *D = dyn_cast<DerefExpr>(A))
      return Self(Self, D->Sub);
    if (const auto *F = dyn_cast<FieldExpr>(A))
      return Self(Self, F->Base);
    if (const auto *I = dyn_cast<IndexExpr>(A))
      return Self(Self, I->Base) && llvm::all_of(I->Indices, [&](Expr *X) {
               return isa<IntLitExpr>(X) || isa<NameExpr>(X);
             });
    // `x - 8.0`, `-x`: the type is that of the operand that has one.
    if (const auto *U = dyn_cast<UnaryExpr>(A))
      return Self(Self, U->Sub);
    if (const auto *B = dyn_cast<BinaryExpr>(A)) {
      bool L = Self(Self, B->LHS), R = Self(Self, B->RHS);
      return (L && R) || (L && literalClass(B->RHS) != LitClass::None) ||
             (R && literalClass(B->LHS) != LitClass::None);
    }
    return false;
  };
  std::vector<Expr *> Checked;
  for (ConceptDecl *C : Unit->Concepts) {
    // `tot::total(&v)`: a concept that the module exports.
    if (C->Unsupported || C->Generics.empty() || !C->Generics[0].Ty ||
        (Of ? C->Module != Of || !C->IsPub : findConcept(C->Name, E->Loc) != C))
      continue;
    for (size_t I = 0; I != C->Requirements.size(); ++I) {
      const FunctionDecl *R = C->Requirements[I];
      if (R->Name != Name || !R->TakesSelf || !R->Ty ||
          R->Params.size() != E->Args.size())
        continue;
      // Of a concept of several parameters, the arguments of the call say
      // the others too: `mul(&m, &v)` is of `Mul<Vec>` (D67).
      Deduction D;
      for (const GenericParam &G : C->Generics)
        D.Params.push_back(G.Ty);
      D.Bound.assign(D.Params.size(), nullptr);
      if (llvm::is_contained(D.Params, nullptr))
        continue;
      // A parameter of a generic requirement is told by the call itself,
      // once the type is known: an argument of such a type tells nothing.
      TypeMap Own;
      for (const GenericParam &G : R->Generics)
        if (G.Ty)
          Own[G.Ty] = Ctx.getError();
      bool Ok = true;
      for (size_t A = 0; Ok && A != E->Args.size(); ++A) {
        Expr *Arg = E->Args[A];
        if (literalClass(Arg) != LitClass::None || (!All && !Plain(Plain, Arg)))
          continue;
        if (!Own.empty() &&
            Ctx.substitute(R->Params[A]->Ty, Own) != R->Params[A]->Ty)
          continue;
        if (!Arg->Ty) {
          check(Arg, nullptr);
          Checked.push_back(Arg);
        }
        if (Arg->Ty->isError()) {
          Failed = true;
          return {};
        }
        Ok = unify(R->Params[A]->Ty, Arg->Ty, D);
      }
      Type *X = D.Bound[0];
      if (!Ok || !X || X->isError() || isa<TypeParamType>(X) ||
          isa<AssocType>(X) || llvm::is_contained(D.Bound, nullptr))
        continue;
      ConceptDecl *Of1 = C;
      if (C->takesArgs())
        Of1 = Ctx.getConceptInstance(
            C, std::vector<Type *>(D.Bound.begin() + 1, D.Bound.end()));
      std::string Why;
      SourceLoc WhyLoc;
      if (!satisfies(X, Of1, Why, WhyLoc) || !witnessNeedsSlot(Of1, X, I))
        continue;
      if (FunctionDecl *S = slotFor(Of1, X, I))
        Result.push_back(S);
    }
  }
  // Found: these arguments are not checked again. Else, unless every
  // argument was looked at, the call is checked as if nothing had been.
  if (!Result.empty())
    PreChecked = E;
  else if (!All)
    for (Expr *A : Checked)
      A->Ty = nullptr;
  return Result;
}

/// `v.total()`: the requirements named \p Name whose first parameter is
/// the type \p X of the receiver, or a reference to it, and that \p X
/// satisfies through an impl (D66). \p NumArgs counts the receiver.
std::vector<FunctionDecl *> Sema::receiverRequirements(Type *X,
                                                       llvm::StringRef Name,
                                                       size_t NumArgs,
                                                       SourceLoc Loc) {
  std::vector<FunctionDecl *> Result;
  if (X->isError() || isa<TypeParamType>(X) || isa<AssocType>(X) ||
      isa<ReferenceType>(X))
    return Result;
  for (ConceptDecl *C : Unit->Concepts) {
    if (C->Unsupported || C->Generics.empty() || !C->Generics[0].Ty ||
        findConcept(C->Name, Loc) != C)
      continue;
    // Of a concept of several parameters, each instance the type has an
    // impl of: the other arguments of the call choose among them (D67).
    std::vector<ConceptDecl *> Instances;
    if (!C->takesArgs())
      Instances.push_back(C);
    else
      for (const auto &[Key, Ws] : Ctx.Witnesses)
        if (Key.first->GenericOf == C && Key.second == X)
          Instances.push_back(const_cast<ConceptDecl *>(Key.first));
    // In an order that does not depend on addresses.
    llvm::sort(Instances, [](const ConceptDecl *A, const ConceptDecl *B) {
      return A->str() < B->str();
    });
    for (ConceptDecl *D : Instances)
      for (size_t I = 0; I != D->Requirements.size(); ++I) {
        const FunctionDecl *R = D->Requirements[I];
        if (R->Name != Name || !R->TakesSelf || !R->Ty ||
            R->Params.size() != NumArgs ||
            stripReferences(R->Params[0]->Ty) != D->Generics[0].Ty)
          continue;
        std::string Why;
        SourceLoc WhyLoc;
        if (!satisfies(X, D, Why, WhyLoc) || !witnessNeedsSlot(D, X, I))
          continue;
        if (FunctionDecl *S = slotFor(D, X, I))
          Result.push_back(S);
      }
  }
  return Result;
}

/// `f64::zero()`: the requirements named \p Name, called by the type,
/// that \p X satisfies (D66). Of two that differ by `const` only, the
/// `const fn`.
std::vector<FunctionDecl *> Sema::associatedFor(Type *X, llvm::StringRef Name,
                                                SourceLoc Loc) {
  std::vector<FunctionDecl *> Result;
  if (isa<TypeParamType>(X) || isa<AssocType>(X))
    return Result;
  for (ConceptDecl *C : Unit->Concepts) {
    if (C->Unsupported || C->Generics.size() != 1 || !C->Generics[0].Ty ||
        findConcept(C->Name, Loc) != C)
      continue;
    for (size_t I = 0; I != C->Requirements.size(); ++I) {
      const FunctionDecl *R = C->Requirements[I];
      if (R->Name != Name || R->isGeneric() || R->TakesSelf || !R->Ty)
        continue;
      std::string Why;
      SourceLoc WhyLoc;
      if (!satisfies(X, C, Why, WhyLoc))
        continue;
      FunctionDecl *S = slotFor(C, X, I);
      if (!S)
        continue;
      bool Twin = false;
      for (FunctionDecl *&E : Result)
        if (E->Ty == S->Ty && E->IsConst != S->IsConst) {
          if (S->IsConst)
            E = S;
          Twin = true;
        }
      if (!Twin)
        Result.push_back(S);
    }
  }
  return Result;
}

/// The slots named \p Name of the type parameter \p Of, or of every type
/// parameter in scope: those called as `T::name(...)`, or the others.
std::vector<FunctionDecl *> Sema::slotsNamed(llvm::StringRef Name,
                                             const TypeParamType *Of,
                                             bool Associated,
                                             const Type *Self) const {
  std::vector<FunctionDecl *> Result;
  if (!Self)
    Self = Of;
  for (const auto &[N, TP] : TypeScope) {
    if (Of && TP != Of)
      continue;
    for (FunctionDecl *S : Env.slots(TP)) {
      if (S->Name != Name || (Self && S->SlotSelf != Self) ||
          isAssociated(S->SlotConcept->Requirements[S->SlotIndex]) !=
              Associated)
        continue;
      // Required twice, once as a `const fn` (`Numeric` and
      // `ConstNumeric`, D65): the `const fn` does for both.
      bool Twin = false;
      for (FunctionDecl *&E : Result)
        if (E->SlotSelf == S->SlotSelf && E->Ty == S->Ty &&
            E->Generics.empty() && S->Generics.empty() &&
            E->IsConst != S->IsConst) {
          if (S->IsConst)
            E = S;
          Twin = true;
        }
      if (!Twin)
        Result.push_back(S);
    }
  }
  return Result;
}
