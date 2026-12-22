//===- SemaConcepts.cpp - Concepts ----------------------------------------===//
//
// Declarations of concepts and of their `impl` (plan §3.9).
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

void Sema::declareConcepts(TranslationUnit &TU) {
  // `concept Clone<T> { fn clone(x: &T) -> T; }` is part of the language:
  // a type whose values are copied and an `Array` satisfy it with no
  // function of the program (plan §3.5).
  {
    auto *C = Ctx.make<ConceptDecl>(SourceLoc(), "Clone");
    GenericParam T;
    T.Name = "T";
    C->Generics.push_back(T);
    bool Unsupported = false;
    declareGenerics(C->Generics, Unsupported);
    Type *Self = C->Generics[0].Ty;
    auto *F = Ctx.make<FunctionDecl>(SourceLoc(), "clone");
    auto *X = Ctx.make<VarDecl>(SourceLoc(), "x", nullptr, nullptr);
    X->IsParam = true;
    X->Ty = Ctx.getReference(Self, /*Mut=*/false);
    F->Params.push_back(X);
    F->Body = nullptr;
    F->Ty = Ctx.getFunction({X->Ty}, Self, false);
    F->TakesSelf = true;
    C->Requirements.push_back(F);
    CloneConcept = C;
    Concepts.emplace(C->Name, C);
    for (auto &Names : ModuleNames)
      Names.second.Concepts.emplace(C->Name, C);
  }
  for (ConceptDecl *C : TU.Concepts) {
    ModuleScope InModule(*this, C->Module);
    C->Unsupported = true; // until it is declared
    if (Ctx.lookupBuiltin(C->Name) || C->Name == "Copy" || C->Name == "Clone") {
      Diags.error(C->Loc,
                  "'" + C->Name + "' is a builtin " +
                      (Ctx.lookupBuiltin(C->Name) ? "type" : "concept"));
      continue;
    }
    // A type of the program may have the name of a concept of the
    // prelude: each is found where its kind is expected.
    auto *Named = dyn_cast_or_null<StructType>(lookupNamedType(C->Name));
    bool OfLibrary = Named && Named->getDecl()->Loc.isPrelude() &&
                     C->Name != "str" && C->Name != "String";
    if (lookupNamedType(C->Name) && !C->Loc.isPrelude() && !OfLibrary) {
      Diags.error(C->Loc, "'" + C->Name + "' is already the name of a type");
      continue;
    }
    if (C->Loc.isPrelude()) {
      PreludeConcepts[C->Name] = C;
      if (C->Name == "Format")
        FormatConcept = C;
    }
    auto [It, Inserted] = Concepts.emplace(C->Name, C);
    // A concept of the program takes the name of one of the prelude.
    if (!Inserted && It->second->Loc.isPrelude() && !C->Loc.isPrelude()) {
      It->second = C;
      Inserted = true;
    }
    if (!Inserted) {
      Diags.error(C->Loc, "redefinition of concept '" + C->Name + "'");
      Diags.note(It->second->Loc, "previous definition is here");
      continue;
    }
    if (C->Generics.empty())
      continue; // the parser said so
    // The first is the type that satisfies the concept; the others are
    // given with it, `M: Mul<V>` (D67).
    if (C->Generics[0].isValue()) {
      Diags.error(C->Generics[0].Loc,
                  "the first parameter of a concept is the type that "
                  "satisfies it, not a value");
      continue;
    }
    bool Unsupported = false;
    declareGenerics(C->Generics, Unsupported);
    C->Unsupported = Unsupported;
  }
  // A concept of several parameters that another requires is declared
  // first: `requires Mul<T, T>` names one of its instances (D67). So are
  // the concepts that constrain a parameter of a requirement, `fn g<R>(...)
  // where R: B;`, and all they require: `R` gets their slots.
  std::vector<ConceptDecl *> Order;
  {
    std::set<ConceptDecl *> Seen;
    auto Place = [&](auto &&Self, ConceptDecl *C) -> void {
      if (!Seen.insert(C).second)
        return;
      ModuleScope InModule(*this, C->Module);
      for (const ConceptDecl::Required &R : C->Requires)
        if (ConceptDecl *Named = findConcept(R.Name, R.Loc);
            Named && llvm::is_contained(TU.Concepts, Named))
          Self(Self, Named);
      for (const FunctionDecl *F : C->Requirements)
        for (const WherePredicate &W : F->Where)
          if (W.Bound && (W.Bound->K == TypeRepr::Named ||
                          W.Bound->K == TypeRepr::Instance))
            if (ConceptDecl *Named = findConcept(W.Bound->Name, W.Bound->Loc);
                Named && llvm::is_contained(TU.Concepts, Named))
              Self(Self, Named);
      Order.push_back(C);
    };
    for (ConceptDecl *C : TU.Concepts)
      Place(Place, C);
  }
  for (ConceptDecl *C : Order) {
    ModuleScope InModule(*this, C->Module);
    if (C->Unsupported)
      continue;
    struct MarkDeclared {
      ConceptDecl *C;
      ~MarkDeclared() { C->Declared = true; }
    } Mark{C};
    enterGenerics(C->Generics);
    CurConcept = C;
    llvm::StringRef Self = C->Generics[0].Name;
    for (size_t I = 0; I != C->AssocTypes.size(); ++I)
      for (size_t J = 0; J != I; ++J)
        if (C->AssocTypes[J].Name == C->AssocTypes[I].Name) {
          Diags.error(C->AssocTypes[I].Loc, "the associated type '" +
                                                C->AssocTypes[I].Name +
                                                "' is already in the concept");
          Diags.note(C->AssocTypes[J].Loc, "previous one is here");
          C->Unsupported = true;
          break;
        }
    for (ConceptDecl::Required &R : C->Requires) {
      ConceptDecl *Several = findConcept(R.Name, R.Loc);
      if (Several && !Several->takesArgs())
        Several = nullptr;
      if (Several && !R.Args.empty() && R.Args[0]->K == TypeRepr::Named &&
          R.Args[0]->Name == Self) {
        // `requires Mul<T, T>`: the concept of one parameter that the
        // other arguments name (D67), declared before this one.
        TypeRepr Named(TypeRepr::Instance, R.Loc);
        Named.Name = R.Name;
        Named.Args = R.Args;
        if (ConceptDecl *Inst = conceptNamed(&Named, 1, false))
          R.Concept = Inst;
        else
          C->Unsupported = true;
      } else if (R.Args.size() != 1 || R.Args[0]->K != TypeRepr::Named ||
                 R.Args[0]->Name != Self) {
        Diags.error(R.Loc, "a required concept applies to the parameter of "
                           "the concept: '" +
                               R.Name + "<" + Self + (Several ? ", ..." : "") +
                               ">'");
        C->Unsupported = true;
      } else if (R.Name == "Copy") {
        R.IsCopy = true;
      } else if (ConceptDecl *Named = findConcept(R.Name, R.Loc)) {
        R.Concept = Named;
      } else {
        Diags.error(R.Loc, "unknown concept '" + R.Name + "'");
        C->Unsupported = true;
      }
    }
    for (size_t I = 0; I != C->Requirements.size(); ++I) {
      FunctionDecl *F = C->Requirements[I];
      // `fn map<U>(x: &T, f: fn(f64) -> U) -> U;`: parameters of its own,
      // without constraints, or with those of its `where` clause.
      if (F->isGeneric()) {
        bool Refused = false;
        declareGenerics(F->Generics, Refused);
        for (const GenericParam &P : F->Generics)
          if (P.Name == Self) {
            Diags.error(P.Loc, "'" + P.Name +
                                   "' is already the parameter of the concept");
            Refused = true;
          }
        if (Refused) {
          C->Unsupported = true;
          continue;
        }
        for (const GenericParam &P : F->Generics)
          TypeScope[P.Name] = P.Ty;
      }
      if (!F->Where.empty()) {
        // `where R: Numeric`: what its own parameters must satisfy.
        unsigned Before = Diags.getNumErrors();
        bool Broken = false;
        for (const WherePredicate &W : F->Where)
          if (W.Cond)
            Diags.error(W.Loc, "a condition on a value in the 'where' clause "
                               "of a requirement is not supported yet");
          else if (W.Param == Self)
            Diags.error(W.Loc, "what '" + Self +
                                   "' must satisfy is written after the name "
                                   "of the concept: 'concept " +
                                   C->Name + "<" + Self + "> requires ...'");
          else if (W.Bound->K == TypeRepr::Named ||
                   W.Bound->K == TypeRepr::Instance) {
            // The parameter gets the slots of the concept: it must be
            // declared, with all it requires.
            ConceptDecl *Named = findConcept(W.Bound->Name, W.Bound->Loc);
            std::vector<ConceptDecl *> All;
            bool Copy = false;
            if (Named)
              conceptClosure(Named, All, Copy);
            for (ConceptDecl *D : All) {
              if (D->GenericOf)
                D = D->GenericOf;
              if (!D->Declared) {
                Diags.error(W.Bound->Loc,
                            "a requirement of '" + C->Name +
                                "' whose parameter is constrained by '" +
                                W.Bound->Name + "', which " +
                                (Named == C ? "is the concept itself"
                                            : "depends on it") +
                                ", is not supported yet");
                Broken = true;
                break;
              }
              Broken |= D->Unsupported;
            }
          }
        if (Diags.getNumErrors() == Before && !Broken)
          bindWhere(F->Generics, F->Where,
                    ("the requirement '" + F->Name + "'").str(),
                    "a requirement", false);
        if (Diags.getNumErrors() != Before || Broken) {
          for (const GenericParam &P : F->Generics)
            TypeScope.erase(P.Name);
          C->Unsupported = true;
          continue;
        }
      }
      struct LeaveOwn {
        Sema &S;
        const FunctionDecl *F;
        ~LeaveOwn() {
          for (const GenericParam &P : F->Generics)
            S.TypeScope.erase(P.Name);
        }
      } Leave{*this, F};
      std::vector<Type *> Params;
      bool Mentions = false, Ok = true;
      for (VarDecl *P : F->Params) {
        P->Ty = resolveType(P->TyRepr);
        Params.push_back(P->Ty);
        TypeMap Probe;
        Probe[C->Generics[0].Ty] = Ctx.getBool();
        bool OfSelf = Ctx.substitute(P->Ty, Probe) != P->Ty;
        F->TakesSelf |= OfSelf;
        Mentions |= OfSelf;
        Ok &= !P->Ty->isError();
      }
      Type *Ret = F->RetRepr ? resolveType(F->RetRepr, /*AllowVoid=*/true)
                             : Ctx.getVoid();
      {
        TypeMap Probe;
        Probe[C->Generics[0].Ty] = Ctx.getBool();
        Mentions |= Ctx.substitute(Ret, Probe) != Ret;
      }
      Ok &= !Ret->isError();
      F->Ty = Ctx.getFunction(std::move(Params), Ret, false);
      // An `[[elemental]]` requirement (D74): values in, a value out;
      // that they are copied is asked of each witness.
      if (F->IsElemental) {
        auto Value = [](Type *T) {
          return T->isError() || (!T->isVoid() && !T->isReference() &&
                                  !isa<DescriptorType>(T) &&
                                  !isa<PointerType>(T) && !isa<ArrayType>(T));
        };
        if (F->Params.empty() || !Value(Ret) ||
            llvm::any_of(F->Params,
                         [&](const VarDecl *P) { return !Value(P->Ty); }))
          Diags.error(F->Loc,
                      "an '[[elemental]]' function takes values that are "
                      "copied, one at least, and returns one: no reference, "
                      "pointer, array or view");
      }
      if (!Ok) {
        C->Unsupported = true;
        continue;
      }
      if (!Mentions) {
        Diags.error(F->Loc, "the requirement '" + F->Name +
                                "' says nothing of '" + Self +
                                "': it does not mention it");
        C->Unsupported = true;
      }
      if (F->IsOperator)
        checkOperatorDecl(F);
      for (size_t J = 0; J != I; ++J)
        if (C->Requirements[J]->Name == F->Name &&
            C->Requirements[J]->Ty == F->Ty) {
          Diags.error(F->Loc, "the requirement '" + F->Name +
                                  "' is already in the concept");
          Diags.note(C->Requirements[J]->Loc, "previous one is here");
        }
    }
    CurConcept = nullptr;
    TypeScope.clear();
  }
  // A concept cannot require itself.
  enum State { Unvisited, InProgress, Done };
  std::map<ConceptDecl *, State> States;
  auto Visit = [&](auto &&Self, ConceptDecl *C) -> void {
    State &St = States[C];
    if (St == Done)
      return;
    if (St == InProgress) {
      Diags.error(C->Loc, "concept '" + C->Name + "' requires itself");
      C->Unsupported = true;
      return;
    }
    St = InProgress;
    for (ConceptDecl::Required &R : C->Requires)
      if (R.Concept) {
        Self(Self, R.Concept);
        if (R.Concept->Unsupported) {
          C->Unsupported = true;
          R.Concept = nullptr;
        }
      }
    States[C] = Done;
  };
  for (ConceptDecl *C : TU.Concepts)
    Visit(Visit, C);
  // What an associated type must satisfy: concepts without associated
  // types of their own, so that `T::Real` has all it needs to be used.
  for (ConceptDecl *C : TU.Concepts)
    for (ConceptDecl::Associated &A : C->AssocTypes)
      for (ConceptDecl::Associated::Bound &B : A.Bounds) {
        ModuleScope InModule(*this, C->Module);
        ConceptDecl *Named = findConcept(B.Name, B.Loc);
        if (!Named) {
          Diags.error(B.Loc, "unknown concept '" + B.Name + "'");
          C->Unsupported = true;
          continue;
        }
        if (Named->Unsupported) {
          C->Unsupported = true;
          continue;
        }
        // `type S: Scaled<f64>;`: the concept of one parameter that the
        // arguments name (D67); they may name the parameter of `C`.
        if (Named->takesArgs() || !B.Args.empty()) {
          TypeRepr Written(TypeRepr::Instance, B.Loc);
          Written.Name = B.Name;
          Written.Args = B.Args;
          enterGenerics(C->Generics);
          Named = conceptNamed(&Written, 0, false);
          TypeScope.clear();
          if (!Named) {
            C->Unsupported = true;
            continue;
          }
        }
        std::vector<ConceptDecl *> All;
        bool Copy = false;
        conceptClosure(Named, All, Copy);
        B.Concept = Named;
        A.IsCopy |= Copy;
      }
  for (ConceptDecl *C : TU.Concepts)
    C->Declared = true;
}

