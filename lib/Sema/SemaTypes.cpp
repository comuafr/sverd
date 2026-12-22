//===- SemaTypes.cpp - Types ----------------------------------------------===//
//
// Resolution of written types: named, generic and associated types,
// fields and payloads.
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

Type *Sema::resolveType(const TypeRepr *T, bool AllowVoid) {
  Type *R = refined(resolveTypeImpl(T, AllowVoid));
  if (Ctx.Querying) {
    if (T->K == TypeRepr::Assoc && Ctx.isQueried(T->MemberLoc)) {
      noteType(R);
      // The associated type itself, whatever it is here.
      if (Ctx.Indexing && !importedModule(T->Name)) {
        const auto *A = dyn_cast<AssocType>(R);
        for (const ConceptDecl *C : Unit->Concepts)
          for (size_t I = 0; I != C->AssocTypes.size(); ++I)
            if (C->AssocTypes[I].Name == T->Member &&
                (!A || A->getConcept()->Loc.Offset == C->Loc.Offset))
              noteAssoc(C, I);
      }
    }
    if (!T->Name.empty() && !(T->K == TypeRepr::Assoc && T->Inner) &&
        Ctx.isQueried(T->Loc))
      noteTypeName(T->Name, T->Loc);
  }
  return R;
}

Type *Sema::resolveTypeImpl(const TypeRepr *T, bool AllowVoid) {
  switch (T->K) {
  case TypeRepr::Value:
    Diags.error(T->Loc, "expected a type, not a value");
    return Ctx.getError();
  case TypeRepr::Assoc:
    return resolveAssoc(T);
  case TypeRepr::Named: {
    if (Ctx.isCompletion(T->Name)) {
      completeType();
      return Ctx.getError();
    }
    if (auto It = TypeScope.find(T->Name); It != TypeScope.end()) {
      if (!It->second->isValueParam())
        return It->second;
      Diags.error(T->Loc, "'" + T->Name + "' is a value parameter, not a type");
      return Ctx.getError();
    }
    if (Type *B = Ctx.lookupBuiltin(T->Name)) {
      if (B->isVoid() && !AllowVoid) {
        Diags.error(T->Loc, "'void' is only allowed as a return type");
        return Ctx.getError();
      }
      return B;
    }
    auto It = Structs.find(nameAt(T->Name, T->Loc));
    if (It != Structs.end()) {
      StructDecl *S = It->second;
      if (!S->isGeneric())
        return S->Ty;
      if (!S->Unsupported)
        Diags.error(T->Loc,
                    "'" + T->Name + "' needs type arguments: " + quote(S->Ty));
      return Ctx.getError();
    }
    auto EnumIt = Enums.find(T->Name);
    if (EnumIt != Enums.end()) {
      EnumDecl *E = EnumIt->second;
      if (!E->isGeneric())
        return E->Ty;
      if (!E->Unsupported)
        Diags.error(T->Loc, "'" + T->Name + "' needs type arguments: '" +
                                T->Name + "<...>'");
      return Ctx.getError();
    }
    if (T->Name == "View" || T->Name == "Array" || T->Name == "Split")
      Diags.error(T->Loc, "'" + T->Name + "' needs type arguments: '" +
                              T->Name + "<T, R>'");
    else if (T->Name == "f16" || T->Name == "bf16")
      Diags.error(T->Loc, "type '" + T->Name + "' is not supported yet");
    else if (T->Name != "<error>") {
      Diags.error(T->Loc, "unknown type '" + T->Name + "'");
      noteCSkipped(T->Loc, T->Name);
    }
    return Ctx.getError();
  }
  case TypeRepr::Array: {
    Type *Elem = resolveType(T->Inner);
    Type *N = sizeValue(T->Size);
    if (!N)
      return Ctx.getError();
    if (auto *C = dyn_cast<ConstIntType>(N); C && C->getValue() < 0) {
      Diags.error(T->Size->Loc,
                  "array size must be a non-negative integer constant");
      return Ctx.getError();
    }
    if (Elem->isError())
      return Elem;
    return Ctx.getArrayOfSize(Elem, N);
  }
  case TypeRepr::Reference: {
    Type *Pointee = resolveType(T->Inner);
    return Pointee->isError() ? Pointee : Ctx.getReference(Pointee, T->Mut);
  }
  case TypeRepr::Pointer: {
    Type *Pointee = resolveType(T->Inner, /*AllowVoid=*/true);
    return Pointee->isError() ? Pointee : Ctx.getPointer(Pointee, T->Mut);
  }
  case TypeRepr::Generic:
    return resolveGeneric(T);
  case TypeRepr::Instance:
    if (Ctx.isCompletion(T->Name)) {
      completeType();
      return Ctx.getError();
    }
    return resolveInstance(T);
  case TypeRepr::Function: {
    std::vector<Type *> Params;
    bool Ok = true;
    for (const TypeRepr *P : T->Params) {
      Params.push_back(resolveType(P));
      Ok &= !Params.back()->isError();
    }
    Type *Result =
        T->Inner ? resolveType(T->Inner, /*AllowVoid=*/true) : Ctx.getVoid();
    if (!Ok || Result->isError())
      return Ctx.getError();
    return Ctx.getFunction(std::move(Params), Result, /*Variadic=*/false);
  }
  }
  return Ctx.getError();
}

