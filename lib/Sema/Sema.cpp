#include "sverd/Sema/Sema.h"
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

static std::string quote(const Type *T) { return "'" + T->str() + "'"; }

static const Expr *ignoreParens(const Expr *E) {
  while (const auto *P = dyn_cast<ParenExpr>(E))
    E = P->Sub;
  return E;
}
static Expr *ignoreParens(Expr *E) {
  return const_cast<Expr *>(ignoreParens(static_cast<const Expr *>(E)));
}

/// Type reached through any number of references: `&&mut T` gives `T`.
static Type *stripReferences(Type *T) {
  while (auto *R = dyn_cast<ReferenceType>(T))
    T = R->getPointee();
  return T;
}

//===----------------------------------------------------------------------===//
// Constant expressions
//===----------------------------------------------------------------------===//

std::optional<int64_t> Sema::evalConstInt(const Expr *E) {
  E = ignoreParens(E);
  if (const auto *N = dyn_cast<NameExpr>(E)) {
    const ConstDecl *C = N->Const;
    if (!C || C->State != ConstDecl::Evaluated || !C->Ty->isInteger() ||
        (!C->Ty->isSignedInteger() &&
         C->Value.Int > static_cast<uint64_t>(INT64_MAX)))
      return std::nullopt;
    return static_cast<int64_t>(C->Value.Int);
  }
  if (const auto *I = dyn_cast<IntLitExpr>(E)) {
    if (I->Value > static_cast<uint64_t>(INT64_MAX))
      return std::nullopt;
    return static_cast<int64_t>(I->Value);
  }
  if (const auto *U = dyn_cast<UnaryExpr>(E)) {
    auto V = evalConstInt(U->Sub);
    if (!V || U->Op != UnaryOp::Neg)
      return std::nullopt;
    return -*V;
  }
  if (const auto *B = dyn_cast<BinaryExpr>(E)) {
    auto L = evalConstInt(B->LHS), R = evalConstInt(B->RHS);
    if (!L || !R)
      return std::nullopt;
    int64_t Result;
    switch (B->Op) {
    case BinaryOp::Add:
      if (__builtin_add_overflow(*L, *R, &Result))
        return std::nullopt;
      return Result;
    case BinaryOp::Sub:
      if (__builtin_sub_overflow(*L, *R, &Result))
        return std::nullopt;
      return Result;
    case BinaryOp::Mul:
      if (__builtin_mul_overflow(*L, *R, &Result))
        return std::nullopt;
      return Result;
    case BinaryOp::Div:
      if (*R == 0 || (*L == INT64_MIN && *R == -1))
        return std::nullopt;
      return *L / *R;
    case BinaryOp::Rem:
      if (*R == 0 || (*L == INT64_MIN && *R == -1))
        return std::nullopt;
      return *L % *R;
    default:
      return std::nullopt;
    }
  }
  return std::nullopt;
}

namespace {}

/// Whether \p E is built only from unsuffixed literals, so that its type is
/// free to follow the context.
static LitClass literalClass(const Expr *E) {
  E = ignoreParens(E);
  if (const auto *I = dyn_cast<IntLitExpr>(E))
    return I->Suffix.empty() ? LitClass::Int : LitClass::None;
  if (const auto *F = dyn_cast<FloatLitExpr>(E))
    return F->Suffix.empty() ? LitClass::Float : LitClass::None;
  // A string literal is a `str`, or a `*u8` for C (D82).
  if (isa<StringLitExpr>(E))
    return LitClass::Str;
  // An operation on literals is a number: a string is alone.
  auto Number = [](LitClass C) {
    return C == LitClass::Str ? LitClass::None : C;
  };
  if (const auto *U = dyn_cast<UnaryExpr>(E))
    return U->Op == UnaryOp::Not ? LitClass::None
                                 : Number(literalClass(U->Sub));
  if (const auto *B = dyn_cast<BinaryExpr>(E)) {
    if (isComparison(B->Op) || isLogical(B->Op))
      return LitClass::None;
    LitClass L = Number(literalClass(B->LHS));
    return L == literalClass(B->RHS) ? L : LitClass::None;
  }
  return LitClass::None;
}

//===----------------------------------------------------------------------===//
// Declarations
//===----------------------------------------------------------------------===//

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

