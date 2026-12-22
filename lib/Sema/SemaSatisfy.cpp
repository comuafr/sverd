//===- SemaSatisfy.cpp - Satisfaction -------------------------------------===//
//
// Whether a type satisfies a concept, and its witnesses (plan §3.9).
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

/// Whether the type \p X satisfies \p C (plan §3.9): a type parameter by
/// its own constraints; a type by having, for each requirement, the
/// operator of the language or a function with exactly the signature
/// asked. These are its witnesses, kept for monomorphisation. Else \p Why
/// says what is missing and \p WhyLoc where it is asked.
bool Sema::satisfies(Type *X, ConceptDecl *C, std::string &Why,
                     SourceLoc &WhyLoc) {
  if (C->Unsupported || X->isError())
    return true; // said already
  // Two impls for every type that ask each other's concept.
  struct Guard {
    std::set<std::pair<const ConceptDecl *, Type *>> &Set;
    std::pair<const ConceptDecl *, Type *> Key;
    bool Fresh;
    Guard(std::set<std::pair<const ConceptDecl *, Type *>> &Set,
          const ConceptDecl *C, Type *X)
        : Set(Set), Key(C, X), Fresh(Set.insert(Key).second) {}
    ~Guard() {
      if (Fresh)
        Set.erase(Key);
    }
  } Once(Satisfying, C, X);
  if (!Once.Fresh) {
    Why = "telling whether " + quote(X) + " satisfies '" + C->Name.str() +
          "' asks the same question again";
    return false;
  }
  if (auto *TP = dyn_cast<TypeParamType>(X)) {
    std::vector<ConceptDecl *> Has;
    bool Copy = false;
    for (const ConstraintEnv::Bound &B : Env.concepts(TP))
      conceptClosure(B.Concept, Has, Copy, TP);
    if (llvm::is_contained(Has, C))
      return true;
    // Or by the impl of every type, when the parameter has what it asks.
    TypeMap AllMap;
    if (ConceptImplDecl *GI = Ctx.genericImplFor(C, X, AllMap);
        GI && GI->Concept) {
      const GenericParam &P = GI->Generics[0];
      bool Holds = !P.Ty->isCopy() || TP->isCopy();
      for (const ConstraintEnv::Bound &B : Env.concepts(P.Ty)) {
        std::string Inner;
        SourceLoc InnerLoc;
        Holds = Holds && satisfies(X, B.Concept, AllMap, Inner, InnerLoc);
      }
      if (Holds)
        return true;
    }
    Why = "a type parameter satisfies a concept with a constraint such as "
          "'where " +
          X->str() + ": " + C->Name.str() + "'";
    return false;
  }
  if (auto *AT = dyn_cast<AssocType>(X)) {
    // By what its declaration says: `type Real: Numeric;`.
    std::vector<ConceptDecl *> Has;
    bool Copy = false;
    for (const ConceptDecl::Associated::Bound &B :
         AT->getConcept()->AssocTypes[AT->getIndex()].Bounds)
      if (B.Concept)
        conceptClosure(boundOf(AT->getConcept(), B, AT->getBase()), Has, Copy,
                       AT);
    if (llvm::is_contained(Has, C))
      return true;
    Why = "an associated type satisfies a concept when its declaration says "
          "so: 'type " +
          AT->getName().str() + ": " + C->Name.str() + ";'";
    return false;
  }
  // A type made with a type parameter: only by the generic impl of its
  // struct, whose `where` clause is checked on the arguments below. The
  // witnesses are made at monomorphisation (ASTContext::witnessesOf).
  if (X->isDependent()) {
    TypeMap Unused;
    if (!Ctx.genericImplFor(C, X, Unused)) {
      const void *Generic = ASTContext::implKey(X);
      if (auto G = Ctx.GenericImpls.find({ASTContext::conceptKey(C), Generic});
          Generic && G != Ctx.GenericImpls.end() && !G->second.empty())
        Why = "no impl of '" + C->Name.str() + "' is for " + quote(X) +
              " whatever its type parameters are; the nearest is that of " +
              quote(G->second[0]->ForTy);
      else
        Generic = nullptr;
      // Else by its functions, generic ones, as for any type.
      if (Generic)
        return false;
    }
  }
  if (Ctx.Witnesses.count({C, X}))
    return true;
  if (auto It = Unsatisfied.find({C, X}); It != Unsatisfied.end()) {
    Why = It->second.first;
    WhyLoc = It->second.second;
    return false;
  }
  auto Fail = [&](std::string Reason, SourceLoc Loc) {
    Why = std::move(Reason);
    // `Clone` is declared nowhere: the note stays where the type is used.
    if (Loc.isValid())
      WhyLoc = Loc;
    Unsatisfied[{C, X}] = {Why, WhyLoc};
    return false;
  };
  // The body of the generic was checked with this: for the guardrails of
  // plan §3.4, a value of the type points into nothing.
  if (!X->isDependent() && X->hasBorrow())
    return Fail("a type that holds a reference or a view satisfies no "
                "concept",
                C->Loc);
  for (const ConceptDecl::Required &R : C->Requires) {
    if (R.IsCopy && X->isMoveOnly())
      return Fail("'" + C->Name.str() +
                      "' requires 'Copy', and a value of "
                      "type " +
                      quote(X) + " is moved",
                  R.Loc);
    if (R.Concept && !satisfies(X, requiredOf(C, R, X), Why, WhyLoc))
      return Fail(Why, WhyLoc);
  }
  TypeMap Map;
  Map[C->Generics[0].Ty] = X;
  std::vector<Witness> Found;
  ConceptImplDecl *Impl = nullptr;
  if (auto Explicit = ConceptImpls.find({C, X}); Explicit != ConceptImpls.end())
    Impl = Explicit->second;
  // `impl<T> C<S<T>> for S<T>`: the impl of this instance, when what its
  // `where` clause asks of the arguments holds.
  std::vector<Type *> ImplArgs;
  TypeMap ImplMap;
  if (!Impl)
    if (ConceptImplDecl *GI = Ctx.genericImplFor(C, X, ImplMap)) {
      // Said: a use of the concept with this type says no more than that.
      if (!GI->Concept)
        return Fail("the impl of '" + C->Name.str() + "' for " +
                        quote(GI->ForTy) + " has an error",
                    GI->Loc);
      for (const GenericParam &P : GI->Generics) {
        Type *A = ImplMap[P.Ty];
        ImplArgs.push_back(A);
        if (P.isValue())
          continue;
        std::string Head = "the impl of '" + C->Name.str() + "' for " +
                           quote(GI->ForTy) + " requires '" + P.Name.str() +
                           ": ";
        if (P.Ty->isCopy() && A->isMoveOnly())
          return Fail(Head + "Copy', and a value of type " + quote(A) +
                          " is moved",
                      GI->Loc);
        for (const ConstraintEnv::Bound &B : Env.concepts(P.Ty)) {
          std::string Inner;
          SourceLoc InnerLoc = GI->Loc;
          if (!satisfies(A, B.Concept, ImplMap, Inner, InnerLoc))
            return Fail(Head + B.Concept->str() + "', which " + quote(A) +
                            " does not satisfy: " + Inner,
                        GI->Loc);
        }
      }
      // Its conditions on values: computed for these arguments, or, in
      // a generic, among those of the declaration around.
      preparePredicates(GI);
      for (const WherePredicate &W : GI->Where) {
        if (!W.Cond || !W.CondFn)
          continue;
        std::string With;
        bool Known = true;
        for (const GenericParam &P : GI->Generics) {
          Type *A = ImplMap[P.Ty];
          Known &= P.isValue() ? isa<ConstIntType>(A)
                               : (!W.OnTypes || !A->isDependent());
          if (P.isValue() || W.OnTypes)
            With +=
                (With.empty() ? "" : ", ") + P.Name.str() + " = " + A->str();
        }
        std::string Head = "the impl of '" + C->Name.str() + "' for " +
                           quote(GI->ForTy) + " has a condition ";
        if (Known) {
          auto V = runConst(W.CondFn, GI->Loc, &ImplMap);
          if (V && V->Int)
            continue;
          return Fail(Head + "that does not hold with " + With, W.Loc);
        }
        if (predicateStated(W.Cond, ImplMap))
          continue;
        // Not kept: another declaration may state it.
        Why = Head + "that nothing here tells to hold, with " + With +
              ": the same condition must be in the 'where' clause of the "
              "declaration around";
        WhyLoc = W.Loc;
        return false;
      }
      std::vector<Type *> Assoc;
      for (Type *T : GI->AssocGiven)
        Assoc.push_back(Ctx.substitute(T, ImplMap));
      if (!Assoc.empty())
        Ctx.AssocTypes[{C, X}] = std::move(Assoc);
      Impl = GI;
    }
  // What the `where` clause of the impl leaves free may be anything.
  if (X->isDependent() && X->hasBorrow())
    return Fail("a type parameter without a concept may be a reference or a "
                "view, and a type that holds one satisfies no concept",
                Impl ? Impl->Loc : C->Loc);
  // Only an impl says which the associated types are.
  if (!C->AssocTypes.empty() && !Impl)
    return Fail("'" + C->Name.str() + "' has the associated type '" +
                    C->AssocTypes[0].Name.str() +
                    "': a type satisfies it with an impl that gives it, "
                    "'impl " +
                    C->of(X->str()) + " for " + X->str() + "'",
                C->AssocTypes[0].Loc);
  // Each associated type satisfies what its declaration asks.
  if (Impl)
    if (auto Given = Ctx.AssocTypes.find({C, X}); Given != Ctx.AssocTypes.end())
      for (size_t I = 0; I != C->AssocTypes.size(); ++I)
        for (const ConceptDecl::Associated::Bound &B :
             C->AssocTypes[I].Bounds) {
          std::string Inner;
          SourceLoc InnerLoc = B.Loc;
          // Being asked already (`type Real: Scalar;`, and `f64::Real` is
          // `f64`): it holds if the rest does.
          ConceptDecl *Asked = B.Concept ? boundOf(C, B, X) : nullptr;
          if (!Asked || Satisfying.count({Asked, Given->second[I]}) ||
              satisfies(Given->second[I], Asked, Inner, InnerLoc))
            continue;
          return Fail("'" + C->AssocTypes[I].Name.str() + "' is " +
                          quote(Given->second[I]) +
                          ", which does not satisfy '" + B.Name.str() +
                          "': " + Inner,
                      B.Loc);
        }
  if (X->isDependent() && Impl)
    return true;
  for (const FunctionDecl *R : C->Requirements) {
    // What `impl Concept<X> for X` gives comes first.
    if (Impl)
      if (FunctionDecl *Given = Impl->Given[Found.size()]) {
        Found.push_back({Given, Witness::Operator, ImplArgs});
        continue;
      }
    auto *Sig = cast<FunctionType>(Ctx.substitute(R->Ty, Map));
    llvm::ArrayRef<Type *> Params = Sig->getParams();
    // An operator the language gives to the type.
    bool Builtin = false;
    if (R->IsOperator) {
      llvm::StringRef Op = R->Name.drop_front(strlen("operator"));
      if (Params.size() == 2 && Params[0] == Params[1])
        for (BinaryOp B = BinaryOp::Mul; !Builtin; B = BinaryOp(int(B) + 1)) {
          Builtin =
              Op == getSpelling(B) && isBuiltinBinary(B, Params[0]) &&
              Sig->getResult() == (isComparison(B) ? Ctx.getBool() : Params[0]);
          if (B == BinaryOp::LogOr)
            break;
        }
      if (Params.size() == 1)
        for (UnaryOp U : {UnaryOp::Neg, UnaryOp::Not, UnaryOp::BitNot})
          Builtin |= Op == getSpelling(U) && isBuiltinUnary(U, Params[0]) &&
                     Sig->getResult() == Params[0];
    }
    if (Builtin) {
      Found.emplace_back(); // no function: the operator of the language
      continue;
    }
    // Else a function with exactly this signature: of an impl of the type
    // for what is called as `T::name`, else any function or operator.
    std::vector<FunctionDecl *> Candidates;
    if (auto It = ImplFunctions.find({X, R->Name}); It != ImplFunctions.end())
      Candidates = It->second;
    if (const void *G = genericOf(X))
      if (auto It = GenericImplFunctions.find({G, R->Name});
          It != GenericImplFunctions.end())
        Candidates.insert(Candidates.end(), It->second.begin(),
                          It->second.end());
    if (!isAssociated(R)) {
      // The functions of the module of the type and of that of the
      // concept, whichever module asks; then those seen from here, to say
      // why one of them does not count.
      std::vector<const ModuleInfo *> Homes = {CurModule};
      if (MultiModule)
        Homes = {homeOf(X), C->Module, nullptr, CurModule};
      for (const ModuleInfo *Home : Homes) {
        const auto &Fns = Home == CurModule || !MultiModule
                              ? Functions
                              : ModuleNames[Home].Functions;
        if (auto It = Fns.find(R->Name); It != Fns.end())
          for (FunctionDecl *F : It->second)
            if (!llvm::is_contained(Candidates, F))
              Candidates.push_back(F);
      }
      if (R->IsOperator)
        if (auto It = Methods.find(R->Name); It != Methods.end())
          Candidates.insert(Candidates.end(), It->second.begin(),
                            It->second.end());
    }
    // A type satisfies a concept the same way in every module (plan
    // §3.14): with the functions of its module and of that of the concept.
    const FunctionDecl *Fn = nullptr, *Elsewhere = nullptr, *Twice = nullptr;
    // A generic function that has the signature, and why its `where`
    // clause does not hold.
    const FunctionDecl *Unmet = nullptr;
    std::string UnmetWhy;
    std::string Asked = requirementName(R) + Sig->str().substr(2);
    // A generic requirement is met by a generic function with as many
    // parameters, of the same kinds, that asks no more of them.
    auto Meets = [&](const FunctionDecl *F) {
      if (!R->isGeneric())
        return !F->isGeneric() && F->Ty == Sig;
      if (F->Generics.size() != R->Generics.size() || F->NumImplGenerics ||
          llvm::any_of(F->Where,
                       [](const WherePredicate &W) { return W.Cond; }))
        return false;
      TypeMap WithOwn = Map;
      for (size_t G = 0; G != R->Generics.size(); ++G) {
        if (!F->Generics[G].Ty ||
            F->Generics[G].isValue() != R->Generics[G].isValue() ||
            !asksNoMore(F->Generics[G].Ty, R->Generics[G].Ty))
          return false;
        WithOwn[R->Generics[G].Ty] = F->Generics[G].Ty;
      }
      return Ctx.substitute(R->Ty, WithOwn) == F->Ty;
    };
    for (const FunctionDecl *F : Candidates)
      if (!F->Unsupported && !F->IsExternC && !F->IsDestructor && Meets(F)) {
        if (isSealed(C) && !F->Loc.isPrelude())
          continue;
        if (!mayWitness(F->Module, X, C))
          Elsewhere = F;
        else if (!Fn)
          Fn = F;
        else if (F != Fn && F->Module != Fn->Module && F->Module && Fn->Module)
          Twice = F;
      }
    // Else a generic function that has this signature for some arguments,
    // which satisfy its constraints: `fn show<V>(x: &Pair<V>)` for
    // `Pair<i32>`, and for `Pair<U>` in a generic.
    std::vector<Type *> FnArgs;
    if (!Fn && !Twice && !R->isGeneric())
      for (const FunctionDecl *F : Candidates) {
        if (!F->isGeneric() || F->Unsupported || F->IsExternC ||
            F->IsDestructor || F->ConceptImpl || !F->Ty ||
            !mayWitness(F->Module, X, C))
          continue;
        Deduction D;
        for (const GenericParam &P : F->Generics)
          D.Params.push_back(P.Ty);
        D.Bound.assign(D.Params.size(), nullptr);
        if (llvm::is_contained(D.Params, nullptr) || !unify(F->Ty, Sig, D) ||
            llvm::is_contained(D.Bound, nullptr) ||
            Ctx.substitute(F->Ty, D.map()) != Sig)
          continue;
        // Its `where` clause: concepts and `Copy`; a condition or a
        // callable is not looked at here.
        bool Holds = llvm::none_of(
            F->Where, [](const WherePredicate &W) { return W.Cond; });
        std::string NotHeld =
            Holds ? "" : "a condition on a value is not looked at here";
        for (size_t I = 0; Holds && I != D.Params.size(); ++I) {
          if (Env.callable(D.Params[I])) {
            Holds = false;
            NotHeld = "a 'fn(...)' constraint is not looked at here";
          } else if (D.Params[I]->isCopy() && D.Bound[I]->isMoveOnly()) {
            Holds = false;
            NotHeld = quote(D.Bound[I]) + " is not 'Copy'";
          }
          for (const ConstraintEnv::Bound &B : Env.concepts(D.Params[I])) {
            std::string Inner;
            SourceLoc InnerLoc;
            if (Holds &&
                !satisfies(D.Bound[I], B.Concept, D.map(), Inner, InnerLoc)) {
              Holds = false;
              NotHeld = quote(D.Bound[I]) + " does not satisfy '" +
                        B.Concept->str() + "'";
            }
          }
        }
        if (!Holds) {
          if (!Unmet) {
            Unmet = F;
            UnmetWhy = NotHeld;
          }
          continue;
        }
        if (Fn) {
          Twice = F;
          break;
        }
        Fn = F;
        FnArgs = D.Bound;
      }
    if (Twice && !FnArgs.empty())
      return Fail("two generic functions are a '" + Asked +
                      "': an 'impl' says which one counts",
                  Twice->Loc);
    if (Twice)
      return Fail("both the module of the type and that of the concept have "
                  "a '" +
                      Asked + "': an 'impl' says which one counts",
                  Twice->Loc);
    // `clone` of a type that has none of its own.
    if (!Fn && C == CloneConcept &&
        (isa<HeapArrayType>(X) || !X->isMoveOnly())) {
      Witness W;
      W.K = isa<HeapArrayType>(X) ? Witness::ArrayClone : Witness::Copy;
      Found.push_back(W);
      continue;
    }
    if (!Fn && Elsewhere)
      return Fail("'" + Asked +
                      "' is in a module that declares neither the type "
                      "nor the concept: the function belongs in one of "
                      "their modules",
                  R->Loc);
    if (!Fn && Unmet)
      return Fail("this generic function would be the '" + Asked +
                      "', but its 'where' clause does not hold: " + UnmetWhy,
                  Unmet->Loc);
    if (!Fn)
      return Fail("there is no '" + Asked + "'" +
                      (isAssociated(R) ? " in an impl of " + quote(X) : ""),
                  R->Loc);
    if (R->IsConst && !Fn->IsConst)
      return Fail("'" + Asked +
                      "' is required as a 'const fn', and this "
                      "one is not",
                  Fn->Loc);
    if (R->IsElemental && !Fn->IsElemental)
      return Fail("'" + Asked +
                      "' is required as an '[[elemental]]' function, and "
                      "this one is not",
                  Fn->Loc);
    Found.push_back({Fn, Witness::Operator, FnArgs});
  }
  if (Ctx.Indexing)
    for (size_t I = 0; I != Found.size() && I != C->Requirements.size(); ++I)
      if (Found[I].Fn && Found[I].Fn->Name == C->Requirements[I]->Name)
        SameName.push_back({Found[I].Fn->Loc, C->Requirements[I]->Loc});
  // The witnesses are those of each instance.
  if (X->isDependent())
    return true;
  Ctx.Witnesses[{C, X}] = std::move(Found);
  return true;
}