/// The slots of an associated type of an associated type, made when the
/// type first appears: `type Real: Scalar;` in `Scalar` has no end.
void Sema::ensureAssocSlots(Type *T) {
  auto *A = dyn_cast<AssocType>(T);
  if (!A || !isa<AssocType>(A->getBase()))
    return;
  TypeParamType *Root = A->getRoot();
  for (const FunctionDecl *S : Env.slots(Root))
    if (S->SlotSelf == A)
      return;
  std::vector<ConceptDecl *> Of;
  bool Copy = false;
  for (const ConceptDecl::Associated::Bound &B :
       A->getConcept()->AssocTypes[A->getIndex()].Bounds)
    if (B.Concept)
      conceptClosure(boundOf(A->getConcept(), B, A->getBase()), Of, Copy, A);
  for (ConceptDecl *E : Of)
    makeSlots(Root, A, E, A->getConcept()->AssocTypes[A->getIndex()].Loc);
}

Type *Sema::resolveAssoc(const TypeRepr *T) {
  if (Ctx.isCompletion(T->Member)) {
    completeAssoc(T);
    return Ctx.getError();
  }
  if (Ctx.isCompletion(T->Name)) {
    completeType();
    return Ctx.getError();
  }
  // `T::Real::Real`: among what the declaration of `Real` asks of it.
  if (T->Inner) {
    Type *Base = resolveType(T->Inner);
    if (Base->isError())
      return Base;
    auto *BA = dyn_cast<AssocType>(Base);
    if (!BA)
      return resolveAssocOf(T, Base);
    std::vector<ConceptDecl *> All;
    bool Ignored = false;
    for (const ConceptDecl::Associated::Bound &B :
         BA->getConcept()->AssocTypes[BA->getIndex()].Bounds)
      if (B.Concept)
        conceptClosure(boundOf(BA->getConcept(), B, BA->getBase()), All,
                       Ignored, BA);
    AssocType *Found = nullptr;
    const ConceptDecl *In = nullptr;
    for (ConceptDecl *C : All)
      for (size_t I = 0; I != C->AssocTypes.size(); ++I) {
        if (C->AssocTypes[I].Name != T->Member)
          continue;
        if (Found) {
          Diags.error(T->MemberLoc,
                      "'" + assocBase(T) + "::" + T->Member +
                          "' is ambiguous: '" + In->Name + "' and '" + C->Name +
                          "' both have an associated type '" + T->Member + "'");
          return Ctx.getError();
        }
        Found = Ctx.getAssoc(BA, C, I, C->AssocTypes[I].Name);
        In = C;
      }
    if (Found) {
      ensureAssocSlots(Found);
      return Found;
    }
    Diags.error(T->MemberLoc, "no associated type '" + T->Member +
                                  "' among what the concepts of '" +
                                  assocBase(T) + "' declare");
    return Ctx.getError();
  }
  // `geom::Point`: a type the module exports (plan §3.14).
  if (const ModuleInfo *M = importedModule(T->Name)) {
    auto &Names = ModuleNames[M];
    if (auto S = Names.Structs.find(T->Member);
        S != Names.Structs.end() && exportedBy(M, S->second) && S->second->Ty) {
      if (S->second->isGeneric())
        return resolveInstance(T, nullptr, S->second);
      if (!T->Args.empty()) {
        Diags.error(T->Loc, "'" + T->Name + "::" + T->Member +
                                "' is not generic: it takes no type arguments");
        return Ctx.getError();
      }
      return S->second->Ty;
    }
    if (auto E = Names.Enums.find(T->Member);
        E != Names.Enums.end() && exportedBy(M, E->second) && E->second->Ty) {
      if (E->second->isGeneric())
        return resolveInstance(T, E->second, nullptr);
      if (!T->Args.empty()) {
        Diags.error(T->Loc, "'" + T->Name + "::" + T->Member +
                                "' is not generic: it takes no type arguments");
        return Ctx.getError();
      }
      return E->second->Ty;
    }
    Diags.error(T->Loc, "the module '" + M->Name + "' exports no type '" +
                            T->Member + "'");
    return Ctx.getError();
  }
  auto It = TypeScope.find(T->Name);
  if (It == TypeScope.end() || It->second->isValueParam()) {
    if (It != TypeScope.end())
      Diags.error(T->Loc, "'" + T->Name + "' is a value parameter, not a type");
    else if (Type *X = lookupNamedType(T->Name))
      return resolveAssocOf(T, X);
    else
      Diags.error(T->Loc, "unknown type '" + T->Name + "'");
    return Ctx.getError();
  }
  TypeParamType *TP = It->second;
  std::vector<ConceptDecl *> All;
  bool Ignored = false;
  if (CurConcept && CurConcept->Generics[0].Ty == TP)
    conceptClosure(CurConcept, All, Ignored, TP);
  for (const ConstraintEnv::Bound &B : Env.concepts(TP))
    conceptClosure(B.Concept, All, Ignored, TP);
  AssocType *Found = nullptr;
  const ConceptDecl *In = nullptr;
  for (ConceptDecl *C : All)
    for (size_t I = 0; I != C->AssocTypes.size(); ++I) {
      if (C->AssocTypes[I].Name != T->Member)
        continue;
      if (Found) {
        Diags.error(T->MemberLoc,
                    "'" + T->Name + "::" + T->Member + "' is ambiguous: '" +
                        In->str() + "' and '" + C->str() +
                        "' both have an associated type '" + T->Member + "'");
        return Ctx.getError();
      }
      Found = Ctx.getAssoc(TP, C, I, C->AssocTypes[I].Name);
      In = C;
    }
  if (Found)
    return Found;
  Diags.error(T->MemberLoc,
              "no associated type '" + T->Member + "' among what " +
                  (All.empty() ? "'" + T->Name + "', which has no concept, has"
                               : "the concepts of '" + T->Name + "' declare"));
  return Ctx.getError();
}