/// `impl Concept<X> for X { ... }` (plan §3.9): each function of the block
/// gives one requirement of the concept, with its exact signature; the type
/// has the others of its own. One impl per couple.
void Sema::declareConceptImpls(TranslationUnit &TU) {
  for (ConceptImplDecl *I : TU.ConceptImpls) {
    ModuleScope InModule(*this, I->Module);
    // `impl<T> ...`: the parameters of the block, with what its `where`
    // clause gives them. Each function has its own.
    struct LeaveGenerics {
      Sema &S;
      ~LeaveGenerics() { S.TypeScope.clear(); }
    } Leave{*this};
    bool BadGenerics = false;
    if (I->isGeneric()) {
      declareGenerics(I->Generics, BadGenerics);
      if (BadGenerics)
        continue;
      enterGenerics(I->Generics);
      bindWhere(I->Generics, I->Where, "the impl", "the impl of a concept",
                /*Quiet=*/!I->Functions.empty());
    }
    TypeRepr *CR = I->ConceptRepr;
    ConceptDecl *Named = findConcept(CR->Name, CR->Loc);
    bool IsConcept =
        (CR->K == TypeRepr::Instance || CR->K == TypeRepr::Named) && Named;
    I->ForTy = resolveType(I->ForRepr);
    if (!IsConcept) {
      if (CR->K == TypeRepr::Instance || CR->K == TypeRepr::Named)
        Diags.error(CR->Loc, "unknown concept '" + CR->Name + "'");
      else
        Diags.error(CR->Loc, "expected a concept, as in 'impl Concept<X> for "
                             "X'");
      continue;
    }
    ConceptDecl *C = Named;
    if (C->Unsupported || I->ForTy->isError())
      continue;
    Type *Arg = !CR->Args.empty() ? resolveType(CR->Args[0]) : nullptr;
    if (Arg && Arg->isError())
      continue;
    // `impl Mul<Mat, Vec> for Mat`: the type, then the other arguments.
    if (Arg == I->ForTy && (C->takesArgs() || CR->Args.size() > 1)) {
      C = conceptNamed(CR, 1, false);
      if (!C)
        continue;
    } else if (Arg != I->ForTy || CR->Args.size() != 1) {
      Diags.error(CR->Loc, "the impl of a concept for " + quote(I->ForTy) +
                               " is 'impl " + C->Name + "<" + I->ForTy->str() +
                               (C->takesArgs() ? ", ..." : "") + "> for " +
                               I->ForTy->str() + "'");
      continue;
    }
    // A generic impl is that of the instances of a generic struct or enum
    // that have its pattern: `Pair<T>`, `Result<T, f64>`.
    const void *ForGeneric = nullptr;
    if (I->isGeneric()) {
      ForGeneric = ASTContext::implKey(I->ForTy);
      // An argument is a parameter of the impl, a type without any, or an
      // instance, an array or a pointer made of those.
      auto Plain = [](auto &&Self, Type *T) -> bool {
        if (isa<TypeParamType>(T) || !T->isDependent())
          return true;
        if (auto *A = dyn_cast<ArrayType>(T))
          return Self(Self, A->getSizeValue()) && Self(Self, A->getElement());
        if (auto *P = dyn_cast<PointerType>(T))
          return Self(Self, P->getPointee());
        // A computed size (`[N + 1]T`) and a function type, whose
        // signature may borrow.
        if (isa<ConstExprType>(T))
          return true;
        if (auto *R = dyn_cast<ReferenceType>(T))
          return Self(Self, R->getPointee());
        if (auto *F = dyn_cast<FunctionType>(T))
          return Self(Self, F->getResult()) &&
                 llvm::all_of(F->getParams(),
                              [&](Type *A) { return Self(Self, A); });
        const std::vector<Type *> *Inner = nullptr;
        if (!ASTContext::instanceOf(T, Inner))
          return false;
        return llvm::all_of(*Inner, [&](Type *A) { return Self(Self, A); });
      };
      // Written with a reference or a view: said as for any such type.
      auto Lends = [](auto &&Self, Type *T) -> bool {
        if (isa<ReferenceType>(T) || isa<ViewType>(T))
          return true;
        if (auto *A = dyn_cast<ArrayType>(T))
          return Self(Self, A->getElement());
        const std::vector<Type *> *Inner = nullptr;
        return ASTContext::instanceOf(T, Inner) &&
               llvm::any_of(*Inner, [&](Type *A) { return Self(Self, A); });
      };
      if (Lends(Lends, I->ForTy)) {
        Diags.error(I->ForRepr->Loc, "a type that holds a reference or a view "
                                     "satisfies no concept");
        continue;
      }
      // `impl<T> C<T> for T`: every type that satisfies its `where`.
      bool ForAll = isa<TypeParamType>(I->ForTy);
      // `impl<V> Mul<Mat, V> for Mat` (D67): the type names no parameter,
      // the arguments of the concept do; the impl is kept under the type.
      if (!ForAll && !I->ForTy->isDependent())
        ForGeneric = I->ForTy;
      if (!ForAll && (!ForGeneric || !Plain(Plain, I->ForTy))) {
        Diags.error(I->ForRepr->Loc,
                    "a generic impl of a concept for " + quote(I->ForTy) +
                        " is not supported yet: it is for an instance of a "
                        "generic struct or enum, an array or a pointer, as "
                        "in 'impl<T> " +
                        C->Name + "<S<T>> for S<T>'");
        continue;
      }
      // A computed size is one a number tells the parameter of: `N + 1`,
      // `2 * N`, not `N + M` nor `N * N`.
      auto Solvable = [](auto &&Self, Type *T) -> bool {
        if (isa<TypeParamType>(T))
          return true;
        auto *X = dyn_cast<ConstExprType>(T);
        if (!X)
          return false;
        if (X->getOp() == ConstExprType::Neg)
          return Self(Self, X->getLHS());
        if (X->getOp() != ConstExprType::Add &&
            X->getOp() != ConstExprType::Sub &&
            X->getOp() != ConstExprType::Mul)
          return false;
        bool L = isa<ConstIntType>(X->getLHS()),
             R = isa<ConstIntType>(X->getRHS());
        return L != R && Self(Self, L ? X->getRHS() : X->getLHS());
      };
      Type *Unsolved = nullptr;
      auto Sizes = [&](auto &&Self, Type *T) -> void {
        if (isa<ConstExprType>(T)) {
          if (!Solvable(Solvable, T) && !Unsolved)
            Unsolved = T;
          return;
        }
        if (auto *A = dyn_cast<ArrayType>(T)) {
          Self(Self, A->getSizeValue());
          Self(Self, A->getElement());
        } else if (auto *P = dyn_cast<PointerType>(T)) {
          Self(Self, P->getPointee());
        } else if (auto *R = dyn_cast<ReferenceType>(T)) {
          Self(Self, R->getPointee());
        } else if (auto *F = dyn_cast<FunctionType>(T)) {
          Self(Self, F->getResult());
          for (Type *A : F->getParams())
            Self(Self, A);
        } else if (const std::vector<Type *> *Inner = nullptr;
                   ASTContext::instanceOf(T, Inner)) {
          for (Type *A : *Inner)
            Self(Self, A);
        }
      };
      Sizes(Sizes, I->ForTy);
      for (Type *A : C->TypeArgs)
        Sizes(Sizes, A);
      if (Unsolved) {
        Diags.error(I->ForRepr->Loc,
                    "an impl for the size " + quote(Unsolved) +
                        " is not supported yet: a size is a parameter and "
                        "a number, as in '[N + 1]T' or '[2 * N]T'");
        continue;
      }
      TypeMap Uses;
      ASTContext::matchPattern(I->ForTy, I->ForTy, Uses);
      // The arguments of a concept of several parameters tell too.
      for (Type *A : C->TypeArgs)
        if (Plain(Plain, A))
          ASTContext::matchPattern(A, A, Uses);
      bool AllUsed = true;
      for (const GenericParam &P : I->Generics)
        if (!Uses.count(P.Ty)) {
          Diags.error(P.Loc,
                      "the parameter '" + P.Name + "' of the impl is not in " +
                          quote(I->ForTy) +
                          (C->TypeArgs.empty()
                               ? ""
                               : " nor in the arguments of the concept") +
                          ": nothing would tell what it is");
          AllUsed = false;
        }
      if (!AllUsed)
        continue;
      auto Borrows = [](auto &&Self, Type *T) -> bool {
        if (!T->isDependent())
          return T->hasBorrow();
        if (auto *A = dyn_cast<ArrayType>(T))
          return Self(Self, A->getElement());
        const std::vector<Type *> *Inner = nullptr;
        if (!ASTContext::instanceOf(T, Inner))
          return false;
        return llvm::any_of(*Inner, [&](Type *A) { return Self(Self, A); });
      };
      if (Borrows(Borrows, I->ForTy)) {
        Diags.error(I->ForRepr->Loc, "a type that holds a reference or a view "
                                     "satisfies no concept");
        continue;
      }
    } else if (I->ForTy->hasBorrow()) {
      Diags.error(I->ForRepr->Loc, "a type that holds a reference or a view "
                                   "satisfies no concept");
      continue;
    }
    if (isSealed(C) && !I->Loc.isPrelude()) {
      Diags.error(I->Loc, "'" + C->Name +
                              "' is given by the language to its numbers: a "
                              "program has no impl of it");
      continue;
    }
    if (!mayWitness(I->Module, I->ForTy, C)) {
      Diags.error(I->Loc, "an impl of '" + C->Name + "' for " +
                              quote(I->ForTy) +
                              " belongs in the module of the concept or in "
                              "that of the type: every module that uses "
                              "both must see it");
      continue;
    }
    if (I->isGeneric()) {
      // An impl for every type cannot ask the concept itself of the type.
      if (auto *TP = dyn_cast<TypeParamType>(I->ForTy)) {
        std::vector<ConceptDecl *> Asked;
        bool Copy = false;
        for (const ConstraintEnv::Bound &B : Env.concepts(TP))
          conceptClosure(B.Concept, Asked, Copy, TP);
        if (llvm::is_contained(Asked, C)) {
          Diags.error(I->Loc, "the impl of '" + C->Name + "' for every type " +
                                  quote(I->ForTy) + " cannot require '" +
                                  C->Name + "' of that type");
          continue;
        }
      }
      // No specialization: two impls of a concept never have a type in
      // common.
      std::vector<ConceptImplDecl *> &Others =
          Ctx.GenericImpls[{ASTContext::conceptKey(C), ForGeneric}];
      // Of a concept of several parameters, the arguments count too:
      // `Mul<Mat<T>, Vec<T>>` and `Mul<Mat<T>, Mat<T>>` are two.
      const ConceptImplDecl *Clash = nullptr;
      for (const ConceptImplDecl *O : Others)
        if (!Clash && ASTContext::implsOverlap(O, I->ForTy, C))
          Clash = O;
      if (Clash) {
        Diags.error(I->Loc, "'" + C->str() + "' already has an impl for " +
                                quote(I->ForTy) +
                                (Clash->ForTy->str() == I->ForTy->str()
                                     ? std::string()
                                     : ": that of " + quote(Clash->ForTy) +
                                           ", which has types in common "
                                           "with it"));
        Diags.note(Clash->Loc, "previous impl is here");
        continue;
      }
      Others.push_back(I);
    }
    auto [Prev, Inserted] =
        ConceptImpls.emplace(std::make_pair(C, I->ForTy), I);
    if (!Inserted) {
      Diags.error(I->Loc, "'" + C->str() + "' already has an impl for " +
                              quote(I->ForTy));
      Diags.note(Prev->second->Loc, "previous impl is here");
      continue;
    }
    I->Concept = C;
    I->Given.assign(C->Requirements.size(), nullptr);
    // The associated types: each one of the concept, once.
    std::vector<Type *> Assoc(C->AssocTypes.size(), nullptr);
    bool Ok = true;
    for (const ConceptImplDecl::Associated &A : I->AssocTypes) {
      Type *Ty = resolveType(A.Repr);
      size_t At = 0;
      while (At != Assoc.size() && C->AssocTypes[At].Name != A.Name)
        ++At;
      if (At == Assoc.size()) {
        Diags.error(A.Loc, "'" + A.Name + "' is not an associated type of '" +
                               C->Name + "'");
        Ok = false;
      } else if (Assoc[At]) {
        Diags.error(A.Loc, "the associated type '" + A.Name +
                               "' is already in the impl");
        Ok = false;
      } else {
        Assoc[At] = Ty;
        if (Ty->isError()) {
          Ok = false;
        } else if (Ty->hasBorrow()) {
          Diags.error(A.Repr->Loc, "an associated type cannot hold a "
                                   "reference or a view");
          Ok = false;
        } else if (C->AssocTypes[At].IsCopy && Ty->isMoveOnly()) {
          Diags.error(A.Repr->Loc, "'" + C->Name + "' declares '" + A.Name +
                                       "' as 'Copy', and a value of type " +
                                       quote(Ty) + " is moved");
          Diags.note(C->AssocTypes[At].Loc, "declared here");
          Ok = false;
        }
      }
    }
    for (size_t At = 0; At != Assoc.size(); ++At)
      if (!Assoc[At]) {
        Diags.error(I->Loc, "the impl lacks 'type " + C->AssocTypes[At].Name +
                                " = ...;', which '" + C->Name + "' declares");
        Diags.note(C->AssocTypes[At].Loc, "declared here");
        Ok = false;
      }
    if (!Ok) {
      // Said: a use of the concept with this type says no more than that.
      Unsatisfied[{C, I->ForTy}] = {"the impl of '" + C->Name.str() + "' for " +
                                        quote(I->ForTy) + " has an error",
                                    I->Loc};
      I->Concept = nullptr;
      continue;
    }
    I->AssocGiven = Assoc;
    Ctx.AssocTypes[{C, I->ForTy}] = std::move(Assoc);
  }
  ImplTypesKnown = true;
  // One impl per type: that of every instance of a struct leaves no room
  // for that of one of them.
  for (ConceptImplDecl *I : TU.ConceptImpls) {
    // And that of every type, `impl<T> C<T> for T`, for no other at all.
    const ConceptImplDecl *Every = nullptr;
    if (I->Concept)
      if (auto All = Ctx.GenericImpls.find(
              {ASTContext::conceptKey(I->Concept), nullptr});
          All != Ctx.GenericImpls.end())
        for (const ConceptImplDecl *O : All->second) {
          TypeMap Unused;
          if (O != I && !Every &&
              ASTContext::matchImpl(O, I->Concept, I->ForTy, Unused))
            Every = O;
        }
    if (I->Concept)
      if (Every) {
        const ConceptImplDecl *Over = Every;
        Diags.error(I->Loc, "'" + I->Concept->str() +
                                "' already has an impl for " + quote(I->ForTy) +
                                ": that of every type " + quote(Over->ForTy));
        Diags.note(Over->Loc, "the generic impl is here");
        if (I->isGeneric())
          llvm::erase(Ctx.GenericImpls[{ASTContext::conceptKey(I->Concept),
                                        ASTContext::implKey(I->ForTy)}],
                      I);
        ConceptImpls.erase({I->Concept, I->ForTy});
        I->Concept = nullptr;
        continue;
      }
    // Also the generic impl kept under the type itself, whose parameters
    // are in the arguments of the concept (D67).
    if (!I->Concept || I->isGeneric())
      continue;
    TypeMap Unused;
    const ConceptImplDecl *Over =
        Ctx.genericImplFor(I->Concept, I->ForTy, Unused);
    if (!Over)
      continue;
    Diags.error(I->Loc, "'" + I->Concept->str() + "' already has an impl for " +
                            quote(I->ForTy) + ": that of " +
                            quote(Over->ForTy));
    Diags.note(Over->Loc, "the generic impl is here");
    ConceptImpls.erase({I->Concept, I->ForTy});
    I->Concept = nullptr;
  }
  // The impls with a function already in error: what they lack is not
  // said again.
  std::set<const ConceptImplDecl *> Broken;
  // The functions, once every associated type is known: a requirement may
  // mention those of a concept that this one requires.
  for (ConceptImplDecl *I : TU.ConceptImpls) {
    ModuleScope InModule(*this, I->Module);
    ConceptDecl *C = I->Concept;
    if (!C)
      continue;
    TypeMap Map;
    Map[C->Generics[0].Ty] = I->ForTy;
    for (FunctionDecl *F : I->Functions) {
      if (F->Unsupported || F->Ty->getResult()->isError() ||
          llvm::any_of(F->Ty->getParams(),
                       [](Type *T) { return T->isError(); })) {
        Broken.insert(I);
        continue;
      }
      // Its own parameters are those of a generic requirement, and have
      // no more constraints than they do.
      size_t Own = F->Generics.size() - F->NumImplGenerics;
      const GenericParam *More = nullptr;
      // The signature, on the parameters of the block.
      FunctionType *FTy = F->Ty;
      if (I->isGeneric()) {
        TypeMap Mine;
        for (size_t G = 0; G != I->Generics.size(); ++G)
          Mine[F->Generics[G].Ty] = I->Generics[G].Ty;
        FTy = cast<FunctionType>(Ctx.substitute(F->Ty, Mine));
      }
      bool Named = false, Matched = false;
      for (size_t R = 0; R != C->Requirements.size(); ++R) {
        const FunctionDecl *Req = C->Requirements[R];
        if (Req->Name != F->Name)
          continue;
        Named = true;
        if (Req->Generics.size() != Own)
          continue;
        TypeMap WithOwn = Map;
        bool SameKinds = true;
        for (size_t G = 0; G != Own; ++G) {
          const GenericParam &Mine = F->Generics[F->NumImplGenerics + G];
          SameKinds &= Mine.isValue() == Req->Generics[G].isValue();
          WithOwn[Req->Generics[G].Ty] = Mine.Ty;
        }
        if (!SameKinds || Ctx.substitute(Req->Ty, WithOwn) != FTy)
          continue;
        for (size_t G = 0; G != Own && !More; ++G) {
          const GenericParam &Mine = F->Generics[F->NumImplGenerics + G];
          if (Mine.Ty && Req->Generics[G].Ty &&
              !asksNoMore(Mine.Ty, Req->Generics[G].Ty))
            More = &Mine;
        }
        if (More) {
          Diags.error(F->Loc, "'" + F->Name + "' asks more of '" + More->Name +
                                  "' than the requirement of '" + C->Name +
                                  "' does");
          Diags.note(Req->Loc, "the requirement is here");
          Broken.insert(I);
          Matched = true;
          break;
        }
        Matched = true;
        if (Req->IsConst && !F->IsConst) {
          Diags.error(F->Loc, "'" + C->Name + "' requires '" + F->Name +
                                  "' as a 'const fn'");
          Diags.note(Req->Loc, "the requirement is here");
          Broken.insert(I);
          break;
        }
        // An `[[elemental]]` requirement is called on arrays: so is its
        // witness.
        if (Req->IsElemental && !F->IsElemental) {
          Diags.error(F->Loc, "'" + C->Name + "' requires '" + F->Name +
                                  "' as an '[[elemental]]' function");
          Diags.note(Req->Loc, "the requirement is here");
          Broken.insert(I);
          break;
        }
        if (I->Given[R]) {
          Diags.error(F->Loc, "redefinition of function '" + F->Name + "'");
          Diags.note(I->Given[R]->Loc, "previous declaration is here");
        } else {
          I->Given[R] = F;
        }
      }
      if (Matched)
        continue;
      if (!Named) {
        Diags.error(F->Loc, "'" + F->Name + "' is not a requirement of '" +
                                C->Name + "'");
        continue;
      }
      Diags.error(F->Loc, "'" + F->Name + "' does not have the signature '" +
                              C->str() + "' requires");
      for (const FunctionDecl *Req : C->Requirements)
        if (Req->Name == F->Name)
          Diags.note(Req->Loc.isValid() ? Req->Loc : F->Loc,
                     "required: '" + requirementName(Req) +
                         Ctx.substitute(Req->Ty, Map)->str().substr(2) + "'");
    }
  }
  // An impl gives what the type lacks: with it, the type satisfies the
  // concept.
  for (ConceptImplDecl *I : TU.ConceptImpls) {
    ModuleScope InModule(*this, I->Module);
    if (!I->Concept)
      continue;
    if (I->isGeneric()) {
      // Nothing is known of the functions of every instance: the impl
      // gives each requirement itself.
      for (size_t R = 0; R != I->Given.size(); ++R)
        if (!I->Given[R]) {
          if (Broken.count(I)) {
            I->Concept = nullptr;
            break;
          }
          Diags.error(I->Loc, "a generic impl gives every requirement of the "
                              "concept, and this one lacks '" +
                                  I->Concept->Requirements[R]->Name + "'");
          Diags.note(I->Concept->Requirements[R]->Loc, "required here");
          I->Concept = nullptr;
          break;
        }
      continue;
    }
    std::string Why;
    SourceLoc WhyLoc = I->Loc;
    if (satisfies(I->ForTy, I->Concept, Why, WhyLoc))
      continue;
    if (Broken.count(I)) {
      Unsatisfied[{I->Concept, I->ForTy}] = {
          "the impl of '" + I->Concept->Name.str() + "' for " +
              quote(I->ForTy) + " has an error",
          I->Loc};
      continue;
    }
    Diags.error(I->Loc, "with this impl, " + quote(I->ForTy) +
                            " still does not satisfy '" + I->Concept->str() +
                            "'");
    Diags.note(WhyLoc, Why);
  }
}