/// `T::Real`: the associated type `Real` of a concept that constrains the
/// type parameter `T`, or of one it requires (plan §3.9).
/// How the type before the last `::` of \p T is written.
static std::string assocBase(const TypeRepr *T) {
  return T->Inner ? assocBase(T->Inner) + "::" + T->Inner->Member.str()
                  : T->Name.str();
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

/// Whether \p T mentions an associated type of one of \p Generics.
static bool namesAssoc(const TypeRepr *T,
                       const std::vector<GenericParam> &Generics) {
  if (!T)
    return false;
  if (T->K == TypeRepr::Assoc)
    for (const GenericParam &P : Generics)
      if (P.Name == T->Name)
        return true;
  if (namesAssoc(T->Inner, Generics))
    return true;
  for (const TypeRepr *P : T->Params)
    if (namesAssoc(P, Generics))
      return true;
  for (const TypeRepr *A : T->Args)
    if (namesAssoc(A, Generics))
      return true;
  return false;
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

void Sema::declareEnums(TranslationUnit &TU) {
  for (EnumDecl *E : TU.Enums) {
    ModuleScope InModule(*this, E->Module);
    if (Ctx.lookupBuiltin(E->Name) || E->Name == "Array" || E->Name == "View") {
      Diags.error(E->Loc, "'" + E->Name + "' is a builtin type");
      continue;
    }
    auto [It, Inserted] = Enums.emplace(E->Name, E);
    if (!Inserted) {
      Diags.error(E->Loc, "redefinition of enum '" + E->Name + "'");
      if (It->second->Loc.isPrelude())
        Diags.note(E->Loc, "'" + E->Name +
                               "' is an enum of the language: 'Option<T>' "
                               "and 'Result<T, E>' are declared in every unit");
      else
        Diags.note(It->second->Loc, "previous definition is here");
      continue;
    }
    E->Ty = Ctx.make<EnumType>(E, E->hasPayload());
    if (!E->isGeneric() && !E->Where.empty())
      Diags.error(E->Where[0].Loc, "a 'where' clause needs generic parameters");
    if (E->isGeneric()) {
      declareGenerics(E->Generics, E->Unsupported);
      // The generic is its own instance for its own parameters.
      for (const GenericParam &P : E->Generics)
        E->TypeArgs.push_back(P.Ty);
      // The `Option` of the prelude (plan §3.12).
      E->IsOption = E->Loc.isPrelude() && E->Name == "Option";
    }
    if (E->Variants.empty())
      Diags.error(E->Loc, "enum '" + E->Name + "' has no variant");
    // The tag of an enum with payloads is one byte.
    bool Payloads = false;
    for (const auto &V : E->Variants)
      Payloads |= !V.PayloadReprs.empty();
    if (Payloads && E->Variants.size() > 256)
      Diags.error(E->Variants[256].Loc,
                  "an enum whose variants carry values with more than 256 "
                  "variants is not supported yet");
    std::set<llvm::StringRef> Seen;
    for (const auto &V : E->Variants)
      if (!Seen.insert(V.Name).second)
        Diags.error(V.Loc, "duplicate variant '" + V.Name + "'");
  }
}

void Sema::declareStructs(TranslationUnit &TU) {
  for (StructDecl *S : TU.Structs) {
    ModuleScope InModule(*this, S->Module);
    if (S->Loc.isPrelude() && S->Name == "str" && !S->isGeneric())
      StrDecl = S;
    if (Ctx.lookupBuiltin(S->Name) || S->Name == "Array" || S->Name == "View") {
      Diags.error(S->Loc, "'" + S->Name + "' is a builtin type");
      continue;
    }
    auto EnumIt = Enums.find(S->Name);
    if (EnumIt != Enums.end()) {
      Diags.error(S->Loc, "'" + S->Name + "' is already defined as an enum");
      if (EnumIt->second->Loc.isPrelude())
        Diags.note(S->Loc, "'" + S->Name +
                               "' is an enum of the language: 'Option<T>' "
                               "and 'Result<T, E>' are declared in every unit");
      else
        Diags.note(EnumIt->second->Loc, "previous definition is here");
      continue;
    }
    auto [It, Inserted] = Structs.emplace(S->Name, S);
    // A struct of the program masks the one of the library of that name
    // (`List`, `Unit`), which the library goes on using; `str` and
    // `String` are those of literals, and stay.
    if (!Inserted && It->second->Loc.isPrelude() && !S->Loc.isPrelude() &&
        S->Name != "str" && S->Name != "String") {
      if (!MultiModule) {
        Structs[maskedName(S->Name)] = It->second;
        MaskedPrelude.insert(S->Name);
      }
      It->second = S;
      Inserted = true;
    }
    if (!Inserted) {
      Diags.error(S->Loc, "redefinition of struct '" + S->Name + "'");
      Diags.note(It->second->Loc, "previous definition is here");
      continue;
    }
    S->Ty = Ctx.make<StructType>(S);
    if (S == StrDecl)
      StrTy = S->Ty;
    if (!S->isGeneric()) {
      if (!S->Where.empty())
        Diags.error(S->Where[0].Loc,
                    "a 'where' clause needs generic parameters");
      continue;
    }
    declareGenerics(S->Generics, S->Unsupported);
    // The generic is its own instance for its own parameters.
    for (const GenericParam &P : S->Generics)
      S->TypeArgs.push_back(P.Ty);
  }
  // A field of an associated type (`r: T::Real`) waits for the `where`
  // clause that gives the parameter its concept (declareStructWheres).
  for (StructDecl *S : TU.Structs) {
    if (!S->Where.empty() && S->isGeneric())
      for (FieldDecl *F : S->Fields)
        S->LateFields |= namesAssoc(F->TyRepr, S->Generics);
    if (!S->LateFields && S->Lay == TypeDecl::LayPending)
      resolveFields(S);
  }
  // What the variants of the enums carry.
  for (EnumDecl *E : TU.Enums) {
    if (!E->Where.empty() && E->isGeneric())
      for (EnumDecl::Variant &V : E->Variants)
        for (TypeRepr *R : V.PayloadReprs)
          E->LateFields |= namesAssoc(R, E->Generics);
    if (!E->LateFields && E->Lay == TypeDecl::LayPending)
      resolvePayloads(E);
  }
  for (EnumDecl *E : TU.Enums)
    E->PayloadsResolved = !E->LateFields;
  // The instances met on the way waited for the fields of their generic.
  for (StructDecl *S : TU.Structs)
    S->FieldsResolved = !S->LateFields;
  Ctx.completeInstances();

  // A struct or an enum cannot contain itself by value.
  enum State { Unvisited, InProgress, Done };
  std::map<const void *, State> States;
  std::vector<EnumDecl *> Broken, Stack;
  std::vector<StructDecl *> BrokenStructs, StructStack;
  auto Visit = [&](auto &&Self, StructDecl *S, EnumDecl *E) -> void {
    const void *Key = S ? static_cast<const void *>(S) : E;
    State &St = States[Key];
    if (St == Done)
      return;
    if (St == InProgress) {
      if (S)
        Diags.error(S->Loc, "struct '" + S->Name + "' contains itself");
      else
        Diags.error(E->Loc, "enum '" + E->Name + "' contains itself");
      Broken.insert(Broken.end(), Stack.begin(), Stack.end());
      BrokenStructs.insert(BrokenStructs.end(), StructStack.begin(),
                           StructStack.end());
      return;
    }
    St = InProgress;
    auto Inner = [&](Type *T) {
      while (auto *A = dyn_cast_or_null<ArrayType>(T))
        T = A->getElement();
      if (auto *ST = dyn_cast_or_null<StructType>(T))
        Self(Self, ST->getDecl(), nullptr);
      else if (auto *ET = dyn_cast_or_null<EnumType>(T))
        Self(Self, nullptr, ET->getDecl());
    };
    if (S) {
      StructStack.push_back(S);
      for (FieldDecl *F : S->Fields)
        Inner(F->Ty);
      StructStack.pop_back();
    } else {
      Stack.push_back(E);
      for (const EnumDecl::Variant &V : E->Variants)
        for (Type *P : V.Payload)
          Inner(P);
      Stack.pop_back();
    }
    States[Key] = Done;
  };
  for (StructDecl *S : TU.Structs)
    if (S->Ty)
      Visit(Visit, S, nullptr);
  for (EnumDecl *E : TU.Enums)
    if (E->Ty)
      Visit(Visit, nullptr, E);
  // What walks the types must end.
  for (EnumDecl *E : Broken)
    for (EnumDecl::Variant &V : E->Variants)
      V.Payload.assign(V.Payload.size(), Ctx.getError());
  for (StructDecl *S : BrokenStructs)
    for (FieldDecl *F : S->Fields)
      F->Ty = Ctx.getError();
}

Type *Sema::lookupNamedType(llvm::StringRef Name) const {
  if (Type *B = Ctx.lookupBuiltin(Name))
    return B;
  auto S = Structs.find(Name);
  if (S != Structs.end())
    return S->second->Ty;
  auto E = Enums.find(Name);
  if (E != Enums.end())
    return E->second->Ty;
  return nullptr;
}

/// Whether \p T, possibly behind references, is a type a program can define
/// operators for: anything but the scalars, whose operators are fixed.
static bool isUserOperand(Type *T) {
  T = stripReferences(T);
  // A type parameter has the operators its concepts require.
  return T->isAggregate() || T->isEnum() || isa<TypeParamType>(T) ||
         isa<AssocType>(T);
}

/// Whether the language itself gives \p Op to two operands of type \p T.
static bool isBuiltinBinary(BinaryOp Op, const Type *T) {
  switch (Op) {
  case BinaryOp::Add:
  case BinaryOp::Sub:
  case BinaryOp::Mul:
  case BinaryOp::Div:
  case BinaryOp::Lt:
  case BinaryOp::Le:
  case BinaryOp::Gt:
  case BinaryOp::Ge:
    return T->isNumeric();
  case BinaryOp::Rem:
  case BinaryOp::Shl:
  case BinaryOp::Shr:
  case BinaryOp::BitAnd:
  case BinaryOp::BitOr:
  case BinaryOp::BitXor:
    return T->isInteger();
  case BinaryOp::Eq:
  case BinaryOp::Ne:
    return T->isNumeric() || T->isBool() || T->isPointer() || T->isEnum();
  case BinaryOp::LogAnd:
  case BinaryOp::LogOr:
    return T->isBool();
  }
  return false;
}
static bool isBuiltinUnary(UnaryOp Op, const Type *T) {
  return Op == UnaryOp::Neg   ? (T->isSignedInteger() || T->isFloat())
         : Op == UnaryOp::Not ? T->isBool()
                              : T->isInteger();
}

/// The name of the requirement \p R with its own parameters, as it is
/// written: `fold<R>`, `make<N: isize>`.
static std::string requirementName(const FunctionDecl *R) {
  std::string S = R->Name.str();
  for (size_t I = 0; I != R->Generics.size(); ++I)
    S += (I ? ", " : "<") + R->Generics[I].Name.str() +
         (R->Generics[I].isValue()
              ? ": " + (R->Generics[I].ValueTy->K == TypeRepr::Named
                            ? R->Generics[I].ValueTy->Name.str()
                            : std::string("isize"))
              : "");
  return R->Generics.empty() ? S : S + ">";
}

/// Whether a requirement of a concept is called as `T::name(...)`: none
/// of its parameters mentions the parameter of the concept (plan §3.9).
static bool isAssociated(const FunctionDecl *Requirement) {
  return !Requirement->TakesSelf;
}

void Sema::checkOperatorDecl(FunctionDecl *F) {
  // The operands alone say what the parameters of a generic operator are
  // (D64): each one is in the type of an operand.
  if (F->isGeneric() && !F->ConceptImpl && !F->Unsupported)
    for (size_t G = F->NumImplGenerics; G != F->Generics.size(); ++G) {
      const GenericParam &P = F->Generics[G];
      if (!P.Ty)
        continue;
      TypeMap Probe;
      Probe[P.Ty] =
          P.isValue() ? static_cast<Type *>(Ctx.getConstInt(0)) : Ctx.getBool();
      if (llvm::none_of(F->Params, [&](const VarDecl *V) {
            return V->Ty && Ctx.substitute(V->Ty, Probe) != V->Ty;
          })) {
        Diags.error(P.Loc, "the parameter '" + P.Name +
                               "' of the operator is in the type of none of "
                               "its operands: nothing would tell what it is");
        F->Unsupported = true;
      }
    }
  llvm::StringRef Op = F->Name.drop_front(strlen("operator"));
  size_t N = F->Params.size();
  bool IsCompound = Op.size() >= 2 && Op.ends_with("=") && Op != "==" &&
                    Op != "!=" && Op != "<=" && Op != ">=";
  bool ArityOk = Op == "[]"                 ? N >= 2
                 : Op == "-"                ? (N == 1 || N == 2)
                 : (Op == "!" || Op == "~") ? N == 1
                                            : N == 2;
  if (!ArityOk) {
    Diags.error(F->Loc, "'" + F->Name + "' has a wrong number of parameters");
    return;
  }
  bool AnyUser = false, AnyError = false;
  for (VarDecl *P : F->Params) {
    AnyUser |= isUserOperand(P->Ty);
    AnyError |= P->Ty->isError();
  }
  if (AnyError)
    return;
  if (!AnyUser)
    Diags.error(F->Loc, "'" + F->Name +
                            "' needs a parameter of a struct, enum or array "
                            "type");
  if (IsCompound) {
    auto *R = dyn_cast<ReferenceType>(F->Params[0]->Ty);
    if (!R || !R->isMut())
      Diags.error(F->Params[0]->Loc, "the first parameter of '" + F->Name +
                                         "' must be a '&mut' reference");
  }
}

/// `fn drop(x: &mut T)` is the destructor of the struct T (plan §3.5).
void Sema::declareDestructor(FunctionDecl *F) {
  StructType *ST = nullptr;
  if (F->Params.size() == 1 && !F->ImplOf && !F->IsExternC &&
      (F->Body || F->IsImported))
    if (auto *R = dyn_cast<ReferenceType>(F->Params[0]->Ty); R && R->isMut())
      ST = dyn_cast<StructType>(R->getPointee());
  bool AnyError = false;
  for (VarDecl *P : F->Params)
    AnyError |= P->Ty->isError();
  if (!ST || !F->Ty->getResult()->isVoid()) {
    if (!AnyError)
      Diags.error(F->Loc, "'drop' is the destructor: it must be declared as "
                          "'fn drop(x: &mut T)' for a struct T");
    return;
  }
  // That of a generic struct is the one of every instance (D63):
  // `fn drop<T>(x: &mut Box<T>)`, with the parameters of the struct in
  // their order and nothing more.
  StructDecl *Of = ST->getDecl();
  if (Of->GenericOf || F->isGeneric()) {
    StructDecl *G = Of->GenericOf;
    bool Every = G && F->Generics.size() == Of->TypeArgs.size();
    for (size_t I = 0; Every && I != F->Generics.size(); ++I)
      Every = F->Generics[I].Ty && Of->TypeArgs[I] == F->Generics[I].Ty;
    if (!Every) {
      std::string Params;
      if (G)
        for (const GenericParam &P : G->Generics)
          Params += (Params.empty() ? "" : ", ") + P.Name.str();
      Diags.error(F->Loc, "a destructor for " + quote(ST) +
                              (G ? ", an instance of a generic struct,"
                                 : ", with parameters of its own,") +
                              " is not supported yet" +
                              (G ? ": the destructor of a generic struct is "
                                   "that of every instance, 'fn drop<...>(x: "
                                   "&mut " +
                                       G->Name.str() + "<" + Params + ">)'"
                                 : ""));
      return;
    }
    // Its `where` clause asks nothing that the struct does not: every
    // instance has the destructor.
    // A condition is compared with those of the struct once every
    // declaration is known (checkDestructorWheres).
    for (const WherePredicate &W : F->Where)
      if (W.Bound && W.Bound->K == TypeRepr::Function) {
        Diags.error(W.Loc, "a 'fn(...)' constraint on the destructor of a "
                           "generic struct is not supported yet");
        return;
      }
    for (size_t I = 0; I != F->Generics.size(); ++I) {
      const TypeParamType *Own = F->Generics[I].Ty, *Its = G->Generics[I].Ty;
      std::vector<ConceptDecl *> Has;
      bool Copy = Its->isCopy();
      for (const ConstraintEnv::Bound &B : Env.concepts(Its))
        conceptClosure(B.Concept, Has, Copy);
      std::string More;
      for (const ConstraintEnv::Bound &B : Env.concepts(Own))
        if (!llvm::is_contained(Has, B.Concept))
          More = B.Concept->Name.str();
      if (More.empty() && Own->isCopy() && !Copy)
        More = "Copy";
      if (!More.empty()) {
        Diags.error(F->Loc, "the destructor of '" + G->Name + "' asks '" +
                                F->Generics[I].Name + ": " + More +
                                "', which the struct does not: every "
                                "instance must have the destructor");
        Diags.note(G->Loc, "the struct is declared here");
        return;
      }
    }
    Of = G;
  }
  if (MultiModule && F->Module != Of->Module) {
    Diags.error(F->Loc, "the destructor of " + quote(ST) +
                            " belongs in the module that declares the struct");
    return;
  }
  F->IsDestructor = true;
  if (!Of->Drop)
    Of->Drop = F; // a second one is reported as a redefinition
}

/// The conditions in the `where` clause of the destructor of a generic
/// struct are conditions of the struct: every instance has the destructor
/// (plan §3.5, D63).
void Sema::checkDestructorWheres(TranslationUnit &TU) {
  for (FunctionDecl *F : TU.Functions) {
    if (!F->IsDestructor || !F->isGeneric() || F->Unsupported ||
        llvm::none_of(F->Where, [](const WherePredicate &W) { return W.Cond; }))
      continue;
    auto *G = const_cast<StructDecl *>(
        cast<StructType>(cast<ReferenceType>(F->Params[0]->Ty)->getPointee())
            ->getDecl()
            ->origin());
    ModuleScope InModule(*this, F->Module);
    preparePredicates(F);
    preparePredicates(G);
    // The parameters of the struct stand for those of the destructor.
    TypeMap Map;
    for (size_t I = 0; I != G->Generics.size(); ++I)
      Map[G->Generics[I].Ty] = F->Generics[I].Ty;
    for (const WherePredicate &W : F->Where) {
      if (!W.Cond || !W.CondFn)
        continue;
      bool Stated = false;
      for (const WherePredicate &Its : G->Where)
        Stated |=
            Its.Cond && Its.CondFn && samePredicate(Its.Cond, W.Cond, Map);
      if (Stated)
        continue;
      Diags.error(W.Loc, "the destructor of '" + G->Name +
                             "' asks a condition that the struct does not: "
                             "every instance must have the destructor");
      Diags.note(G->Loc, "the struct is declared here");
    }
  }
}

const void *Sema::genericOf(const Type *T) {
  if (const auto *S = dyn_cast<StructType>(T))
    return S->getDecl()->origin()->isGeneric() ? S->getDecl()->origin()
                                               : nullptr;
  if (const auto *E = dyn_cast<EnumType>(T))
    return E->getDecl()->origin()->isGeneric() ? E->getDecl()->origin()
                                               : nullptr;
  // `Array<T, R>`, whose functions are in the library (D101).
  static const char OfArray = 0;
  if (isa<HeapArrayType>(T))
    return &OfArray;
  return nullptr;
}

void Sema::computeMoveOnly(TranslationUnit &TU) {
  for (StructDecl *S : TU.Structs)
    S->IsMoveOnly = S->Drop != nullptr;
  // A struct is move-only as soon as one of its fields is.
  std::vector<StructDecl *> All = TU.Structs;
  All.insert(All.end(), Ctx.structInstances().begin(),
             Ctx.structInstances().end());
  // The destructor of a generic struct is that of each instance.
  for (StructDecl *S : All)
    if (S->GenericOf && S->GenericOf->Drop)
      S->IsMoveOnly = true;
  for (bool Changed = true; Changed;) {
    Changed = false;
    for (StructDecl *S : All) {
      if (S->IsMoveOnly)
        continue;
      for (FieldDecl *F : S->Fields)
        if (F->Ty && F->Ty->isMoveOnly()) {
          S->IsMoveOnly = Changed = true;
          break;
        }
    }
    // And an enum as soon as one of its variants carries such a value.
    std::vector<EnumDecl *> AllEnums = TU.Enums;
    AllEnums.insert(AllEnums.end(), Ctx.enumInstances().begin(),
                    Ctx.enumInstances().end());
    for (EnumDecl *E : AllEnums) {
      if (E->IsMoveOnly)
        continue;
      for (const EnumDecl::Variant &V : E->Variants)
        for (Type *P : V.Payload)
          if (P->isMoveOnly())
            E->IsMoveOnly = Changed = true;
    }
  }
}

void Sema::declareFunctions(TranslationUnit &TU) {
  struct ResetDeclFn {
    Sema &S;
    ~ResetDeclFn() { S.DeclFn = nullptr; }
  } Reset{*this};
  for (FunctionDecl *F : TU.Functions) {
    ModuleScope InModule(*this, F->Module);
    DeclFn = F;
    declareGenerics(F->Generics, F->Unsupported);
    enterGenerics(F->Generics);
    if (F->isGeneric()) {
      const char *What = F->IsExternC ? "an extern \"C\" function"
                         : F->Name == "main" && !F->ImplOf ? "'main'"
                                                           : nullptr;
      if (What)
        Diags.error(F->Loc, Twine(What) + " cannot be generic");
      if (!F->ExportName.empty())
        Diags.error(F->Loc, "a generic function has no symbol to name: "
                            "'export_name' does not apply");
      F->Unsupported |= What != nullptr;
    }
    if (!F->isGeneric() && !F->Where.empty())
      Diags.error(F->Where[0].Loc, "a 'where' clause needs generic parameters");
    for (WherePredicate &W : F->Where) {
      // A condition on the value parameters: checked once every function
      // is declared, for it may call one (preparePredicates).
      if (W.Cond || !F->isGeneric())
        continue;
      GenericParam *GP = nullptr;
      for (GenericParam &P : F->Generics)
        if (P.Name == W.Param)
          GP = &P;
      if (!GP || GP->isValue()) {
        Diags.error(W.Loc, "'" + W.Param + "' is not a type parameter of '" +
                               F->Name + "'");
        continue;
      }
      // `Copy` is the one concept there is before concepts are declared
      // (plan §3.5).
      if (W.Bound->K == TypeRepr::Named && W.Bound->Name == "Copy" &&
          !lookupNamedType("Copy")) {
        if (GP->Ty->isCopy())
          Diags.error(W.Loc,
                      "'" + W.Param + "' already has the 'Copy' constraint");
        GP->Ty->setCopy();
        GP->CopyLoc = W.Loc;
        continue;
      }
      if (W.Bound->K == TypeRepr::Named || W.Bound->K == TypeRepr::Instance) {
        ConceptDecl *Named = conceptNamed(W.Bound, 0, false);
        if (!Named) {
          F->Unsupported = true;
          continue;
        }
        if (Named->Unsupported) {
          F->Unsupported = true;
          continue;
        }
        bool Again = false;
        for (const ConstraintEnv::Bound &B : Env.concepts(GP->Ty))
          Again |= B.Concept == Named;
        if (Again) {
          Diags.error(W.Loc, "'" + W.Param + "' already has the '" +
                                 W.Bound->Name + "' constraint");
          continue;
        }
        bindConcept(*GP, Named, W.Loc);
        continue;
      }
      if (W.Bound->K != TypeRepr::Function) {
        Diags.error(W.Bound->Loc, "a constraint is a concept, 'Copy' or "
                                  "'fn(...)'");
        F->Unsupported = true;
        continue;
      }
      if (F->Unsupported)
        continue;
      Type *Bound = resolveType(W.Bound);
      if (Bound->isError())
        continue;
      if (Env.callable(GP->Ty)) {
        Diags.error(W.Loc, "'" + W.Param + "' already has a 'fn' constraint");
        continue;
      }
      Env.setCallable(GP->Ty, cast<FunctionType>(Bound));
      GP->ConstraintLoc = W.Loc;
    }
    if (F->ImplOf) {
      F->ImplTy = F->Unsupported ? Ctx.getError() : resolveType(F->ImplOf);
      auto *ST = dyn_cast<StructType>(F->ImplTy);
      if (F->ConceptImpl) {
        // Any type can be given what a concept requires.
      } else if (!F->ImplTy->isError() && !isa<BuiltinType>(F->ImplTy) && !ST &&
                 !isa<EnumType>(F->ImplTy) &&
                 !(isa<HeapArrayType>(F->ImplTy) && F->Loc.isPrelude())) {
        Diags.error(F->ImplOf->Loc,
                    "an impl of " + quote(F->ImplTy) + " is not supported yet");
        F->ImplTy = Ctx.getError();
      } else if (F->NumImplGenerics && !F->ImplTy->isError() &&
                 !genericOf(F->ImplTy)) {
        Diags.error(F->ImplOf->Loc,
                    "a generic impl of " + quote(F->ImplTy) +
                        ", which is not a generic struct or enum, is "
                        "not supported yet");
        F->ImplTy = Ctx.getError();
      }
      // `impl<T> Num<T>`: a value of the struct exists only where its
      // `where` clause holds, so its functions have what the clause gives.
      ST = dyn_cast<StructType>(F->ImplTy);
      auto *ImplEnum = dyn_cast<EnumType>(F->ImplTy);
      const TypeDecl *G =
          ST         ? static_cast<const TypeDecl *>(ST->getDecl()->origin())
          : ImplEnum ? ImplEnum->getDecl()->origin()
                     : nullptr;
      const std::vector<Type *> *ImplArgs = ST ? &ST->getDecl()->TypeArgs
                                            : ImplEnum
                                                ? &ImplEnum->getDecl()->TypeArgs
                                                : nullptr;
      if (G && G->isGeneric() && !G->Unsupported)
        for (const WherePredicate &W : G->Where) {
          if (W.Cond)
            continue;
          for (size_t I = 0; I != G->Generics.size(); ++I) {
            if (G->Generics[I].Name != W.Param || G->Generics[I].isValue())
              continue;
            GenericParam *Mine = nullptr;
            for (GenericParam &P : F->Generics)
              if (P.Ty && P.Ty == (*ImplArgs)[I])
                Mine = &P;
            if (!Mine)
              continue;
            if (G->Generics[I].Ty->isCopy() && !Mine->Ty->isCopy()) {
              Mine->Ty->setCopy();
              Mine->CopyLoc = W.Loc;
            }
            if (FunctionType *Sig = Env.callable(G->Generics[I].Ty);
                Sig && !Env.callable(Mine->Ty)) {
              Env.setCallable(
                  Mine->Ty,
                  cast<FunctionType>(Ctx.substitute(
                      Sig, ASTContext::makeTypeMap(G->Generics, *ImplArgs))));
              Mine->ConstraintLoc = W.Loc;
            }
            for (const ConstraintEnv::Bound &B :
                 Env.concepts(G->Generics[I].Ty)) {
              bool Has = false;
              for (const ConstraintEnv::Bound &Mb : Env.concepts(Mine->Ty))
                Has |= Mb.Concept == B.Concept;
              if (!Has)
                bindConcept(*Mine, B.Concept, W.Loc);
            }
          }
        }
    }
    std::vector<Type *> Params;
    std::set<llvm::StringRef> Seen;
    for (VarDecl *P : F->Params) {
      P->Ty = F->Unsupported ? Ctx.getError() : resolveType(P->TyRepr);
      Params.push_back(P->Ty);
      if (!Seen.insert(P->Name).second)
        Diags.error(P->Loc, "duplicate parameter '" + P->Name + "'");
      if (P->MayAlias && !P->Ty->isReference() && !isa<ViewType>(P->Ty) &&
          !P->Ty->isError())
        Diags.error(P->Loc,
                    "'may_alias' applies to a reference or view parameter");
      if (auto *RT = dyn_cast<ReferenceType>(P->Ty);
          P->Replaces && !(RT && RT->isMut()) && !P->Ty->isError())
        Diags.error(P->Loc, "'replaces' applies to a '&mut' parameter");
      // A complex number goes through a thunk (plan §6.7).
      if (F->IsExternC && !F->IsFortran && !F->Body && !F->IsVariadic &&
          complexElementOf(P->Ty))
        F->PassesComplex = true;
      else if (F->IsExternC && !F->IsFortran && P->Ty->isAggregate())
        Diags.error(P->Loc, "passing " + quote(P->Ty) +
                                " by value to C is not supported yet");
      // Fortran takes every argument by reference (plan §3.15).
      if (F->IsFortran && !P->Ty->isError()) {
        if (!P->Ty->isReference() && !P->Ty->isPointer())
          Diags.error(P->Loc, "a procedure of Fortran takes its arguments by "
                              "reference: '" +
                                  P->Name + "' is a '&" + P->Ty->str() +
                                  "', or a pointer for an array");
        else if (P->Ty == Ctx.getPointer(Ctx.getU8(), /*Mut=*/true))
          Diags.error(P->Loc, "a character argument that Fortran writes, a "
                              "'*mut u8', is not supported yet");
      }
      // A function pointer follows the Sverd convention, which is that of
      // C only as long as no aggregate is passed by value.
      if (auto *FT = dyn_cast<FunctionType>(P->Ty); FT && F->IsExternC) {
        bool Agg = FT->getResult()->isAggregate();
        for (Type *T : FT->getParams())
          Agg |= T->isAggregate();
        if (Agg)
          Diags.error(P->Loc, "passing to C a " + quote(P->Ty) +
                                  ", which takes or returns an aggregate by "
                                  "value, is not supported yet");
      }
    }
    Type *Ret = F->Unsupported ? Ctx.getError()
                : F->RetRepr   ? resolveType(F->RetRepr, /*AllowVoid=*/true)
                               : Ctx.getVoid();
    TypeScope.clear();
    if (F->IsExternC && !F->Body && !F->IsVariadic && complexElementOf(Ret))
      F->PassesComplex = true;
    else if (F->IsExternC && !F->IsFortran && Ret->isAggregate())
      Diags.error(F->Loc, "returning " + quote(Ret) +
                              " by value from C is not supported yet");
    if (F->IsFortran && F->IsVariadic)
      Diags.error(F->Loc, "a procedure of Fortran is not variadic");
    if (F->IsFortran && !Ret->isError() && !Ret->isVoid() &&
        !Ret->isNumeric() && !complexElementOf(Ret))
      Diags.error(F->Loc, "a procedure of Fortran that returns " + quote(Ret) +
                              " is not supported yet; a subroutine returns "
                              "nothing, a function an integer, a float or a "
                              "complex number");
    F->Ty = Ctx.getFunction(std::move(Params), Ret, F->IsVariadic);
    // `[[elemental]]` (D74): values in, a value out, one element at a time.
    if (F->IsElemental) {
      auto Scalar = [](Type *T) {
        return T->isError() ||
               (!T->isVoid() && !T->isMoveOnly() && !T->isReference() &&
                !isa<DescriptorType>(T) && !isa<PointerType>(T));
      };
      if (F->ImplOf && !F->ConceptImpl)
        ElementalInImpls.insert(F->Name);
      if (F->IsExternC || F->IsVariadic || (!F->Body && !F->IsImported))
        Diags.error(F->Loc, "'[[elemental]]' applies to a function of the "
                            "program, with a body");
      else if (F->Params.empty() || !Scalar(Ret) ||
               llvm::any_of(F->Params,
                            [&](const VarDecl *P) { return !Scalar(P->Ty); }))
        Diags.error(F->Loc,
                    "an '[[elemental]]' function takes values that are "
                    "copied, one at least, and returns one: no reference, "
                    "pointer, array or view");
    }

    checkFusedDecl(F);

    if (F->Name == "main" && !F->IsExternC && !F->ImplOf &&
        (!F->Params.empty() || Ret != Ctx.getBuiltin(BuiltinType::I32)))
      Diags.error(F->Loc, "'main' must be declared as 'fn main() -> i32'");
    // A function of `impl Concept<X> for X` is called through the concept
    // only: it is no candidate of a call, and its signature is that of a
    // requirement (declareConceptImpls).
    if (F->ConceptImpl)
      continue;
    if (F->IsOperator && !F->Unsupported)
      checkOperatorDecl(F);
    if (F->Name == "drop" && !F->Unsupported) {
      if (F->Loc.isPrelude() && F->Ty && !F->Params.empty() &&
          isa<TypeParamType>(F->Params[0]->Ty)) {
        StdOnly.push_back(F);
        continue;
      }
      declareDestructor(F);
    }

    const void *ImplGeneric =
        F->ImplTy && !F->ImplTy->isError() ? genericOf(F->ImplTy) : nullptr;
    std::vector<FunctionDecl *> &Set =
        F->NumImplGenerics && ImplGeneric
            ? GenericImplFunctions[{ImplGeneric, F->Name}]
        : F->ImplOf ? ImplFunctions[{F->ImplTy, F->Name}]
                    : Functions[F->Name];
    bool Repeated = false;
    for (FunctionDecl *Other : Set) {
      bool BothC = F->IsExternC && Other->IsExternC;
      // Two generics are the same when they are up to the names of their
      // parameters.
      bool Identical = !F->Unsupported && !Other->Unsupported &&
                       F->Generics.size() == Other->Generics.size();
      // A value parameter is not a type parameter.
      for (size_t I = 0; Identical && I != F->Generics.size(); ++I)
        Identical = F->Generics[I].isValue() == Other->Generics[I].isValue();
      if (Identical) {
        std::vector<Type *> Mine, Theirs;
        for (const GenericParam &P : F->Generics)
          Mine.push_back(P.Ty);
        TypeMap Map = ASTContext::makeTypeMap(Other->Generics, Mine);
        for (Type *P : Other->Ty->getParams())
          Theirs.push_back(Ctx.substitute(P, Map));
        Identical = llvm::ArrayRef<Type *>(Theirs) == F->Ty->getParams() &&
                    (!F->ImplTy || !Other->ImplTy ||
                     Ctx.substitute(Other->ImplTy, Map) == F->ImplTy);
        // Two functions with different constraints are two overloads
        // (plan §3.7); a condition is opaque, a call tells them apart or
        // is ambiguous.
        auto HasCond = [](const WherePredicate &W) {
          return W.Cond != nullptr;
        };
        if (Identical && (llvm::any_of(F->Where, HasCond) ||
                          llvm::any_of(Other->Where, HasCond)))
          Identical = false;
        if (Identical)
          Identical = constraintFacts(F, Mine) == constraintFacts(Other, Mine);
      }
      if (BothC && F->Ty == Other->Ty && !F->Body && !Other->Body &&
          !F->IsImported && !Other->IsImported) {
        Repeated = true; // the same declaration again: one candidate
        break;
      }
      // A C function may have the name of a function of the library
      // (`remove`, `truncate`): the arguments tell them apart.
      bool OfPrelude = F->Loc.isPrelude() != Other->Loc.isPrelude();
      if (Identical || ((F->IsExternC || Other->IsExternC) && !OfPrelude) ||
          (F->Name == "main" && !F->ImplOf)) {
        Diags.error(F->Loc, Identical
                                ? "redefinition of function '" + F->Name + "'"
                                : "function '" + F->Name +
                                      "' with C linkage cannot be overloaded");
        Diags.note(Other->Loc, "previous declaration is here");
        break;
      }
    }
    // One C function has one signature, whichever module declares it.
    if (F->IsExternC && !F->Body && !F->Ty->isError()) {
      auto [Prev, New] = ExternDecls.emplace(F->Name, F);
      if (!New && Prev->second->Ty != F->Ty &&
          Prev->second->Module != F->Module) {
        Diags.error(F->Loc,
                    "the C function '" + F->Name +
                        "' is declared with another signature in "
                        "the module '" +
                        (Prev->second->Module ? Prev->second->Module->Name
                                              : "prelude") +
                        "'");
        Diags.note(Prev->second->Loc, "the other declaration is here");
      }
    }
    if (F->Name == "_")
      Diags.error(F->Loc, "'_' is not a name: it stands for what a pattern "
                          "of 'match' leaves aside");
    // One C symbol has one definition.
    if (!F->ImplOf && !F->isGeneric() && (F->Body || F->IsImported) &&
        (F->IsExternC || !F->ExportName.empty())) {
      llvm::StringRef Symbol = F->ExportName.empty() ? F->Name : F->ExportName;
      auto [Prev, New] = ExportedSymbols.emplace(Symbol, F);
      if (Symbol == "main" && F->Name != "main") {
        Diags.error(F->Loc, "'main' is the symbol of the program's entry: "
                            "another function cannot be exported under it");
      } else if (!New) {
        Diags.error(F->Loc, "the C symbol '" + Symbol +
                                "' is defined twice in the program");
        Diags.note(Prev->second->Loc, "the other definition is here");
      }
    }
    if (Repeated)
      continue;
    Set.push_back(F);
    if (F->ImplOf)
      Methods[F->Name].push_back(F);
  }
}

/// The bytes a value of type \p T takes where it is declared, roughly;
/// saturates at \p Cap, 0 when it depends on a parameter.
static uint64_t roughSize(const Type *T, uint64_t Cap, unsigned Depth = 0) {
  if (!T || Depth > 64)
    return 0;
  if (const auto *A = dyn_cast<ArrayType>(T)) {
    if (!A->hasKnownSize())
      return 0;
    uint64_t E = roughSize(A->getElement(), Cap, Depth + 1);
    uint64_t N = A->getSize();
    return E && N > Cap / E ? Cap : E * N;
  }
  if (const auto *S = dyn_cast<StructType>(T)) {
    uint64_t Sum = 0;
    for (const FieldDecl *F : S->getDecl()->Fields)
      Sum = std::min(Cap, Sum + roughSize(F->Ty, Cap, Depth + 1));
    return Sum;
  }
  if (const auto *E = dyn_cast<EnumType>(T)) {
    uint64_t Max = 0;
    for (const auto &V : E->getDecl()->Variants) {
      uint64_t Sum = 0;
      for (const Type *P : V.Payload)
        Sum = std::min(Cap, Sum + roughSize(P, Cap, Depth + 1));
      Max = std::max(Max, Sum);
    }
    return std::min(Cap, Max + 8);
  }
  if (isa<DescriptorType>(T))
    return 8 * (1 + cast<DescriptorType>(T)->getRank());
  if (T->isDependent() || T->isError())
    return 0;
  return 8;
}

/// Whether a value of type \p T holds a `&mut` reference, through which a
/// call could write to what it designates.
static bool holdsMutRef(const Type *T, std::set<const Type *> &Seen) {
  if (!T || !Seen.insert(T).second)
    return false;
  if (const auto *R = dyn_cast<ReferenceType>(T))
    return R->isMut() || holdsMutRef(R->getPointee(), Seen);
  if (const auto *A = dyn_cast<ArrayType>(T))
    return holdsMutRef(A->getElement(), Seen);
  if (const auto *D = dyn_cast<DescriptorType>(T))
    return holdsMutRef(D->getElement(), Seen);
  if (const auto *S = dyn_cast<StructType>(T)) {
    for (const FieldDecl *F : S->getDecl()->Fields)
      if (holdsMutRef(F->Ty, Seen))
        return true;
    return false;
  }
  if (const auto *E = dyn_cast<EnumType>(T)) {
    for (const auto &V : E->getDecl()->Variants)
      for (const Type *P : V.Payload)
        if (holdsMutRef(P, Seen))
          return true;
  }
  return false;
}

/// Whether a variable of type \p T from outside a `parallel for` cannot be
/// used in it at all: it holds a `&mut` reference, other than a `&mut` to
/// an array, which is how the loop writes its elements.
static bool lendsWrites(const Type *T) {
  if (!T)
    return false;
  std::set<const Type *> Seen;
  if (auto *RT = dyn_cast<ReferenceType>(T);
      RT && isa<DescriptorType>(RT->getPointee()))
    return holdsMutRef(RT->getPointee(), Seen);
  return holdsMutRef(T, Seen);
}

void Sema::checkParallelWrite(const Expr *E, bool IsAssignment) {
  if (ParallelFrames.empty())
    return;
  // The elements of an array or of a view are what the loop writes.
  const VarDecl *V = nullptr;
  for (E = ignoreParens(E); !V; E = ignoreParens(E)) {
    if (auto *I = dyn_cast<IndexExpr>(E)) {
      // Through a reference too: `a[i] = x` with `a: &mut Array<f64, 1>`.
      if (I->OpTarget || !I->Base->Ty ||
          isa<DescriptorType>(stripReferences(I->Base->Ty)))
        return;
      E = I->Base;
    } else if (auto *F = dyn_cast<FieldExpr>(E)) {
      E = F->Base;
    } else if (auto *D = dyn_cast<DerefExpr>(E)) {
      E = D->Sub;
    } else if (auto *N = dyn_cast<NameExpr>(E)) {
      if (!N->Var)
        return;
      V = N->Var;
    } else {
      return;
    }
  }
  for (auto It = ParallelFrames.rbegin(); It != ParallelFrames.rend(); ++It) {
    if (It->Locals.count(V))
      return;
    if (It->Reductions.count(V))
      continue;
    // Its use was reported already.
    if (lendsWrites(V->Ty))
      return;
    Diags.error(E->Loc,
                Twine(IsAssignment ? "cannot write to '" : "cannot borrow '") +
                    V->Name + (IsAssignment ? "'" : "' as '&mut'") +
                    " in a 'parallel for': it is declared outside "
                    "the loop, whose iterations may run in any "
                    "order");
    return;
  }
}

void Sema::declareVar(VarDecl *V) {
  if (Ctx.isQueried(V->Loc))
    noteVariable(V);
  if (V->Name == "_") {
    Diags.error(V->Loc, "'_' is not a name: it stands for what a pattern of "
                        "'match' leaves aside");
    return;
  }
  if (!ParallelFrames.empty())
    ParallelFrames.back().Locals.insert(V);
  auto [It, Inserted] = Scopes.back().emplace(V->Name, V);
  if (!Inserted) {
    Diags.error(V->Loc, "redeclaration of '" + V->Name + "' in the same scope");
    Diags.note(It->second->Loc, "previous declaration is here");
  }
}

VarDecl *Sema::lookupVar(llvm::StringRef Name) const {
  for (auto It = Scopes.rbegin(), E = Scopes.rend(); It != E; ++It) {
    auto Found = It->find(Name);
    if (Found != It->end())
      return Found->second;
  }
  return nullptr;
}

static bool blockHasBreak(const Stmt *S) {
  if (isa<BreakStmt>(S))
    return true;
  if (const auto *B = dyn_cast<BlockStmt>(S)) {
    for (const Stmt *Sub : B->Stmts)
      if (blockHasBreak(Sub))
        return true;
  } else if (const auto *I = dyn_cast<IfStmt>(S)) {
    return blockHasBreak(I->Then) || (I->Else && blockHasBreak(I->Else));
  } else if (const auto *M = dyn_cast<MatchStmt>(S)) {
    for (const MatchStmt::Arm &A : M->Arms)
      if (blockHasBreak(A.Body))
        return true;
  }
  // A break inside a nested loop leaves that loop, not this one.
  return false;
}

/// Whether control can never reach the end of \p S.
static bool alwaysReturns(const Stmt *S) {
  if (isa<ReturnStmt>(S))
    return true;
  if (const auto *ES = dyn_cast<ExprStmt>(S)) {
    const auto *C = dyn_cast<CallExpr>(ignoreParens(ES->E));
    return C && C->Builtin == BuiltinFn::Panic;
  }
  if (const auto *B = dyn_cast<BlockStmt>(S)) {
    for (const Stmt *Sub : B->Stmts)
      if (alwaysReturns(Sub))
        return true;
    return false;
  }
  if (const auto *I = dyn_cast<IfStmt>(S))
    return I->Else && alwaysReturns(I->Then) && alwaysReturns(I->Else);
  if (const auto *W = dyn_cast<WhileStmt>(S)) {
    const auto *C = dyn_cast<BoolLitExpr>(ignoreParens(W->Cond));
    return C && C->Value && !blockHasBreak(W->Body);
  }
  // One arm always runs: Sema checks that the patterns cover every value.
  if (const auto *M = dyn_cast<MatchStmt>(S)) {
    for (const MatchStmt::Arm &A : M->Arms)
      if (!alwaysReturns(A.Body))
        return false;
    return !M->Arms.empty();
  }
  return false;
}

void Sema::checkFunction(FunctionDecl *F) {
  if (!F->Body || F->BodyState != FunctionDecl::Unchecked)
    return;
  ModuleScope InModule(*this, F->Module);
  if (F->Unsupported) {
    // Its signature has no types to check the body against.
    F->BodyState = FunctionDecl::Checked;
    F->BodyHasErrors = true;
    return;
  }
  F->BodyState = FunctionDecl::Checking;
  preparePredicates(F);
  auto SavedTypeScope = std::move(TypeScope);
  enterGenerics(F->Generics);
  unsigned ErrorsBefore = Diags.getNumErrors();
  bool SavedErrorType = SawErrorType;
  SawErrorType = false;
  CurFn = F;
  LoopDepth = 0;
  UnsafeDepth = 0;
  if (F->IsConst) {
    for (VarDecl *P : F->Params)
      if (!P->Ty->isError() && !isConstType(P->Ty))
        Diags.error(P->Loc, "a parameter of type " + quote(P->Ty) +
                                " is not supported in a const fn");
    Type *Ret = F->Ty->getResult();
    if (!Ret->isError() && !Ret->isVoid() && !isConstType(Ret))
      Diags.error(F->Loc, "a result of type " + quote(Ret) +
                              " is not supported in a const fn");
  }
  Scopes.emplace_back();
  for (VarDecl *P : F->Params)
    Scopes.back().emplace(P->Name, P);
  checkBlock(F->Body);
  Scopes.pop_back();
  if (!F->Ty->getResult()->isVoid() && !F->Ty->getResult()->isError() &&
      !alwaysReturns(F->Body))
    Diags.error(F->Loc, "function '" + F->Name +
                            "' does not return a value on all paths");
  CurFn = nullptr;
  TypeScope = std::move(SavedTypeScope);
  // An error in the signature was reported with the declaration.
  F->BodyHasErrors = Diags.getNumErrors() != ErrorsBefore || SawErrorType ||
                     F->Ty->getResult()->isError();
  SawErrorType |= SavedErrorType;
  for (Type *P : F->Ty->getParams())
    F->BodyHasErrors |= P->isError();
  F->BodyState = FunctionDecl::Checked;
}

void Sema::swapNames(NameSet &NS) {
  std::swap(Structs, NS.Structs);
  std::swap(Enums, NS.Enums);
  std::swap(Concepts, NS.Concepts);
  std::swap(Consts, NS.Consts);
  std::swap(Functions, NS.Functions);
}

const ModuleInfo *Sema::importedModule(llvm::StringRef Name) {
  if (TypeScope.count(Name) || lookupNamedType(Name))
    return nullptr;
  if (MultiModule && CurModule)
    for (const ModuleInfo::Import &I : CurModule->Imports)
      if (I.Name == Name)
        return I.Module;
  // The library, unless the program has something of that name (D104).
  return Name == "std" ? &StdModule : nullptr;
}

void Sema::seedStd(TranslationUnit &TU) {
  StdModule.Name = "std";
  NameSet &NS = ModuleNames[&StdModule];
  for (StructDecl *S : TU.Structs)
    if (S->Loc.isPrelude())
      NS.Structs.emplace(S->Name, S);
  for (EnumDecl *E : TU.Enums)
    if (E->Loc.isPrelude())
      NS.Enums.emplace(E->Name, E);
  for (ConceptDecl *C : TU.Concepts)
    if (C->Loc.isPrelude())
      NS.Concepts.emplace(C->Name, C);
  for (ConstDecl *C : TU.Consts)
    if (C->Loc.isPrelude())
      NS.Consts.emplace(C->Name, C);
}

void Sema::seedStdFunctions() {
  NameSet &NS = ModuleNames[&StdModule];
  auto Add =
      [&](const std::map<llvm::StringRef, std::vector<FunctionDecl *>> &Fns) {
        for (const auto &[Name, Named] : Fns)
          for (FunctionDecl *F : Named)
            // The destructors are not called: `std::drop` is the one of
            // StdOnly.
            if (F->Loc.isPrelude() && !F->SlotConcept && Name != "drop" &&
                !llvm::is_contained(NS.Functions[Name], F))
              NS.Functions[Name].push_back(F);
      };
  Add(Functions);
  for (const auto &[M, Names] : ModuleNames)
    if (M != &StdModule)
      Add(Names.Functions);
  for (FunctionDecl *F : StdOnly)
    NS.Functions[F->Name].push_back(F);
  for (auto It = NS.Functions.begin(); It != NS.Functions.end();)
    It = It->second.empty() ? NS.Functions.erase(It) : std::next(It);
}

std::vector<FunctionDecl *> Sema::exportedFunctions(const ModuleInfo *M,
                                                    llvm::StringRef Name) {
  std::vector<FunctionDecl *> Result;
  auto It = ModuleNames[M].Functions.find(Name);
  if (It != ModuleNames[M].Functions.end())
    for (FunctionDecl *F : It->second)
      if (exportedBy(M, F))
        Result.push_back(F);
  return Result;
}

const ModuleInfo *Sema::homeOf(const Type *T) {
  if (const auto *S = dyn_cast<StructType>(T))
    return S->getDecl()->origin()->Module;
  if (const auto *E = dyn_cast<EnumType>(T))
    return E->getDecl()->origin()->Module;
  return nullptr;
}

/// `Plain` of the prelude (D85): the types whose every pattern of bits is
/// a value, which the library reads from bytes. Only the prelude says
/// which they are; a program that could would read a `bool` from a file.
bool Sema::isSealed(const ConceptDecl *C) const {
  return C->Loc.isPrelude() &&
         (C->Name == "Plain" || C->Name == "Float" || C->Name == "Extremes");
}

bool Sema::mayWitness(const ModuleInfo *M, const Type *X,
                      const ConceptDecl *C) const {
  return !MultiModule || !M || M == homeOf(X) || M == C->Module;
}

Type *Sema::argumentHint(Type *P) {
  if (!P->isDependent())
    return P;
  if (auto *A = dyn_cast<ArrayType>(P); A && !A->getElement()->isDependent())
    return P;
  return nullptr;
}

void Sema::noteCSkipped(SourceLoc Loc, llvm::StringRef Name) {
  if (auto It = Unit->CSkipped.find(Name.str()); It != Unit->CSkipped.end())
    Diags.note(Loc, "an imported C header declares '" + Name + "', but " +
                        It->second + ", which is not supported yet");
}

/// Where the fields of \p S without `pub` are visible, for a diagnostic.
static std::string privateTo(const StructDecl *S) {
  const ModuleInfo *M = S->origin()->Module;
  return M ? "module '" + M->Name.str() + "'" : "the standard library";
}

/// Where the program has functions of the name, those of the library that
/// the arguments cannot be for are left out: the call is then resolved,
/// and an error said, as if the program had the name to itself. An
/// argument tells its type when it is a variable, behind `&` or not, or a
/// literal; \p Recv is the type of the receiver of `x.f(...)`.
void Sema::prunePrelude(std::vector<FunctionDecl *> &Candidates,
                        llvm::ArrayRef<Expr *> Args, Type *Recv, bool Always) {
  auto OfLibrary = [](const FunctionDecl *F) {
    return F->Loc.isPrelude() && !F->SlotConcept;
  };
  if (!llvm::all_of(Candidates, OfLibrary))
    llvm::erase_if(Candidates, [&](const FunctionDecl *F) {
      return OfLibrary(F) && F->fuses();
    });
  if (llvm::none_of(Candidates, OfLibrary))
    return;
  // Among functions of the library alone, only what names another type of
  // the library than the first argument has goes (`push` of a `Heap` for a
  // `List`): the error is then about the one function that was meant.
  bool Nominal = !Always && llvm::all_of(Candidates, OfLibrary);
  auto Peek = [&](auto &&Self, const Expr *A) -> Type * {
    A = ignoreParens(A);
    if (A->Ty)
      return A->Ty;
    if (const auto *R = dyn_cast<AddrOfExpr>(A))
      return Self(Self, R->Sub);
    if (const auto *N = dyn_cast<NameExpr>(A))
      if (VarDecl *V = lookupVar(N->Name))
        return V->Ty;
    return nullptr;
  };
  // Whether a value of type \p A may be given for a parameter \p P: the
  // same type, or the same generic, kind for kind.
  auto Fits = [&](auto &&Self, Type *P, Type *A) -> bool {
    P = stripReferences(P);
    A = stripReferences(A);
    if (P == A || isa<TypeParamType>(P) || A->isError())
      return true;
    // A parameter of the function around is no type of the library.
    if (isa<TypeParamType>(A) || isa<AssocType>(A))
      return false;
    if (P->getKind() != A->getKind())
      return false;
    const std::vector<Type *> *PArgs = nullptr, *AArgs = nullptr;
    if (const void *G = ASTContext::instanceOf(P, PArgs))
      return G == ASTContext::instanceOf(A, AArgs);
    if (isa<StructType>(P) || isa<EnumType>(P) || isa<BuiltinType>(P))
      return false;
    return true;
  };
  size_t Offset = Recv ? 1 : 0;
  // `Option::None`, `Shape::Circle(x)`: the enum of a variant, whose type
  // is not known yet.
  auto VariantOf = [&](const Expr *A) -> const EnumDecl * {
    A = ignoreParens(A);
    if (const auto *C = dyn_cast<CallExpr>(A))
      A = ignoreParens(C->Callee);
    const auto *Path = dyn_cast<PathExpr>(A);
    if (!Path || Path->QualRepr || TypeScope.count(Path->Qualifier))
      return nullptr;
    auto It = Enums.find(Path->Qualifier);
    return It != Enums.end() && It->second->findVariant(Path->Name) >= 0
               ? It->second
               : nullptr;
  };
  if (Nominal) {
    Type *First = Recv ? Recv : Args.empty() ? nullptr : Peek(Peek, Args[0]);
    First = First ? stripReferences(First) : nullptr;
    if (!First || !(isa<StructType>(First) || isa<EnumType>(First)))
      return;
    std::vector<FunctionDecl *> Kept = Candidates;
    llvm::erase_if(Kept, [&](const FunctionDecl *F) {
      if (!F->Ty || F->Params.empty())
        return false;
      Type *P = stripReferences(F->Params[0]->Ty);
      return (isa<StructType>(P) || isa<EnumType>(P)) && !Fits(Fits, P, First);
    });
    if (!Kept.empty())
      Candidates = std::move(Kept);
    return;
  }
  llvm::erase_if(Candidates, [&](const FunctionDecl *F) {
    if (!OfLibrary(F) || !F->Ty)
      return false;
    if (F->Params.size() != Args.size() + Offset)
      return true;
    if (Recv && !Fits(Fits, F->Params[0]->Ty, Recv))
      return true;
    for (size_t I = 0; I != Args.size(); ++I) {
      Type *P = F->Params[I + Offset]->Ty;
      if (LitClass C = literalClass(Args[I]); C != LitClass::None) {
        if (!isa<TypeParamType>(stripReferences(P)) && !literalFits(C, P))
          return true;
        continue;
      }
      if (Type *A = Peek(Peek, Args[I]); A && !Fits(Fits, P, A))
        return true;
      if (const EnumDecl *E = VariantOf(Args[I])) {
        Type *S = stripReferences(P);
        const auto *ET = dyn_cast<EnumType>(S);
        if (!isa<TypeParamType>(S) &&
            !(ET && (ET->getDecl() == E || ET->getDecl()->GenericOf == E)))
          return true;
      }
    }
    return false;
  });
}

llvm::StringRef Sema::maskedName(llvm::StringRef Name) {
  return Ctx.intern(("<prelude>::" + Name).str());
}

llvm::StringRef Sema::nameAt(llvm::StringRef Name, SourceLoc At) {
  return At.isPrelude() && MaskedPrelude.count(Name) ? maskedName(Name) : Name;
}

Type *Sema::literalDefault(LitClass C) {
  return C == LitClass::Int     ? Ctx.getISize()
         : C == LitClass::Float ? Ctx.getF64()
         : StrTy                ? StrTy
                                : Ctx.getPointer(Ctx.getU8(), false);
}

bool Sema::literalFits(LitClass C, Type *T) {
  if (C == LitClass::Int)
    return T->isInteger();
  if (C == LitClass::Float)
    return T->isFloat();
  return T == StrTy || T == Ctx.getPointer(Ctx.getU8(), false);
}

bool Sema::fieldHidden(const StructDecl *S, const FieldDecl *F,
                       SourceLoc At) const {
  const ModuleInfo *Home = S->origin()->Module;
  // What a struct of the prelude keeps to itself (`str`, `String`): the
  // program reads it through its functions only.
  if (S->origin()->Loc.isPrelude())
    return !F->IsPub && !At.isPrelude();
  return MultiModule && CurModule && Home && Home != CurModule && !F->IsPub;
}

void Sema::dropHidden(std::vector<FunctionDecl *> &Fns) const {
  if (!MultiModule || !CurModule)
    return;
  llvm::erase_if(Fns, [&](const FunctionDecl *F) {
    return F->Module && F->Module != CurModule && !F->IsPub && !F->SlotConcept;
  });
}

void Sema::enterModule(const ModuleInfo *M) {
  if (!MultiModule || M == CurModule)
    return;
  swapNames(ModuleNames[CurModule]);
  swapNames(ModuleNames[M]);
  CurModule = M;
}

/// Before anything is declared: each module sees the types, the concepts
/// and the constants of the prelude, and the `pub` ones of the modules it
/// imports.
void Sema::seedImportedNames(TranslationUnit &TU) {
  for (const ModuleInfo *M : TU.Modules) {
    NameSet &NS = ModuleNames[M];
    auto Sees = [&](const ModuleInfo *Owner, bool IsPub) {
      return !Owner || (Owner != M && IsPub && M->imports(Owner));
    };
    auto Clash = [&](const ModuleInfo *A, const ModuleInfo *B,
                     llvm::StringRef Name) {
      if (!A || !B || A == B)
        return;
      for (const ModuleInfo::Import &I : M->Imports)
        if (I.Module == B)
          Diags.error(I.Loc, "'" + Name + "' is exported by '" + A->Name +
                                 "' and by '" + B->Name +
                                 "', both imported here");
    };
    for (StructDecl *S : TU.Structs)
      if (Sees(S->Module, S->IsPub))
        if (auto [It, New] = NS.Structs.emplace(S->Name, S); !New) {
          // The struct of a module comes before that of the library.
          if (It->second->Loc.isPrelude() && S->Name != "str" &&
              S->Name != "String")
            It->second = S;
          else
            Clash(It->second->Module, S->Module, S->Name);
        }
    for (EnumDecl *E : TU.Enums)
      if (Sees(E->Module, E->IsPub))
        if (auto [It, New] = NS.Enums.emplace(E->Name, E); !New)
          Clash(It->second->Module, E->Module, E->Name);
    for (ConceptDecl *C : TU.Concepts)
      if (Sees(C->Module, C->IsPub))
        if (auto [It, New] = NS.Concepts.emplace(C->Name, C); !New) {
          // The concept of a module comes before that of the prelude.
          if (It->second->Loc.isPrelude())
            It->second = C;
          else
            Clash(It->second->Module, C->Module, C->Name);
        }
    for (ConstDecl *C : TU.Consts)
      if (Sees(C->Module, C->IsPub))
        if (auto [It, New] = NS.Consts.emplace(C->Name, C); !New)
          Clash(It->second->Module, C->Module, C->Name);
  }
}

/// Once the functions are declared: each module sees those of the prelude
/// and the `pub` ones of the modules it imports, as overloads of its own.
void Sema::mergeImportedFunctions(TranslationUnit &TU) {
  const ModuleInfo *Was = CurModule;
  swapNames(ModuleNames[Was]);
  for (const ModuleInfo *M : TU.Modules) {
    NameSet &NS = ModuleNames[M];
    auto Add = [&](const ModuleInfo *From) {
      for (const auto &[Name, Fns] : ModuleNames[From].Functions)
        for (FunctionDecl *F : Fns)
          if (F->Module == From && (!From || F->IsPub)) {
            // A C function that the module declares itself and that a
            // header declares too (`printf`) is one function: one symbol.
            auto &Known = NS.Functions[Name];
            if (F->IsExternC && !F->IsFortran && !F->Body &&
                llvm::any_of(Known, [&](const FunctionDecl *K) {
                  return K->IsExternC && !K->IsFortran && !K->Body &&
                         K->Ty == F->Ty;
                }))
              continue;
            Known.push_back(F);
          }
    };
    Add(nullptr);
    for (const ModuleInfo::Import &I : M->Imports)
      if (I.Module)
        Add(I.Module);
  }
  swapNames(ModuleNames[Was]);
}

bool Sema::check(TranslationUnit &TU) {
  Unit = &TU;
  MultiModule = TU.Modules.size() > 1;
  if (MultiModule)
    seedImportedNames(TU);
  seedStd(TU);
  declareConsts(TU);
  declareEnums(TU);
  declareStructs(TU);
  declareConcepts(TU);
  declareStructWheres(TU);
  declareFunctions(TU);
  if (MultiModule)
    mergeImportedFunctions(TU);
  seedStdFunctions();
  computeMoveOnly(TU);
  MoveOnlyKnown = true;
  declareConceptImpls(TU);
  completeLateFields(TU);
  checkDestructorWheres(TU);
  for (auto [Loc, Elem] : PendingElements)
    checkElementType(Loc, Elem);
  for (auto [Loc, T] : PendingTypes)
    checkTypeValid(Loc, T);
  DeclsDone = true;
  for (PendingInstance &P : PendingInstances) {
    ModuleScope InModule(*this, P.Fn   ? P.Fn->Module
                                : P.In ? P.In->Module
                                       : P.G->Module);
    DeclFn = P.Fn;
    DeclStruct = P.In;
    checkInstanceWhere(P.Loc, P.G, P.Args);
  }
  DeclFn = nullptr;
  DeclStruct = nullptr;
  PendingInstances.clear();
  for (ConstDecl *C : TU.Consts) {
    ModuleScope InModule(*this, C->Module);
    if (lookupNamedType(C->Name))
      Diags.error(C->Loc, "'" + C->Name + "' is already the name of a type");
    else if (auto It = Functions.find(C->Name); It != Functions.end()) {
      Diags.error(C->Loc, "'" + C->Name + "' is already defined as a function");
      Diags.note(It->second[0]->Loc, "previous definition is here");
    }
    constValue(C, C->Loc);
  }
  for (FunctionDecl *F : TU.Functions)
    preparePredicates(F);
  for (StructDecl *S : TU.Structs)
    if (!S->Where.empty())
      preparePredicates(S);
  for (EnumDecl *E : TU.Enums)
    if (!E->Where.empty())
      preparePredicates(E);
  for (FunctionDecl *F : TU.Functions)
    if (Ctx.Indexing ? !F->Loc.isPrelude()
                     : Ctx.CompletionName.empty() || holdsCursor(F))
      checkFunction(F);
  // For the instances of the generics: `Pair<i32>` where the definition
  // only knew that `Pair<U>` has the functions.
  Ctx.FindWitnesses = [this](const ConceptDecl *C, Type *X) {
    std::string Why;
    SourceLoc WhyLoc;
    return satisfies(X, const_cast<ConceptDecl *>(C), Why, WhyLoc);
  };
  return !Diags.hasErrors();
}

//===----------------------------------------------------------------------===//
// Compile-time evaluation (plan §3.10)
//===----------------------------------------------------------------------===//

Sema::Sema(ASTContext &Ctx, DiagnosticEngine &Diags)
    : Ctx(Ctx), Diags(Diags), ConstLower(new ConstLowering(Ctx)) {}
Sema::~Sema() { Ctx.FindWitnesses = nullptr; }

struct Sema::FreshContext {
  Sema &S;
  std::vector<std::map<llvm::StringRef, VarDecl *>> Scopes;
  std::vector<std::vector<std::map<llvm::StringRef, VarDecl *>>> Hidden;
  std::map<llvm::StringRef, TypeParamType *> TypeScope;
  FunctionDecl *CurFn;
  unsigned LoopDepth, UnsafeDepth, ConstExprDepth;
  bool ConstTypeReported, SawErrorType;
  std::vector<ParallelFrame> ParallelFrames;
  std::vector<std::pair<unsigned, const char *>> WholeLoops;

  explicit FreshContext(Sema &S)
      : S(S), Scopes(std::move(S.Scopes)), Hidden(std::move(S.Hidden)),
        TypeScope(std::move(S.TypeScope)), CurFn(S.CurFn),
        LoopDepth(S.LoopDepth), UnsafeDepth(S.UnsafeDepth),
        ConstExprDepth(S.ConstExprDepth),
        ConstTypeReported(S.ConstTypeReported), SawErrorType(S.SawErrorType),
        ParallelFrames(std::move(S.ParallelFrames)),
        WholeLoops(std::move(S.WholeLoops)) {
    S.ParallelFrames.clear();
    S.WholeLoops.clear();
    S.Scopes.clear();
    S.Hidden.clear();
    S.TypeScope.clear();
    S.CurFn = nullptr;
    S.LoopDepth = S.UnsafeDepth = S.ConstExprDepth = 0;
    S.ConstTypeReported = false;
  }
  ~FreshContext() {
    S.Scopes = std::move(Scopes);
    S.Hidden = std::move(Hidden);
    S.TypeScope = std::move(TypeScope);
    S.CurFn = CurFn;
    S.LoopDepth = LoopDepth;
    S.UnsafeDepth = UnsafeDepth;
    S.ConstExprDepth = ConstExprDepth;
    S.ConstTypeReported = ConstTypeReported;
    S.SawErrorType = SawErrorType;
    S.ParallelFrames = std::move(ParallelFrames);
    S.WholeLoops = std::move(WholeLoops);
  }
};

void Sema::declareConsts(TranslationUnit &TU) {
  for (ConstDecl *C : TU.Consts) {
    ModuleScope InModule(*this, C->Module);
    auto [It, Inserted] = Consts.emplace(C->Name, C);
    if (!Inserted) {
      Diags.error(C->Loc, "redefinition of constant '" + C->Name + "'");
      Diags.note(It->second->Loc, "previous definition is here");
      C->State = ConstDecl::Failed;
      C->Ty = Ctx.getError();
    }
  }
}

/// The types whose values exist at compile time: integers, floats, bools,
/// enums, and the arrays and structs made of them (plan §3.10).
bool Sema::isConstType(const Type *T) const {
  if (const auto *B = dyn_cast<BuiltinType>(T))
    return !B->isVoid();
  if (T->isEnum())
    return true;
  // In a generic `const fn`: what the parameter stands for is a type of
  // a constant expression, which the call checked.
  if (isa<TypeParamType>(T) || isa<AssocType>(T))
    return true;
  if (const auto *A = dyn_cast<ArrayType>(T))
    return isConstType(A->getElement());
  if (const auto *S = dyn_cast<StructType>(T)) {
    if (T->isMoveOnly())
      return false;
    for (const FieldDecl *F : S->getDecl()->Fields)
      if (!F->Ty || !isConstType(F->Ty))
        return false;
    return true;
  }
  return false;
}

void Sema::requireConstCallee(SourceLoc Loc, const FunctionDecl *Target) {
  if (!inConst() || Target->IsConst)
    return;
  // What a concept requires is a `const fn` when the concept says so, and
  // then so is the witness of every type (D65).
  if (Target->SlotConcept) {
    const FunctionDecl *R =
        Target->SlotConcept->Requirements[Target->SlotIndex];
    Diags.error(Loc, "cannot call '" + Target->Name + "' in " + constContext() +
                         ": '" + Target->SlotConcept->Name +
                         "' does not require it as a 'const fn'");
    if (R->Loc.isValid())
      Diags.note(R->Loc, "the requirement is here");
    return;
  }
  Diags.error(Loc, "cannot call '" + Target->Name + "' in " + constContext() +
                       ": it is not a 'const fn'");
  Diags.note(Target->Loc, "declared here");
}

/// Whether \p E is made of literals, names and operators only: what can be
/// evaluated before the structs and the functions are declared.
static bool isSimpleConstExpr(const Expr *E) {
  switch (E->getKind()) {
  case Expr::EK_IntLit:
  case Expr::EK_FloatLit:
  case Expr::EK_BoolLit:
  case Expr::EK_Name:
  case Expr::EK_Path:
  case Expr::EK_TypeQuery:
    return true;
  case Expr::EK_Paren:
    return isSimpleConstExpr(cast<ParenExpr>(E)->Sub);
  case Expr::EK_Unary:
    return isSimpleConstExpr(cast<UnaryExpr>(E)->Sub);
  case Expr::EK_Binary:
    return isSimpleConstExpr(cast<BinaryExpr>(E)->LHS) &&
           isSimpleConstExpr(cast<BinaryExpr>(E)->RHS);
  case Expr::EK_Ternary:
    return isSimpleConstExpr(cast<TernaryExpr>(E)->Cond) &&
           isSimpleConstExpr(cast<TernaryExpr>(E)->Then) &&
           isSimpleConstExpr(cast<TernaryExpr>(E)->Else);
  case Expr::EK_Cast:
    return isSimpleConstExpr(cast<CastExpr>(E)->Sub);
  default:
    return false;
  }
}

/// While the declarations are made, `sizeof(T)` or `is_copy<T>` in the
/// type of a field or of a parameter needs the layout of \p T: the fields
/// of its structs are resolved now, whatever the order of the file, and
/// whether each is move-only is told from its destructor and its fields.
/// False, an error being reported, when a type needs its own layout.
bool Sema::layoutKnown(Type *T, SourceLoc Loc) {
  if (auto *A = dyn_cast<ArrayType>(T))
    return layoutKnown(A->getElement(), Loc);
  TypeDecl *D = nullptr;
  if (auto *ST = dyn_cast<StructType>(T))
    D = ST->getDecl();
  else if (auto *ET = dyn_cast<EnumType>(T))
    D = ET->getDecl();
  if (!D)
    return true;
  auto *S = D->IsEnum ? nullptr : static_cast<StructDecl *>(D);
  auto *E = D->IsEnum ? static_cast<EnumDecl *>(D) : nullptr;
  TypeDecl *G = S ? static_cast<TypeDecl *>(S->GenericOf)
                  : static_cast<TypeDecl *>(E->GenericOf);
  TypeDecl *Own = G ? G : D;
  if (Own->Lay == TypeDecl::LayResolving) {
    Diags.error(Loc, Twine("the layout of ") + Own->kind() + " '" + Own->Name +
                         "' depends on itself");
    return false;
  }
  if (Own->LateFields || Own->Unsupported) {
    Diags.error(Loc, Twine("the layout of ") + Own->kind() + " '" + Own->Name +
                         "' in a declaration is not supported yet: a field "
                         "of an associated type is known later");
    return false;
  }
  if (Own->Lay == TypeDecl::LayPending) {
    FreshContext Fresh(*this);
    llvm::SaveAndRestore SavedFn(DeclFn, static_cast<FunctionDecl *>(nullptr));
    llvm::SaveAndRestore SavedIn(DeclStruct, static_cast<TypeDecl *>(nullptr));
    if (Own->IsEnum)
      resolvePayloads(static_cast<EnumDecl *>(Own));
    else
      resolveFields(static_cast<StructDecl *>(Own));
  }
  // An instance gets its fields from those of its generic.
  if (G) {
    if (S)
      S->GenericOf->FieldsResolved = true;
    else
      E->GenericOf->PayloadsResolved = true;
    Ctx.completeInstances();
  }
  bool MoveOnly = false;
  if (S) {
    for (FieldDecl *F : S->Fields) {
      if (!F->Ty || !layoutKnown(F->Ty, Loc))
        return false;
      MoveOnly |= F->Ty->isMoveOnly();
    }
    // The destructor, by how it is written when the functions are not
    // declared yet: `fn drop(x: &mut S)` in the module of the struct.
    const StructDecl *O = S->origin();
    MoveOnly |= O->Drop != nullptr;
    for (const FunctionDecl *F : Unit->Functions) {
      if (F->Name != "drop" || F->ImplOf || F->Params.size() != 1 ||
          F->Module != O->Module)
        continue;
      const TypeRepr *R = F->Params[0]->TyRepr;
      MoveOnly |= R && R->K == TypeRepr::Reference && R->Inner &&
                  (R->Inner->K == TypeRepr::Named ||
                   R->Inner->K == TypeRepr::Instance) &&
                  R->Inner->Name == O->Name;
    }
    S->IsMoveOnly |= MoveOnly;
  } else {
    for (const EnumDecl::Variant &V : E->Variants)
      for (Type *P : V.Payload) {
        if (!layoutKnown(P, Loc))
          return false;
        MoveOnly |= P->isMoveOnly();
      }
    E->IsMoveOnly |= MoveOnly;
  }
  return true;
}

/// Makes sure \p C has its type and its value; false if it cannot, an
/// error being reported, here or before. \p Use is where it is needed.
bool Sema::constValue(ConstDecl *C, SourceLoc Use) {
  switch (C->State) {
  case ConstDecl::Evaluated:
    return true;
  case ConstDecl::Failed:
    return false;
  case ConstDecl::Evaluating:
    Diags.error(Use,
                "the value of constant '" + C->Name + "' depends on itself");
    return false;
  case ConstDecl::Unevaluated:
    break;
  }
  if (!DeclsDone && !isSimpleConstExpr(C->Init)) {
    Diags.error(Use, "using constant '" + C->Name +
                         "' in the type of a field or of a parameter is not "
                         "supported yet: its value is not made of literals, "
                         "constants and operators only");
    Diags.note(C->Loc, "declared here");
    return false;
  }
  // The initializer sees the constants and the functions, not the locals
  // of the function that happens to need it first.
  if (ConstDepth >= 1000) {
    Diags.error(Use, "the constants depend on each other too deeply for the "
                     "compiler: declare '" +
                         C->Name + "' after what it uses");
    return false;
  }
  llvm::SaveAndRestore Deeper(ConstDepth, ConstDepth + 1);
  FreshContext Fresh(*this);
  ModuleScope InModule(*this, C->Module);
  C->State = ConstDecl::Evaluating;
  C->Ty = resolveType(C->TyRepr);
  if (!C->Ty->isError() && !isConstType(C->Ty)) {
    Diags.error(C->TyRepr->Loc,
                "a constant of type " + quote(C->Ty) + " is not supported");
    C->Ty = Ctx.getError();
  }
  std::optional<ConstValue> V;
  if (!C->Ty->isError())
    V = evalConst(C->Init, C->Ty);
  if (V)
    C->Value = std::move(*V);
  C->State = V ? ConstDecl::Evaluated : ConstDecl::Failed;
  return V.has_value();
}

/// The value of the constant expression \p E, of type \p Ty; nullopt if
/// it has none, an error being reported, here or before.
std::optional<ConstValue> Sema::evalConst(Expr *E, Type *Ty) {
  if (!DeclsDone && !isSimpleConstExpr(E)) {
    Diags.error(E->Loc, "in the type of a field or of a parameter, a "
                        "constant expression that is not made of literals, "
                        "constants and operators only is not supported yet");
    SawErrorType = true;
    return std::nullopt;
  }
  bool SavedErrorType = SawErrorType;
  llvm::SaveAndRestore Early(EarlyConst, !DeclsDone);
  hir::Function *F = lowerConstExpr(E, Ty);
  std::optional<ConstValue> V;
  if (F)
    V = runConst(F, E->Loc, nullptr);
  // Until a value comes out, whatever needs it is in error too.
  SawErrorType = !V || SavedErrorType;
  return V;
}

/// Checks the constant expression \p E against \p Ty and lowers it, with
/// the `const fn` it calls; null if it has errors, reported here or before.
hir::Function *Sema::lowerConstExpr(Expr *E, Type *Ty) {
  unsigned ErrorsBefore = Diags.getNumErrors();
  bool SavedReported = ConstTypeReported, SavedErrorType = SawErrorType;
  ConstTypeReported = SawErrorType = false;
  ++ConstExprDepth;
  bool Ok = expectType(E, Ty);
  --ConstExprDepth;
  Ok &= !SawErrorType && Diags.getNumErrors() == ErrorsBefore;
  ConstTypeReported = SavedReported;
  SawErrorType |= SavedErrorType;
  if (!Ok) {
    SawErrorType = true;
    return nullptr;
  }

  hir::Function *F = ConstLower->expression(E);
  // The instances of the generic functions it calls may need functions of
  // their own: what a type gives a concept.
  do {
    while (const FunctionDecl *Pending = ConstLower->nextPending()) {
      auto *FD = const_cast<FunctionDecl *>(Pending);
      if (FD->BodyState == FunctionDecl::Unchecked) {
        FreshContext Fresh(*this);
        checkFunction(FD);
      }
      if (FD->BodyState == FunctionDecl::Checking)
        ConstLower->defer(FD);
      else if (!FD->BodyHasErrors)
        ConstLower->lowerBody(FD);
    }
    unsigned Before = Diags.getNumErrors();
    bool More = ConstLower->instantiate(F, Diags);
    if (Diags.getNumErrors() != Before)
      Diags.note(E->Loc, "needed by this constant expression");
    if (!More)
      break;
  } while (true);
  if (Diags.getNumErrors() != ErrorsBefore) {
    SawErrorType = true;
    return nullptr;
  }
  return F;
}

/// The value \p F computes, \p Values being those of the value parameters
/// it mentions; nullopt if it has none, an error being reported, here or
/// before.
std::optional<ConstValue> Sema::runConst(hir::Function *F, SourceLoc Loc,
                                         const TypeMap *Values) {
  const hir::Function *Blocked = nullptr;
  std::optional<ConstValue> V = hir::evaluate(*F, Diags, Blocked, Values, &Ctx);
  if (Blocked) {
    // With errors in its body, enough is said already.
    const FunctionDecl *FD = ConstLower->declOf(Blocked);
    if (FD->BodyState == FunctionDecl::Checking) {
      Diags.error(Loc, "this constant expression calls '" + FD->Name +
                           "', whose body is still being checked: the "
                           "body depends on it");
      Diags.note(FD->Loc, "declared here");
    }
    return std::nullopt;
  }
  return V;
}

/// Checks the conditions of the `where` clause of \p F, once: each is a
/// `bool` constant expression on its value parameters (plan §3.9).
void Sema::preparePredicates(FunctionDecl *F) {
  if (F->PredicatesDone || !F->isGeneric() || F->Unsupported)
    return;
  F->PredicatesDone = true;
  FreshContext Fresh(*this);
  ModuleScope InModule(*this, F->Module);
  prepareWhere(F->Generics, F->Where);
}

void Sema::preparePredicates(ConceptImplDecl *I) {
  if (I->PredicatesDone || !I->isGeneric())
    return;
  I->PredicatesDone = true;
  FreshContext Fresh(*this);
  ModuleScope InModule(*this, I->Module);
  prepareWhere(I->Generics, I->Where);
}

void Sema::preparePredicates(TypeDecl *S) {
  if (S->PredicatesDone || !S->isGeneric() || S->Unsupported)
    return;
  S->PredicatesDone = true;
  FreshContext Fresh(*this);
  ModuleScope InModule(*this, S->Module);
  prepareWhere(S->Generics, S->Where);
}

void Sema::prepareWhere(const std::vector<GenericParam> &Generics,
                        std::vector<WherePredicate> &Where) {
  enterGenerics(Generics);
  for (WherePredicate &W : Where) {
    if (!W.Cond)
      continue;
    // What the plan has and the compiler has not yet.
    llvm::StringRef Later;
    auto Scan = [&](auto &&Self, const Expr *E) -> void {
      if (const auto *N = dyn_cast<NameExpr>(E)) {
        if (Later.empty() && TypeScope.count(N->Name) &&
            !TypeScope[N->Name]->isValueParam())
          Later = N->Name;
      } else if (isa<TypeQueryExpr>(E)) {
        W.OnTypes = true;
      } else if (const auto *P = dyn_cast<ParenExpr>(E)) {
        Self(Self, P->Sub);
      } else if (const auto *U = dyn_cast<UnaryExpr>(E)) {
        Self(Self, U->Sub);
      } else if (const auto *B = dyn_cast<BinaryExpr>(E)) {
        Self(Self, B->LHS);
        Self(Self, B->RHS);
      } else if (const auto *C = dyn_cast<CallExpr>(E)) {
        // `size::<T>() > 4`: a generic `const fn` asks of the type too.
        if (const auto *N = dyn_cast<NameExpr>(C->Callee))
          W.OnTypes |= !N->TypeArgs.empty();
        else if (const auto *P = dyn_cast<PathExpr>(C->Callee))
          W.OnTypes |= !P->TypeArgs.empty() || P->QualRepr;
        else
          Self(Self, C->Callee);
        for (const Expr *A : C->Args)
          Self(Self, A);
      }
    };
    Scan(Scan, W.Cond);
    if (!Later.empty()) {
      Diags.error(W.Loc, "the type '" + Later +
                             "' is not a value: a condition asks of a type "
                             "with 'sizeof(" +
                             Later + ")' or 'is_copy<" + Later + ">'");
      continue;
    }
    W.CondFn = lowerConstExpr(W.Cond, Ctx.getBool());
  }
  TypeScope.clear();
}

/// Whether the condition \p Theirs of a callee, its parameters standing
/// for what \p Map says, is the condition \p Ours of the generic being
/// checked: the same operators and functions on the same values.
bool Sema::samePredicate(const Expr *Theirs, const Expr *Ours,
                         const TypeMap &Map, const TypeMap *OursMap) {
  Theirs = ignoreParens(Theirs);
  Ours = ignoreParens(Ours);
  if (Theirs->Ty && Theirs->Ty->isInteger() && !isa<CallExpr>(Theirs))
    if (Type *A = symbolicValue(Theirs)) {
      Type *B = symbolicValue(Ours);
      if (B && OursMap)
        B = Ctx.substitute(B, *OursMap);
      return B && Ctx.substitute(A, Map) == B;
    }
  if (Theirs->getKind() != Ours->getKind())
    return false;
  if (const auto *B = dyn_cast<BinaryExpr>(Theirs)) {
    const auto *O = cast<BinaryExpr>(Ours);
    return B->Op == O->Op && !B->OpTarget && !O->OpTarget &&
           samePredicate(B->LHS, O->LHS, Map, OursMap) &&
           samePredicate(B->RHS, O->RHS, Map, OursMap);
  }
  if (const auto *U = dyn_cast<UnaryExpr>(Theirs)) {
    const auto *O = cast<UnaryExpr>(Ours);
    return U->Op == O->Op && !U->OpTarget && !O->OpTarget &&
           samePredicate(U->Sub, O->Sub, Map, OursMap);
  }
  if (const auto *L = dyn_cast<BoolLitExpr>(Theirs))
    return L->Value == cast<BoolLitExpr>(Ours)->Value;
  if (const auto *Q = dyn_cast<TypeQueryExpr>(Theirs)) {
    const auto *O = cast<TypeQueryExpr>(Ours);
    if (Q->Q != O->Q || !Q->Of || !O->Of)
      return false;
    return Ctx.substitute(Q->Of, Map) ==
           (OursMap ? Ctx.substitute(O->Of, *OursMap) : O->Of);
  }
  if (const auto *C = dyn_cast<CallExpr>(Theirs)) {
    const auto *O = cast<CallExpr>(Ours);
    if (!C->Target || C->Target != O->Target ||
        C->TypeArgs.size() != O->TypeArgs.size() ||
        C->Args.size() != O->Args.size())
      return false;
    // The same generic function for the same types.
    for (size_t I = 0; I != C->TypeArgs.size(); ++I)
      if (Ctx.substitute(C->TypeArgs[I], Map) !=
          (OursMap ? Ctx.substitute(O->TypeArgs[I], *OursMap) : O->TypeArgs[I]))
        return false;
    for (size_t I = 0; I != C->Args.size(); ++I)
      if (!samePredicate(C->Args[I], O->Args[I], Map, OursMap))
        return false;
    return true;
  }
  return false;
}

/// Whether the condition \p Theirs, its parameters standing for what
/// \p Map says, is one of those known here: of the `where` clause of the
/// function around, of the struct whose impl it belongs to, or of the
/// struct being declared.
bool Sema::predicateStated(const Expr *Theirs, const TypeMap &Map) {
  FunctionDecl *Fn = CurFn ? CurFn : DeclFn;
  if (Fn) {
    preparePredicates(Fn);
    for (const WherePredicate &Mine : Fn->Where)
      if (Mine.Cond && Mine.CondFn && samePredicate(Theirs, Mine.Cond, Map))
        return true;
    // A value of the struct exists only where its conditions hold: in a
    // function of its impl, and in its destructor.
    Type *Of = Fn->ImplTy;
    if (Fn->IsDestructor && !Fn->Params.empty() && Fn->Params[0]->Ty)
      if (auto *R = dyn_cast<ReferenceType>(Fn->Params[0]->Ty))
        Of = R->getPointee();
    if (auto *ST = dyn_cast_or_null<StructType>(Of)) {
      const StructDecl *Inst = ST->getDecl();
      auto *G = const_cast<StructDecl *>(Inst->origin());
      if (G->isGeneric() && !G->Where.empty()) {
        preparePredicates(G);
        TypeMap Mine;
        for (size_t I = 0; I != G->Generics.size(); ++I)
          Mine[G->Generics[I].Ty] = Inst->TypeArgs[I];
        for (const WherePredicate &W : G->Where)
          if (W.Cond && W.CondFn && samePredicate(Theirs, W.Cond, Map, &Mine))
            return true;
      }
    }
  }
  if (DeclStruct && !CurFn) {
    preparePredicates(DeclStruct);
    for (const WherePredicate &W : DeclStruct->Where)
      if (W.Cond && W.CondFn && samePredicate(Theirs, W.Cond, Map))
        return true;
  }
  return false;
}

ConceptDecl *Sema::findConcept(llvm::StringRef Name, SourceLoc From) {
  if (From.isPrelude())
    if (auto It = PreludeConcepts.find(Name); It != PreludeConcepts.end())
      return It->second;
  auto It = Concepts.find(Name);
  return It == Concepts.end() ? nullptr : It->second;
}

/// The concept a constraint or an impl names: `Numeric`, or `Mul<V>` for
/// a concept of several parameters, the first being the type constrained
/// (D67). \p First is the number of arguments written before the others
/// (`impl Mul<Mat, Vec>`: one). Null when it is none, said unless \p Quiet.
ConceptDecl *Sema::conceptNamed(const TypeRepr *R, size_t First, bool Quiet) {
  if (Ctx.isCompletion(R->Name))
    completeConcept();
  if (Ctx.isQueried(R->Loc))
    if (const ConceptDecl *C = findConcept(R->Name, R->Loc))
      noteConcept(C);
  auto Error = [&](SourceLoc Loc, const Twine &Msg) {
    if (!Quiet)
      Diags.error(Loc, Msg);
  };
  ConceptDecl *Named = findConcept(R->Name, R->Loc);
  if (!Named) {
    Error(R->Loc, "unknown concept '" + R->Name + "'");
    return nullptr;
  }
  if (Named->Unsupported || Named->Generics.empty())
    return Named;
  size_t Given = R->Args.size() < First ? 0 : R->Args.size() - First;
  size_t Asked = Named->Generics.size() - 1;
  if (Given != Asked) {
    std::string Shape = Named->Name.str() + "<";
    for (size_t I = 1; I != Named->Generics.size(); ++I)
      Shape += (I > 1 ? ", " : "") + Named->Generics[I].Name.str();
    Error(R->Loc, Asked ? "the concept '" + Named->Name + "' takes " +
                              Twine(Asked) +
                              (Asked == 1 ? " argument" : " arguments") +
                              " with the type it constrains: '" + Shape + ">'"
                        : "the concept '" + Named->Name +
                              "' takes no argument: it constrains one type");
    return nullptr;
  }
  if (!Asked)
    return Named;
  if (!Named->Declared) {
    Diags.error(R->Loc, "a concept of several parameters in the declaration "
                        "of a concept is not supported yet");
    return nullptr;
  }
  std::vector<Type *> Args;
  for (size_t I = 0; I != Asked; ++I) {
    const GenericParam &P = Named->Generics[I + 1];
    Type *A = resolveGenericArg(R->Args[First + I]);
    if (A->isError())
      return nullptr;
    if (A->isValue() && P.isValue() &&
        !checkArgKind(R->Args[First + I]->Loc, P, A, !Quiet))
      return nullptr;
    if (A->isValue() != P.isValue()) {
      Error(R->Args[First + I]->Loc,
            "'" + P.Name + "' of '" + Named->Name + "' is a " +
                (P.isValue() ? "value" : "type") + ", and this is a " +
                (A->isValue() ? "value" : "type"));
      return nullptr;
    }
    Args.push_back(A);
  }
  return Ctx.getConceptInstance(Named, std::move(Args));
}

/// Whether \p X satisfies \p C once the arguments of the concept are
/// those \p Map gives: `M: Mul<V>` asked of the types of a call.
bool Sema::satisfies(Type *X, ConceptDecl *C, const TypeMap &Map,
                     std::string &Why, SourceLoc &WhyLoc) {
  return satisfies(X, Ctx.substituteConcept(C, Map), Why, WhyLoc);
}

/// The constraints of a `where` clause that is not that of a function (of
/// a struct, of the impl of a concept): what each gives to its parameter
/// (plan §3.9). The conditions are left alone.
void Sema::bindWhere(std::vector<GenericParam> &Generics,
                     std::vector<WherePredicate> &Where, llvm::StringRef Owner,
                     const char *What, bool Quiet) {
  bool OnType =
      llvm::StringRef(What) == "a struct" || llvm::StringRef(What) == "an enum";
  auto Error = [&](SourceLoc Loc, const Twine &Msg) {
    if (!Quiet)
      Diags.error(Loc, Msg);
  };
  for (WherePredicate &W : Where) {
    if (W.Cond)
      continue;
    GenericParam *GP = nullptr;
    for (GenericParam &P : Generics)
      if (P.Name == W.Param)
        GP = &P;
    if (!GP || GP->isValue()) {
      Error(W.Loc, "'" + W.Param + "' is not a type parameter of " + Owner);
      continue;
    }
    if (W.Bound->K == TypeRepr::Named && W.Bound->Name == "Copy" &&
        !lookupNamedType("Copy")) {
      if (GP->Ty->isCopy())
        Error(W.Loc, "'" + W.Param + "' already has the 'Copy' constraint");
      GP->Ty->setCopy();
      GP->CopyLoc = W.Loc;
      continue;
    }
    if (W.Bound->K != TypeRepr::Named && W.Bound->K != TypeRepr::Instance) {
      if (W.Bound->K == TypeRepr::Function && OnType) {
        // `struct Op<F> where F: fn(f64) -> f64`: checked at each instance,
        // and how a value of the type is called in the `impl` of the type.
        Type *Bound = resolveType(W.Bound);
        if (Bound->isError())
          continue;
        if (Env.callable(GP->Ty)) {
          Error(W.Loc, "'" + W.Param + "' already has a 'fn' constraint");
          continue;
        }
        Env.setCallable(GP->Ty, cast<FunctionType>(Bound));
        GP->ConstraintLoc = W.Loc;
      } else if (W.Bound->K == TypeRepr::Function)
        Diags.error(W.Bound->Loc, Twine("a 'fn' constraint on ") + What +
                                      " is not supported yet");
      else
        Error(W.Bound->Loc, "a constraint is a concept, 'Copy' or 'fn(...)'");
      continue;
    }
    ConceptDecl *Named = conceptNamed(W.Bound, 0, Quiet);
    if (!Named)
      continue;
    if (Named->Unsupported)
      continue;
    bool Again = false;
    for (const ConstraintEnv::Bound &B : Env.concepts(GP->Ty))
      Again |= B.Concept == Named;
    if (Again) {
      Error(W.Loc, "'" + W.Param + "' already has the '" + W.Bound->Name +
                       "' constraint");
      continue;
    }
    bindConcept(*GP, Named, W.Loc);
  }
}

void Sema::declareStructWheres(TranslationUnit &TU) {
  for (StructDecl *S : TU.Structs) {
    if (!S->isGeneric() || S->Unsupported || S->Where.empty() ||
        !S->Generics[0].Ty)
      continue;
    ModuleScope InModule(*this, S->Module);
    // `where M: Mul<V>` names the other parameters.
    enterGenerics(S->Generics);
    bindWhere(S->Generics, S->Where, ("'" + S->Name + "'").str(), "a struct",
              false);
    TypeScope.clear();
  }
  for (StructDecl *S : TU.Structs)
    if (S->LateFields)
      resolveFields(S);
  for (EnumDecl *E : TU.Enums) {
    if (!E->isGeneric() || E->Unsupported || E->Where.empty() ||
        !E->Generics[0].Ty)
      continue;
    ModuleScope InModule(*this, E->Module);
    enterGenerics(E->Generics);
    bindWhere(E->Generics, E->Where, ("'" + E->Name + "'").str(), "an enum",
              false);
    TypeScope.clear();
  }
  for (EnumDecl *E : TU.Enums)
    if (E->LateFields)
      resolvePayloads(E);
}

/// The `where` clause of the generic struct \p G for the instance named at
/// \p Loc with \p Args: checked like that of a function at a call. With
/// the parameters of the declaration around for arguments, that
/// declaration must say the same.
bool Sema::checkInstanceWhere(SourceLoc Loc, TypeDecl *G,
                              const std::vector<Type *> &Args) {
  if (G->Where.empty() || G->Unsupported)
    return true;
  if (!DeclsDone) {
    PendingInstances.push_back({Loc, G, Args, DeclFn, DeclStruct});
    return true;
  }
  TypeMap Map;
  bool Known = true, TypesKnown = true;
  std::string Values, Types;
  for (size_t I = 0; I != Args.size(); ++I) {
    if (Args[I]->isError())
      return true;
    Map[G->Generics[I].Ty] = Args[I];
    if (G->Generics[I].isValue()) {
      Known &= isa<ConstIntType>(Args[I]);
      Values += (Values.empty() ? "" : ", ") + G->Generics[I].Name.str() +
                " = " + Args[I]->str();
    } else {
      TypesKnown &= !Args[I]->isDependent();
      Types += (Types.empty() ? "" : ", ") + G->Generics[I].Name.str() + " = " +
               Args[I]->str();
    }
  }
  for (size_t I = 0; I != Args.size(); ++I) {
    const GenericParam &P = G->Generics[I];
    if (P.isValue())
      continue;
    if (P.Ty->isCopy() && Args[I]->isMoveOnly()) {
      Diags.error(Loc, quote(Args[I]) + " does not satisfy '" + P.Name +
                           ": Copy', which " + G->kind() + " '" + G->Name +
                           "' requires");
      Diags.note(P.CopyLoc, "the constraint is here");
      return false;
    }
    if (FunctionType *Wanted = Env.callable(P.Ty)) {
      auto *Sig = cast<FunctionType>(Ctx.substitute(Wanted, Map));
      if (!isCallableAs(Args[I], Sig)) {
        Diags.error(Loc, quote(Args[I]) + " does not satisfy '" + P.Name +
                             ": " + Sig->str() + "', which " + G->kind() +
                             " '" + G->Name + "' requires");
        Diags.note(P.ConstraintLoc, "the constraint is here");
        if (auto *S = dyn_cast<StructType>(Args[I]))
          if (const LambdaExpr *L = S->getDecl()->ClosureOf)
            Diags.note(L->Loc, "the lambda is a " + quote(L->Fn->Ty));
        return false;
      }
    }
    for (const ConstraintEnv::Bound &B : Env.concepts(P.Ty)) {
      std::string Why;
      SourceLoc WhyLoc = Loc;
      if (satisfies(Args[I], B.Concept,
                    ASTContext::makeTypeMap(G->Generics, Args), Why, WhyLoc))
        continue;
      Diags.error(Loc, quote(Args[I]) + " does not satisfy '" + P.Name + ": " +
                           B.Concept->str() + "', which " + G->kind() + " '" +
                           G->Name + "' requires");
      Diags.note(B.Loc, "the constraint is here");
      Diags.note(WhyLoc, Why);
      return false;
    }
  }
  preparePredicates(G);
  for (const WherePredicate &W : G->Where) {
    if (!W.Cond || !W.CondFn)
      continue;
    if (W.OnTypes && Values.find(Types) == std::string::npos)
      Values += (Values.empty() ? "" : ", ") + Types;
    if (Known && (TypesKnown || !W.OnTypes)) {
      auto V = runConst(W.CondFn, Loc, &Map);
      if (V && V->Int)
        continue;
      if (V) {
        Diags.error(
            Loc, Twine("this instance of ") + G->kind() + " '" + G->Name +
                     "' does not satisfy its 'where' clause, with " + Values);
        Diags.note(W.Loc, "the condition that does not hold is here");
      } else {
        Diags.note(Loc, Twine("in the 'where' clause of this instance of ") +
                            G->kind() + " '" + G->Name + "', with " + Values);
      }
      return false;
    }
    if (predicateStated(W.Cond, Map))
      continue;
    Diags.error(Loc, Twine("nothing tells here that the 'where' clause of ") +
                         G->kind() + " '" + G->Name + "' holds, with " +
                         Values +
                         ": the same condition must be in the 'where' "
                         "clause of the declaration around");
    Diags.note(W.Loc, "the condition is here");
    return false;
  }
  return true;
}

/// The conditions of the `where` clause of \p F for the call at \p Loc,
/// whose arguments \p D gives. With numbers for the value parameters, each is
/// computed. With the parameters of the generic around, nothing is known
/// of them but its own conditions: one of them must be the same.
bool Sema::checkPredicates(SourceLoc Loc, FunctionDecl *F, const Deduction &D,
                           bool Diagnose) {
  preparePredicates(F);
  TypeMap Map = D.map();
  bool Known = true;
  std::string Values, Types;
  for (size_t I = 0; I != D.Params.size(); ++I)
    if (D.Params[I]->isValueParam()) {
      Known &= isa<ConstIntType>(D.Bound[I]);
      Values += (Values.empty() ? "" : ", ") + D.Params[I]->getName().str() +
                " = " + D.Bound[I]->str();
    }
  bool TypesKnown = true;
  for (size_t I = 0; I != D.Params.size(); ++I)
    if (!D.Params[I]->isValueParam()) {
      TypesKnown &= !D.Bound[I]->isDependent();
      Types += (Types.empty() ? "" : ", ") + D.Params[I]->getName().str() +
               " = " + D.Bound[I]->str();
    }
  for (const WherePredicate &W : F->Where) {
    if (!W.Cond || !W.CondFn)
      continue;
    if (W.OnTypes && Values.find(Types) == std::string::npos)
      Values += (Values.empty() ? "" : ", ") + Types;
    if (Known && (TypesKnown || !W.OnTypes)) {
      auto V = runConst(W.CondFn, Loc, &Map);
      if (V && V->Int)
        continue;
      if (V && Diagnose) {
        Diags.error(Loc, "this call of '" + F->Name +
                             "' does not satisfy its 'where' clause, with " +
                             Values);
        Diags.note(W.Loc, "the condition that does not hold is here");
      } else if (!V) {
        Diags.note(Loc, "in the 'where' clause of this call of '" + F->Name +
                            "', with " + Values);
      }
      return false;
    }
    if (predicateStated(W.Cond, Map))
      continue;
    if (Diagnose) {
      Diags.error(Loc, "nothing tells here that the 'where' clause of '" +
                           F->Name + "' holds, with " + Values +
                           ": the same condition must be in the 'where' "
                           "clause of the function around");
      Diags.note(W.Loc, "the condition is here");
    }
    return false;
  }
  return true;
}

/// The value of \p E, a constant expression of type `isize`: the size of
/// an array, a rank.
std::optional<int64_t> Sema::evalConstISize(Expr *E) {
  // The usual case, without the interpreter.
  if (auto *I = dyn_cast<IntLitExpr>(ignoreParens(E));
      I && I->Suffix.empty() && I->Value <= static_cast<uint64_t>(INT64_MAX)) {
    I->Ty = E->Ty = Ctx.getISize();
    return static_cast<int64_t>(I->Value);
  }
  auto V = evalConst(E, Ctx.getISize());
  if (!V)
    return std::nullopt;
  return static_cast<int64_t>(V->Int);
}

//===----------------------------------------------------------------------===//
// Statements
//===----------------------------------------------------------------------===//

void Sema::checkBlock(BlockStmt *B) {
  Scopes.emplace_back();
  for (Stmt *S : B->Stmts)
    checkStmt(S);
  Scopes.pop_back();
}

/// Collects the `try` of a statement, then checks that each can be tested
/// ahead of the statement without changing the order of evaluation.
struct Sema::TryScope {
  Sema &S;
  std::vector<TryExpr *> List;
  std::vector<TryExpr *> *Saved;
  std::vector<AddrOfExpr *> Temps;
  std::vector<AddrOfExpr *> *SavedTemps;
  std::vector<Expr *> Held;
  std::vector<Expr *> *SavedHeld;
  bool SavedSaw;
  explicit TryScope(Sema &S)
      : S(S), Saved(S.TryList), SavedTemps(S.TempList), SavedHeld(S.HeldList),
        SavedSaw(S.SawElementwise) {
    S.TryList = &List;
    S.TempList = &Temps;
    S.HeldList = &Held;
    S.SawElementwise = false;
  }
  void finish(Expr *Root) { finish(llvm::ArrayRef<Expr *>(Root)); }
  /// \p Roots are evaluated one after the other.
  void finish(llvm::ArrayRef<Expr *> Roots) {
    S.TryList = Saved;
    S.TempList = SavedTemps;
    S.HeldList = SavedHeld;
    bool Saw = S.SawElementwise;
    S.SawElementwise = SavedSaw || Saw;
    if (List.empty() && Temps.empty() && Held.empty())
      return;
    S.Spills.clear();
    S.SawElementwise = Saw;
    for (size_t I = 0; I != Roots.size(); ++I)
      if (Roots[I] && !S.tryOrder(Roots[I]) &&
          !S.spillBefore(Roots[I], Roots.drop_front(I + 1)))
        break;
    S.SawElementwise = SavedSaw || Saw;
    for (TryExpr *T : List)
      if (!T->Hoisted && T->Enum)
        S.Diags.error(T->Loc,
                      "a 'try' after an expression that is evaluated before "
                      "it is not supported yet: bind its value with 'let' "
                      "ahead of this statement");
    // A borrowed temporary (D88) that could not be put ahead in order.
    std::set<AddrOfExpr *> Said;
    for (AddrOfExpr *A : Temps)
      if (!A->Hoisted && Said.insert(A).second)
        S.Diags.error(A->Sub->Loc,
                      "borrowing a temporary value here is not supported "
                      "yet: bind it with 'let' ahead of this statement");
    std::set<Expr *> SaidHeld;
    for (Expr *E : Held)
      if (!E->Spill && SaidHeld.insert(E).second)
        S.Diags.error(E->Loc, "using a temporary array in place here is not "
                              "supported yet: bind it with 'let' ahead of this "
                              "statement");
  }
};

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

void Sema::checkStmt(Stmt *S) {
  ConstTypeReported = false;
  switch (S->getKind()) {
  case Stmt::SK_Block: {
    bool IsUnsafe = cast<BlockStmt>(S)->IsUnsafe;
    if (IsUnsafe && inConst())
      Diags.error(S->Loc, "an 'unsafe' block is not allowed in a const fn");
    else if (IsUnsafe && CurFn && CurFn->IsPure)
      Diags.error(S->Loc, "an 'unsafe' block is not allowed in a pure "
                          "function");
    UnsafeDepth += IsUnsafe;
    checkBlock(cast<BlockStmt>(S));
    UnsafeDepth -= IsUnsafe;
    return;
  }
  case Stmt::SK_Let: {
    VarDecl *V = cast<LetStmt>(S)->Var;
    TryScope Tries(*this);
    Type *Declared = V->TyRepr ? resolveType(V->TyRepr) : nullptr;
    if (!V->Init) {
      Diags.error(V->Loc, "a variable without an initializer is not "
                          "supported yet");
      V->Ty = Declared ? Declared : Ctx.getError();
    } else if (Declared) {
      ArrayValueRoot = V->Init;
      expectType(V->Init, Declared);
      V->Ty = Declared;
    } else {
      ArrayValueRoot = V->Init;
      V->Ty = check(V->Init, nullptr);
      if (V->Ty->isVoid()) {
        Diags.error(V->Init->Loc, "initializer has no value");
        V->Ty = Ctx.getError();
      }
    }
    Tries.finish(V->Init);
    declareVar(V);
    // A local lives on the stack, whose size the language does not know
    // (plan §3.6): past 1 MiB, say so where it is declared.
    if (const uint64_t Limit = 1 << 20; roughSize(V->Ty, Limit + 1) > Limit)
      Diags.warning(V->Loc, "'" + V->Name +
                                "' takes more than 1 MiB of the "
                                "stack, which may overflow; an 'Array' is "
                                "allocated on the heap");
    return;
  }
  case Stmt::SK_Expr: {
    TryScope Tries(*this);
    auto *RA = dyn_cast<AssignExpr>(ignoreParens(cast<ExprStmt>(S)->E));
    bool Reduces = RA && !ReduceVars.empty() && checkReduceUpdate(RA);
    StmtExpr = ignoreParens(cast<ExprStmt>(S)->E);
    check(cast<ExprStmt>(S)->E, nullptr);
    StmtExpr = nullptr;
    if (Reduces)
      checkReduceCall(RA);
    Tries.finish(cast<ExprStmt>(S)->E);
    return;
  }
  case Stmt::SK_Return: {
    auto *R = cast<ReturnStmt>(S);
    Type *Ret = refined(CurFn->Ty->getResult());
    if (!ParallelFrames.empty())
      Diags.error(R->Loc, "'return' is not allowed in a 'parallel for'");
    if (CurFn->fuses() && CurFn->Body && CurFn->Body->Stmts.back() != R)
      Diags.error(R->Loc, "a function with a '[[fused]]' parameter returns at "
                          "its end: another 'return' is not supported yet");
    TryScope Tries(*this);
    if (!R->Value) {
      if (!Ret->isVoid() && !Ret->isError())
        Diags.error(R->Loc, "function '" + CurFn->Name + "' must return a " +
                                quote(Ret));
    } else if (Ret->isVoid()) {
      check(R->Value, nullptr);
      Diags.error(R->Value->Loc,
                  "function '" + CurFn->Name + "' does not return a value");
    } else {
      ArrayValueRoot = R->Value;
      expectType(R->Value, Ret);
    }
    Tries.finish(R->Value);
    return;
  }
  case Stmt::SK_Break:
  case Stmt::SK_Continue:
    if (LoopDepth == 0)
      Diags.error(S->Loc, Twine("'") +
                              (isa<BreakStmt>(S) ? "break" : "continue") +
                              "' outside of a loop");
    else if (!WholeLoops.empty() && WholeLoops.back().first == LoopDepth)
      Diags.error(S->Loc,
                  Twine("'") + (isa<BreakStmt>(S) ? "break" : "continue") +
                      "' is not allowed in a '" + WholeLoops.back().second +
                      "': the loop runs every iteration to its end");
    // The elements are visited by a nest of loops, which is left whole.
    else if (isa<BreakStmt>(S) && !ElementLoops.empty() &&
             ElementLoops.back().first == LoopDepth)
      ElementLoops.back().second->BreaksOut = true;
    return;
  case Stmt::SK_If: {
    auto *I = cast<IfStmt>(S);
    {
      TryScope Tries(*this);
      expectType(I->Cond, Ctx.getBool());
      Tries.finish(I->Cond);
    }
    checkBlock(I->Then);
    if (I->Else)
      checkStmt(I->Else);
    return;
  }
  case Stmt::SK_Where: {
    auto *W = cast<WhereStmt>(S);
    // The mask has a name: nothing is allocated behind the statement.
    auto *N = dyn_cast<NameExpr>(ignoreParens(W->Mask));
    Type *MT = N ? stripReferences(check(W->Mask, nullptr)) : nullptr;
    auto *MD = MT ? dyn_cast<DescriptorType>(MT) : nullptr;
    bool Good = MD && MD->getElement()->isBool();
    if (!N) {
      Diags.error(W->Mask->Loc, "the mask of a 'where' is an array or a view "
                                "of 'bool' that has a name: give it one "
                                "first ('let m = a > 0.0;')");
    } else if (!Good && !MT->isError()) {
      Diags.error(W->Mask->Loc, "the mask of a 'where' is an array or a view "
                                "of 'bool', found " +
                                    quote(MT));
    }
    for (BlockStmt *B : {W->Then, W->Else}) {
      if (!B)
        continue;
      for (Stmt *Sub : B->Stmts) {
        auto *ES = dyn_cast<ExprStmt>(Sub);
        auto *A = ES ? dyn_cast<AssignExpr>(ES->E) : nullptr;
        if (!A) {
          Diags.error(Sub->Loc,
                      "a 'where' holds array assignments and nothing else");
          continue;
        }
        llvm::SaveAndRestore<const AssignExpr *> SA(WhereAssign,
                                                    Good ? A : nullptr);
        llvm::SaveAndRestore<const Expr *> SM(WhereMask, W->Mask);
        llvm::SaveAndRestore<bool> SN(WhereNot, B == W->Else);
        unsigned Before = Diags.getNumErrors();
        checkStmt(Sub);
        if (Good && !A->Mask && Diags.getNumErrors() == Before)
          Diags.error(A->Loc, "an assignment in a 'where' is one to the "
                              "elements of an array");
      }
    }
    return;
  }
  case Stmt::SK_While: {
    auto *W = cast<WhileStmt>(S);
    {
      // Evaluated at each turn: the lowering puts its tests in the loop.
      TryScope Tries(*this);
      expectType(W->Cond, Ctx.getBool());
      Tries.finish(W->Cond);
    }
    ++LoopDepth;
    checkBlock(W->Body);
    --LoopDepth;
    return;
  }
  case Stmt::SK_For: {
    auto *F = cast<ForStmt>(S);
    // `for x in e` where `e` is no array: a value asked for the next one
    // until it has none (D84). The type of `e` says which loop it is; `e`
    // is then checked as the value of a variable.
    if (F->AsIterator && F->Iters[0].Lo) {
      Type *T;
      {
        std::vector<TryExpr *> Scratch;
        llvm::SaveAndRestore<std::vector<TryExpr *> *> Peek(TryList, &Scratch);
        std::vector<AddrOfExpr *> ScratchTemps;
        llvm::SaveAndRestore<std::vector<AddrOfExpr *> *> PeekTemps(
            TempList, &ScratchTemps);
        std::vector<Expr *> ScratchHeld;
        llvm::SaveAndRestore<std::vector<Expr *> *> PeekHeld(HeldList,
                                                             &ScratchHeld);
        llvm::SaveAndRestore<std::vector<const Expr *>> NoSpill(Spills);
        llvm::SaveAndRestore<bool> NoMark(SawElementwise);
        FusedRead = ignoreParens(F->Iters[0].Lo);
        T = check(F->Iters[0].Lo, nullptr);
      }
      if (T->isError())
        return;
      Type *U = stripReferences(T);
      if (isa<StructType>(U) || isa<EnumType>(U) || isa<TypeParamType>(U) ||
          isa<AssocType>(U)) {
        const char *Kind = F->IsParallel  ? "a 'parallel for'"
                           : F->HasReduce ? "a 'reduce(...) for'"
                                          : nullptr;
        if (Kind) {
          Diags.error(F->Loc, Twine(Kind) +
                                  " takes ranges or the elements of an "
                                  "array, not the values of an iterator");
          return;
        }
        if (inConst()) {
          Diags.error(F->Loc, Twine("a loop over an iterator is not "
                                    "supported in ") +
                                  constContext());
          return;
        }
        F->OverIterator = true;
        // A reference to the iterator is the `&mut` that `next` takes.
        if (isa<ReferenceType>(T))
          F->IterNext->Args[0] = cast<AddrOfExpr>(F->IterNext->Args[0])->Sub;
        // The `next` of the type, called on a variable of its type before
        // the loop is checked: what is wrong with it is said of the loop.
        SourceLoc At = F->Iters[0].Lo->Loc;
        std::string Asks = "'for " + F->Iters[0].Var->Name.str() +
                           " in' over a value of type " + quote(U) +
                           " calls 'next(&mut " + U->str() +
                           ") -> Option<T>' for each value";
        auto *Probe = Ctx.make<VarDecl>(At, "<iter>", nullptr, nullptr);
        Probe->Ty = T;
        Probe->Mutable = true;
        Expr *Arg = Ctx.make<NameExpr>(At, Probe->Name);
        if (!isa<ReferenceType>(T))
          Arg = Ctx.make<AddrOfExpr>(At, /*Mut=*/true, Arg);
        auto *Call = Ctx.make<CallExpr>(At, Ctx.make<NameExpr>(At, "next"),
                                        std::vector<Expr *>{Arg});
        Scopes.emplace_back();
        declareVar(Probe);
        unsigned Before = Diags.getNumErrors();
        Type *R = check(Call, nullptr);
        Scopes.pop_back();
        auto *Opt = dyn_cast<EnumType>(R);
        if (R->isError() || Diags.getNumErrors() != Before) {
          Diags.note(At, Asks);
          return;
        }
        if (!Opt || !Opt->getDecl()->GenericOf ||
            !Opt->getDecl()->GenericOf->IsOption) {
          Diags.error(At, "the 'next' of " + quote(U) + " returns " + quote(R) +
                              ", not an 'Option'");
          Diags.note(At, Asks);
          return;
        }
        checkStmt(F->AsIterator);
        return;
      }
    }
    llvm::SaveAndRestore<std::vector<TryExpr *> *> NoTry(TryList, nullptr);
    checkFor(F, 0);
    return;
  }
  case Stmt::SK_Match:
    checkMatch(cast<MatchStmt>(S));
    return;
  }
}

/// `match` (plan §3.12): the patterns are those of the type matched on,
/// each value has an arm, and each arm can be reached.
void Sema::checkMatch(MatchStmt *M) {
  using Arm = MatchStmt::Arm;
  TryScope Tries(*this);
  Type *T = check(M->Subject, nullptr);
  Tries.finish(M->Subject);
  Type *U = T;
  if (auto *R = dyn_cast<ReferenceType>(T)) {
    M->Mode = R->isMut() ? MatchStmt::ByMutRef : MatchStmt::ByRef;
    U = R->getPointee();
  }
  auto *ET = dyn_cast<EnumType>(U);
  if (!ET && !U->isInteger() && !U->isBool() && !U->isError()) {
    Diags.error(M->Subject->Loc, "cannot match on a value of type " + quote(T) +
                                     ": 'match' takes an enum, an integer or "
                                     "a bool");
    U = Ctx.getError();
  }
  M->MatchedTy = U;
  if (auto *N = dyn_cast<NameExpr>(ignoreParens(M->Subject)))
    M->OnParam = N->ValueParam;
  M->SubjectIsPlace = classifyPlace(M->Subject) != PlaceKind::NotPlace;
  EnumDecl *D = ET ? ET->getDecl() : nullptr;
  // An instance is spelled by the name of its generic: `Option::Some(x)`.
  llvm::StringRef EName = D ? D->origin()->Name : llvm::StringRef();

  const Arm *CatchAll = nullptr;
  std::map<uint64_t, const Arm *> Seen; // variant, integer or bool
  bool Wrong = false;                   // one of the patterns
  for (Arm &A : M->Arms) {
    std::vector<VarDecl *> Vars;
    bool Ok = !U->isError();
    if (CatchAll && Ok) {
      Diags.error(A.Loc, "this arm is never reached: the '_' arm takes every "
                         "value");
      Diags.note(CatchAll->Loc, "'_' is here");
      Ok = false;
    }
    std::optional<uint64_t> Key;
    std::string Spelling;
    if (Ctx.isQueried(A.Loc) && !A.Qualifier.empty())
      noteTypeName(A.Qualifier, A.Loc);
    if (Ctx.isQueried(A.NameLoc) && D)
      for (const EnumDecl::Variant &V : D->Variants)
        if (V.Name == A.Name)
          noteVariant(D, V);
    if (Ctx.isCompletion(A.Name) || Ctx.isCompletion(A.Qualifier)) {
      if (D)
        offerVariants(D, /*Qualified=*/!Ctx.isCompletion(A.Name));
      Ok = false;
    }
    switch (A.K) {
    case Arm::Wildcard:
      if (!CatchAll)
        CatchAll = &A;
      break;
    case Arm::Literal:
      if (!Ok) {
        check(A.Lit, nullptr);
      } else if (D) {
        check(A.Lit, nullptr);
        Diags.error(A.Loc, "expected a variant of '" + EName +
                               "' as the pattern: '" + EName +
                               "::" + D->Variants[0].Name + "'");
      } else if (expectType(A.Lit, U)) {
        if (auto *BL = dyn_cast<BoolLitExpr>(A.Lit)) {
          Key = BL->Value;
          Spelling = BL->Value ? "true" : "false";
        } else if (auto V = evalConstInt(A.Lit)) {
          Key = static_cast<uint64_t>(*V);
          Spelling = std::to_string(*V);
        } else if (auto *IL = dyn_cast<IntLitExpr>(ignoreParens(A.Lit))) {
          // Past the largest `i64`.
          Key = IL->Value;
          Spelling = std::to_string(IL->Value);
        } else if (auto *Neg = dyn_cast<UnaryExpr>(ignoreParens(A.Lit));
                   Neg && Neg->Op == UnaryOp::Neg &&
                   isa<IntLitExpr>(ignoreParens(Neg->Sub))) {
          // The smallest `i64`.
          uint64_t Abs = cast<IntLitExpr>(ignoreParens(Neg->Sub))->Value;
          Key = 0 - Abs;
          Spelling = "-" + std::to_string(Abs);
        }
      }
      break;
    case Arm::Variant: {
      if (!Ok)
        break;
      if (!D) {
        Diags.error(A.Loc, "a value of type " + quote(U) +
                               " is matched with literals and '_', not with "
                               "a variant");
        break;
      }
      if (A.Qualifier != EName) {
        Diags.error(A.Loc, "expected a variant of '" + EName + "', found '" +
                               A.Qualifier + "::" + A.Name + "'");
        break;
      }
      int Index = D->findVariant(A.Name);
      if (Index < 0) {
        Diags.error(A.NameLoc,
                    "no variant '" + A.Name + "' in enum '" + EName + "'");
        break;
      }
      A.Index = Index;
      Key = Index;
      Spelling = (EName + "::" + A.Name).str();
      const EnumDecl::Variant &V = D->Variants[Index];
      size_t N = V.Payload.size();
      if (A.Bindings.size() != N || (N == 0 && A.HasParens)) {
        if (N == 0)
          Diags.error(A.NameLoc, "variant '" + A.Name + "' of '" + EName +
                                     "' carries no value: write '" + EName +
                                     "::" + A.Name + "'");
        else
          Diags.error(A.NameLoc,
                      "variant '" + A.Name + "' of '" + EName + "' carries " +
                          Twine(N) + (N == 1 ? " value" : " values") +
                          ": the pattern names " +
                          (N == 1 ? "it" : "each of them") + ", or puts '_'");
        Diags.note(V.Loc, "declared here");
        Key.reset();
        break;
      }
      std::set<llvm::StringRef> Names;
      for (size_t I = 0; I != N; ++I) {
        MatchStmt::Binding &B = A.Bindings[I];
        if (B.Name == "_")
          continue;
        if (!Names.insert(B.Name).second) {
          Diags.error(B.Loc, "'" + B.Name +
                                 "' names two values of the "
                                 "pattern");
          continue;
        }
        Type *P = V.Payload[I];
        // A name is the value, or refers to it in the subject; a reference
        // the variant carries is taken as it is.
        Type *Ty =
            M->Mode == MatchStmt::ByValue || P->isReference() || P->isError()
                ? P
                : Ctx.getReference(P, M->Mode == MatchStmt::ByMutRef);
        M->Consumes |= M->Mode == MatchStmt::ByValue && P->isMoveOnly();
        B.Var = Ctx.make<VarDecl>(B.Loc, B.Name, nullptr, nullptr);
        B.Var->Ty = Ty;
        B.Var->Mutable = false;
        Vars.push_back(B.Var);
      }
      break;
    }
    }
    // The names of a wrong pattern: the body is not wrong for them.
    if (A.K == Arm::Variant && !Key) {
      Wrong = true;
      for (MatchStmt::Binding &B : A.Bindings)
        if (B.Name != "_" && !B.Var) {
          B.Var = Ctx.make<VarDecl>(B.Loc, B.Name, nullptr, nullptr);
          B.Var->Ty = Ctx.getError();
          Vars.push_back(B.Var);
        }
    }
    if (Key && Ok) {
      auto [It, Inserted] = Seen.emplace(*Key, &A);
      if (!Inserted) {
        Diags.error(A.Loc, "'" + Spelling + "' is matched twice");
        Diags.note(It->second->Loc, "the first arm is here");
      }
    }
    // In the arm of a literal, a value parameter is that number: a view
    // of that rank is indexed there.
    TypeMap Outer = Refined;
    if (M->OnParam && A.K == Arm::Literal && Key && Ok) {
      for (auto &[P, V] : Refined)
        V = Ctx.substitute(
            V,
            TypeMap{{M->OnParam, Ctx.getConstInt(static_cast<int64_t>(*Key))}});
      Refined[M->OnParam] = Ctx.getConstInt(static_cast<int64_t>(*Key));
      A.Refines = true;
      A.Number = static_cast<int64_t>(*Key);
    }
    Scopes.emplace_back();
    for (VarDecl *V : Vars)
      declareVar(V);
    checkBlock(A.Body);
    Scopes.pop_back();
    Refined = std::move(Outer);
  }
  if (U->isError() || CatchAll || Wrong)
    return;
  // Each value has an arm (plan §3.12).
  if (D) {
    std::string Missing;
    unsigned Count = 0;
    for (size_t I = 0; I != D->Variants.size(); ++I)
      if (!Seen.count(I)) {
        Missing += (Count++ ? ", '" : "'") + EName.str() +
                   "::" + D->Variants[I].Name.str() + "'";
      }
    if (Count)
      Diags.error(M->Loc, "this match has no arm for " + Missing + ": add " +
                              (Count == 1 ? "it" : "them") + ", or a '_' arm");
  } else if (U->isBool()) {
    if (!Seen.count(0) || !Seen.count(1))
      Diags.error(M->Loc, Twine("this match has no arm for '") +
                              (!Seen.count(1) ? "true" : "false") +
                              "': add it, or a '_' arm");
  } else {
    Diags.error(M->Loc, "a match on a value of type " + quote(U) +
                            " needs a '_' arm: the literals cannot cover "
                            "every value");
  }
}

/// Checks iterator \p IterIndex and what it encloses. Each iterator opens a
/// scope, so an inner bound may use an outer loop variable.
/// How a variable of `reduce(op: v)` is updated in the loop.
static std::string reduceForm(ReduceOp Op, llvm::StringRef V) {
  switch (Op) {
  case ReduceOp::Add:
    return (V + " += ...' or '" + V + " -= ...").str();
  case ReduceOp::Min:
  case ReduceOp::Max:
    return (V + " = " + getSpelling(Op) + "(" + V + ", ...)").str();
  case ReduceOp::LogAnd:
  case ReduceOp::LogOr:
    return (V + " = " + V + " " + getSpelling(Op) + " ...").str();
  default:
    return (V + " " + getSpelling(Op) + "= ...").str();
  }
}

/// Whether \p A updates a variable of a `reduce` around, in the one form
/// its operation allows (plan §3.13); notes then the uses of the name that
/// are part of the update. An error when the form is another one.
bool Sema::checkReduceUpdate(AssignExpr *A) {
  auto *N = dyn_cast<NameExpr>(ignoreParens(A->LHS));
  VarDecl *V = N ? lookupVar(N->Name) : nullptr;
  auto It = V ? ReduceVars.find(V) : ReduceVars.end();
  if (It == ReduceVars.end())
    return false;
  ReduceOp Op = It->second;
  auto IsV = [&](Expr *E) {
    auto *EN = dyn_cast<NameExpr>(ignoreParens(E));
    return EN && lookupVar(EN->Name) == V;
  };
  const Expr *Second = nullptr;
  bool Ok = false;
  switch (Op) {
  case ReduceOp::Add:
    Ok = A->HasOp && (A->Op == BinaryOp::Add || A->Op == BinaryOp::Sub);
    break;
  case ReduceOp::Mul:
    Ok = A->HasOp && A->Op == BinaryOp::Mul;
    break;
  case ReduceOp::And:
    Ok = A->HasOp && A->Op == BinaryOp::BitAnd;
    break;
  case ReduceOp::Or:
    Ok = A->HasOp && A->Op == BinaryOp::BitOr;
    break;
  case ReduceOp::Xor:
    Ok = A->HasOp && A->Op == BinaryOp::BitXor;
    break;
  case ReduceOp::Min:
  case ReduceOp::Max: {
    auto *C = dyn_cast<CallExpr>(ignoreParens(A->RHS));
    auto *Callee = C ? dyn_cast<NameExpr>(C->Callee) : nullptr;
    if (!A->HasOp && Callee && Callee->Name == getSpelling(Op) &&
        C->Args.size() == 2 && IsV(C->Args[0]) != IsV(C->Args[1])) {
      Ok = true;
      Second = ignoreParens(C->Args[IsV(C->Args[0]) ? 0 : 1]);
    }
    break;
  }
  case ReduceOp::LogAnd:
  case ReduceOp::LogOr: {
    auto *B = dyn_cast<BinaryExpr>(ignoreParens(A->RHS));
    if (!A->HasOp && B && IsV(B->LHS) &&
        B->Op ==
            (Op == ReduceOp::LogAnd ? BinaryOp::LogAnd : BinaryOp::LogOr)) {
      Ok = true;
      Second = ignoreParens(B->LHS);
    }
    break;
  }
  }
  if (!Ok) {
    Diags.error(A->Loc, "in a loop that reduces it with '" +
                            Twine(getSpelling(Op)) + "', '" + V->Name +
                            "' is only updated as '" + reduceForm(Op, V->Name) +
                            "'");
    // The uses are reported once.
    ReduceVars.erase(It);
    return false;
  }
  ReduceUses.insert(ignoreParens(A->LHS));
  if (Second)
    ReduceUses.insert(Second);
  A->Reduce = true;
  return true;
}

/// `m = min(m, x)` reduces only with the `min` of the language.
void Sema::checkReduceCall(AssignExpr *A) {
  auto *C = dyn_cast<CallExpr>(ignoreParens(A->RHS));
  if (!C || A->HasOp || A->RHS->Ty->isError())
    return;
  if (C->Builtin != BuiltinFn::Math ||
      (C->Math != MathFn::Min && C->Math != MathFn::Max)) {
    Diags.error(C->Loc, "the update of a reduction variable calls the "
                        "'min' or the 'max' of the language");
    A->Reduce = false;
  }
}

void Sema::checkFor(ForStmt *F, size_t IterIndex) {
  if (IterIndex == F->Iters.size()) {
    // The ranges are evaluated before the loop: they read the variables
    // of the reduction as any other.
    auto Saved = ReduceVars;
    if (F->HasReduce) {
      for (ForStmt::Reduction &R : F->Reductions) {
        VarDecl *V = lookupVar(R.Name);
        if (Ctx.isCompletion(R.Name))
          offerVariables();
        if (!V) {
          Diags.error(R.Loc, "use of undeclared identifier '" + R.Name + "'");
          continue;
        }
        R.Var = V;
        if (Ctx.isQueried(R.Loc))
          noteVariable(V);
        Type *T = V->Ty;
        if (T->isError())
          continue;
        bool Fits = true;
        switch (R.Op) {
        case ReduceOp::Add:
        case ReduceOp::Mul:
          // Any type that has the operator; reassociated when it is the
          // one of the language.
          Fits = !T->isReference() && !T->isBool();
          break;
        case ReduceOp::Min:
        case ReduceOp::Max:
          Fits = T->isNumeric() || isNumberParam(T);
          break;
        case ReduceOp::And:
        case ReduceOp::Or:
        case ReduceOp::Xor:
          Fits = T->isInteger();
          break;
        case ReduceOp::LogAnd:
        case ReduceOp::LogOr:
          Fits = T->isBool();
          break;
        }
        if (!Fits)
          Diags.error(R.Loc, "'" + R.Name + "' is a " + quote(T) +
                                 ": it cannot be reduced with '" +
                                 getSpelling(R.Op) + "'");
        else if (!V->Mutable)
          Diags.error(R.Loc, "the reduction variable '" + R.Name +
                                 "' is not declared 'mut'");
        else if (ReduceVars.count(V) && !Saved.count(V))
          Diags.error(R.Loc, "'" + R.Name +
                                 "' is named twice in the reductions of "
                                 "this loop");
        else if (ReduceVars.count(V))
          Diags.error(R.Loc, "'" + R.Name +
                                 "' is already the reduction variable of a "
                                 "loop around this one");
        else
          ReduceVars[V] = R.Op;
        // By an operator of the program: each thread can have a part of
        // its own when the type has a neutral value, its `zero()` for `+`
        // and its `one()` for `*`, as `sum` and `product` start from.
        bool Arith = R.Op == ReduceOp::Add || R.Op == ReduceOp::Mul;
        if (Fits && F->IsParallel && Arith && !T->isNumeric() &&
            !T->isMoveOnly() && !isa<DescriptorType>(T)) {
          llvm::StringRef Name = R.Op == ReduceOp::Add ? "zero" : "one";
          auto *AT = dyn_cast<AssocType>(T);
          std::vector<FunctionDecl *> Neutrals =
              isa<TypeParamType>(T) || AT
                  ? slotsNamed(Name,
                               AT ? AT->getRoot() : cast<TypeParamType>(T),
                               true, T)
                  : associatedFor(T, Name, R.Loc);
          llvm::erase_if(Neutrals, [&](const FunctionDecl *Z) {
            return !Z->Params.empty() || Z->Ty->getResult() != T;
          });
          auto *Whole = Ctx.make<NameExpr>(R.Loc, "whole");
          auto *Part = Ctx.make<NameExpr>(R.Loc, "part");
          Whole->Ty = Part->Ty = T;
          FunctionDecl *Op = nullptr;
          std::vector<Type *> OpArgs;
          if (Neutrals.size() == 1 &&
              checkOperator(R.Loc, R.Op == ReduceOp::Add ? "+" : "*",
                            {Whole, Part}, Op, OpArgs,
                            /*Diagnose=*/false) == T &&
              Op) {
            R.Neutral = Neutrals[0];
            R.Combine = Op;
            R.CombineTypeArgs = std::move(OpArgs);
          }
        }
      }
    }
    ++LoopDepth;
    if (F->IsParallel) {
      ParallelFrame Frame;
      Frame.Depth = LoopDepth;
      for (const ForStmt::Reduction &R : F->Reductions)
        if (R.Var)
          Frame.Reductions.insert(R.Var);
      ParallelFrames.push_back(std::move(Frame));
    }
    if (F->IsParallel || F->HasReduce)
      WholeLoops.push_back(
          {LoopDepth, F->IsParallel ? "parallel for" : "reduce(...) for"});
    bool OverElements = !F->Iters.empty() && F->Iters[0].Elements;
    if (OverElements)
      ElementLoops.push_back({LoopDepth, F});
    checkBlock(F->Body);
    if (OverElements)
      ElementLoops.pop_back();
    if (F->IsParallel || F->HasReduce)
      WholeLoops.pop_back();
    if (F->IsParallel)
      ParallelFrames.pop_back();
    --LoopDepth;
    ReduceVars = std::move(Saved);
    return;
  }
  ForStmt::Iter &It = F->Iters[IterIndex];
  // The first range is evaluated once, ahead of the loop: so are its
  // `try`. An inner one is evaluated at each turn of the loops around.
  std::optional<TryScope> Tries;
  if (IterIndex == 0)
    Tries.emplace(*this);
  if (It.Elements) {
    // The variable is a copy of each element: nothing is written through
    // it.
    FusedRead = ignoreParens(It.Lo);
    Type *T = check(It.Lo, nullptr);
    auto *D = dyn_cast<DescriptorType>(stripReferences(T));
    Type *Elem = D ? D->getElement() : Ctx.getError();
    if (!D && !T->isError())
      Diags.error(It.Lo->Loc, "'for " + It.Var->Name +
                                  " in' is followed by a range, 'a..b', or "
                                  "by an 'Array' or a 'View' whose elements "
                                  "it visits; found " +
                                  quote(T));
    else if (D && inConst())
      Diags.error(F->Loc, Twine("a loop over the elements of an array is "
                                "not supported in ") +
                              constContext());
    else if (D && isa<HeapArrayType>(T) &&
             classifyPlace(It.Lo) == PlaceKind::NotPlace) {
      Diags.error(It.Lo->Loc, "cannot visit the elements of a temporary "
                              "array: give it a name first");
      Elem = Ctx.getError();
    }
    // Each element is copied into the variable.
    if (!Elem->isError() && Elem->isMoveOnly()) {
      Diags.error(It.Lo->Loc, "'for " + It.Var->Name +
                                  " in' copies each element, and a value of "
                                  "type " +
                                  quote(Elem) +
                                  " is moved: the type needs 'Copy'");
      Elem = Ctx.getError();
    }
    It.Var->Ty = Elem;
    It.Var->Mutable = false;
    if (Tries)
      Tries->finish(It.Lo);
    Scopes.emplace_back();
    declareVar(It.Var);
    checkFor(F, IterIndex + 1);
    Scopes.pop_back();
    return;
  }
  expectType(It.Lo, Ctx.getISize());
  expectType(It.Hi, Ctx.getISize());
  if (It.Step) {
    expectType(It.Step, Ctx.getISize());
    if (evalConstInt(It.Step) == std::optional<int64_t>(0))
      Diags.error(It.Step->Loc, "loop step cannot be zero");
  }
  if (Tries)
    Tries->finish({It.Lo, It.Hi, It.Step});
  It.Var->Ty = Ctx.getISize();
  It.Var->Mutable = false;
  It.Var->IsLoopVar = true;
  for (size_t J = 0; J != IterIndex; ++J)
    if (F->Iters[J].Var->Name == It.Var->Name) {
      Diags.error(It.Var->Loc, "two indices of the same loop are named '" +
                                   It.Var->Name + "'");
      break;
    }
  Scopes.emplace_back();
  declareVar(It.Var);
  checkFor(F, IterIndex + 1);
  Scopes.pop_back();
}

//===----------------------------------------------------------------------===//
// Expressions
//===----------------------------------------------------------------------===//

bool Sema::isCoercible(Type *From, Type *To) const {
  if (From == To || From->isError() || To->isError())
    return true;
  // The only implicit conversions drop mutability of a target (plan §3.2).
  if (auto *FR = dyn_cast<ReferenceType>(From))
    if (auto *TR = dyn_cast<ReferenceType>(To))
      return FR->getPointee() == TR->getPointee() && FR->isMut() &&
             !TR->isMut();
  if (auto *FP = dyn_cast<PointerType>(From))
    if (auto *TP = dyn_cast<PointerType>(To))
      return FP->getPointee() == TP->getPointee() && FP->isMut() &&
             !TP->isMut();
  // A lambda without captures is as good as a function (plan §3.8).
  if (auto *FS = dyn_cast<StructType>(From))
    if (const LambdaExpr *L = FS->getDecl()->ClosureOf)
      return L->Captures.empty() && L->Fn->Ty == To;
  if (auto *FV = dyn_cast<ViewType>(From))
    if (auto *TV = dyn_cast<ViewType>(To))
      // A view also loses the static knowledge of its layout.
      return FV->getElement() == TV->getElement() &&
             FV->getRank() == TV->getRank() &&
             FV->getRankParam() == TV->getRankParam() &&
             (FV->isMut() || !TV->isMut()) &&
             (FV->getLayout() == TV->getLayout() || TV->isStrided());
  return false;
}

/// Whether the elements of the array or view \p E can be written: through
/// references, every one on the way must be `&mut`.
bool Sema::isMutableContainer(const Expr *E) const {
  Type *T = E->Ty;
  if (!isa<ReferenceType>(T))
    return classifyPlace(E) == PlaceKind::Mutable;
  for (; auto *R = dyn_cast<ReferenceType>(T); T = R->getPointee())
    if (!R->isMut())
      return false;
  return true;
}

/// An `Array<T, R>` passed for a `View<T, R>` parameter is converted, as an
/// array passed to a dummy argument in Fortran (plan §3.6, D21). \p NeedsMut
/// tells that the conversion fails only because the array is not mutable.
bool Sema::canViewArg(const Expr *Arg, Type *Param, bool &NeedsMut) const {
  NeedsMut = false;
  auto *V = dyn_cast<ViewType>(Param);
  auto *A = dyn_cast_or_null<HeapArrayType>(Arg->Ty ? stripReferences(Arg->Ty)
                                                    : nullptr);
  if (!V || !A || V->getElement() != A->getElement() ||
      V->getRank() != A->getRank() || V->getRankParam() != A->getRankParam())
    return false;
  if (classifyPlace(Arg) == PlaceKind::NotPlace && !isa<ReferenceType>(Arg->Ty))
    return false; // a temporary array would die with the call
  NeedsMut = V->isMut() && !isMutableContainer(Arg);
  return !NeedsMut;
}

bool Sema::expectArg(Expr *E, Type *Param) {
  Type *Actual = check(E, Param);
  bool NeedsMut;
  if (isCoercible(Actual, Param) || canViewArg(E, Param, NeedsMut))
    return true;
  if (NeedsMut)
    Diags.error(E->Loc, "passing this " + quote(stripReferences(Actual)) +
                            " as a " + quote(Param) + " needs a mutable array");
  else
    mismatch(E, Param, Actual);
  return false;
}

/// Reports that \p E has type \p Actual where \p Expected is needed, with
/// what there is to know when a closure is involved.
void Sema::mismatch(Expr *E, Type *Expected, Type *Actual) {
  Diags.error(E->Loc,
              "expected " + quote(Expected) + ", found " + quote(Actual));
  auto *S = dyn_cast<StructType>(Actual);
  const LambdaExpr *L = S ? S->getDecl()->ClosureOf : nullptr;
  if (!L)
    return;
  if (auto *FT = dyn_cast<FunctionType>(Expected)) {
    if (!L->Captures.empty())
      Diags.note(L->Loc, "only a lambda without captures converts to a "
                         "function pointer");
    else if (L->Fn->Ty != FT)
      Diags.note(L->Loc, "the lambda is a " + quote(L->Fn->Ty));
  } else if (auto *ES = dyn_cast<StructType>(Expected);
             ES && ES->getDecl()->ClosureOf) {
    Diags.note(L->Loc, "each lambda has a type of its own, even with the "
                       "same signature");
  }
}

bool Sema::expectType(Expr *E, Type *Expected) {
  Type *Actual = check(E, Expected);
  if (isCoercible(Actual, Expected))
    return true;
  mismatch(E, Expected, Actual);
  return false;
}

/// A lambda: its captures become the fields of a struct that only it has,
/// and its body is checked as a function that sees them and its
/// parameters.
Type *Sema::checkLambda(LambdaExpr *L) {
  // An expression can be checked twice.
  if (L->Closure)
    return L->Closure->Ty;
  if (inConst()) {
    Diags.error(L->Loc,
                Twine("a lambda is not supported yet in ") + constContext());
    return Ctx.getError();
  }
  FunctionDecl *F = L->Fn;
  auto *D = Ctx.make<StructDecl>(L->Loc, "closure");
  D->ClosureOf = L;
  // In a generic function, the closure type and the body of the lambda
  // are generic on its parameters: one closure type per instance.
  if (CurFn && CurFn->isGeneric()) {
    D->Generics = CurFn->Generics;
    F->Generics = CurFn->Generics;
    for (const GenericParam &P : D->Generics)
      D->TypeArgs.push_back(P.Ty);
    D->FieldsResolved = true;
  }
  std::map<llvm::StringRef, VarDecl *> Scope;
  for (LambdaExpr::Capture &C : L->Captures) {
    if (Ctx.isCompletion(C.Name))
      offerVariables();
    VarDecl *V = lookupVar(C.Name);
    Type *Ty = Ctx.getError();
    if (!V) {
      Diags.error(C.Loc, "use of undeclared identifier '" + C.Name + "'");
    } else if (ReduceVars.count(V)) {
      Diags.error(C.Loc, "cannot capture '" + C.Name +
                             "': it is the reduction variable of a loop "
                             "around");
    } else if (C.Kind == LambdaExpr::ByCopy) {
      Ty = V->Ty;
    } else if (V->Ty->isReference()) {
      Diags.error(C.Loc, "'" + C.Name +
                             "' is a reference already; capture it by copy");
    } else if (C.Kind == LambdaExpr::ByMutRef && !ParallelFrames.empty() &&
               !ParallelFrames.back().Locals.count(V)) {
      Diags.error(C.Loc, "cannot capture '" + C.Name +
                             "' by '&mut' in a 'parallel for': it is "
                             "declared outside the loop");
    } else if (C.Kind == LambdaExpr::ByMutRef && !V->Mutable) {
      Diags.error(C.Loc, "cannot capture '" + C.Name +
                             "' by '&mut': it is not declared 'mut'");
    } else if (!V->Ty->isError()) {
      Ty = Ctx.getReference(V->Ty, C.Kind == LambdaExpr::ByMutRef);
    }
    C.Outer = V;
    C.Inner = Ctx.make<VarDecl>(C.Loc, C.Name, nullptr, nullptr);
    C.Inner->Ty = Ty;
    if (!Scope.emplace(C.Name, C.Inner).second)
      Diags.error(C.Loc, "'" + C.Name + "' is captured twice");
    auto *Field =
        Ctx.make<FieldDecl>(C.Loc, C.Name, nullptr, unsigned(D->Fields.size()));
    Field->Ty = Ty;
    D->Fields.push_back(Field);
    D->IsMoveOnly |= Ty->isMoveOnly();
  }
  std::vector<Type *> Params;
  for (VarDecl *P : F->Params) {
    P->Ty = resolveType(P->TyRepr);
    Params.push_back(P->Ty);
    if (!Scope.emplace(P->Name, P).second)
      Diags.error(P->Loc, "'" + P->Name +
                              "' is already a capture or a parameter of the "
                              "lambda");
  }
  Type *Ret = F->RetRepr ? resolveType(F->RetRepr) : Ctx.getVoid();
  F->Ty = Ctx.getFunction(Params, Ret, /*Variadic=*/false);
  D->Name = Ctx.intern("closure " + F->Ty->str());
  D->Ty = Ctx.make<StructType>(D);
  L->Closure = D;

  // The body is a function of its own.
  FunctionDecl *SavedFn = CurFn;
  F->IsPure = SavedFn && SavedFn->IsPure;
  unsigned SavedLoops = LoopDepth, SavedUnsafe = UnsafeDepth;
  std::vector<ParallelFrame> SavedFrames = std::move(ParallelFrames);
  ParallelFrames.clear();
  Hidden.push_back(std::move(Scopes));
  Scopes.clear();
  Scopes.push_back(std::move(Scope));
  CurFn = F;
  LoopDepth = UnsafeDepth = 0;
  if (F->Body) {
    checkBlock(F->Body);
    if (!Ret->isVoid() && !Ret->isError() && !alwaysReturns(F->Body))
      Diags.error(L->Loc, "the lambda does not return a value on all paths");
  }
  Scopes = std::move(Hidden.back());
  Hidden.pop_back();
  CurFn = SavedFn;
  LoopDepth = SavedLoops;
  UnsafeDepth = SavedUnsafe;
  ParallelFrames = std::move(SavedFrames);
  D->ClosureId = Unit->Lambdas.size();
  Unit->Lambdas.push_back(F);
  return D->Ty;
}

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

Type *Sema::check(Expr *E, Type *Hint) {
  if (E == ArrayValueRoot) {
    ArrayValueRoot = nullptr;
    if (!Elementwise.active() && mayMakeArray(E))
      return checkArrayValue(E, Hint);
  }
  // `c ? x : y` is a choice for each element when its condition has an
  // array; else it is made once, between two values or two arrays.
  auto *Choice = Elementwise.active() ? dyn_cast<TernaryExpr>(E) : nullptr;
  if (Choice && CondDone != Choice) {
    size_t Before = Elementwise.Leaves.size();
    {
      llvm::SaveAndRestore<unsigned> Free(Elementwise.Free,
                                          Elementwise.Free + 1);
      expectType(Choice->Cond, Ctx.getBool());
    }
    Choice->PerElement = Elementwise.Leaves.size() != Before;
    CondDone = Choice;
  }
  if (Elementwise.active() &&
      (!isElementwiseOp(E) || (Choice && !Choice->PerElement))) {
    // An operand: checked as anywhere else, then an array of the right
    // shape stands for its elements.
    auto Saved = std::move(Elementwise);
    Elementwise = {};
    FusedRead = ignoreParens(E);
    Type *T = check(E, Hint);
    Elementwise = std::move(Saved);
    auto *D = dyn_cast<DescriptorType>(stripReferences(T));
    if (!D)
      return T;
    // In a value, the first array gives the rank, and each its elements.
    if (Elementwise.Infer) {
      if (!Elementwise.Rank)
        Elementwise.Rank = Ctx.rankValue(D);
      if (Ctx.rankValue(D) != Elementwise.Rank) {
        Diags.error(E->Loc, "expected an array or a view of rank " +
                                Elementwise.Rank->str() +
                                ", like the operands before it, found " +
                                quote(T));
        return Ctx.getError();
      }
      if (isa<HeapArrayType>(T) && classifyPlace(E) == PlaceKind::NotPlace) {
        Diags.error(E->Loc, "an operand of an expression on arrays cannot "
                            "be a temporary array: give it a name first");
        return Ctx.getError();
      }
      E->Elementwise = true;
      Elementwise.Any = true;
      Elementwise.Leaves.push_back({E, E->Ty});
      return E->Ty = D->getElement();
    }
    // What is compared, or the condition of a choice, is of any type.
    if ((D->getElement() != Elementwise.Elem && !Elementwise.Free) ||
        Ctx.rankValue(D) != Elementwise.Rank) {
      Diags.error(E->Loc, "expected an array or a view of rank " +
                              Elementwise.Rank->str() + " of " +
                              quote(Elementwise.Elem) +
                              ", like the left-hand side, found " + quote(T));
      return Ctx.getError();
    }
    E->Elementwise = true;
    Elementwise.Any = true;
    // Until the right-hand side is checked, the operand has the type of
    // an element: an operator of the program is chosen on it.
    Elementwise.Leaves.push_back({E, E->Ty});
    return E->Ty = D->getElement();
  }
  // The call of a function of the program in an expression on arrays:
  // for each element when an argument has an array.
  auto *PerElem = Elementwise.active() ? dyn_cast<CallExpr>(E) : nullptr;
  if (PerElem && isa<NameExpr>(PerElem->Callee) &&
      lookupVar(cast<NameExpr>(PerElem->Callee)->Name))
    PerElem = nullptr;
  size_t LeavesBefore = Elementwise.Leaves.size();
  // `x.f(y)` becomes `f(x, y)`: where the name is, before that.
  SourceLoc CalleeLoc;
  if (auto *Call = dyn_cast<CallExpr>(E); Call && Ctx.Querying) {
    Expr *Callee = ignoreParens(Call->Callee);
    if (auto *F = dyn_cast<FieldExpr>(Callee))
      CalleeLoc = F->NameLoc;
    else if (auto *P = dyn_cast<PathExpr>(Callee)) {
      CalleeLoc = P->NameLoc;
      if (Ctx.isQueried(P->Loc))
        noteTypeName(P->Qualifier, P->Loc);
    } else
      CalleeLoc = Callee->Loc;
  }
  E->Ty = refined(checkImpl(E, Hint));
  if (Ctx.Querying) {
    auto *Call = dyn_cast<CallExpr>(E);
    if (Call && Ctx.isQueried(CalleeLoc) && Call->VariantOf)
      noteVariant(Call->VariantOf, Call->VariantOf->Variants[Call->Variant]);
    else if (Call && Ctx.isQueried(CalleeLoc) && Call->Target)
      noteFunction(Call->Target);
    else
      noteUse(E);
  }
  if (PerElem && PerElem->Builtin == BuiltinFn::None &&
      Elementwise.Leaves.size() != LeavesBefore && !E->Ty->isError()) {
    PerElem->PerElement = true;
    if (!PerElem->Target || !PerElem->Target->IsElemental) {
      Diags.error(E->Loc, "a function applied to the elements of an array "
                          "is declared '[[elemental]]'");
      E->Ty = Ctx.getError();
    }
  }
  ensureAssocSlots(stripReferences(E->Ty));
  SawErrorType |= E->Ty->isError();
  if (inConst() && !ConstTypeReported && !E->Ty->isError() &&
      !E->Ty->isVoid() && !isConstType(E->Ty)) {
    // Once per statement: what contains this expression fails as well.
    ConstTypeReported = true;
    Diags.error(E->Loc, "a value of type " + quote(E->Ty) +
                            " is not supported in " + constContext());
  }
  return E->Ty;
}

Type *Sema::checkIntLit(IntLitExpr *E, Type *Hint, bool Negated) {
  Type *T = Ctx.getISize();
  if (!E->Suffix.empty()) {
    T = Ctx.lookupBuiltin(E->Suffix);
    if (!T || !T->isInteger()) {
      Diags.error(E->Loc, "invalid integer literal suffix '" + E->Suffix + "'");
      return Ctx.getError();
    }
  } else if (Hint && Hint->isInteger()) {
    T = Hint;
  }
  unsigned Bits = cast<BuiltinType>(T)->getBitWidth();
  uint64_t Max;
  if (T->isSignedInteger())
    Max = (uint64_t(1) << (Bits - 1)) - (Negated ? 0 : 1);
  else
    Max = Bits == 64 ? UINT64_MAX : (uint64_t(1) << Bits) - 1;
  if (E->Value > Max)
    Diags.error(E->Loc, "integer literal does not fit in " + quote(T));
  return T;
}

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

/// Name of the variable at the root of a place, for diagnostics.
static const NameExpr *rootName(const Expr *E) {
  for (;;) {
    E = ignoreParens(E);
    if (const auto *N = dyn_cast<NameExpr>(E))
      return N;
    if (const auto *F = dyn_cast<FieldExpr>(E))
      E = F->Base;
    else if (const auto *I = dyn_cast<IndexExpr>(E))
      E = I->Base;
    else
      return nullptr;
  }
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

/// Whether `LT op RT` is resolved among the user-defined operators rather
/// than by the builtin rules.
static bool needsOperatorFn(BinaryOp Op, Type *LT, Type *RT) {
  if (LT->isError() || RT->isError())
    return false;
  // Enums compare for equality on their own.
  if (LT == RT && LT->isEnum() && (Op == BinaryOp::Eq || Op == BinaryOp::Ne))
    return false;
  return isUserOperand(LT) || isUserOperand(RT);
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

Type *Sema::checkImpl(Expr *E, Type *Hint) {
  switch (E->getKind()) {
  case Expr::EK_IntLit:
    return checkIntLit(cast<IntLitExpr>(E), Hint, /*Negated=*/false);
  case Expr::EK_FloatLit: {
    auto *F = cast<FloatLitExpr>(E);
    Type *T = Hint && Hint->isFloat() ? Hint : Ctx.getF64();
    if (!F->Suffix.empty()) {
      T = Ctx.lookupBuiltin(F->Suffix);
      if (!T || !T->isFloat()) {
        Diags.error(E->Loc, "invalid floating-point literal suffix '" +
                                F->Suffix + "'");
        return Ctx.getError();
      }
    }
    if (T == Ctx.getF32() && !F->Digits.empty() &&
        std::isinf(std::strtof(F->Digits.str().c_str(), nullptr)))
      Diags.error(E->Loc, "float literal is too large for 'f32'");
    return T;
  }
  case Expr::EK_BoolLit:
    return Ctx.getBool();
  case Expr::EK_StringLit:
    // A `str`; a `*u8` that ends with a zero where C expects one (D82).
    if (!StrTy || (Hint && Hint == Ctx.getPointer(Ctx.getU8(), false)))
      return Ctx.getPointer(Ctx.getU8(), /*Mut=*/false);
    return StrTy;
  case Expr::EK_Name: {
    auto *N = cast<NameExpr>(E);
    if (Ctx.isCompletion(N->Name)) {
      completeName(Hint, StmtExpr == E);
      return Ctx.getError();
    }
    if (!N->TypeArgs.empty() && (lookupVar(N->Name) || Consts.count(N->Name))) {
      Diags.error(E->Loc, "'" + N->Name + "' takes no type arguments");
      return Ctx.getError();
    }
    if (VarDecl *V = lookupVar(N->Name)) {
      if (ConstExprDepth) {
        Diags.error(E->Loc, "'" + N->Name +
                                "' is a variable: its value is not known at "
                                "compile time");
        return Ctx.getError();
      }
      N->Var = V;
      if (V->Fused && FusedRead != N) {
        Diags.error(E->Loc, "'" + N->Name +
                                "' is a '[[fused]]' parameter, which has no "
                                "memory of its own: it is read element by "
                                "element, by 'for x in " +
                                N->Name + "', '" + N->Name +
                                "[i]' or in an expression on arrays, and "
                                "has its 'len()' and its 'extent(d)'");
        return Ctx.getError();
      }
      // In a `parallel for`, a value from outside that holds a `&mut`
      // reference would let any call write outside the loop (a closure
      // that captured by `&mut`, a struct with a `&mut` field). A `&mut`
      // to an array is how the loop writes its elements.
      if (!ParallelFrames.empty() && !ParallelFrames.back().Locals.count(V) &&
          lendsWrites(V->Ty)) {
        Diags.error(E->Loc,
                    "cannot use '" + N->Name +
                        "' in a 'parallel for': it is declared outside "
                        "the loop and holds a '&mut' reference, through "
                        "which two iterations could write to the same "
                        "variable");
      }
      if (auto It = ReduceVars.find(V);
          It != ReduceVars.end() && !ReduceUses.count(E)) {
        Diags.error(E->Loc, "in a loop that reduces it with '" +
                                Twine(getSpelling(It->second)) + "', '" +
                                N->Name + "' is only updated as '" +
                                reduceForm(It->second, N->Name) +
                                "': its value is not known before the end "
                                "of the loop");
        ReduceVars.erase(It);
      }
      return V->Ty;
    }
    // `N` of `fn f<N: isize>`: a value known in each instance.
    if (auto It = TypeScope.find(N->Name);
        It != TypeScope.end() && It->second->isValueParam()) {
      if (!N->TypeArgs.empty()) {
        Diags.error(E->Loc, "'" + N->Name + "' takes no type arguments");
        return Ctx.getError();
      }
      N->ValueParam = It->second;
      return It->second->getValueTy() ? It->second->getValueTy()
                                      : Ctx.getISize();
    }
    if (auto It = Consts.find(N->Name); It != Consts.end()) {
      if (!constValue(It->second, E->Loc))
        return Ctx.getError();
      N->Const = It->second;
      return It->second->Ty;
    }
    if (auto It = Functions.find(N->Name); It != Functions.end())
      return checkFunctionValue(E->Loc, N->Name, It->second, Hint, N->Fn,
                                N->TypeArgs, N->FnTypeArgs);
    for (const auto &Outer : Hidden)
      for (const auto &Scope : Outer)
        if (Scope.count(N->Name)) {
          Diags.error(E->Loc, "'" + N->Name +
                                  "' is not captured; add it to the capture "
                                  "list of the lambda");
          return Ctx.getError();
        }
    if (TypeScope.count(N->Name))
      Diags.error(E->Loc, "'" + N->Name + "' is a type parameter, not a value");
    else {
      Diags.error(E->Loc, "use of undeclared identifier '" + N->Name + "'");
      noteCSkipped(E->Loc, N->Name);
    }
    return Ctx.getError();
  }
  case Expr::EK_Lambda:
    return checkLambda(cast<LambdaExpr>(E));
  case Expr::EK_Path: {
    auto *P = cast<PathExpr>(E);
    if (Ctx.isCompletion(P->Name) || Ctx.isCompletion(P->Qualifier)) {
      completePath(P);
      return Ctx.getError();
    }
    auto It = Enums.find(P->Qualifier);
    if (const ModuleInfo *M =
            P->QualRepr ? nullptr : importedModule(P->Qualifier)) {
      // `geom::N`, `geom::f`: a constant or a function the module exports.
      auto &Names = ModuleNames[M];
      if (auto C = Names.Consts.find(P->Name);
          C != Names.Consts.end() && exportedBy(M, C->second)) {
        if (!constValue(C->second, E->Loc))
          return Ctx.getError();
        P->Const = C->second;
        return C->second->Ty;
      }
      std::vector<FunctionDecl *> Fns = exportedFunctions(M, P->Name);
      if (!Fns.empty())
        return checkFunctionValue(
            E->Loc, Ctx.intern((P->Qualifier + "::" + P->Name).str()), Fns,
            Hint, P->Fn, P->TypeArgs, P->FnTypeArgs);
      Diags.error(P->NameLoc, "the module '" + M->Name +
                                  "' exports no constant nor function '" +
                                  P->Name + "'");
      return Ctx.getError();
    }
    if (It == Enums.end()) {
      // `S::f`, and `Pair::<i32>::get` or `Pair::get` for a function of a
      // generic impl.
      // So are those of a type of a module, `geom::Pair::<i32>::get`.
      bool OfType = P->QualRepr &&
                    (P->QualRepr->K == TypeRepr::Instance ||
                     (P->QualRepr->K == TypeRepr::Assoc &&
                      !P->QualRepr->Inner && importedModule(P->Qualifier)));
      Type *T = OfType        ? resolveType(P->QualRepr)
                : P->QualRepr ? nullptr
                              : lookupNamedType(P->Qualifier);
      if (T && T->isError())
        return T;
      if (T) {
        std::vector<FunctionDecl *> Fns;
        if (auto It = ImplFunctions.find({T, P->Name});
            It != ImplFunctions.end())
          Fns = It->second;
        if (const void *G = genericOf(T))
          if (auto It = GenericImplFunctions.find({G, P->Name});
              It != GenericImplFunctions.end())
            Fns.insert(Fns.end(), It->second.begin(), It->second.end());
        dropHidden(Fns);
        if (!Fns.empty())
          return checkFunctionValue(
              E->Loc, Ctx.intern((P->Qualifier + "::" + P->Name).str()), Fns,
              Hint, P->Fn, P->TypeArgs, P->FnTypeArgs,
              P->QualRepr ? T : nullptr);
      }
      if (Structs.count(P->Qualifier) || Ctx.lookupBuiltin(P->Qualifier))
        Diags.error(P->NameLoc,
                    "'" + P->Qualifier + "::" + P->Name + "' is not a value");
      else
        Diags.error(E->Loc, "unknown type '" + P->Qualifier + "'");
      return Ctx.getError();
    }
    int Index = It->second->findVariant(P->Name);
    if (Index < 0) {
      Diags.error(P->NameLoc, "no variant '" + P->Name + "' in enum '" +
                                  P->Qualifier + "'");
      return Ctx.getError();
    }
    if (size_t N = It->second->Variants[Index].PayloadReprs.size()) {
      Diags.error(P->NameLoc, "variant '" + P->Name + "' of '" + P->Qualifier +
                                  "' carries " + Twine(N) +
                                  (N == 1 ? " value" : " values") + ": '" +
                                  P->Qualifier + "::" + P->Name + "(...)'");
      return Ctx.getError();
    }
    if (It->second->Ty->isSum() && inConst()) {
      Diags.error(E->Loc, Twine("an enum with payloads is not supported yet "
                                "in ") +
                              constContext());
      return Ctx.getError();
    }
    EnumDecl *D = variantEnum(P, It->second, Index, Hint, nullptr);
    if (!D)
      return Ctx.getError();
    P->Enum = D;
    P->Variant = Index;
    return D->Ty;
  }
  case Expr::EK_TypeQuery: {
    auto *Q = cast<TypeQueryExpr>(E);
    bool IsCopy = Q->Q == TypeQueryExpr::IsCopy;
    Q->Of = resolveType(Q->Repr);
    if (Q->Of->isError())
      return Ctx.getError();
    // In a declaration, the types it needs are laid out now.
    if (!DeclsDone && !Q->Of->isDependent() && !layoutKnown(Q->Of, E->Loc))
      return Ctx.getError();
    if (EarlyConst && Q->Of->isDependent()) {
      Diags.error(E->Loc, Twine(IsCopy ? "'is_copy'" : "'sizeof'") + " of " +
                              quote(Q->Of) +
                              ", which depends on a parameter, in the type of "
                              "a field or of a parameter is not supported yet");
      return Ctx.getError();
    }
    return IsCopy ? Ctx.getBool() : Ctx.getISize();
  }
  case Expr::EK_Paren:
    return check(cast<ParenExpr>(E)->Sub, Hint);
  case Expr::EK_Try:
    return checkTry(cast<TryExpr>(E));
  case Expr::EK_Unary: {
    auto *U = cast<UnaryExpr>(E);
    Type *T;
    if (U->Op == UnaryOp::Neg && isa<IntLitExpr>(U->Sub))
      T = U->Sub->Ty = checkIntLit(cast<IntLitExpr>(U->Sub), Hint, true);
    else
      T = check(U->Sub, U->Op == UnaryOp::Not ? Ctx.getBool() : Hint);
    if (T->isError())
      return T;
    if (U->Op != UnaryOp::Not && misplacedArrayExpr(E, getSpelling(U->Op), T))
      return Ctx.getError();
    if (isUserOperand(T))
      return checkOperator(E->Loc, getSpelling(U->Op), {U->Sub}, U->OpTarget,
                           U->OpTypeArgs);
    bool Ok = U->Op == UnaryOp::Neg   ? (T->isSignedInteger() || T->isFloat())
              : U->Op == UnaryOp::Not ? T->isBool()
                                      : T->isInteger();
    if (!Ok) {
      Diags.error(E->Loc, Twine("operator '") + getSpelling(U->Op) +
                              "' does not apply to " + quote(T));
      return Ctx.getError();
    }
    return T;
  }
  case Expr::EK_Binary:
    return checkBinary(cast<BinaryExpr>(E), Hint);
  case Expr::EK_Assign:
    return checkAssign(cast<AssignExpr>(E));
  case Expr::EK_Ternary: {
    auto *T = cast<TernaryExpr>(E);
    if (CondDone == T)
      CondDone = nullptr;
    else
      expectType(T->Cond, Ctx.getBool());
    if (literalClass(T->Then) != LitClass::None &&
        literalClass(T->Else) == LitClass::None) {
      Type *ElseTy = check(T->Else, Hint);
      expectType(T->Then, ElseTy);
      return ElseTy;
    }
    Type *ThenTy = check(T->Then, Hint);
    if (ThenTy->isVoid()) {
      Diags.error(T->Then->Loc, "operand of '?:' has no value");
      return Ctx.getError();
    }
    expectType(T->Else, ThenTy);
    return ThenTy;
  }
  case Expr::EK_Call:
    return checkCall(cast<CallExpr>(E), Hint);
  case Expr::EK_Index:
    return checkIndex(cast<IndexExpr>(E));
  case Expr::EK_Range:
    Diags.error(E->Loc, "a range is only allowed as an index");
    return Ctx.getError();
  case Expr::EK_Field: {
    auto *F = cast<FieldExpr>(E);
    Type *BaseTy = check(F->Base, nullptr);
    if (BaseTy->isError())
      return BaseTy;
    if (Ctx.isCompletion(F->Name)) {
      completeMember(F->Base);
      return Ctx.getError();
    }
    auto *S = dyn_cast<StructType>(stripReferences(BaseTy));
    if (!S) {
      Diags.error(E->Loc, "type " + quote(BaseTy) + " has no fields");
      return Ctx.getError();
    }
    F->Field = S->getDecl()->findField(F->Name);
    if (!F->Field) {
      Diags.error(E->Loc, "no field '" + F->Name + "' in struct '" +
                              S->getDecl()->Name + "'");
      return Ctx.getError();
    }
    if (fieldHidden(S->getDecl(), F->Field, E->Loc))
      Diags.error(E->Loc, "the field '" + F->Name + "' of struct '" +
                              S->getDecl()->Name + "' is private to " +
                              privateTo(S->getDecl()));
    return F->Field->Ty;
  }
  case Expr::EK_Cast: {
    return checkCast(cast<CastExpr>(E));
  }
  case Expr::EK_AddrOf: {
    auto *A = cast<AddrOfExpr>(E);
    auto *HintRef = dyn_cast_or_null<ReferenceType>(Hint);
    Type *T = check(A->Sub, HintRef ? HintRef->getPointee() : nullptr);
    if (T->isError())
      return T;
    if (A->Mut) {
      if (requireMutablePlace(A->Sub, /*IsAssignment=*/false))
        checkParallelWrite(A->Sub, /*IsAssignment=*/false);
    } else if (classifyPlace(A->Sub) == PlaceKind::NotPlace) {
      auto *N = dyn_cast<NameExpr>(ignoreParens(A->Sub));
      if (N && N->Const)
        Diags.error(E->Loc, "cannot take the address of the constant '" +
                                N->Name +
                                "', which is a value and has none: copy it "
                                "to a variable first");
      else if (TryList && TempList && CurFn && !inConst() && !T->isVoid()) {
        // D88: the temporary lives in a variable ahead of the statement.
        A->Temp = true;
        TempList->push_back(A);
      } else
        Diags.error(E->Loc, "cannot take the address of a temporary value");
    }
    return Ctx.getReference(T, A->Mut);
  }
  case Expr::EK_Deref: {
    auto *D = cast<DerefExpr>(E);
    Type *T = check(D->Sub, nullptr);
    if (T->isError())
      return T;
    if (auto *R = dyn_cast<ReferenceType>(T))
      return R->getPointee();
    if (auto *P = dyn_cast<PointerType>(T)) {
      requireUnsafe(E->Loc, "dereferencing a raw pointer");
      if (P->getPointee()->isVoid()) {
        Diags.error(E->Loc, "cannot dereference a " + quote(T));
        return Ctx.getError();
      }
      return P->getPointee();
    }
    Diags.error(E->Loc, "cannot dereference a value of type " + quote(T));
    return Ctx.getError();
  }
  case Expr::EK_ArrayLit: {
    auto *A = cast<ArrayLitExpr>(E);
    auto *HintArr = dyn_cast_or_null<ArrayType>(Hint);
    Type *Elem = HintArr ? HintArr->getElement() : nullptr;
    if (A->Elements.empty()) {
      if (Elem)
        return Ctx.getArray(Elem, uint64_t(0));
      Diags.error(E->Loc, "cannot infer the element type of an empty array");
      return Ctx.getError();
    }
    Type *First = check(A->Elements[0], Elem);
    for (size_t I = 1; I != A->Elements.size(); ++I)
      expectType(A->Elements[I], First);
    if (First->isError())
      return First;
    if (First->isVoid()) {
      Diags.error(A->Elements[0]->Loc, "array element has no value");
      return Ctx.getError();
    }
    return Ctx.getArray(First, A->Elements.size());
  }
  case Expr::EK_ArrayRepeat: {
    auto *A = cast<ArrayRepeatExpr>(E);
    auto *HintArr = dyn_cast_or_null<ArrayType>(Hint);
    Type *Elem = check(A->Value, HintArr ? HintArr->getElement() : nullptr);
    Type *N = sizeValue(A->Count);
    if (!N)
      return Ctx.getError();
    if (auto *C = dyn_cast<ConstIntType>(N); C && C->getValue() < 0) {
      Diags.error(A->Count->Loc,
                  "array size must be a non-negative integer constant");
      return Ctx.getError();
    }
    if (Elem->isError())
      return Elem;
    if (Elem->isVoid()) {
      Diags.error(A->Value->Loc, "array element has no value");
      return Ctx.getError();
    }
    return Ctx.getArrayOfSize(Elem, N);
  }
  case Expr::EK_StructLit:
    return checkStructLit(cast<StructLitExpr>(E), Hint);
  }
  return Ctx.getError();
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

/// `a[i, j]` is an element; with a range for one index at least, a view
/// of the elements selected (plan §3.6).
Type *Sema::checkElementOrSubview(IndexExpr *I, DescriptorType *D) {
  unsigned Ranges = 0;
  for (Expr *Idx : I->Indices) {
    auto *R = dyn_cast<RangeExpr>(Idx);
    if (!R) {
      expectType(Idx, Ctx.getISize());
      if (auto C = evalConstInt(Idx); C && *C < 0)
        Diags.error(Idx->Loc, "index " + Twine(*C) + " is negative");
      continue;
    }
    ++Ranges;
    R->Ty = Ctx.getVoid();
    for (Expr *Bound : {R->Lo, R->Hi})
      if (Bound) {
        expectType(Bound, Ctx.getISize());
        if (auto C = evalConstInt(Bound); C && *C < 0)
          Diags.error(Bound->Loc, "bound " + Twine(*C) + " is negative");
      }
    if (R->Lo && R->Hi)
      if (auto Lo = evalConstInt(R->Lo), Hi = evalConstInt(R->Hi);
          Lo && Hi && *Lo > *Hi)
        Diags.error(R->Loc, "range " + Twine(*Lo) + ".." + Twine(*Hi) +
                                " ends before it starts");
  }
  // The number of indices is that of each instance: not written once.
  if (D->getRankParam()) {
    Diags.error(I->Loc,
                "a " + quote(D) + " is not indexed: its rank is " +
                    (isa<TypeParamType>(D->getRankParam())
                         ? "the parameter '"
                         : "computed from parameters, '") +
                    D->getRankParam()->str() +
                    "'; its elements are reached by an array assignment "
                    "or by 'for x in v'");
    return Ctx.getError();
  }
  if (I->Indices.size() != D->getRank()) {
    Diags.error(I->Loc, quote(D) + " takes " + Twine(D->getRank()) +
                            (D->getRank() == 1 ? " index, " : " indices, ") +
                            Twine(I->Indices.size()) + " given");
    return Ctx.getError();
  }
  // A temporary array is read from a variable made for it (D88).
  bool Held = false;
  bool Temporary = temporaryArray(I->Base, Held);
  if (Ranges == 0)
    return D->getElement();

  // A sub-view. Its elements are writable when those of the base are.
  auto *V = dyn_cast<ViewType>(D);
  if (Temporary && !Held) {
    Diags.error(I->Loc, "cannot take a view of a temporary array");
    return Ctx.getError();
  }
  bool Mut = V ? V->isMut() : isMutableContainer(I->Base);
  // `ColMajor` survives when the first dimension is kept as a range: its
  // stride is still 1. A row `a[i, ..]` is `Strided`.
  bool Strided = (V && V->isStrided()) || !isa<RangeExpr>(I->Indices[0]);
  return Ctx.getView(D->getElement(), Mut, Ranges,
                     Strided ? ViewLayout::Strided : ViewLayout::ColMajor);
}

Type *Sema::checkIndex(IndexExpr *I) {
  if (!I->isSubview())
    FusedRead = ignoreParens(I->Base);
  Type *BaseTy = check(I->Base, nullptr);
  if (auto *D = dyn_cast<DescriptorType>(stripReferences(BaseTy)))
    return checkElementOrSubview(I, D);
  if (I->isSubview()) {
    for (Expr *Idx : I->Indices)
      if (auto *R = dyn_cast<RangeExpr>(Idx)) {
        if (R->Lo)
          check(R->Lo, nullptr);
        if (R->Hi)
          check(R->Hi, nullptr);
      } else {
        check(Idx, nullptr);
      }
    if (!BaseTy->isError())
      Diags.error(I->Loc, "a sub-view of a " + quote(BaseTy) +
                              " is not supported yet; only arrays and views "
                              "have sub-views");
    return Ctx.getError();
  }
  auto *A = dyn_cast<ArrayType>(stripReferences(BaseTy));
  if (!A && isUserOperand(BaseTy)) {
    std::vector<Expr *> Args = {I->Base};
    Args.insert(Args.end(), I->Indices.begin(), I->Indices.end());
    Type *Result =
        checkOperator(I->Loc, "[]", Args, I->OpTarget, I->OpTypeArgs);
    // A reference result designates the element itself.
    if (auto *R = dyn_cast<ReferenceType>(Result))
      return R->getPointee();
    return Result;
  }
  for (Expr *Idx : I->Indices)
    expectType(Idx, Ctx.getISize());
  if (BaseTy->isError())
    return BaseTy;
  if (!A) {
    Diags.error(I->Loc, "type " + quote(BaseTy) + " cannot be indexed");
    return Ctx.getError();
  }
  if (I->Indices.size() != 1) {
    Diags.error(I->Loc, "a stack array takes exactly one index");
    return Ctx.getError();
  }
  // With a size that depends on a parameter, each instance tells.
  if (auto C = evalConstInt(I->Indices[0]))
    if (*C < 0 ||
        (A->hasKnownSize() && static_cast<uint64_t>(*C) >= A->getSize()))
      Diags.error(I->Indices[0]->Loc,
                  "index " + Twine(*C) + " is out of bounds for " + quote(A));
  return A->getElement();
}

bool Sema::requireUnsafe(SourceLoc Loc, const Twine &What) {
  if (UnsafeDepth != 0)
    return true;
  Diags.error(Loc, What + " requires an 'unsafe' block");
  return false;
}

Type *Sema::checkCast(CastExpr *E) {
  Type *To = resolveType(E->To);
  // A string literal cast to a pointer is the `char *` of C (D82).
  Type *From =
      check(E->Sub, To->isPointer() && isa<StringLitExpr>(ignoreParens(E->Sub))
                        ? Ctx.getPointer(Ctx.getU8(), false)
                        : nullptr);
  if (To->isError() || From->isError())
    return To;
  if (From == To)
    return To;
  // An enum converts to its variant number; the reverse could make a value
  // that names no variant, and is not offered.
  if ((From->isNumeric() && To->isNumeric()) ||
      ((From->isBool() || From->isEnum()) && To->isInteger()))
    return To;

  // Conversions to and from raw pointers (plan §3.17).
  Type *USize = Ctx.getBuiltin(BuiltinType::USize);
  if (auto *TP = dyn_cast<PointerType>(To)) {
    // A reference decays to a pointer to its target, or to the first element
    // of the array it refers to. Nothing can go wrong until the pointer is
    // used, so this needs no `unsafe`.
    if (auto *FR = dyn_cast<ReferenceType>(From)) {
      Type *Target = FR->getPointee();
      auto *Arr = dyn_cast<ArrayType>(Target);
      bool SameTarget = Target == TP->getPointee() ||
                        (Arr && Arr->getElement() == TP->getPointee());
      if (SameTarget && (FR->isMut() || !TP->isMut()))
        return To;
    } else if (From->isPointer() || From == USize) {
      requireUnsafe(E->Loc, "converting " + quote(From) + " to " + quote(To));
      return To;
    }
  } else if (From->isPointer() && To == USize) {
    requireUnsafe(E->Loc, "converting " + quote(From) + " to " + quote(To));
    return To;
  }
  Diags.error(E->Loc, "cannot cast " + quote(From) + " to " + quote(To));
  return Ctx.getError();
}

//===----------------------------------------------------------------------===//
// Generics (plan §3.9)
//===----------------------------------------------------------------------===//

/// Gives each parameter of a generic its type.
//===----------------------------------------------------------------------===//
// Concepts (plan §3.9)
//===----------------------------------------------------------------------===//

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

void Sema::declareGenerics(std::vector<GenericParam> &Params,
                           bool &Unsupported) {
  std::set<llvm::StringRef> Seen;
  unsigned Index = 0;
  for (GenericParam &P : Params) {
    if (!Seen.insert(P.Name).second)
      Diags.error(P.Loc, "duplicate generic parameter '" + P.Name + "'");
    else if (Ctx.lookupBuiltin(P.Name))
      Diags.error(P.Loc, "'" + P.Name + "' is a builtin type");
    // A value parameter is of an integer type or a `bool`.
    Type *ValueTy = nullptr;
    if (P.ValueTy) {
      ValueTy = P.ValueTy->K == TypeRepr::Named
                    ? Ctx.lookupBuiltin(P.ValueTy->Name)
                    : nullptr;
      if (!ValueTy || !(ValueTy->isInteger() || ValueTy->isBool())) {
        Diags.error(P.ValueTy->Loc, "a value parameter is of an integer type "
                                    "or a 'bool'");
        Unsupported = true;
        ValueTy = nullptr;
      }
    }
    P.Ty = Ctx.make<TypeParamType>(P.Name, Index++, P.isValue());
    P.Ty->Loc = P.Loc;
    if (ValueTy && ValueTy != Ctx.getISize())
      P.Ty->setValueTy(ValueTy);
  }
}

void Sema::enterGenerics(const std::vector<GenericParam> &Params) {
  TypeScope.clear();
  // A declaration refused before its parameters were made has none.
  for (const GenericParam &P : Params)
    if (P.Ty)
      TypeScope[P.Name] = P.Ty;
}

/// Reports a type an instantiation made and the language has not, such as
/// a view of references.
bool Sema::checkTypeValid(SourceLoc Loc, Type *T) {
  if (!MoveOnlyKnown) {
    PendingTypes.push_back({Loc, T});
    return true;
  }
  std::string Why = Ctx.findInvalidType(T);
  if (Why.empty())
    return true;
  Diags.error(Loc, Why);
  return false;
}

/// `Pair<i32, f64>`: an instance of a generic struct.
Type *Sema::resolveInstance(const TypeRepr *T, EnumDecl *QualEnum,
                            StructDecl *QualStruct) {
  // Named through its module, `geom::Pair<i32>`: the generic is known.
  std::string Shown = QualEnum || QualStruct
                          ? (T->Name + "::" + T->Member).str()
                          : T->Name.str();
  std::vector<Type *> Args;
  bool Ok = true;
  for (const TypeRepr *A : T->Args) {
    Args.push_back(resolveGenericArg(A));
    Ok &= !Args.back()->isError();
  }
  auto EIt = Enums.find(T->Name);
  if (QualEnum || (!QualStruct && EIt != Enums.end() &&
                   !TypeScope.count(T->Name) && EIt->second->isGeneric())) {
    EnumDecl *G = QualEnum ? QualEnum : EIt->second;
    if (G->Unsupported)
      return Ctx.getError();
    if (Args.size() != G->Generics.size()) {
      Diags.error(T->Loc, "'" + Shown + "' takes " + Twine(G->Generics.size()) +
                              " type argument" +
                              (G->Generics.size() == 1 ? "" : "s") + ", " +
                              Twine(T->Args.size()) + " given");
      Diags.note(G->Loc, "declared here");
      return Ctx.getError();
    }
    if (!Ok)
      return Ctx.getError();
    for (size_t I = 0; I != Args.size(); ++I)
      if (!checkArgKind(T->Args[I]->Loc, G->Generics[I], Args[I], true))
        return Ctx.getError();
    EnumDecl *D = Ctx.getEnumInstance(G, std::move(Args));
    if (!checkInstanceWhere(T->Loc, G, D->TypeArgs))
      return Ctx.getError();
    return checkTypeValid(T->Loc, D->Ty) ? D->Ty : Ctx.getError();
  }
  auto It = Structs.find(nameAt(T->Name, T->Loc));
  if (!QualStruct && (It == Structs.end() || TypeScope.count(T->Name) ||
                      !It->second->isGeneric())) {
    if (TypeScope.count(T->Name) || lookupNamedType(T->Name))
      Diags.error(T->Loc, "'" + T->Name + "' is not a generic " +
                              (Enums.count(T->Name) && !TypeScope.count(T->Name)
                                   ? "enum"
                                   : "struct") +
                              ": it takes no type arguments");
    else
      Diags.error(T->Loc, "unknown type '" + T->Name + "'");
    return Ctx.getError();
  }
  StructDecl *G = QualStruct ? QualStruct : It->second;
  if (G->Unsupported)
    return Ctx.getError();
  if (Args.size() != G->Generics.size()) {
    Diags.error(T->Loc, "'" + Shown + "' takes " + Twine(G->Generics.size()) +
                            " type argument" +
                            (G->Generics.size() == 1 ? "" : "s") + ", " +
                            Twine(T->Args.size()) + " given");
    Diags.note(G->Loc, "declared here");
    return Ctx.getError();
  }
  if (!Ok)
    return Ctx.getError();
  for (size_t I = 0; I != Args.size(); ++I)
    if (!checkArgKind(T->Args[I]->Loc, G->Generics[I], Args[I], true))
      return Ctx.getError();
  StructDecl *D = Ctx.getStructInstance(G, std::move(Args));
  if (!checkInstanceWhere(T->Loc, G, D->TypeArgs))
    return Ctx.getError();
  return checkTypeValid(T->Loc, D->Ty) ? D->Ty : Ctx.getError();
}

/// An argument of a generic: a type, or a value. A lone name is one or
/// the other.
Type *Sema::resolveGenericArg(const TypeRepr *A) {
  Type *V = nullptr;
  // A value that is not an `isize`: of another integer type or a `bool`,
  // for a value parameter of that type.
  auto Value = [&](Expr *E) -> Type * {
    Type *T = mentionsValueParam(E) ? nullptr : valueArgType(E);
    if (!T || T == Ctx.getISize() || !(T->isInteger() || T->isBool()))
      return sizeValue(E);
    auto C = evalConst(E, T);
    return C ? Ctx.getConstInt(C->Int, T) : nullptr;
  };
  if (A->K == TypeRepr::Value) {
    V = Value(A->Size);
  } else if (A->K == TypeRepr::Named) {
    if (auto It = TypeScope.find(A->Name); It != TypeScope.end()) {
      if (Ctx.isQueried(A->Loc))
        noteTypeName(A->Name, A->Loc);
      return refined(It->second);
    }
    if (lookupNamedType(A->Name) || !Consts.count(A->Name))
      return resolveType(A);
    V = Value(Ctx.make<NameExpr>(A->Loc, A->Name));
  } else {
    return resolveType(A);
  }
  if (!V)
    return Ctx.getError();
  if (std::string Why = Ctx.findInvalidType(V); !Why.empty()) {
    Diags.error(A->Loc, Why);
    return Ctx.getError();
  }
  return V;
}

/// Whether \p Arg is of the kind the parameter \p P takes, a type or a
/// value.
bool Sema::checkArgKind(SourceLoc Loc, const GenericParam &P, Type *&Arg,
                        bool Diagnose) {
  if (Arg->isValue() && P.isValue() && P.Ty) {
    // The value is of the type of the parameter; an `isize` that is known
    // becomes a value of another integer type when it fits.
    Type *Want = P.Ty->getValueTy() ? P.Ty->getValueTy() : Ctx.getISize();
    Type *Has = Ctx.getISize();
    if (auto *C = dyn_cast<ConstIntType>(Arg)) {
      if (C->getValueTy())
        Has = C->getValueTy();
      if (Has != Want && !C->getValueTy() && Want->isInteger()) {
        unsigned Bits = cast<BuiltinType>(Want)->getBitWidth();
        int64_t V = C->getValue();
        bool Fits = Want->isSignedInteger()
                        ? llvm::isIntN(Bits, V)
                        : V >= 0 && (Bits >= 63 || llvm::isUIntN(Bits, V));
        if (!Fits) {
          if (Diagnose)
            Diags.error(Loc, "'" + P.Name + "' is a value of type " +
                                 quote(Want) + ": " + std::to_string(V) +
                                 " does not fit");
          return false;
        }
        Arg = Ctx.getConstInt(V, Want);
        return true;
      }
    } else if (auto *TP = dyn_cast<TypeParamType>(Arg)) {
      if (TP->getValueTy())
        Has = TP->getValueTy();
    }
    if (Has == Want)
      return true;
    if (Diagnose)
      Diags.error(Loc, "'" + P.Name + "' is a value of type " + quote(Want) +
                           ": '" + Arg->str() + "' is of type " + quote(Has));
    return false;
  }
  if (Arg->isValue() == P.isValue())
    return true;
  if (Diagnose)
    Diags.error(Loc, P.isValue() ? "'" + P.Name + "' is a value parameter: " +
                                       quote(Arg) + " is a type"
                                 : "'" + P.Name + "' is a type parameter: " +
                                       quote(Arg) + " is a value");
  return false;
}

/// The type of the value \p E given for a value parameter, told from how
/// it is written: null when nothing says it is not an `isize`.
Type *Sema::valueArgType(const Expr *E) {
  switch (E->getKind()) {
  case Expr::EK_BoolLit:
    return Ctx.getBool();
  case Expr::EK_IntLit: {
    llvm::StringRef Suffix = cast<IntLitExpr>(E)->Suffix;
    return Suffix.empty() ? nullptr : Ctx.lookupBuiltin(Suffix);
  }
  case Expr::EK_Name: {
    auto It = Consts.find(cast<NameExpr>(E)->Name);
    if (It == Consts.end() || lookupVar(cast<NameExpr>(E)->Name) ||
        !constValue(It->second, E->Loc))
      return nullptr;
    return It->second->Ty;
  }
  case Expr::EK_Paren:
    return valueArgType(cast<ParenExpr>(E)->Sub);
  case Expr::EK_Unary:
    return cast<UnaryExpr>(E)->Op == UnaryOp::Not &&
                   !valueArgType(cast<UnaryExpr>(E)->Sub)
               ? nullptr
               : valueArgType(cast<UnaryExpr>(E)->Sub);
  case Expr::EK_Binary: {
    const auto *B = cast<BinaryExpr>(E);
    switch (B->Op) {
    case BinaryOp::Lt:
    case BinaryOp::Le:
    case BinaryOp::Gt:
    case BinaryOp::Ge:
    case BinaryOp::Eq:
    case BinaryOp::Ne:
    case BinaryOp::LogAnd:
    case BinaryOp::LogOr:
      return Ctx.getBool();
    default:
      break;
    }
    Type *L = valueArgType(B->LHS);
    return L ? L : valueArgType(B->RHS);
  }
  case Expr::EK_Ternary:
    return valueArgType(cast<TernaryExpr>(E)->Then);
  case Expr::EK_Call: {
    // The result of the one function of that name.
    const auto *N = dyn_cast<NameExpr>(ignoreParens(cast<CallExpr>(E)->Callee));
    if (!N)
      return nullptr;
    auto It = Functions.find(N->Name);
    if (It == Functions.end() || It->second.size() != 1 ||
        It->second[0]->isGeneric() || !It->second[0]->Ty)
      return nullptr;
    return It->second[0]->Ty->getResult();
  }
  default:
    return nullptr;
  }
}

/// Whether the constant expression \p E mentions a value parameter of the
/// generic around: it then has a value in each instance only.
bool Sema::mentionsValueParam(const Expr *E) const {
  switch (E->getKind()) {
  case Expr::EK_Name: {
    llvm::StringRef Name = cast<NameExpr>(E)->Name;
    auto It = TypeScope.find(Name);
    return It != TypeScope.end() && It->second->isValueParam() &&
           !lookupVar(Name);
  }
  case Expr::EK_Paren:
    return mentionsValueParam(cast<ParenExpr>(E)->Sub);
  case Expr::EK_Unary:
    return mentionsValueParam(cast<UnaryExpr>(E)->Sub);
  case Expr::EK_Binary:
    return mentionsValueParam(cast<BinaryExpr>(E)->LHS) ||
           mentionsValueParam(cast<BinaryExpr>(E)->RHS);
  case Expr::EK_Cast:
    return mentionsValueParam(cast<CastExpr>(E)->Sub);
  case Expr::EK_Ternary:
    return mentionsValueParam(cast<TernaryExpr>(E)->Cond) ||
           mentionsValueParam(cast<TernaryExpr>(E)->Then) ||
           mentionsValueParam(cast<TernaryExpr>(E)->Else);
  case Expr::EK_Call: {
    for (const Expr *A : cast<CallExpr>(E)->Args)
      if (mentionsValueParam(A))
        return true;
    return false;
  }
  default:
    return false;
  }
}

/// The checked `isize` expression \p E as a value on the parameters; null
/// when it is more than literals, constants, parameters and arithmetic.
Type *Sema::symbolicValue(const Expr *E) {
  E = ignoreParens(E);
  if (const auto *I = dyn_cast<IntLitExpr>(E))
    return Ctx.getConstInt(static_cast<int64_t>(I->Value));
  if (const auto *N = dyn_cast<NameExpr>(E)) {
    if (N->ValueParam)
      return N->ValueParam;
    if (N->Const && N->Const->State == ConstDecl::Evaluated)
      return Ctx.getConstInt(static_cast<int64_t>(N->Const->Value.Int));
    return nullptr;
  }
  if (const auto *U = dyn_cast<UnaryExpr>(E)) {
    Type *Sub =
        U->Op == UnaryOp::Neg && !U->OpTarget ? symbolicValue(U->Sub) : nullptr;
    return Sub ? Ctx.getConstExpr(ConstExprType::Neg, Sub, nullptr) : nullptr;
  }
  if (const auto *B = dyn_cast<BinaryExpr>(E)) {
    ConstExprType::Op Op;
    switch (B->Op) {
    case BinaryOp::Add:
      Op = ConstExprType::Add;
      break;
    case BinaryOp::Sub:
      Op = ConstExprType::Sub;
      break;
    case BinaryOp::Mul:
      Op = ConstExprType::Mul;
      break;
    case BinaryOp::Div:
      Op = ConstExprType::Div;
      break;
    case BinaryOp::Rem:
      Op = ConstExprType::Rem;
      break;
    default:
      return nullptr;
    }
    Type *L = symbolicValue(B->LHS);
    Type *R = L ? symbolicValue(B->RHS) : nullptr;
    return R ? Ctx.getConstExpr(Op, L, R) : nullptr;
  }
  return nullptr;
}

/// The value of \p E, a constant expression of type `isize`: a number, or
/// in a generic an expression on its value parameters. Null if it has
/// none, an error being reported.
Type *Sema::sizeValue(Expr *E) {
  if (!Refined.empty()) {
    TypeMap Saved = std::move(Refined);
    Refined.clear();
    Type *V = sizeValue(E);
    Refined = std::move(Saved);
    return refined(V);
  }
  if (!mentionsValueParam(E)) {
    auto N = evalConstISize(E);
    return N ? Ctx.getConstInt(*N) : nullptr;
  }
  unsigned ErrorsBefore = Diags.getNumErrors();
  bool SavedErrorType = SawErrorType;
  SawErrorType = false;
  // A call is not looked at: it could not be computed, and in a signature
  // the functions are not all declared yet.
  bool Simple = isSimpleConstExpr(E);
  if (Simple) {
    ++ConstExprDepth;
    bool Ok = expectType(E, Ctx.getISize());
    --ConstExprDepth;
    Ok &= !SawErrorType && Diags.getNumErrors() == ErrorsBefore;
    SawErrorType = true;
    if (!Ok)
      return nullptr;
  }
  SawErrorType = true;
  Type *V = Simple ? symbolicValue(E) : nullptr;
  if (!V) {
    Diags.error(E->Loc, "in a value that depends on a generic parameter, "
                        "more than literals, constants, parameters and "
                        "'+ - * / %' is not supported yet");
    return nullptr;
  }
  if (std::string Why = Ctx.findInvalidType(V); !Why.empty()) {
    Diags.error(E->Loc, Why);
    return nullptr;
  }
  SawErrorType = SavedErrorType;
  return V;
}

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

/// `S { a: x, b: y }`. For a generic struct, the type arguments are those
/// written, `S::<i32> { ... }`, else those of the expected type, else
/// deduced from the fields.
Type *Sema::checkStructLit(StructLitExpr *L, Type *Hint) {
  auto CheckFieldsOnly = [&] {
    for (auto &F : L->Fields)
      if (!F.Value->Ty || literalClass(F.Value) != LitClass::None)
        check(F.Value, nullptr);
    return Ctx.getError();
  };
  StructDecl *S = nullptr;
  if (Ctx.isCompletion(L->Name) || Ctx.isCompletion(L->Qualifier)) {
    if (const ModuleInfo *M = importedModule(L->Qualifier))
      completeExport(M, /*Values=*/true);
    else
      completeName(Hint, /*IsStmt=*/false);
    return CheckFieldsOnly();
  }
  if (!L->Qualifier.empty()) {
    const ModuleInfo *M = importedModule(L->Qualifier);
    if (!M) {
      Diags.error(L->Loc, "'" + L->Qualifier +
                              "' is not a module imported "
                              "here");
      return CheckFieldsOnly();
    }
    auto Found = ModuleNames[M].Structs.find(L->Name);
    if (Found == ModuleNames[M].Structs.end() ||
        !exportedBy(M, Found->second)) {
      Diags.error(L->Loc, "the module '" + M->Name + "' exports no struct '" +
                              L->Name + "'");
      return CheckFieldsOnly();
    }
    S = Found->second;
  } else {
    auto It = Structs.find(nameAt(L->Name, L->Loc));
    if (It == Structs.end() || TypeScope.count(L->Name)) {
      Diags.error(L->Loc, "unknown struct '" + L->Name + "'");
      return CheckFieldsOnly();
    }
    S = It->second;
  }
  if (!Ctx.CompletionName.empty())
    completeField(S, L);
  if (!S->isGeneric() && !L->TypeArgs.empty()) {
    Diags.error(L->Loc, "'" + L->Name +
                            "' is not a generic struct: it takes no type "
                            "arguments");
    return CheckFieldsOnly();
  }
  if (S->isGeneric()) {
    if (S->Unsupported)
      return CheckFieldsOnly();
    auto *HintStruct = dyn_cast_or_null<StructType>(Hint);
    StructDecl *Inst = nullptr;
    bool FromHint = false;
    if (!L->TypeArgs.empty()) {
      std::vector<Type *> Args;
      bool Ok = true;
      for (const TypeRepr *R : L->TypeArgs) {
        Args.push_back(resolveGenericArg(R));
        Ok &= !Args.back()->isError();
      }
      if (Args.size() != S->Generics.size()) {
        Diags.error(L->Loc, "'" + L->Name + "' takes " +
                                Twine(S->Generics.size()) + " type argument" +
                                (S->Generics.size() == 1 ? "" : "s") + ", " +
                                Twine(Args.size()) + " given");
        Ok = false;
      }
      for (size_t I = 0; Ok && I != Args.size(); ++I)
        Ok = checkArgKind(L->TypeArgs[I]->Loc, S->Generics[I], Args[I], true);
      if (!Ok)
        return CheckFieldsOnly();
      Inst = Ctx.getStructInstance(S, std::move(Args));
    } else if (HintStruct && HintStruct->getDecl()->origin() == S) {
      // Validated where the type was written.
      Inst = HintStruct->getDecl();
      FromHint = true;
    } else {
      Deduction D;
      for (const GenericParam &P : S->Generics)
        D.Params.push_back(P.Ty);
      D.Bound.assign(D.Params.size(), nullptr);
      bool AnyError = false;
      for (auto &F : L->Fields) {
        FieldDecl *FD = S->findField(F.Name);
        if (!FD || FD->Ty->isError() || literalClass(F.Value) != LitClass::None)
          continue;
        Type *T = check(F.Value, FD->Ty->isDependent() ? nullptr : FD->Ty);
        AnyError |= T->isError();
        if (!T->isError())
          unify(FD->Ty, T, D);
      }
      if (AnyError)
        return CheckFieldsOnly();
      for (auto &F : L->Fields) {
        FieldDecl *FD = S->findField(F.Name);
        auto *TP = dyn_cast_or_null<TypeParamType>(FD ? FD->Ty : nullptr);
        LitClass C = literalClass(F.Value);
        if (TP && C != LitClass::None && !D.Bound[TP->getIndex()])
          D.Bound[TP->getIndex()] = literalDefault(C);
      }
      for (size_t I = 0; I != D.Params.size(); ++I)
        if (!D.Bound[I]) {
          Diags.error(L->Loc,
                      Twine("cannot deduce the ") +
                          (D.Params[I]->isValueParam() ? "value" : "type") +
                          " parameter '" + D.Params[I]->getName() +
                          "' of struct '" + L->Name + "'; write it, as in '" +
                          L->Name + "::<...> { ... }'");
          return CheckFieldsOnly();
        }
      Inst = Ctx.getStructInstance(S, D.Bound);
    }
    if (!FromHint && (!checkInstanceWhere(L->Loc, S, Inst->TypeArgs) ||
                      !checkTypeValid(L->Loc, Inst->Ty)))
      return CheckFieldsOnly();
    S = Inst;
  }
  L->Struct = S;
  std::set<llvm::StringRef> Seen;
  for (auto &F : L->Fields) {
    FieldDecl *FD = S->findField(F.Name);
    if (!FD) {
      Diags.error(F.Loc,
                  "no field '" + F.Name + "' in struct '" + L->Name + "'");
      check(F.Value, nullptr);
    } else if (!Seen.insert(F.Name).second) {
      Diags.error(F.Loc, "field '" + F.Name + "' is initialized twice");
      check(F.Value, nullptr);
    } else {
      if (fieldHidden(S, FD, F.Loc))
        Diags.error(F.Loc, "the field '" + F.Name + "' of struct '" + L->Name +
                               "' is private to " + privateTo(S));
      expectType(F.Value, FD->Ty);
    }
  }
  for (FieldDecl *FD : S->Fields)
    if (!Seen.count(FD->Name))
      Diags.error(L->Loc, "missing field '" + FD->Name +
                              "' in initializer of '" + L->Name + "'");
  return S->Ty;
}

/// The enum whose variant the path \p P names, \p G or, when it is
/// generic, its instance: the one the path spells (`Option::<f64>::None`),
/// else the one expected, else the one the values \p Call gives tell. Null
/// after an error.
EnumDecl *Sema::variantEnum(PathExpr *P, EnumDecl *G, unsigned Index,
                            Type *Hint, CallExpr *Call) {
  auto CheckRest = [&] {
    if (Call)
      for (Expr *A : Call->Args)
        if (!A->Ty || literalClass(A) != LitClass::None)
          check(A, nullptr);
    return nullptr;
  };
  if (P->QualRepr) {
    // Says what is wrong when the enum takes no arguments.
    Type *T = resolveType(P->QualRepr);
    if (auto *ET = dyn_cast<EnumType>(T))
      return ET->getDecl();
    return CheckRest();
  }
  if (!G->isGeneric())
    return G;
  if (G->Unsupported)
    return CheckRest();
  EnumDecl *D = nullptr;
  auto *HE = dyn_cast_or_null<EnumType>(Hint);
  if (HE && HE->getDecl()->origin() == G) {
    // Validated where the type was written.
    return HE->getDecl();
  }
  Deduction Dd;
  for (const GenericParam &GP : G->Generics)
    Dd.Params.push_back(GP.Ty);
  Dd.Bound.assign(Dd.Params.size(), nullptr);
  const EnumDecl::Variant &V = G->Variants[Index];
  if (Call && Call->Args.size() == V.Payload.size()) {
    bool AnyError = false;
    for (size_t I = 0; I != Call->Args.size(); ++I) {
      Expr *A = Call->Args[I];
      Type *PT = V.Payload[I];
      if (PT->isError() || literalClass(A) != LitClass::None)
        continue;
      Type *T = check(A, argumentHint(PT));
      AnyError |= T->isError();
      if (!T->isError())
        unify(PT, T, Dd);
    }
    if (AnyError)
      return CheckRest();
    for (size_t I = 0; I != Call->Args.size(); ++I) {
      auto *TP = dyn_cast<TypeParamType>(V.Payload[I]);
      LitClass C = literalClass(Call->Args[I]);
      if (TP && C != LitClass::None && TP->getIndex() < Dd.Bound.size() &&
          Dd.Params[TP->getIndex()] == TP && !Dd.Bound[TP->getIndex()])
        Dd.Bound[TP->getIndex()] = literalDefault(C);
    }
  }
  for (size_t I = 0; I != Dd.Params.size(); ++I)
    if (!Dd.Bound[I]) {
      Diags.error(P->Loc,
                  Twine("cannot deduce the ") +
                      (Dd.Params[I]->isValueParam() ? "value" : "type") +
                      " parameter '" + Dd.Params[I]->getName() + "' of enum '" +
                      G->Name + "'; write it, as in '" + G->Name +
                      "::<...>::" + P->Name + "', or give the value a type");
      return CheckRest();
    }
  D = Ctx.getEnumInstance(G, Dd.Bound);
  if (!checkInstanceWhere(P->Loc, G, D->TypeArgs) ||
      !checkTypeValid(P->Loc, D->Ty))
    return CheckRest();
  return D;
}

/// `Shape::Rect(w, h)`: the value of a variant, made of what it carries
/// (plan §3.12).
Type *Sema::checkVariant(CallExpr *E, PathExpr *Path, Type *Hint) {
  EnumDecl *G = Enums[Path->Qualifier];
  unsigned Index = G->findVariant(Path->Name);
  size_t N = G->Variants[Index].PayloadReprs.size();
  if (N == 0 || N != E->Args.size() || !Path->TypeArgs.empty()) {
    std::string Of =
        ("variant '" + Path->Name + "' of '" + G->Name + "'").str();
    if (!Path->TypeArgs.empty())
      Diags.error(Path->NameLoc, Of + " takes no type arguments");
    else if (N == 0)
      Diags.error(E->Loc, Of + " carries no value: write '" + G->Name +
                              "::" + Path->Name + "'");
    else
      Diags.error(E->Loc, Of + " carries " + Twine(N) +
                              (N == 1 ? " value, " : " values, ") +
                              Twine(E->Args.size()) + " given");
    Diags.note(G->Variants[Index].Loc, "declared here");
    for (Expr *A : E->Args)
      check(A, nullptr);
    return Ctx.getError();
  }
  EnumDecl *D = variantEnum(Path, G, Index, Hint, E);
  if (!D)
    return Ctx.getError();
  Path->Enum = D;
  Path->Variant = Index;
  for (size_t I = 0; I != N; ++I)
    expectType(E->Args[I], D->Variants[Index].Payload[I]);
  if (inConst()) {
    Diags.error(E->Loc,
                Twine("an enum with payloads is not supported yet in ") +
                    constContext());
    return Ctx.getError();
  }
  E->VariantOf = D;
  E->Variant = Index;
  return D->Ty;
}

//===----------------------------------------------------------------------===//
// Calls and overload resolution
//===----------------------------------------------------------------------===//

/// Checks the arguments of a call to \p F, the only candidate, and reports
/// mismatches.
bool Sema::checkArgs(CallExpr *E, FunctionDecl *F) {
  size_t NumParams = F->Params.size();
  if (E->Args.size() < NumParams ||
      (E->Args.size() > NumParams && !F->IsVariadic)) {
    Diags.error(E->Loc,
                "function '" + F->Name + "' expects " + Twine(NumParams) +
                    (F->IsVariadic ? " or more" : "") +
                    (NumParams == 1 && !F->IsVariadic ? " argument, "
                                                      : " arguments, ") +
                    Twine(E->Args.size()) + " given");
    Diags.note(F->Loc, "declared here");
    for (Expr *A : E->Args)
      check(A, nullptr);
    return false;
  }
  bool Ok = true;
  for (size_t I = 0; I != E->Args.size(); ++I) {
    if (I < NumParams) {
      Ok &= expectArg(E->Args[I], F->Params[I]->Ty);
      continue;
    }
    // Variadic part: C default promotions are not applied implicitly. A
    // string literal is the `char *` of C there.
    auto Literal = [](auto &&Self, const Expr *A) -> bool {
      A = ignoreParens(A);
      if (const auto *T = dyn_cast<TernaryExpr>(A))
        return Self(Self, T->Then) && Self(Self, T->Else);
      return isa<StringLitExpr>(A);
    };
    Type *T = check(E->Args[I], Literal(Literal, E->Args[I])
                                    ? Ctx.getPointer(Ctx.getU8(), false)
                                    : nullptr);
    auto *B = dyn_cast<BuiltinType>(T);
    bool Passable =
        T->isError() || T->isPointer() || T->isReference() ||
        (B && B->getBitWidth() >= 32 && B != Ctx.getBuiltin(BuiltinType::F32));
    if (!Passable) {
      Diags.error(E->Args[I]->Loc, "cannot pass " + quote(T) +
                                       " to a variadic function; cast it "
                                       "to a 32-bit or 64-bit type");
      Ok = false;
    }
  }
  return Ok;
}

std::vector<FunctionDecl *> Sema::visibleFunctions(llvm::StringRef Name) const {
  std::vector<FunctionDecl *> Result;
  auto Free = Functions.find(Name);
  if (Free != Functions.end())
    Result = Free->second;
  auto InImpl = Methods.find(Name);
  if (InImpl != Methods.end())
    Result.insert(Result.end(), InImpl->second.begin(), InImpl->second.end());
  dropHidden(Result);
  // What the concepts of the type parameters in scope require.
  std::vector<FunctionDecl *> Required = slotsNamed(Name, nullptr, false);
  Result.insert(Result.end(), Required.begin(), Required.end());
  return Result;
}

/// Operands of an operator are borrowed implicitly: with
/// `fn operator+(a: &M, b: &M)`, `x + y` passes `&x` and `&y`. A `&mut`
/// parameter needs a mutable place; a `&` one also takes a temporary.
bool Sema::canAutoRef(const Expr *Arg, Type *Param) const {
  auto *R = dyn_cast<ReferenceType>(Param);
  if (!R || R->getPointee() != Arg->Ty)
    return false;
  return !R->isMut() || Arg == ElementPlace ||
         classifyPlace(Arg) == PlaceKind::Mutable;
}

/// Whether `x.f(...)` passes `&x` or `&mut x` (plan §3.7, D62): the
/// receiver \p Recv is a place, no function among \p Candidates takes it
/// as it is, and one takes a reference to it. \p Mut when all those that
/// do want a `&mut`.
bool Sema::borrowsReceiver(const Expr *Recv,
                           llvm::ArrayRef<FunctionDecl *> Candidates,
                           size_t NumArgs, bool &Mut) {
  Type *T = Recv->Ty;
  if (!T || T->isError() || isa<ReferenceType>(T))
    return false;
  // A temporary is lent too (D88), but only to read: what is written to
  // it would be lost.
  bool IsTemp = classifyPlace(Recv) == PlaceKind::NotPlace;
  if (IsTemp) {
    auto *N = dyn_cast<NameExpr>(ignoreParens(Recv));
    if ((N && N->Const) || T->isVoid() || !TryList || !TempList)
      return false;
  }
  bool Shared = false, Unique = false;
  for (FunctionDecl *F : Candidates) {
    if (F->Params.size() != NumArgs || F->IsVariadic || !F->Params[0]->Ty)
      continue;
    auto Takes = [&](Type *P) {
      // A type that names no parameter of the function is compared as it
      // is: `fn f<A>(x: &P, a: A)` takes a `&P`, not a `P`.
      if (!F->isGeneric() || !P->isDependent()) {
        bool NeedsMut;
        return isCoercible(T, P) || canViewArg(Recv, P, NeedsMut);
      }
      Deduction D;
      for (const GenericParam &G : F->Generics)
        D.Params.push_back(G.Ty);
      D.Bound.assign(D.Params.size(), nullptr);
      return unify(P, T, D);
    };
    Type *P = F->Params[0]->Ty;
    if (Takes(P))
      return false;
    if (auto *R = dyn_cast<ReferenceType>(P); R && Takes(R->getPointee()))
      (R->isMut() ? Unique : Shared) = true;
  }
  Mut = !Shared;
  if (IsTemp)
    return Shared;
  return Shared || Unique;
}

/// Picks the candidate that \p Args call. With no implicit numeric
/// conversion, a candidate is viable when each argument has exactly the
/// parameter type (or coerces by dropping `mut`). Only unsuffixed literals
/// are flexible; a candidate that takes them at their default type is
/// preferred. Returns null, after a diagnostic if \p Diagnose is set or the
/// call is ambiguous.
FunctionDecl *Sema::resolveOverload(SourceLoc Loc, llvm::StringRef Name,
                                    llvm::ArrayRef<FunctionDecl *> Candidates,
                                    std::vector<Expr *> &Args, bool AutoRef,
                                    bool Diagnose) {
  std::vector<LitClass> Classes;
  bool AnyError = false;
  for (Expr *A : Args) {
    Classes.push_back(literalClass(A));
    if (Classes.back() == LitClass::None) {
      if (!A->Ty)
        check(A, nullptr);
      AnyError |= A->Ty->isError();
    }
  }
  auto CheckLiterals = [&] {
    for (size_t I = 0; I != Args.size(); ++I)
      if (Classes[I] != LitClass::None)
        check(Args[I], nullptr);
  };
  if (AnyError) {
    CheckLiterals();
    return nullptr;
  }

  FunctionDecl *Best = nullptr;
  unsigned BestCost = ~0u;
  bool Ambiguous = false;
  for (FunctionDecl *F : Candidates) {
    if (F->Params.size() != Args.size() || F->IsVariadic)
      continue;
    unsigned Cost = 0;
    bool Viable = true;
    for (size_t I = 0; I != Args.size() && Viable; ++I) {
      Type *P = F->Params[I]->Ty;
      if (Classes[I] == LitClass::Int) {
        Viable = P->isInteger();
        Cost += P != Ctx.getISize();
      } else if (Classes[I] == LitClass::Float) {
        Viable = P->isFloat();
        Cost += P != Ctx.getF64();
      } else if (Classes[I] == LitClass::Str) {
        Viable = literalFits(LitClass::Str, P);
        Cost += P != StrTy;
      } else if (isCoercible(Args[I]->Ty, P)) {
        // One for a dropped `mut`, one for a layout that is forgotten: the
        // overload that keeps more of the argument wins.
        auto *FV = dyn_cast<ViewType>(Args[I]->Ty);
        auto *TV = dyn_cast<ViewType>(P);
        if (FV && TV)
          Cost += (FV->isMut() != TV->isMut()) +
                  (FV->getLayout() != TV->getLayout());
        else
          Cost += Args[I]->Ty != P;
      } else if (bool NeedsMut; canViewArg(Args[I], P, NeedsMut)) {
        Cost += 1;
      } else {
        // Between `&mut T` and `&T` overloads, a mutable place takes the
        // first, as a `&mut` argument would.
        Viable = AutoRef && canAutoRef(Args[I], P);
        Cost += cast_or_null<ReferenceType>(Viable ? P : nullptr) &&
                        cast<ReferenceType>(P)->isMut()
                    ? 1
                    : 2;
      }
    }
    if (!Viable)
      continue;
    if (Cost < BestCost) {
      Best = F;
      BestCost = Cost;
      Ambiguous = false;
    } else if (Cost == BestCost) {
      Ambiguous = true;
    }
  }
  if (!Best && !Diagnose)
    return nullptr;
  if (!Best || Ambiguous) {
    CheckLiterals();
    std::string Types;
    for (size_t I = 0; I != Args.size(); ++I)
      Types += (I ? ", " : "") + Args[I]->Ty->str();
    Diags.error(Loc, Twine(Best ? "ambiguous call to '" : "no overload of '") +
                         Name + (Best ? "' with" : "' accepts") +
                         " arguments (" + Types + ")");
    for (FunctionDecl *F : Candidates)
      Diags.note(F->Loc, "candidate: " + F->Ty->str());
    return nullptr;
  }
  for (size_t I = 0; I != Args.size(); ++I)
    if (Classes[I] != LitClass::None)
      check(Args[I], Best->Params[I]->Ty);
  return Best;
}

/// A literal takes its type from its context.
static bool isNumericLiteral(const Expr *E) {
  if (const auto *U = dyn_cast<UnaryExpr>(E))
    if (U->Op == UnaryOp::Neg)
      E = U->Sub;
  return isa<IntLitExpr>(E) || isa<FloatLitExpr>(E);
}

/// Whether \p T is a type parameter that stands for a number of the
/// language, which `min` and `max` then take.
bool Sema::isNumberParam(Type *T) {
  auto It = PreludeConcepts.find("Extremes");
  std::string Why;
  SourceLoc WhyLoc;
  return (isa<TypeParamType>(T) || isa<AssocType>(T)) &&
         It != PreludeConcepts.end() && satisfies(T, It->second, Why, WhyLoc);
}

/// A function of `math`: every argument has the type of the result. That
/// type is the one of the first argument that is not a literal, else the
/// expected one, else the default of the first literal.
Type *Sema::checkMath(CallExpr *E, MathFn Fn, Type *Hint) {
  E->Builtin = BuiltinFn::Math;
  E->Math = Fn;
  llvm::StringRef Name = Fn.getName();
  // Only the functions IEEE 754 rounds exactly: the others would give at
  // compile time the result of the libm of the compiler.
  if (inConst() && !Fn.isConst())
    Diags.error(E->Loc,
                "'" + Name + "' is not supported yet in " + constContext());
  if (E->Args.size() != Fn.getArity()) {
    Diags.error(E->Loc, "'" + Name + "' expects " + Twine(Fn.getArity()) +
                            " argument" + (Fn.getArity() == 1 ? "" : "s") +
                            ", " + Twine(E->Args.size()) + " given");
    for (Expr *A : E->Args)
      check(A, nullptr);
    return Ctx.getError();
  }
  Type *T = nullptr;
  Expr *From = nullptr;
  for (Expr *A : E->Args)
    if (!isNumericLiteral(A)) {
      From = A;
      T = check(A, nullptr);
      break;
    }
  if (!T) {
    From = E->Args[0];
    T = check(From, Hint && Hint->isNumeric() ? Hint : nullptr);
  }
  bool OK = true;
  if (T->isError()) {
    OK = false;
  } else {
    bool IntOK = Fn == MathFn::Min || Fn == MathFn::Max ||
                 (Fn == MathFn::Abs && T->isSignedInteger());
    if (!T->isFloat() && !(T->isInteger() && IntOK) &&
        !((Fn == MathFn::Min || Fn == MathFn::Max) && isNumberParam(T))) {
      const char *Wanted = Fn == MathFn::Min || Fn == MathFn::Max ? "a numeric"
                           : Fn == MathFn::Abs
                               ? "a floating-point or signed integer"
                               : "a floating-point";
      Diags.error(From->Loc, "'" + Name + "' expects " + Wanted +
                                 " argument, got " + quote(T));
      OK = false;
    }
  }
  for (Expr *A : E->Args)
    if (A != From) {
      if (OK)
        OK &= expectType(A, T);
      else
        check(A, nullptr);
    }
  return OK ? T : Ctx.getError();
}

/// A function named where a value is expected: a pointer to it (plan
/// §3.8). Among overloads, the expected type chooses.
Type *Sema::checkFunctionValue(SourceLoc Loc, llvm::StringRef Name,
                               llvm::ArrayRef<FunctionDecl *> Candidates,
                               Type *Hint, FunctionDecl *&Chosen,
                               const std::vector<TypeRepr *> &Written,
                               std::vector<Type *> &TypeArgs, Type *QualTy) {
  // The functions of the program first: those of the library of the same
  // name are not what the name says there.
  std::vector<FunctionDecl *> Own;
  for (FunctionDecl *C : Candidates)
    if (!C->Loc.isPrelude() || C->SlotConcept)
      Own.push_back(C);
  if (!Own.empty() && Own.size() != Candidates.size())
    Candidates = Own;
  FunctionDecl *F = nullptr;
  if (Candidates.size() == 1) {
    F = Candidates[0];
  } else {
    for (FunctionDecl *C : Candidates)
      if (C->Ty == Hint)
        F = C;
    if (!F) {
      Diags.error(Loc, "'" + Name +
                           "' is overloaded: the context must say "
                           "which function is meant, as in "
                           "'let f: fn(...) -> ... = " +
                           Name + ";'");
      for (FunctionDecl *C : Candidates)
        Diags.note(C->Loc, "candidate: " + C->Ty->str());
      return Ctx.getError();
    }
  }
  if (F->Ty->isError())
    return Ctx.getError();
  if (!F->isGeneric() && !Written.empty()) {
    Diags.error(Loc, "'" + Name +
                         "' is not a generic function: it takes no type "
                         "arguments");
    return Ctx.getError();
  }
  Type *Ty = F->Ty;
  if (F->isGeneric()) {
    // One of its instances: the type arguments are written, `id::<i32>`,
    // or come from the function type the context expects.
    std::vector<Type *> Explicit;
    bool Ok = true;
    for (const TypeRepr *R : Written) {
      Explicit.push_back(resolveGenericArg(R));
      Ok &= !Explicit.back()->isError();
    }
    if (!Ok)
      return Ctx.getError();
    auto *Use = Ctx.make<CallExpr>(Loc, nullptr, std::vector<Expr *>());
    std::vector<Type *> Bound;
    if (!deduce(Use, Name, F, QualTy, Explicit,
                dyn_cast_or_null<FunctionType>(Hint), /*Diagnose=*/true, Bound,
                /*AsValue=*/true))
      return Ctx.getError();
    Ty = Ctx.substitute(F->Ty, ASTContext::makeTypeMap(F->Generics, Bound));
    TypeArgs = std::move(Bound);
  }
  if (F->IsVariadic) {
    Diags.error(Loc, "using the variadic function '" + Name +
                         "' as a value is not supported yet");
    return Ctx.getError();
  }
  if (F->IsDestructor) {
    Diags.error(Loc, "a destructor cannot be used as a value");
    return Ctx.getError();
  }
  // Calling it through the pointer would escape the check of the call.
  if (F->IsFortran) {
    Diags.error(Loc, "using the Fortran procedure '" + Name +
                         "' as a value is not supported yet");
    return Ctx.getError();
  }
  // The function of that name and type is a thunk away.
  if (F->PassesComplex) {
    Diags.error(Loc, "using the function '" + Name +
                         "', which passes a complex number by value to C, as "
                         "a value is not supported yet");
    return Ctx.getError();
  }
  if ((F->IsExternC && !F->Body && !F->IsImported) || F->IsCWrapper)
    requireUnsafe(Loc, "using the extern function '" + Name + "' as a value");
  Chosen = F;
  return Ty;
}

/// `f(args)` where `f` is a value of a function type.
Type *Sema::checkIndirectCall(CallExpr *E, Type *CalleeTy) {
  // Through references, as for a callable type parameter: `f(x)` with
  // `f: &closure` or `f: &fn(...)` is `(*f)(x)`.
  while (auto *RT = dyn_cast<ReferenceType>(CalleeTy)) {
    Type *To = RT->getPointee();
    auto *ST = dyn_cast<StructType>(To);
    if (!isa<FunctionType>(To) && !isa<ReferenceType>(To) &&
        !(ST && ST->getDecl()->ClosureOf))
      break;
    auto *D = Ctx.make<DerefExpr>(E->Callee->Loc, E->Callee);
    D->Ty = To;
    E->Callee = D;
    CalleeTy = To;
  }
  auto *FT = dyn_cast<FunctionType>(CalleeTy);
  // A closure is called directly: its type tells which lambda made it.
  LambdaExpr *Closure = nullptr;
  if (auto *S = dyn_cast<StructType>(CalleeTy))
    if ((Closure = S->getDecl()->ClosureOf))
      FT = Closure->Fn->Ty;
  // A type parameter is called as its constraint says (plan §3.8), also
  // through references: `f: &F` is how a callable is lent.
  auto *TP = dyn_cast<TypeParamType>(stripReferences(CalleeTy));
  if (TP)
    FT = Env.callable(TP);
  if (!FT) {
    if (!CalleeTy->isError())
      Diags.error(E->Loc,
                  "a value of type " + quote(CalleeTy) + " cannot be called");
    if (TP)
      Diags.note(E->Loc, "a type parameter is callable with a constraint "
                         "such as 'where " +
                             TP->getName() + ": fn(...) -> ...'");
    for (Expr *A : E->Args)
      check(A, nullptr);
    return Ctx.getError();
  }
  E->IsIndirect = !Closure && !TP;
  E->CallableSig = TP ? FT : nullptr;
  E->Closure = Closure;
  size_t NumParams = FT->getParams().size();
  if (E->Args.size() != NumParams) {
    Diags.error(E->Loc, "a " + quote(FT) + " expects " + Twine(NumParams) +
                            (NumParams == 1 ? " argument, " : " arguments, ") +
                            Twine(E->Args.size()) + " given");
    for (Expr *A : E->Args)
      check(A, nullptr);
    return Ctx.getError();
  }
  for (size_t I = 0; I != NumParams; ++I)
    expectArg(E->Args[I], FT->getParams()[I]);
  return FT->getResult();
}

/// Whether \p Path is a function that the library gives to `Array<T, R>`:
/// `Array::<f64, 2>::like` (D101).
bool Sema::ofLibraryArray(const PathExpr *Path) {
  Type *T = resolveType(Path->QualRepr);
  return isa<HeapArrayType>(T) &&
         GenericImplFunctions.count({genericOf(T), Path->Name});
}

/// `Array::<T, R>::new(n0, ...)`: one extent per dimension, or an array of
/// them.
Type *Sema::checkArrayNew(CallExpr *E, PathExpr *Path) {
  Type *T = resolveType(Path->QualRepr);
  auto *V = dyn_cast<ViewType>(T);
  // `View::<T, R>::from_raw(p, n0, ...)`: the view of memory that the
  // program vouches for, as that of a C caller (plan §3.6).
  // `from_raw_strides(p, n0, ..., s1, ...)` also gives the strides the
  // layout keeps: the `lda` of a block of a matrix of Fortran.
  bool WithStrides = V && Path->Name == "from_raw_strides";
  bool FromRaw = V && (Path->Name == "from_raw" || WithStrides);
  Type *PtrTy = nullptr;
  // The extents, in one array of them (D101): `new(extents(v))`, the only
  // way when the rank is a parameter.
  bool InArray = false;
  auto *Made = dyn_cast<DescriptorType>(T);
  for (size_t I = 0; I != E->Args.size(); ++I) {
    if (!FromRaw && Path->Name != "new") {
      check(E->Args[I], nullptr);
      continue;
    }
    if (FromRaw && I == 0) {
      PtrTy = check(E->Args[0], nullptr);
      continue;
    }
    if (Made && !WithStrides && E->Args.size() == (FromRaw ? 2 : 1)) {
      Type *Rank = Ctx.rankValue(Made);
      Type *All = Ctx.getArrayOfSize(Ctx.getISize(), Rank);
      bool One = !Made->getRankParam() && Made->getRank() == 1;
      Type *Got = check(E->Args[I], One ? Ctx.getISize() : All);
      if (Got->isError())
        return Got;
      if (isa<ArrayType>(Got)) {
        if (Got != All) {
          mismatch(E->Args[I], All, Got);
          return Ctx.getError();
        }
        InArray = true;
      } else if (!isCoercible(Got, Ctx.getISize())) {
        mismatch(E->Args[I], Ctx.getISize(), Got);
      }
      continue;
    }
    expectType(E->Args[I], Ctx.getISize());
  }
  if (T->isError())
    return T;
  if (FromRaw) {
    requireUnsafe(E->Loc, "making a view from a raw pointer");
    if (inConst()) {
      Diags.error(E->Loc,
                  "'" + Path->Name + "' is not supported in " + constContext());
      return Ctx.getError();
    }
    if (V->getRankParam() && !InArray) {
      Diags.error(E->Loc, "'" + Path->Name + "' of " + quote(T) +
                              ", whose rank is a generic parameter, cannot "
                              "list its extents: 'from_raw(p, extents(v))' "
                              "takes those of an array or a view of that "
                              "rank");
      return Ctx.getError();
    }
    unsigned NumStrides = !WithStrides     ? 0
                          : V->isStrided() ? V->getRank()
                                           : V->getRank() - 1;
    if (!InArray && E->Args.size() != 1 + V->getRank() + NumStrides) {
      Diags.error(
          E->Loc,
          "'" + Path->Name + "' of " + quote(T) + " expects a pointer and " +
              Twine(V->getRank()) +
              (V->getRank() == 1 ? " extent" : " extents") +
              (!WithStrides ? ", "
               : NumStrides == 1
                   ? ", then 1 stride, "
                   : ", then " + Twine(NumStrides) + " strides, ") +
              Twine(E->Args.size()) +
              (E->Args.size() == 1 ? " argument given" : " arguments given"));
      return Ctx.getError();
    }
    if (PtrTy->isError())
      return PtrTy;
    auto *P = dyn_cast<PointerType>(PtrTy);
    if (!P || P->getPointee() != V->getElement() ||
        (V->isMut() && !P->isMut())) {
      Diags.error(E->Args[0]->Loc,
                  "expected " +
                      quote(Ctx.getPointer(V->getElement(), V->isMut())) +
                      ", found " + quote(PtrTy));
      return Ctx.getError();
    }
    for (size_t I = 1; I != E->Args.size(); ++I)
      if (auto C = evalConstInt(E->Args[I]); C && *C < 0)
        Diags.error(E->Args[I]->Loc,
                    Twine(I <= V->getRank() ? "extent " : "stride ") +
                        Twine(*C) + " is negative");
    E->Builtin =
        WithStrides ? BuiltinFn::ViewFromRawStrides : BuiltinFn::ViewFromRaw;
    return T;
  }
  auto *A = dyn_cast<HeapArrayType>(T);
  if (!A || Path->Name != "new") {
    Diags.error(Path->NameLoc,
                "no function '" + Path->Name + "' in " + quote(T) +
                    (A   ? "; an array is created by 'new' or by 'like'"
                     : V ? "; a view is made from an array, or from a raw "
                           "pointer by 'from_raw' or 'from_raw_strides'"
                         : "; a view is made from an array"));
    return Ctx.getError();
  }
  if (InArray) {
    E->Builtin = BuiltinFn::ArrayNew;
    return T;
  }
  if (A->getRankParam()) {
    Diags.error(E->Loc, "'new' of " + quote(T) +
                            ", whose rank is a generic parameter, cannot "
                            "list its extents: 'like(v)' takes those of an "
                            "array or a view of that rank");
    return Ctx.getError();
  }
  if (E->Args.size() != A->getRank()) {
    Diags.error(E->Loc, "'new' of " + quote(T) + " expects " +
                            Twine(A->getRank()) +
                            (A->getRank() == 1 ? " extent, " : " extents, ") +
                            Twine(E->Args.size()) + " given");
    return Ctx.getError();
  }
  for (Expr *Arg : E->Args)
    if (auto C = evalConstInt(Arg); C && *C < 0)
      Diags.error(Arg->Loc, "extent " + Twine(*C) + " is negative");
  E->Builtin = BuiltinFn::ArrayNew;
  return T;
}

bool Sema::temporaryArray(Expr *Base, bool &Held) {
  Held = false;
  if (!Base->Ty || !isa<HeapArrayType>(Base->Ty) ||
      classifyPlace(Base) != PlaceKind::NotPlace)
    return false;
  if (TryList && HeldList && CurFn && !inConst()) {
    // `make().c.view()`: the whole value is kept, and its field read.
    Expr *Root = ignoreParens(Base);
    while (auto *F = dyn_cast<FieldExpr>(Root))
      Root = ignoreParens(F->Base);
    Held = true;
    Root->HeldTemp = true;
    HeldList->push_back(Root);
  }
  return true;
}

/// `len`, `extent`, `view`, `view_mut` and `split_at` of an array or a
/// view; the receiver is used in place, not moved.
Type *Sema::checkDescriptorMethod(CallExpr *E, FieldExpr *Callee,
                                  DescriptorType *D) {
  llvm::StringRef Name = Callee->Name;
  unsigned Expected =
      Name == "extent" || Name == "split_at" || Name == "stride" ? 1 : 0;
  // `x.split_at(k, d)` cuts along dimension `d`.
  if (Name == "split_at" && E->Args.size() == 2)
    Expected = 2;
  if (E->Args.size() != Expected) {
    Diags.error(E->Loc, "'" + Name + "' expects " + Twine(Expected) +
                            (Expected == 1 ? " argument, " : " arguments, ") +
                            Twine(E->Args.size()) + " given");
    for (Expr *A : E->Args)
      check(A, nullptr);
    return Ctx.getError();
  }
  auto *V = dyn_cast<ViewType>(D);
  // A temporary array is read in place from a variable made for it (D88);
  // what would write to it, or leave a pointer into it, is refused.
  bool Held = false;
  bool Temporary = temporaryArray(Callee->Base, Held);
  if (Held &&
      (Name == "len" || Name == "extent" || Name == "stride" || Name == "view"))
    Temporary = false;
  if (Name == "len") {
    E->Builtin = BuiltinFn::Len;
    return Ctx.getISize();
  }
  if (Name == "extent" || Name == "stride") {
    // `stride(d)`: how many elements apart two neighbours along `d` are;
    // for the second dimension of a matrix, the `lda` of BLAS (plan §3.15).
    E->Builtin = Name == "extent" ? BuiltinFn::Extent : BuiltinFn::Stride;
    expectType(E->Args[0], Ctx.getISize());
    // With a rank that is a parameter, each instance has its own bound.
    if (auto C = evalConstInt(E->Args[0]);
        C && (*C < 0 || (!D->getRankParam() && *C >= int64_t(D->getRank()))))
      Diags.error(E->Args[0]->Loc, "dimension " + Twine(*C) +
                                       " is out of bounds for " + quote(D));
    return Ctx.getISize();
  }
  if (Name == "split_at") {
    expectType(E->Args[0], Ctx.getISize());
    if (auto C = evalConstInt(E->Args[0]); C && *C < 0)
      Diags.error(E->Args[0]->Loc, "position " + Twine(*C) + " is negative");
    E->SplitDim = D->getRank() - 1;
    if (E->Args.size() == 2) {
      // The type of the halves depends on it: a constant.
      expectType(E->Args[1], Ctx.getISize());
      auto Dim = evalConstInt(E->Args[1]);
      if (!Dim) {
        if (!E->Args[1]->Ty->isError())
          Diags.error(E->Args[1]->Loc,
                      "the dimension 'split_at' cuts must be a constant");
        return Ctx.getError();
      }
      // With a rank that is a parameter, each instance has its own bound.
      if (*Dim < 0 || (!D->getRankParam() && *Dim >= int64_t(D->getRank()))) {
        Diags.error(E->Args[1]->Loc, "dimension " + Twine(*Dim) +
                                         " is out of bounds for " + quote(D));
        return Ctx.getError();
      }
      E->SplitDim = unsigned(*Dim);
    }
  }
  if (Temporary) {
    Diags.error(E->Loc, Name.starts_with("as_")
                            ? "cannot take a pointer into a temporary array"
                            : "cannot take a view of a temporary array");
    return Ctx.getError();
  }
  if (Name == "split_at") {
    // The two halves are writable when the elements of the receiver are,
    // as for a sub-view. A cut along the last dimension keeps the layout;
    // along another, the halves have gaps (`Strided`).
    E->Builtin = BuiltinFn::SplitAt;
    bool Mut = V ? V->isMut() : isMutableContainer(Callee->Base);
    // The last dimension of each instance, or one that may not be it.
    if (D->getRankParam()) {
      E->SplitLast = E->Args.size() == 1;
      return Ctx.getSplit(
          cast<ViewType>(Ctx.getViewOf(D->getElement(), Mut, Ctx.rankValue(D),
                                       !E->SplitLast ? ViewLayout::Strided
                                       : V           ? V->getLayout()
                                                     : ViewLayout::ColMajor)));
    }
    ViewLayout Layout = E->SplitDim + 1 != D->getRank() ? ViewLayout::Strided
                        : V                             ? V->getLayout()
                                                        : ViewLayout::ColMajor;
    return Ctx.getSplit(
        Ctx.getView(D->getElement(), Mut, D->getRank(), Layout));
  }
  // The address of the first element, for C and Fortran: nothing follows
  // what is done through it.
  if (Name == "as_ptr") {
    E->Builtin = BuiltinFn::AsPtr;
    return Ctx.getPointer(D->getElement(), /*Mut=*/false);
  }
  if (Name == "view") {
    E->Builtin = BuiltinFn::View;
    return Ctx.getViewOf(D->getElement(), false, Ctx.rankValue(D),
                         V ? V->getLayout() : ViewLayout::ColMajor);
  }
  bool Ptr = Name == "as_mut_ptr";
  E->Builtin = Ptr ? BuiltinFn::AsMutPtr : BuiltinFn::ViewMut;
  if (V && !V->isMut()) {
    Diags.error(E->Loc, Twine("cannot make a mutable ") +
                            (Ptr ? "pointer" : "view") + " from a " + quote(V));
    return Ctx.getError();
  }
  if (!V && !isMutableContainer(Callee->Base)) {
    if (isa<ReferenceType>(Callee->Base->Ty))
      Diags.error(E->Loc, Twine("cannot make a mutable ") +
                              (Ptr ? "pointer" : "view") +
                              " through a '&' reference; it needs '&mut'");
    else
      requireMutablePlace(Callee->Base, /*IsAssignment=*/false);
    return Ctx.getError();
  }
  if (Ptr)
    return Ctx.getPointer(D->getElement(), /*Mut=*/true);
  return Ctx.getViewOf(D->getElement(), true, Ctx.rankValue(D),
                       V ? V->getLayout() : ViewLayout::ColMajor);
}

/// `clone(&x)` when neither the program nor a concept in scope has a
/// `clone` for the type: a copy of a value that is copied, a new `Array`
/// with the same elements (plan §3.5). Null when the call is not that.
Type *Sema::checkBuiltinClone(CallExpr *E) {
  unsigned Before = Diags.getNumErrors();
  Type *ArgTy = check(E->Args[0], nullptr);
  // An argument with an error is not checked again as that of a function.
  if (ArgTy->isError() || Diags.getNumErrors() != Before)
    return Ctx.getError();
  auto *R = dyn_cast<ReferenceType>(ArgTy);
  if (!R)
    return nullptr;
  Type *X = R->getPointee();
  if (!isa<HeapArrayType>(X) && (X->isMoveOnly() || X->isError()))
    return nullptr;
  auto Takes = [&](const FunctionDecl *F) {
    return F->Ty && F->Ty->getParams().size() == 1 &&
           stripReferences(F->Ty->getParams()[0]) == X;
  };
  if (auto It = Functions.find("clone"); It != Functions.end())
    if (llvm::any_of(It->second, Takes))
      return nullptr;
  if (llvm::any_of(slotsNamed("clone", nullptr, false), Takes))
    return nullptr;
  if (inConst() && isa<HeapArrayType>(X)) {
    Diags.error(E->Loc, Twine("the clone of an array is not supported in ") +
                            constContext());
    return Ctx.getError();
  }
  E->Builtin = BuiltinFn::Clone;
  return X;
}

Type *Sema::checkCall(CallExpr *E, Type *Hint) {
  Expr *Callee = ignoreParens(E->Callee);
  auto CheckArgsOnly = [&] {
    for (Expr *A : E->Args)
      check(A, nullptr);
    return Ctx.getError();
  };

  // The hole of an interpolated string (D83): a place is written through
  // a reference, so that a `String` named there is not moved; another
  // value is given to the function that takes it.
  if (E->FmtHole && E->Args.size() == 4) {
    E->FmtHole = false;
    Expr *V = E->Args[1];
    Type *T = check(V, nullptr);
    if (T->isError() || T->isVoid()) {
      if (T->isVoid())
        Diags.error(V->Loc, "the hole of an interpolated string needs a "
                            "value: this expression has none");
      check(E->Args[0], nullptr);
      return Ctx.getError();
    }
    if (Type *U = stripReferences(T); FormatConcept && U != StrTy) {
      std::string Why;
      SourceLoc WhyLoc;
      if (!satisfies(U, FormatConcept, Why, WhyLoc)) {
        Diags.error(V->Loc, "a value of type " + quote(U) +
                                " cannot be written in a string: the type "
                                "has no 'impl Format<" +
                                U->str() + "> for " + U->str() + "'");
        check(E->Args[0], nullptr);
        return Ctx.getError();
      }
    }
    // The format of a type of the language is known here: a letter and a
    // number of digits. That of another type is its `fmt`'s to read.
    if (auto *Spec = dyn_cast<StringLitExpr>(E->Args[3])) {
      Type *U = stripReferences(T);
      llvm::StringRef Letters;
      bool Known = true;
      if (U->isInteger())
        Letters = "DdXxBb";
      else if (U->isFloat())
        Letters = "FfEeGg";
      else if (U != StrTy && !U->isBool() &&
               !(isa<StructType>(U) &&
                 cast<StructType>(U)->getDecl()->Name == "String" &&
                 cast<StructType>(U)->getDecl()->Loc.isPrelude()))
        Known = false;
      llvm::StringRef F = Spec->Value;
      if (Known && !F.empty() &&
          (!Letters.contains(F[0]) || F.size() > 3 ||
           !llvm::all_of(F.drop_front(),
                         [](char C) { return C >= '0' && C <= '9'; }))) {
        Diags.error(
            V->Loc,
            "unknown format '" + F + "' for a value of type " + quote(U) +
                (U->isInteger()
                     ? ": an integer takes 'D', 'X', 'x' or 'B', and "
                       "a least number of digits, as in '{n:X8}'"
                 : U->isFloat() ? ": a float takes 'F', 'E', 'e', 'G' or "
                                  "'g', and a number of digits, as in "
                                  "'{x:F3}'"
                                : ": this type takes none"));
        check(E->Args[0], nullptr);
        return Ctx.getError();
      }
    }
    if (!isa<ReferenceType>(T)) {
      if (classifyPlace(V) != PlaceKind::NotPlace)
        E->Args[1] = Ctx.make<AddrOfExpr>(V->Loc, /*Mut=*/false, V);
      else if (auto *N = dyn_cast<NameExpr>(Callee))
        N->Name = "__fmt_val";
    }
  }

  std::vector<FunctionDecl *> Candidates;
  llvm::StringRef Name;
  // The type that qualifies the callee with its arguments, `S::<i32>::f`,
  // and the type arguments of the function, `f::<i32>`.
  Type *QualTy = nullptr;
  const std::vector<TypeRepr *> *TypeArgs = nullptr;
  // `(x.f)(y)` calls the field `f`, a function value; `x.f(y)` is always
  // `f(x, y)`.
  if (isa<ParenExpr>(E->Callee) && isa<FieldExpr>(Callee) && !E->IsMethodCall)
    return checkIndirectCall(E, check(E->Callee, nullptr));
  if (auto *Field = dyn_cast<FieldExpr>(Callee)) {
    // `x.f(y)` is `f(x, y)` (plan §3.7). The functions of impl blocks are
    // candidates too, whatever their type.
    // An expression can be checked twice (first for its type, then against
    // an expected one): the receiver moves to the arguments only once.
    if (Field->Name == "len" || Field->Name == "extent")
      FusedRead = ignoreParens(Field->Base);
    Type *BaseTy =
        E->IsMethodCall ? Field->Base->Ty : check(Field->Base, nullptr);
    if (BaseTy->isError())
      return CheckArgsOnly();
    Name = Field->Name;
    if (Ctx.isCompletion(Name)) {
      completeMember(Field->Base);
      return CheckArgsOnly();
    }
    if (auto *D = dyn_cast<DescriptorType>(stripReferences(BaseTy));
        D && !E->IsMethodCall &&
        (Name == "len" || Name == "extent" || Name == "view" ||
         Name == "view_mut" || Name == "split_at" || Name == "stride" ||
         Name == "as_ptr" || Name == "as_mut_ptr"))
      return checkDescriptorMethod(E, Field, D);
    // `p.offset(n)`: the pointer `n` elements further (or before), as in
    // C. Nothing is checked: the result must stay in the same object.
    if (auto *P = dyn_cast<PointerType>(BaseTy);
        P && !E->IsMethodCall && Name == "offset") {
      requireUnsafe(E->Loc, "the offset of a raw pointer");
      if (E->Args.size() != 1) {
        Diags.error(E->Loc, "'offset' expects 1 argument, " +
                                Twine(E->Args.size()) + " given");
        return CheckArgsOnly();
      }
      Type *N = check(E->Args[0], Ctx.getISize());
      if (N->isError())
        return Ctx.getError();
      if (N != Ctx.getISize()) {
        mismatch(E->Args[0], Ctx.getISize(), N);
        return Ctx.getError();
      }
      if (P->getPointee()->isVoid() || isa<FunctionType>(P->getPointee())) {
        Diags.error(E->Loc, "a " + quote(BaseTy) +
                                " has no element size: 'offset' does not "
                                "apply");
        return Ctx.getError();
      }
      E->Builtin = BuiltinFn::PtrOffset;
      return BaseTy;
    }
    // `p.read()` and `p.write(v)` (D80): the value at a raw pointer moved
    // out, or stored where there is none. What a container is made of: the
    // program answers for which memory holds a value.
    if (auto *P = dyn_cast<PointerType>(BaseTy);
        P && !E->IsMethodCall && (Name == "read" || Name == "write")) {
      bool Write = Name == "write";
      requireUnsafe(E->Loc, Write ? "writing through a raw pointer"
                                  : "reading through a raw pointer");
      if (E->Args.size() != (Write ? 1u : 0u)) {
        Diags.error(E->Loc,
                    "'" + Name + "' expects " +
                        Twine(Write ? "1 argument, " : "no argument, ") +
                        Twine(E->Args.size()) + " given");
        return CheckArgsOnly();
      }
      Type *Pointee = P->getPointee();
      if (Pointee->isVoid() || isa<FunctionType>(Pointee)) {
        Diags.error(E->Loc, "a " + quote(BaseTy) + " has no value: '" + Name +
                                "' does not apply");
        return CheckArgsOnly();
      }
      if (!Write) {
        E->Builtin = BuiltinFn::PtrRead;
        return Pointee;
      }
      if (!P->isMut()) {
        Diags.error(E->Loc, "cannot write through a " + quote(BaseTy) +
                                ": it is not a '*mut'");
        return CheckArgsOnly();
      }
      Type *V = check(E->Args[0], Pointee);
      if (V->isError())
        return Ctx.getError();
      if (V != Pointee) {
        mismatch(E->Args[0], Pointee, V);
        return Ctx.getError();
      }
      if (StmtExpr != E) {
        Diags.error(E->Loc, "'write' through a raw pointer is a statement: "
                            "it has no value");
        return Ctx.getError();
      }
      E->Builtin = BuiltinFn::PtrWrite;
      return Ctx.getVoid();
    }
    Candidates = visibleFunctions(Name);
    // Checked again, the call has its receiver among its arguments.
    prunePrelude(Candidates, E->Args, E->IsMethodCall ? nullptr : BaseTy);
    // Or what a concept requires of the type of the receiver, which
    // satisfies it through an impl (D66); a function of the program with
    // this very signature passes first.
    if (!E->IsMethodCall)
      for (FunctionDecl *S : receiverRequirements(stripReferences(BaseTy), Name,
                                                  E->Args.size() + 1, E->Loc))
        if (llvm::none_of(Candidates, [&](const FunctionDecl *F) {
              return F == S || (!F->isGeneric() && F->Ty == S->Ty);
            }))
          Candidates.push_back(S);
    if (Candidates.empty()) {
      Diags.error(Field->Loc,
                  "no function '" + Name + "' to call on a " + quote(BaseTy));
      if (auto *S = dyn_cast<StructType>(stripReferences(BaseTy)))
        if (FieldDecl *FD = S->getDecl()->findField(Name);
            FD && isa<FunctionType>(FD->Ty))
          Diags.note(Field->Loc, "to call the field '" + Name +
                                     "', put it in parentheses: '(x." + Name +
                                     ")(...)'");
      return CheckArgsOnly();
    }
    if (!E->IsMethodCall) {
      Expr *Recv = Field->Base;
      if (bool Mut;
          borrowsReceiver(Recv, Candidates, E->Args.size() + 1, Mut)) {
        Recv = Ctx.make<AddrOfExpr>(Recv->Loc, Mut, Recv);
      }
      E->Args.insert(E->Args.begin(), Recv);
    }
    E->IsMethodCall = true;
  } else if (auto *Path = dyn_cast<PathExpr>(Callee);
             Path && (Ctx.isCompletion(Path->Name) ||
                      Ctx.isCompletion(Path->Qualifier))) {
    completePath(Path);
    return CheckArgsOnly();
  } else if (auto *Path = dyn_cast<PathExpr>(Callee);
             Path && Path->QualRepr && Path->QualRepr->K == TypeRepr::Generic &&
             !ofLibraryArray(Path)) {
    return checkArrayNew(E, Path);
  } else if (auto *Path = dyn_cast<PathExpr>(Callee);
             Path && !Path->QualRepr && TypeScope.count(Path->Qualifier) &&
             !TypeScope[Path->Qualifier]->isValueParam()) {
    // `T::zero()`: a function a concept of `T` requires of the type
    // itself.
    Name = Ctx.intern((Path->Qualifier + "::" + Path->Name).str());
    Candidates = slotsNamed(Path->Name, TypeScope[Path->Qualifier],
                            /*Associated=*/true);
    if (Candidates.empty()) {
      Diags.error(Path->NameLoc, "no function '" + Path->Name +
                                     "' among what the concepts of '" +
                                     Path->Qualifier + "' require of the type");
      return CheckArgsOnly();
    }
    TypeArgs = &Path->TypeArgs;
  } else if (auto *Path = dyn_cast<PathExpr>(Callee);
             Path && Path->QualRepr && Path->QualRepr->K == TypeRepr::Assoc &&
             TypeScope.count(Path->QualRepr->Name) &&
             !TypeScope[Path->QualRepr->Name]->isValueParam()) {
    // `T::Real::zero()`: a function the concepts of the associated type
    // require of the type itself.
    Type *T = resolveType(Path->QualRepr);
    if (T->isError())
      return CheckArgsOnly();
    std::string Spelt =
        assocBase(Path->QualRepr) + "::" + Path->QualRepr->Member.str();
    Name = Ctx.intern(Spelt + "::" + Path->Name.str());
    if (auto *AT = dyn_cast<AssocType>(T))
      Candidates =
          slotsNamed(Path->Name, AT->getRoot(), /*Associated=*/true, T);
    if (Candidates.empty()) {
      Diags.error(Path->NameLoc, "no function '" + Path->Name +
                                     "' among what the concepts of '" + Spelt +
                                     "' require of the type");
      return CheckArgsOnly();
    }
    TypeArgs = &Path->TypeArgs;
  } else if (auto *Path = dyn_cast<PathExpr>(Callee);
             Path && Enums.count(Path->Qualifier) &&
             !TypeScope.count(Path->Qualifier) &&
             Enums[Path->Qualifier]->findVariant(Path->Name) >= 0) {
    return checkVariant(E, Path, Hint);
  } else if (auto *Path = dyn_cast<PathExpr>(Callee);
             Path && !Path->QualRepr && importedModule(Path->Qualifier)) {
    // `geom::norm(p)`: a function the module exports (plan §3.14).
    const ModuleInfo *M = importedModule(Path->Qualifier);
    Name = Ctx.intern((Path->Qualifier + "::" + Path->Name).str());
    Candidates = exportedFunctions(M, Path->Name);
    // Or what a concept of the module requires of the type of an
    // argument (D66).
    if (Candidates.empty()) {
      bool Failed = false;
      Candidates = requirementsFor(E, Path->Name, Failed, /*All=*/true, M);
      if (Failed)
        return CheckArgsOnly();
      if (!Path->TypeArgs.empty())
        llvm::erase_if(Candidates,
                       [](const FunctionDecl *S) { return !S->isGeneric(); });
    }
    // `std::sqrt(x)`: a function of the language, whatever the program
    // declares under that name.
    if (Candidates.empty() && M == &StdModule)
      if (auto Fn = Ctx.getMathFn(Path->Name))
        return checkMath(E, *Fn, Hint);
    if (Candidates.empty()) {
      Diags.error(Path->NameLoc, "the module '" + M->Name +
                                     "' exports no function '" + Path->Name +
                                     "'");
      return CheckArgsOnly();
    }
    TypeArgs = &Path->TypeArgs;
  } else if (auto *Path = dyn_cast<PathExpr>(Callee)) {
    Type *T = Path->QualRepr ? resolveType(Path->QualRepr)
                             : lookupNamedType(Path->Qualifier);
    if (T && T->isError())
      return CheckArgsOnly();
    if (!T) {
      Diags.error(Path->Loc, "unknown type '" + Path->Qualifier + "'");
      return CheckArgsOnly();
    }
    Name = Ctx.intern((Path->Qualifier + "::" + Path->Name).str());
    if (auto It = ImplFunctions.find({T, Path->Name});
        It != ImplFunctions.end())
      Candidates = It->second;
    // The functions of `impl<T> S<...>` blocks. With `S::<i32>::f`, the
    // type gives the parameters of the block; with `S::f`, the arguments
    // of the call do.
    if (const void *G = genericOf(T))
      if (auto It = GenericImplFunctions.find({G, Path->Name});
          It != GenericImplFunctions.end())
        Candidates.insert(Candidates.end(), It->second.begin(),
                          It->second.end());
    dropHidden(Candidates);
    // Else what a concept the type satisfies requires of it (D66).
    if (Candidates.empty() && Path->TypeArgs.empty())
      Candidates = associatedFor(T, Path->Name, Path->Loc);
    if (auto *ET = dyn_cast<EnumType>(T);
        ET && Candidates.empty() && Path->QualRepr &&
        ET->getDecl()->findVariant(Path->Name) >= 0) {
      Diags.error(Path->Loc, "a variant named through its module is not "
                             "supported yet: write '" +
                                 Path->QualRepr->Member + "::" + Path->Name +
                                 "'");
      return CheckArgsOnly();
    }
    if (Candidates.empty()) {
      Diags.error(Path->NameLoc,
                  Twine(isa<EnumType>(T) ? "no variant '" : "no function '") +
                      Path->Name +
                      (isa<EnumType>(T) ? "' in enum '" : "' in an impl of '") +
                      (Path->QualRepr && Path->QualRepr->K == TypeRepr::Assoc
                           ? T->str()
                           : Path->Qualifier.str()) +
                      "'");
      return CheckArgsOnly();
    }
    if (Path->QualRepr)
      QualTy = T;
    TypeArgs = &Path->TypeArgs;
  } else if (auto *N = dyn_cast<NameExpr>(Callee)) {
    Name = N->Name;
    TypeArgs = &N->TypeArgs;
    if (Ctx.isCompletion(Name)) {
      completeName(nullptr, StmtExpr == E);
      return CheckArgsOnly();
    }
    if (lookupVar(Name))
      return checkIndirectCall(E, check(Callee, nullptr));
    if (Name == "clone" && E->Args.size() == 1 && N->TypeArgs.empty())
      if (Type *T = checkBuiltinClone(E))
        return T;
    auto It = Functions.find(Name);
    // A function that a concept of a type parameter in scope requires.
    std::vector<FunctionDecl *> Required = slotsNamed(Name, nullptr, false);
    // One of an associated type: that of an argument may be an associated
    // type further on (`re(re(x))`), whose slots are made when it appears.
    if (llvm::any_of(Required, [](const FunctionDecl *S) {
          return isa<AssocType>(S->SlotSelf);
        })) {
      bool Any = false;
      for (Expr *A : E->Args)
        if (!A->Ty && literalClass(A) == LitClass::None) {
          check(A, nullptr);
          Any = true;
        }
      if (Any) {
        PreChecked = E;
        Required = slotsNamed(Name, nullptr, false);
      }
    }
    // Or of the type of an argument, which satisfies the concept (D66).
    if (N->TypeArgs.empty()) {
      bool Failed = false;
      std::vector<FunctionDecl *> OfTypes = requirementsFor(E, Name, Failed);
      if (Failed)
        return CheckArgsOnly();
      // A function of the program with this very signature passes first.
      if (It != Functions.end())
        llvm::erase_if(OfTypes, [&](const FunctionDecl *S) {
          return llvm::any_of(It->second, [&](const FunctionDecl *F) {
            return !F->isGeneric() && F->Ty == S->Ty;
          });
        });
      Required.insert(Required.end(), OfTypes.begin(), OfTypes.end());
    }
    // The functions of the library on an expression on arrays, `sum`...: one
    // of the program with that name, or a requirement, hides them.
    auto OfLibrary = [](const FunctionDecl *F) {
      return F->Loc.isPrelude() && F->fuses();
    };
    if (It != Functions.end() && Required.empty() &&
        llvm::all_of(It->second, OfLibrary))
      return resolveCall(E, Name, It->second, nullptr, N->TypeArgs, Hint);
    if (It != Functions.end() && llvm::all_of(It->second, OfLibrary))
      It = Functions.end();
    if (It == Functions.end() && !Required.empty()) {
      static const std::vector<TypeRepr *> NoArgs;
      return resolveCall(E, Name, Required, nullptr, NoArgs, Hint);
    }
    // In the library `sqrt` is that of the language, whatever function of
    // that name the program declares.
    if (It == Functions.end() || E->Loc.isPrelude())
      if (auto Fn = Ctx.getMathFn(Name))
        return checkMath(E, *Fn, Hint);
    if (It == Functions.end() && (Name == "panic" || Name == "assert")) {
      // Compiler builtins (plan §3.12), unless the program defines the name.
      bool IsPanic = Name == "panic";
      E->Builtin = IsPanic ? BuiltinFn::Panic : BuiltinFn::Assert;
      if (E->Args.size() != 1) {
        Diags.error(E->Loc, "'" + Name + "' expects 1 argument, " +
                                Twine(E->Args.size()) + " given");
        CheckArgsOnly();
      } else if (auto *Msg = dyn_cast<StringLitExpr>(ignoreParens(E->Args[0]));
                 IsPanic && Msg && inConst()) {
        // The one place where a `const fn` has a string.
        E->Args[0]->Ty = Msg->Ty = Ctx.getPointer(Ctx.getU8(), false);
      } else {
        expectType(E->Args[0], IsPanic ? Ctx.getPointer(Ctx.getU8(), false)
                                       : Ctx.getBool());
      }
      return Ctx.getVoid();
    }
    // The name is only that of functions of the library, and none is for
    // these arguments: it is looked for as if they were not there.
    bool NoneFits = false;
    if (It != Functions.end()) {
      std::vector<FunctionDecl *> Fitting = It->second;
      prunePrelude(Fitting, E->Args, nullptr, /*Always=*/true);
      NoneFits = Fitting.empty();
    }
    // No function has the name: every argument may tell the type whose
    // concept requires it, none having a type to expect.
    if (It == Functions.end() || NoneFits) {
      bool Failed = false;
      std::vector<FunctionDecl *> OfTypes =
          requirementsFor(E, Name, Failed, /*All=*/true);
      if (Failed)
        return CheckArgsOnly();
      // `fold::<i32>(&p, 7)`: the parameters of a generic requirement.
      if (!N->TypeArgs.empty())
        llvm::erase_if(OfTypes,
                       [](const FunctionDecl *S) { return !S->isGeneric(); });
      if (!OfTypes.empty())
        return resolveCall(E, Name, OfTypes, nullptr, N->TypeArgs, Hint);
    }
    if (NoneFits && Name == "clone" && Required.empty()) {
      Diags.error(N->Loc, "no 'clone' for these arguments: 'clone(&x)' "
                          "copies a value that is copied or an 'Array'; "
                          "another type needs its 'fn clone(x: &T) -> T'");
      return CheckArgsOnly();
    }
    if (It == Functions.end()) {
      if (Methods.count(Name))
        Diags.error(N->Loc, "function '" + Name +
                                "' belongs to an impl block; call it as "
                                "'Type::" +
                                Name + "(...)' or 'x." + Name + "(...)'");
      else if (Name == "clone")
        Diags.error(N->Loc, "no 'clone' for these arguments: 'clone(&x)' "
                            "copies a value that is copied or an 'Array'; "
                            "another type needs its 'fn clone(x: &T) -> T'");
      else {
        Diags.error(N->Loc, "use of undeclared function '" + Name + "'");
        noteCSkipped(N->Loc, Name);
      }
      return CheckArgsOnly();
    }
    Candidates = It->second;
    Candidates.insert(Candidates.end(), Required.begin(), Required.end());
  } else {
    return checkIndirectCall(E, check(E->Callee, nullptr));
  }

  // `std::f(x)` asks for the library: its functions all stay, and the error
  // is about them.
  auto *StdPath = dyn_cast<PathExpr>(Callee);
  if (!(StdPath && !StdPath->QualRepr && !E->IsMethodCall &&
        importedModule(StdPath->Qualifier) == &StdModule))
    prunePrelude(Candidates, E->Args, nullptr);
  static const std::vector<TypeRepr *> None;
  return resolveCall(E, Name, Candidates, QualTy, TypeArgs ? *TypeArgs : None,
                     Hint);
}