/// `f64::Real`: what the impl of a concept for \p X gives for the
/// associated type (plan §3.9).
Type *Sema::resolveAssocOf(const TypeRepr *T, Type *X) {
  if (X->isError())
    return X;
  if (const std::vector<Type *> *Args = nullptr;
      X->isDependent() || (ASTContext::instanceOf(X, Args) && !Args)) {
    Diags.error(T->Loc, "the associated type of a generic type is not "
                        "supported yet");
    return Ctx.getError();
  }
  if (!AssocOf.insert({X, T->Member}).second) {
    Diags.error(T->Loc, "'" + assocBase(T) + "::" + T->Member +
                            "' is defined by itself");
    return Ctx.getError();
  }
  struct Leave {
    Sema &S;
    std::pair<Type *, llvm::StringRef> Key;
    ~Leave() { S.AssocOf.erase(Key); }
  } L{*this, {X, T->Member}};
  Type *Found = nullptr;
  llvm::StringRef In;
  bool Named = false;
  auto Take = [&](llvm::StringRef C, Type *Ty) {
    C = Ctx.intern(C);
    if (Found && In != C) {
      Diags.error(T->MemberLoc, "'" + assocBase(T) + "::" + T->Member +
                                    "' is ambiguous: '" + In + "' and '" + C +
                                    "' both have an associated type '" +
                                    T->Member + "'");
      Found = Ctx.getError();
      return;
    }
    Found = Ty;
    In = C;
  };
  if (ImplTypesKnown) {
    for (ConceptDecl *C : Unit->Concepts)
      for (size_t I = 0; I != C->AssocTypes.size(); ++I) {
        if (C->AssocTypes[I].Name != T->Member)
          continue;
        Named = true;
        if (Found && Found->isError())
          continue;
        // Of a concept of several parameters, each instance the type has
        // an impl of gives one: `Mat::Out` when there is only one (D67).
        if (C->takesArgs()) {
          std::vector<std::pair<std::string, Type *>> Each;
          for (const auto &[Key, Given] : Ctx.AssocTypes)
            if (Key.first->GenericOf == C && Key.second == X &&
                I < Given.size())
              Each.push_back({Key.first->str(), Given[I]});
          llvm::sort(Each);
          for (const auto &[Shown, Ty] : Each)
            Take(Shown, Ty);
          continue;
        }
        auto Given = Ctx.AssocTypes.find({C, X});
        if (Given != Ctx.AssocTypes.end() && I < Given->second.size()) {
          Take(C->Name, Given->second[I]);
          continue;
        }
        // An impl for every type, or for the instances of a generic.
        TypeMap Map;
        const ConceptImplDecl *GI = Ctx.genericImplFor(C, X, Map);
        std::string Why;
        SourceLoc WhyLoc;
        if (GI && I < GI->AssocGiven.size() && satisfies(X, C, Why, WhyLoc))
          Take(C->Name, Ctx.substitute(GI->AssocGiven[I], Map));
      }
  } else {
    // In a signature or a field, before the impls are declared: the impl
    // is found by what it writes.
    for (ConceptImplDecl *I : Unit->ConceptImpls) {
      if (I->isGeneric() || I->ForRepr->K != TypeRepr::Named)
        continue;
      for (const ConceptImplDecl::Associated &A : I->AssocTypes) {
        if (A.Name != T->Member)
          continue;
        Named = true;
        ModuleScope InModule(*this, I->Module);
        // The concepts may not be declared yet: the name stands for one.
        if (lookupNamedType(I->ForRepr->Name) != X ||
            (Found && Found->isError()))
          continue;
        // Two impls of a concept of several parameters are two concepts.
        std::string Shown = I->ConceptRepr->Name.str();
        for (size_t K = 1; K < I->ConceptRepr->Args.size(); ++K)
          Shown += (K == 1 ? "<" : ", ") +
                   (I->ConceptRepr->Args[K]->K == TypeRepr::Named
                        ? I->ConceptRepr->Args[K]->Name.str()
                        : "#" + std::to_string(
                                    I->ConceptRepr->Args[K]->Loc.Offset)) +
                   (K + 1 == I->ConceptRepr->Args.size() ? ">" : "");
        Take(Shown, resolveType(A.Repr));
      }
    }
    if (!Found)
      for (ConceptDecl *C : Unit->Concepts)
        for (const ConceptDecl::Associated &A : C->AssocTypes)
          Named |= A.Name == T->Member;
  }
  if (Found)
    return Found;
  if (!Named)
    Diags.error(T->MemberLoc,
                "no concept has an associated type '" + T->Member + "'");
  else if (ImplTypesKnown)
    Diags.error(T->MemberLoc, "no impl of a concept for " + quote(X) +
                                  " gives a type '" + T->Member + "'");
  else
    Diags.error(T->MemberLoc,
                "no impl of a concept for " + quote(X) + " gives a type '" +
                    T->Member +
                    "' (in a signature or a field, that of a generic impl "
                    "is not supported yet)");
  return Ctx.getError();
}

bool Sema::checkElementType(SourceLoc Loc, Type *Elem) {
  if (Elem->isReference())
    Diags.error(Loc, "references cannot be the elements of an array or a view");
  // What a type parameter stands for is checked at the instantiation.
  else if (Elem->isDescriptor() || (Elem->isMoveOnly() && !Elem->isDependent()))
    Diags.error(Loc,
                "elements of type " + quote(Elem) + " are not supported yet");
  else
    return true;
  return false;
}

/// `Array<T, R>` and `View<[mut] T, R[, Layout]>` (plan §3.6).
Type *Sema::resolveGeneric(const TypeRepr *T) {
  // `Split<...>` takes what `View<...>` does: it is two such views.
  bool IsSplit = T->Name == "Split";
  bool IsView = T->Name == "View" || IsSplit;
  Type *Elem = resolveType(T->Inner);
  bool Ok = !Elem->isError();
  if (Ctx.isCompletion(T->Layout))
    for (const char *Name : {"Strided", "ColMajor"})
      offer(Completion::Type, Name, "layout", SourceLoc(), 0);
  if (T->NumArgs < 2 || (!IsView && T->NumArgs > 2)) {
    if (IsView)
      Diags.error(T->Loc, "'" + T->Name +
                              "' takes an element type, a rank and "
                              "optionally a layout: '" +
                              T->Name + "<T, R>'");
    else
      Diags.error(T->Loc, "'Array' takes an element type and a rank: "
                          "'Array<T, R>'");
    return Ctx.getError();
  }
  if (T->Mut && !IsView) {
    Diags.error(T->Loc, "'mut' only qualifies the target of a reference, a "
                        "pointer or a view");
    Ok = false;
  }
  if (Ok) {
    if (MoveOnlyKnown)
      Ok = checkElementType(T->Inner->Loc, Elem);
    else
      PendingElements.push_back({T->Inner->Loc, Elem});
  }
  // The rank is a value parameter or a constant.
  if (auto *N = dyn_cast<NameExpr>(T->Size); N && Ctx.isCompletion(N->Name))
    completeName(nullptr, /*IsStmt=*/false);
  // Fortran allows 15 dimensions; 7 was its limit for long and is plenty.
  std::optional<int64_t> Rank;
  // `View<T, R>`: the rank is a value parameter, each instance has its
  // own (D68).
  Type *RankParam = nullptr;
  if (const auto *N = dyn_cast<NameExpr>(T->Size);
      N && mentionsValueParam(T->Size))
    RankParam = TypeScope.find(N->Name)->second;
  else if (mentionsValueParam(T->Size)) {
    // A rank computed from the parameters, `View<T, (R + 1)>`.
    RankParam = sizeValue(T->Size);
    if (!RankParam)
      return Ctx.getError();
  } else
    Rank = evalConstISize(T->Size);
  if (RankParam) {
  } else if (!Rank) {
    Ok = false;
  } else if (*Rank < 1 || *Rank > 7) {
    Diags.error(T->Size->Loc, "the rank must be an integer constant between "
                              "1 and 7");
    Ok = false;
  }
  if (!T->Layout.empty() && T->Layout != "ColMajor" && T->Layout != "Strided") {
    if (T->Layout == "RowMajor")
      Diags.error(T->LayoutLoc,
                  "layout '" + T->Layout + "' is not supported yet");
    else
      Diags.error(T->LayoutLoc,
                  "unknown layout '" + T->Layout +
                      "'; expected 'ColMajor', 'RowMajor' or 'Strided'");
    Ok = false;
  }
  if (!Ok)
    return Ctx.getError();
  if (RankParam) {
    if (IsView || IsSplit) {
      Type *V = Ctx.getViewOf(Elem, T->Mut, RankParam,
                              T->Layout == "Strided" ? ViewLayout::Strided
                                                     : ViewLayout::ColMajor);
      return IsSplit ? Ctx.getSplit(cast<ViewType>(V)) : V;
    }
    return Ctx.getHeapArrayOf(Elem, RankParam);
  }
  if (IsView) {
    ViewType *V = Ctx.getView(Elem, T->Mut, *Rank,
                              T->Layout == "Strided" ? ViewLayout::Strided
                                                     : ViewLayout::ColMajor);
    if (IsSplit)
      return Ctx.getSplit(V);
    return V;
  }
  return Ctx.getHeapArray(Elem, *Rank);
}

void Sema::resolveFields(StructDecl *S) {
  ModuleScope InModule(*this, S->Module);
  std::set<llvm::StringRef> Seen;
  enterGenerics(S->Generics);
  DeclStruct = S;
  S->Lay = TypeDecl::LayResolving;
  for (FieldDecl *F : S->Fields) {
    // A struct that could not be declared has no parameters to resolve
    // its fields with.
    bool Declared = !S->isGeneric() || S->Generics[0].Ty;
    F->Ty =
        S->Unsupported || !Declared ? Ctx.getError() : resolveType(F->TyRepr);
    if (!Seen.insert(F->Name).second)
      Diags.error(F->Loc, "duplicate field '" + F->Name + "'");
    // Plan §3.4, guard 4.
    if (F->Ty->isReference())
      Diags.error(F->Loc, "a field cannot have a reference type");
  }
  S->Lay = TypeDecl::LayDone;
  DeclStruct = nullptr;
  TypeScope.clear();
}

void Sema::resolvePayloads(EnumDecl *E) {
  ModuleScope InModule(*this, E->Module);
  enterGenerics(E->Generics);
  DeclStruct = E;
  E->Lay = TypeDecl::LayResolving;
  bool Declared =
      E->Ty && !E->Unsupported && (!E->isGeneric() || E->Generics[0].Ty);
  for (EnumDecl::Variant &V : E->Variants)
    for (TypeRepr *R : V.PayloadReprs) {
      Type *T = Declared ? resolveType(R) : Ctx.getError();
      if (T->isVoid()) {
        Diags.error(R->Loc, "a variant cannot carry a 'void'");
        T = Ctx.getError();
      }
      V.Payload.push_back(T);
    }
  E->Lay = TypeDecl::LayDone;
  DeclStruct = nullptr;
  TypeScope.clear();
}

/// Once the impls say what the associated types are, the instances of the
/// generics that have one in a field get their fields.
void Sema::completeLateFields(TranslationUnit &TU) {
  bool Any = false;
  for (StructDecl *S : TU.Structs)
    if (S->LateFields)
      S->FieldsResolved = Any = true;
  for (EnumDecl *E : TU.Enums)
    if (E->LateFields)
      E->PayloadsResolved = Any = true;
  if (!Any)
    return;
  Ctx.completeInstances();
  computeMoveOnly(TU);
}
