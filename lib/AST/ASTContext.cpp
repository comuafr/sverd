#include "sverd/AST/ASTContext.h"
#include "sverd/AST/AST.h"
#include "llvm/Support/MathExtras.h"
#include <cassert>
#include <set>

using namespace sverd;

void ASTContext::addMathFn(const FunctionDecl *F) { MathFns[F->Name] = F; }

std::optional<MathFn> ASTContext::getMathFn(llvm::StringRef Name) const {
  for (MathFn Fn : {MathFn::Abs, MathFn::Min, MathFn::Max})
    if (Fn.getName() == Name)
      return Fn;
  if (auto It = MathFns.find(Name); It != MathFns.end())
    return MathFn(It->second);
  return std::nullopt;
}

ASTContext *ASTContext::Active = nullptr;

ASTContext::ASTContext()
    : Builtins{
          BuiltinType(BuiltinType::I8),    BuiltinType(BuiltinType::I16),
          BuiltinType(BuiltinType::I32),   BuiltinType(BuiltinType::I64),
          BuiltinType(BuiltinType::ISize), BuiltinType(BuiltinType::U8),
          BuiltinType(BuiltinType::U16),   BuiltinType(BuiltinType::U32),
          BuiltinType(BuiltinType::U64),   BuiltinType(BuiltinType::USize),
          BuiltinType(BuiltinType::F32),   BuiltinType(BuiltinType::F64),
          BuiltinType(BuiltinType::Bool),  BuiltinType(BuiltinType::Void)} {
  Active = this;
}

ASTContext::~ASTContext() {
  if (Active == this)
    Active = nullptr;
  for (auto It = Nodes.rbegin(), E = Nodes.rend(); It != E; ++It)
    It->second(It->first);
}

Type *ASTContext::lookupBuiltin(llvm::StringRef Name) {
  for (BuiltinType &B : Builtins)
    if (Name == B.getName())
      return &B;
  return nullptr;
}

PointerType *ASTContext::getPointer(Type *Pointee, bool Mut) {
  PointerType *&T = Pointers[{Pointee, Mut}];
  if (!T)
    T = make<PointerType>(Pointee, Mut);
  return T;
}

ReferenceType *ASTContext::getReference(Type *Pointee, bool Mut) {
  ReferenceType *&T = References[{Pointee, Mut}];
  if (!T)
    T = make<ReferenceType>(Pointee, Mut);
  return T;
}

ArrayType *ASTContext::getArray(Type *Element, uint64_t Size) {
  return getArrayOfSize(Element, getConstInt(Size));
}

ArrayType *ASTContext::getArrayOfSize(Type *Element, Type *Size) {
  assert(Size->isValue() && "the size of an array is a value");
  ArrayType *&T = Arrays[{Element, Size}];
  if (!T)
    T = make<ArrayType>(Element, Size);
  return T;
}

AssocType *ASTContext::getAssoc(Type *Base, const ConceptDecl *C,
                                unsigned Index, llvm::StringRef Name) {
  AssocType *&T = Assocs[{Base, C, Index}];
  if (!T)
    T = make<AssocType>(Base, C, Index, Name);
  return T;
}

ConstIntType *ASTContext::getConstInt(int64_t V) {
  ConstIntType *&T = ConstInts[V];
  if (!T)
    T = make<ConstIntType>(V);
  return T;
}

ConstIntType *ASTContext::getConstInt(int64_t V, Type *Ty) {
  if (!Ty || Ty == getISize())
    return getConstInt(V);
  ConstIntType *&T = TypedConstInts[{V, Ty}];
  if (!T)
    T = make<ConstIntType>(V, Ty);
  return T;
}

/// The result of \p Op in `isize`, as the interpreter computes it (plan
/// §3.10); false when it has none.
static bool foldConst(ConstExprType::Op Op, int64_t L, int64_t R,
                      int64_t &Out) {
  switch (Op) {
  case ConstExprType::Add:
    return !__builtin_add_overflow(L, R, &Out);
  case ConstExprType::Sub:
    return !__builtin_sub_overflow(L, R, &Out);
  case ConstExprType::Mul:
    return !__builtin_mul_overflow(L, R, &Out);
  case ConstExprType::Div:
  case ConstExprType::Rem:
    if (R == 0 || (L == INT64_MIN && R == -1))
      return false;
    Out = Op == ConstExprType::Div ? L / R : L % R;
    return true;
  case ConstExprType::Neg:
    return !__builtin_sub_overflow(int64_t(0), L, &Out);
  }
  return false;
}

Type *ASTContext::getConstExpr(ConstExprType::Op Op, Type *LHS, Type *RHS) {
  auto *L = llvm::dyn_cast<ConstIntType>(LHS);
  auto *R = RHS ? llvm::dyn_cast<ConstIntType>(RHS) : nullptr;
  int64_t V;
  if (L && (R || !RHS) &&
      foldConst(Op, L->getValue(), R ? R->getValue() : 0, V))
    return getConstInt(V);
  ConstExprType *&T = ConstExprs[{Op, LHS, RHS}];
  if (!T)
    T = make<ConstExprType>(Op, LHS, RHS);
  return T;
}

HeapArrayType *ASTContext::getHeapArray(Type *Element, unsigned Rank) {
  HeapArrayType *&T = HeapArrays[{Element, Rank}];
  if (!T)
    T = make<HeapArrayType>(Element, Rank, getPointer(Element, true),
                            getISize());
  return T;
}

ViewType *ASTContext::getView(Type *Element, bool Mut, unsigned Rank,
                              ViewLayout Layout) {
  ViewType *&T = Views[{Element, Mut, Rank, Layout}];
  if (!T)
    T = make<ViewType>(Element, Mut, Rank, Layout, getPointer(Element, Mut),
                       getISize());
  return T;
}

Type *ASTContext::rankValue(const DescriptorType *D) {
  return D->getRankParam() ? D->getRankParam() : getConstInt(D->getRank());
}

Type *ASTContext::getHeapArrayOf(Type *Element, Type *Rank) {
  // A constant that is no rank stays in the type, for findInvalidType
  // to say so where the instance is asked.
  if (auto *N = llvm::dyn_cast<ConstIntType>(Rank);
      N && N->getValue() >= 1 && N->getValue() <= 7)
    return getHeapArray(Element, unsigned(N->getValue()));
  if (Rank->isError())
    return Rank;
  HeapArrayType *&T = RankedArrays[{Element, Rank}];
  if (!T) {
    T = make<HeapArrayType>(Element, 0, getPointer(Element, true), getISize());
    T->setRankParam(Rank);
  }
  return T;
}

Type *ASTContext::getViewOf(Type *Element, bool Mut, Type *Rank,
                            ViewLayout Layout) {
  if (auto *N = llvm::dyn_cast<ConstIntType>(Rank);
      N && N->getValue() >= 1 && N->getValue() <= 7)
    return getView(Element, Mut, unsigned(N->getValue()), Layout);
  if (Rank->isError())
    return Rank;
  ViewType *&T = RankedViews[{Element, Mut, Rank, Layout}];
  if (!T) {
    T = make<ViewType>(Element, Mut, 0, Layout, getPointer(Element, Mut),
                       getISize());
    T->setRankParam(Rank);
  }
  return T;
}

FunctionType *ASTContext::getFunction(std::vector<Type *> Params, Type *Result,
                                      bool Variadic) {
  FunctionType *&T = Functions[{Params, Result, Variadic}];
  if (!T)
    T = make<FunctionType>(std::move(Params), Result, Variadic);
  return T;
}

namespace sverd {
StructType *ASTContext::getSplit(ViewType *Half) {
  StructType *&T = Splits[Half];
  if (T)
    return T;
  // "View<mut f64, 1>" gives "Split<mut f64, 1>".
  auto *D =
      make<StructDecl>(SourceLoc(), intern("Split" + Half->str().substr(4)));
  D->SplitOf = Half;
  unsigned Index = 0;
  for (const char *Name : {"left", "right"}) {
    auto *F = make<FieldDecl>(SourceLoc(), Name, nullptr, Index++);
    F->Ty = Half;
    D->Fields.push_back(F);
  }
  T = D->Ty = make<StructType>(D);
  return T;
}
} // namespace sverd

//===----------------------------------------------------------------------===//
// Generic structs and substitution (plan §3.9)
//===----------------------------------------------------------------------===//

namespace sverd {

std::string ConceptDecl::str() const {
  std::string S = Name.str();
  for (size_t I = 0; I != TypeArgs.size(); ++I)
    S += (I ? ", " : "<") + TypeArgs[I]->str();
  return TypeArgs.empty() ? S : S + ">";
}

std::string ConceptDecl::of(const std::string &X) const {
  std::string S = Name.str() + "<" + X;
  for (const Type *A : TypeArgs)
    S += ", " + A->str();
  return S + ">";
}

ConceptDecl *ASTContext::getConceptInstance(ConceptDecl *Generic,
                                            std::vector<Type *> Args) {
  assert(Generic->takesArgs() && Args.size() + 1 == Generic->Generics.size());
  ConceptDecl *&D = ConceptInstances[{Generic, Args}];
  if (D)
    return D;
  D = make<ConceptDecl>(*Generic);
  D->GenericOf = Generic;
  D->TypeArgs = Args;
  D->Generics.resize(1);
  TypeMap Map;
  for (size_t I = 0; I != Args.size(); ++I)
    if (Generic->Generics[I + 1].Ty)
      Map[Generic->Generics[I + 1].Ty] = Args[I];
  // The requirements, on the same parameter: only their types change,
  // `T::Out` being the associated type of this concept.
  auto Saved = Rebind;
  Rebind = {Generic, D};
  D->Requirements.clear();
  for (const FunctionDecl *R : Generic->Requirements) {
    auto *F = make<FunctionDecl>(*R);
    F->Params.clear();
    for (const VarDecl *P : R->Params) {
      auto *V = make<VarDecl>(*P);
      if (V->Ty)
        V->Ty = substitute(V->Ty, Map);
      F->Params.push_back(V);
    }
    if (F->Ty)
      F->Ty = llvm::cast<FunctionType>(substitute(F->Ty, Map));
    D->Requirements.push_back(F);
  }
  Rebind = Saved;
  return D;
}

const ConceptDecl *ASTContext::conceptKey(const ConceptDecl *C) {
  return C->GenericOf ? C->GenericOf : C;
}

ConceptDecl *ASTContext::substituteConcept(const ConceptDecl *C,
                                           const TypeMap &Map) {
  auto *Same = const_cast<ConceptDecl *>(C);
  // In the requirements of an instance being made, `T::Out` is its own.
  if (C == Rebind.first)
    return Rebind.second;
  if (!C->GenericOf || Map.empty())
    return Same;
  std::vector<Type *> Args;
  bool Changed = false;
  for (Type *A : C->TypeArgs) {
    Args.push_back(substitute(A, Map));
    Changed |= Args.back() != A;
  }
  return Changed ? getConceptInstance(C->GenericOf, std::move(Args)) : Same;
}

bool ASTContext::matchImpl(const ConceptImplDecl *I, const ConceptDecl *C,
                           Type *X, TypeMap &Map) {
  Map.clear();
  // An impl with an error has no concept left: found by its type alone,
  // for the caller to say so.
  if (!I->Concept)
    return matchPattern(I->ForTy, X, Map);
  if (conceptKey(I->Concept) != conceptKey(C) ||
      I->Concept->TypeArgs.size() != C->TypeArgs.size())
    return false;
  if (!matchPattern(I->ForTy, X, Map))
    return false;
  for (size_t A = 0; A != C->TypeArgs.size(); ++A)
    if (!matchPattern(I->Concept->TypeArgs[A], C->TypeArgs[A], Map))
      return false;
  return true;
}

StructDecl *ASTContext::getStructInstance(StructDecl *Generic,
                                          std::vector<Type *> Args) {
  assert(Generic->isGeneric() && Args.size() == Generic->Generics.size());
  if (Args == Generic->TypeArgs)
    return Generic;
  StructDecl *&D = Instances[{Generic, Args}];
  if (D)
    return D;
  std::string Name = Generic->Name.str();
  for (size_t I = 0; I != Args.size(); ++I)
    Name += (I ? ", " : "<") + Args[I]->str();
  // The closure of a lambda in a generic function: named by the
  // signature the lambda has in this instance.
  if (Generic->ClosureOf && Generic->ClosureOf->Fn->Ty)
    Name = "closure " + substitute(Generic->ClosureOf->Fn->Ty,
                                   makeTypeMap(Generic->Generics, Args))
                            ->str();
  else
    Name += ">";
  D = make<StructDecl>(Generic->Loc, intern(Name));
  D->IsPub = Generic->IsPub;
  D->GenericOf = Generic;
  D->ClosureOf = Generic->ClosureOf;
  D->TypeArgs = std::move(Args);
  D->Ty = make<StructType>(D);
  InstanceList.push_back(D);
  StructDecl *Result = D; // completing may add to the map
  if (Generic->FieldsResolved)
    completeInstance(Result);
  else
    Incomplete.push_back(Result);
  return Result;
}

void ASTContext::completeInstance(StructDecl *D) {
  const StructDecl *G = D->GenericOf;
  D->FieldsResolved = true;
  // Each level of `struct A<T> { a: *A<[2]T> }` needs the next.
  if (InstanceDepth > 64) {
    D->Endless = true;
    return;
  }
  ++InstanceDepth;
  TypeMap Map = makeTypeMap(G->Generics, D->TypeArgs);
  D->IsMoveOnly |= G->Drop != nullptr;
  for (const FieldDecl *F : G->Fields) {
    auto *Field = make<FieldDecl>(F->Loc, F->Name, F->TyRepr, F->Index);
    Field->IsPub = F->IsPub;
    Field->Ty = F->Ty ? substitute(F->Ty, Map) : getError();
    D->Fields.push_back(Field);
    D->IsMoveOnly |= Field->Ty->isMoveOnly();
  }
  --InstanceDepth;
}

EnumDecl *ASTContext::getEnumInstance(EnumDecl *Generic,
                                      std::vector<Type *> Args) {
  assert(Generic->isGeneric() && Args.size() == Generic->Generics.size());
  if (Args == Generic->TypeArgs)
    return Generic;
  EnumDecl *&D = EnumInstances[{Generic, Args}];
  if (D)
    return D;
  std::string Name = Generic->Name.str();
  for (size_t I = 0; I != Args.size(); ++I)
    Name += (I ? ", " : "<") + Args[I]->str();
  D = make<EnumDecl>(Generic->Loc, intern(Name + ">"));
  D->IsPub = Generic->IsPub;
  D->GenericOf = Generic;
  D->TypeArgs = std::move(Args);
  D->Ty = make<EnumType>(D, Generic->hasPayload());
  EnumInstanceList.push_back(D);
  EnumDecl *Result = D; // completing may add to the map
  if (Generic->PayloadsResolved)
    completeInstance(Result);
  else
    IncompleteEnums.push_back(Result);
  return Result;
}

void ASTContext::completeInstance(EnumDecl *D) {
  const EnumDecl *G = D->GenericOf;
  D->PayloadsResolved = true;
  TypeMap Map = makeTypeMap(G->Generics, D->TypeArgs);
  if (InstanceDepth > 64)
    D->Endless = true;
  ++InstanceDepth;
  for (const EnumDecl::Variant &V : G->Variants) {
    EnumDecl::Variant N{V.Loc, V.Name, V.PayloadReprs, {}};
    N.Value = V.Value;
    N.HasValue = V.HasValue;
    for (Type *P : V.Payload) {
      N.Payload.push_back(D->Endless ? getError() : substitute(P, Map));
      D->IsMoveOnly |= N.Payload.back()->isMoveOnly();
    }
    D->Variants.push_back(std::move(N));
  }
  --InstanceDepth;
}

void ASTContext::completeInstances() {
  // Completing one may make others. Those whose generic has no fields
  // yet (a call made early, for a `sizeof` in a declaration) go on
  // waiting.
  std::vector<StructDecl *> Waiting;
  std::vector<EnumDecl *> WaitingEnums;
  while (!Incomplete.empty() || !IncompleteEnums.empty()) {
    if (!Incomplete.empty()) {
      StructDecl *D = Incomplete.back();
      Incomplete.pop_back();
      if (D->FieldsResolved)
        continue;
      if (D->GenericOf->FieldsResolved)
        completeInstance(D);
      else
        Waiting.push_back(D);
      continue;
    }
    EnumDecl *D = IncompleteEnums.back();
    IncompleteEnums.pop_back();
    if (D->PayloadsResolved)
      continue;
    if (D->GenericOf->PayloadsResolved)
      completeInstance(D);
    else
      WaitingEnums.push_back(D);
  }
  Incomplete = std::move(Waiting);
  IncompleteEnums = std::move(WaitingEnums);
}

Type *ASTContext::substitute(Type *T, const TypeMap &Map) {
  if (Map.empty())
    return T;
  switch (T->getKind()) {
  case Type::TK_Builtin:
  case Type::TK_Error:
  case Type::TK_ConstInt:
    return T;
  case Type::TK_Enum: {
    EnumDecl *D = llvm::cast<EnumType>(T)->getDecl();
    if (D->TypeArgs.empty())
      return T;
    std::vector<Type *> Args;
    for (Type *A : D->TypeArgs)
      Args.push_back(substitute(A, Map));
    if (Args == D->TypeArgs)
      return T;
    return getEnumInstance(D->GenericOf ? D->GenericOf : D, std::move(Args))
        ->Ty;
  }
  case Type::TK_TypeParam: {
    auto It = Map.find(llvm::cast<TypeParamType>(T));
    return It == Map.end() ? T : It->second;
  }
  case Type::TK_Assoc: {
    // Of another type parameter, the same associated type; of a type,
    // what its impl of the concept says.
    // The base may be an associated type itself (`T::Real::Real`).
    auto *A = llvm::cast<AssocType>(T);
    Type *Base = substitute(A->getBase(), Map);
    if (Base == A->getBase() &&
        substituteConcept(A->getConcept(), Map) == A->getConcept())
      return T;
    if (Base->isError())
      return Base;
    // `M::Out` of `M: Mul<V>`: of `Mul<Vec>` where `V` is `Vec`.
    const ConceptDecl *Of = substituteConcept(A->getConcept(), Map);
    if (llvm::isa<TypeParamType>(Base) || llvm::isa<AssocType>(Base))
      return getAssoc(Base, Of, A->getIndex(), A->getName());
    auto Given = AssocTypes.find({Of, Base});
    if (Given == AssocTypes.end() && !Base->isDependent() &&
        witnessesOf(Of, Base))
      Given = AssocTypes.find({Of, Base});
    if (Given == AssocTypes.end() || A->getIndex() >= Given->second.size())
      return getError();
    return Given->second[A->getIndex()];
  }
  case Type::TK_ConstExpr: {
    auto *X = llvm::cast<ConstExprType>(T);
    return getConstExpr(X->getOp(), substitute(X->getLHS(), Map),
                        X->getRHS() ? substitute(X->getRHS(), Map) : nullptr);
  }
  case Type::TK_Pointer: {
    auto *P = llvm::cast<PointerType>(T);
    return getPointer(substitute(P->getPointee(), Map), P->isMut());
  }
  case Type::TK_Reference: {
    auto *R = llvm::cast<ReferenceType>(T);
    return getReference(substitute(R->getPointee(), Map), R->isMut());
  }
  case Type::TK_Array: {
    auto *A = llvm::cast<ArrayType>(T);
    return getArrayOfSize(substitute(A->getElement(), Map),
                          substitute(A->getSizeValue(), Map));
  }
  case Type::TK_HeapArray: {
    auto *A = llvm::cast<HeapArrayType>(T);
    if (A->getRankParam())
      return getHeapArrayOf(substitute(A->getElement(), Map),
                            substitute(A->getRankParam(), Map));
    return getHeapArray(substitute(A->getElement(), Map), A->getRank());
  }
  case Type::TK_View: {
    auto *V = llvm::cast<ViewType>(T);
    if (V->getRankParam())
      return getViewOf(substitute(V->getElement(), Map), V->isMut(),
                       substitute(V->getRankParam(), Map), V->getLayout());
    return getView(substitute(V->getElement(), Map), V->isMut(), V->getRank(),
                   V->getLayout());
  }
  case Type::TK_Struct: {
    StructDecl *D = llvm::cast<StructType>(T)->getDecl();
    if (D->SplitOf)
      return getSplit(llvm::cast<ViewType>(substitute(D->SplitOf, Map)));
    if (D->TypeArgs.empty())
      return T;
    std::vector<Type *> Args;
    for (Type *A : D->TypeArgs)
      Args.push_back(substitute(A, Map));
    if (Args == D->TypeArgs)
      return T;
    StructDecl *G = D->GenericOf ? D->GenericOf : D;
    return getStructInstance(G, std::move(Args))->Ty;
  }
  case Type::TK_Function: {
    auto *F = llvm::cast<FunctionType>(T);
    std::vector<Type *> Params;
    for (Type *P : F->getParams())
      Params.push_back(substitute(P, Map));
    return getFunction(std::move(Params), substitute(F->getResult(), Map),
                       F->isVariadic());
  }
  }
  return T;
}

static std::string findInvalid(const Type *T, std::set<const Type *> &Seen) {
  if (!Seen.insert(T).second)
    return "";
  switch (T->getKind()) {
  case Type::TK_Builtin:
  case Type::TK_Error:
  case Type::TK_TypeParam:
  case Type::TK_Assoc:
  case Type::TK_ConstInt:
    return "";
  case Type::TK_Enum: {
    const EnumDecl *D = llvm::cast<EnumType>(T)->getDecl();
    if (D->Endless)
      return "the instantiation of enum '" + D->GenericOf->Name.str() +
             "' does not end: each instance needs another";
    if (!D->GenericOf)
      return "";
    for (const EnumDecl::Variant &V : D->Variants)
      for (const Type *P : V.Payload)
        if (std::string Why = findInvalid(P, Seen); !Why.empty())
          return Why;
    return "";
  }
  case Type::TK_ConstExpr: {
    // With numbers for operands, it would be a number if it had a value.
    const auto *X = llvm::cast<ConstExprType>(T);
    const auto *R =
        X->getRHS() ? llvm::dyn_cast<ConstIntType>(X->getRHS()) : nullptr;
    bool ByZero =
        R && R->getValue() == 0 &&
        (X->getOp() == ConstExprType::Div || X->getOp() == ConstExprType::Rem);
    if (ByZero ||
        (llvm::isa<ConstIntType>(X->getLHS()) && (R || !X->getRHS()))) {
      return "'" + T->str() + "' has no value: " +
             (ByZero ? "it divides by zero" : "it does not fit in 'isize'");
    }
    std::string Why = findInvalid(X->getLHS(), Seen);
    if (Why.empty() && X->getRHS())
      Why = findInvalid(X->getRHS(), Seen);
    return Why;
  }
  case Type::TK_Pointer:
    return findInvalid(llvm::cast<PointerType>(T)->getPointee(), Seen);
  case Type::TK_Reference:
    return findInvalid(llvm::cast<ReferenceType>(T)->getPointee(), Seen);
  case Type::TK_Array: {
    const auto *A = llvm::cast<ArrayType>(T);
    if (const auto *N = llvm::dyn_cast<ConstIntType>(A->getSizeValue());
        N && N->getValue() < 0)
      return "in '" + T->str() + "', the size of the array is negative";
    std::string Why = findInvalid(A->getSizeValue(), Seen);
    return Why.empty() ? findInvalid(A->getElement(), Seen) : Why;
  }
  case Type::TK_HeapArray:
  case Type::TK_View: {
    const Type *Elem = llvm::cast<DescriptorType>(T)->getElement();
    if (const Type *R = llvm::cast<DescriptorType>(T)->getRankParam();
        R && llvm::isa<ConstIntType>(R))
      return "in '" + T->str() + "', the rank is not between 1 and 7";
    if (Elem->isReference())
      return "in '" + T->str() +
             "', references cannot be the elements of an array or a view";
    // What a type parameter stands for is checked when it is known.
    if (Elem->isDescriptor() || (Elem->isMoveOnly() && !Elem->isDependent()))
      return "in '" + T->str() + "', elements of type '" + Elem->str() +
             "' are not supported yet";
    return findInvalid(Elem, Seen);
  }
  case Type::TK_Struct: {
    const StructDecl *D = llvm::cast<StructType>(T)->getDecl();
    if (D->Endless)
      return "the instantiation of struct '" + D->GenericOf->Name.str() +
             "' does not end: each instance needs another";
    for (const Type *A : D->TypeArgs)
      if (A->isValue())
        if (std::string Why = findInvalid(A, Seen); !Why.empty())
          return Why;
    if (!D->GenericOf)
      return "";
    for (const FieldDecl *F : D->Fields) {
      // A closure holds what it captures by reference.
      if (F->Ty->isReference() && !D->ClosureOf)
        return "in '" + D->Name.str() + "', the field '" + F->Name.str() +
               "' would have the reference type '" + F->Ty->str() + "'";
      std::string Why = findInvalid(F->Ty, Seen);
      if (!Why.empty())
        return Why;
    }
    return "";
  }
  case Type::TK_Function: {
    const auto *F = llvm::cast<FunctionType>(T);
    for (const Type *P : F->getParams()) {
      std::string Why = findInvalid(P, Seen);
      if (!Why.empty())
        return Why;
    }
    return findInvalid(F->getResult(), Seen);
  }
  }
  return "";
}

std::string ASTContext::findInvalidType(const Type *T) {
  std::set<const Type *> Seen;
  return findInvalid(T, Seen);
}

} // namespace sverd

const std::vector<Witness> *ASTContext::witnessesOf(const ConceptDecl *C,
                                                    Type *X) {
  if (auto It = Witnesses.find({C, X}); It != Witnesses.end())
    return &It->second;
  TypeMap Map;
  const ConceptImplDecl *GI = genericImplFor(C, X, Map);
  if (!GI) {
    // By its functions, which only Sema knows how to find.
    if (!X->isDependent() && FindWitnesses && FindWitnesses(C, X))
      if (auto It = Witnesses.find({C, X}); It != Witnesses.end())
        return &It->second;
    return nullptr;
  }
  if (!GI->Concept)
    return nullptr;
  std::vector<Type *> Args;
  for (const GenericParam &P : GI->Generics)
    Args.push_back(Map[P.Ty]);
  std::vector<Type *> Assoc;
  for (Type *T : GI->AssocGiven)
    Assoc.push_back(substitute(T, Map));
  if (!Assoc.empty())
    AssocTypes[{C, X}] = std::move(Assoc);
  std::vector<Witness> Found;
  for (const FunctionDecl *F : GI->Given)
    Found.push_back({F, Witness::Operator, Args});
  return &(Witnesses[{C, X}] = std::move(Found));
}

const void *ASTContext::instanceOf(const Type *T,
                                   const std::vector<Type *> *&Args) {
  if (const auto *S = llvm::dyn_cast<StructType>(T)) {
    Args = &S->getDecl()->TypeArgs;
    return S->getDecl()->GenericOf;
  }
  if (const auto *E = llvm::dyn_cast<EnumType>(T)) {
    Args = &E->getDecl()->TypeArgs;
    return E->getDecl()->GenericOf;
  }
  return nullptr;
}

const void *ASTContext::implKey(const Type *T) {
  static const char Arrays = 0, Pointers = 0, Functions = 0;
  if (llvm::isa<ArrayType>(T))
    return &Arrays;
  if (llvm::isa<PointerType>(T))
    return &Pointers;
  if (llvm::isa<FunctionType>(T))
    return &Functions;
  const std::vector<Type *> *Args = nullptr;
  return instanceOf(T, Args);
}

/// The number that the value pattern \p P must be, \p V: `N + 1` is 4
/// when `N` is 3. Only what has one unknown on one side is solved; a
/// parameter is never negative, being a size. False when nothing fits.
static bool solveValue(Type *P, int64_t V, TypeMap &Map) {
  if (auto *C = llvm::dyn_cast<ConstIntType>(P))
    return C->getValue() == V;
  if (auto *TP = llvm::dyn_cast<TypeParamType>(P)) {
    if (V < 0)
      return false;
    auto It = Map.find(TP);
    if (It != Map.end()) {
      auto *Known = llvm::dyn_cast<ConstIntType>(It->second);
      return Known && Known->getValue() == V;
    }
    return false; // bound by the caller, which has the context
  }
  return false;
}

bool ASTContext::matchValue(Type *P, int64_t V, TypeMap &Map) {
  if (auto *TP = llvm::dyn_cast<TypeParamType>(P)) {
    if (V < 0)
      return false;
    Type *N = Active->getConstInt(V);
    auto [It, New] = Map.emplace(TP, N);
    return New || It->second == N;
  }
  auto *X = llvm::dyn_cast<ConstExprType>(P);
  if (!X)
    return solveValue(P, V, Map);
  auto *L = llvm::dyn_cast<ConstIntType>(X->getLHS());
  auto *R = X->getRHS() ? llvm::dyn_cast<ConstIntType>(X->getRHS()) : nullptr;
  switch (X->getOp()) {
  case ConstExprType::Neg:
    return matchValue(X->getLHS(), -V, Map);
  case ConstExprType::Add:
    if (R)
      return matchValue(X->getLHS(), V - R->getValue(), Map);
    if (L)
      return matchValue(X->getRHS(), V - L->getValue(), Map);
    return false;
  case ConstExprType::Sub:
    if (R)
      return matchValue(X->getLHS(), V + R->getValue(), Map);
    if (L)
      return matchValue(X->getRHS(), L->getValue() - V, Map);
    return false;
  case ConstExprType::Mul: {
    auto *K = R ? R : L;
    Type *Other = R ? X->getLHS() : X->getRHS();
    if (!K || K->getValue() == 0 || V % K->getValue() != 0)
      return false;
    return matchValue(Other, V / K->getValue(), Map);
  }
  default:
    return false;
  }
}

bool ASTContext::matchPattern(Type *Pattern, Type *X, TypeMap &Map) {
  if (auto *P = llvm::dyn_cast<TypeParamType>(Pattern)) {
    auto [It, New] = Map.emplace(P, X);
    return New || It->second == X;
  }
  if (!Pattern->isDependent())
    return Pattern == X;
  // `[N + 1]T`: the size says what `N` is. Against itself, the pattern
  // only tells which parameters it names.
  if (auto *PE = llvm::dyn_cast<ConstExprType>(Pattern)) {
    if (Pattern == X) {
      matchPattern(PE->getLHS(), PE->getLHS(), Map);
      if (PE->getRHS())
        matchPattern(PE->getRHS(), PE->getRHS(), Map);
      return true;
    }
    auto *V = llvm::dyn_cast<ConstIntType>(X);
    return V && !V->getValueTy() && matchValue(Pattern, V->getValue(), Map);
  }
  // `fn(A) -> B`: a function type of what matches.
  if (auto *PF = llvm::dyn_cast<FunctionType>(Pattern)) {
    auto *XF = llvm::dyn_cast<FunctionType>(X);
    if (!XF || PF->getParams().size() != XF->getParams().size() ||
        PF->isVariadic() != XF->isVariadic())
      return false;
    for (size_t I = 0; I != PF->getParams().size(); ++I)
      if (!matchPattern(PF->getParams()[I], XF->getParams()[I], Map))
        return false;
    return matchPattern(PF->getResult(), XF->getResult(), Map);
  }
  // `&T` in the signature of a function type.
  if (auto *PR = llvm::dyn_cast<ReferenceType>(Pattern)) {
    auto *XR = llvm::dyn_cast<ReferenceType>(X);
    return XR && PR->isMut() == XR->isMut() &&
           matchPattern(PR->getPointee(), XR->getPointee(), Map);
  }
  // `[N]T`, `[4]T`, `*T`: an array or a pointer of what matches.
  if (auto *PA = llvm::dyn_cast<ArrayType>(Pattern)) {
    auto *XA = llvm::dyn_cast<ArrayType>(X);
    return XA && matchPattern(PA->getSizeValue(), XA->getSizeValue(), Map) &&
           matchPattern(PA->getElement(), XA->getElement(), Map);
  }
  if (auto *PP = llvm::dyn_cast<PointerType>(Pattern)) {
    auto *XP = llvm::dyn_cast<PointerType>(X);
    return XP && PP->isMut() == XP->isMut() &&
           matchPattern(PP->getPointee(), XP->getPointee(), Map);
  }
  const std::vector<Type *> *PArgs = nullptr, *XArgs = nullptr;
  const void *G = instanceOf(Pattern, PArgs);
  if (!G || G != instanceOf(X, XArgs))
    return false;
  for (size_t I = 0; I != PArgs->size(); ++I)
    if (!matchPattern((*PArgs)[I], (*XArgs)[I], Map))
      return false;
  return true;
}

static Type *boundTo(Type *T, const std::map<Type *, Type *> &Bound) {
  for (auto It = Bound.find(T); It != Bound.end(); It = Bound.find(T))
    T = It->second;
  return T;
}

/// Whether the parameter \p P is in \p T: no type is made of itself.
static bool occursIn(Type *P, Type *T, const std::map<Type *, Type *> &Bound) {
  T = boundTo(T, Bound);
  if (T == P)
    return true;
  if (auto *A = llvm::dyn_cast<ArrayType>(T))
    return occursIn(P, A->getSizeValue(), Bound) ||
           occursIn(P, A->getElement(), Bound);
  if (auto *Ptr = llvm::dyn_cast<PointerType>(T))
    return occursIn(P, Ptr->getPointee(), Bound);
  if (auto *R = llvm::dyn_cast<ReferenceType>(T))
    return occursIn(P, R->getPointee(), Bound);
  if (auto *F = llvm::dyn_cast<FunctionType>(T))
    return occursIn(P, F->getResult(), Bound) ||
           llvm::any_of(F->getParams(),
                        [&](Type *A) { return occursIn(P, A, Bound); });
  if (auto *X = llvm::dyn_cast<ConstExprType>(T))
    return occursIn(P, X->getLHS(), Bound) ||
           (X->getRHS() && occursIn(P, X->getRHS(), Bound));
  const std::vector<Type *> *Args = nullptr;
  if (!ASTContext::instanceOf(T, Args))
    return false;
  return llvm::any_of(*Args, [&](Type *A) { return occursIn(P, A, Bound); });
}

static bool unifyPatterns(Type *A, Type *B, std::map<Type *, Type *> &Bound) {
  A = boundTo(A, Bound);
  B = boundTo(B, Bound);
  if (A == B)
    return true;
  if (llvm::isa<TypeParamType>(A)) {
    if (occursIn(A, B, Bound))
      return false;
    Bound[A] = B;
    return true;
  }
  if (llvm::isa<TypeParamType>(B)) {
    if (occursIn(B, A, Bound))
      return false;
    Bound[B] = A;
    return true;
  }
  // A computed size and a number have a value in common when the number
  // can be that size; two computed sizes are taken to have one.
  if (llvm::isa<ConstExprType>(A) || llvm::isa<ConstExprType>(B)) {
    Type *E = llvm::isa<ConstExprType>(A) ? A : B, *O = E == A ? B : A;
    if (auto *V = llvm::dyn_cast<ConstIntType>(O)) {
      TypeMap Unused;
      return ASTContext::matchValueFree(E, V->getValue());
    }
    return O->isValue();
  }
  if (auto *AF = llvm::dyn_cast<FunctionType>(A)) {
    auto *BF = llvm::dyn_cast<FunctionType>(B);
    if (!BF || AF->getParams().size() != BF->getParams().size() ||
        AF->isVariadic() != BF->isVariadic())
      return false;
    for (size_t I = 0; I != AF->getParams().size(); ++I)
      if (!unifyPatterns(AF->getParams()[I], BF->getParams()[I], Bound))
        return false;
    return unifyPatterns(AF->getResult(), BF->getResult(), Bound);
  }
  if (auto *AR = llvm::dyn_cast<ReferenceType>(A)) {
    auto *BR = llvm::dyn_cast<ReferenceType>(B);
    return BR && AR->isMut() == BR->isMut() &&
           unifyPatterns(AR->getPointee(), BR->getPointee(), Bound);
  }
  if (auto *AA = llvm::dyn_cast<ArrayType>(A)) {
    auto *BA = llvm::dyn_cast<ArrayType>(B);
    return BA && unifyPatterns(AA->getSizeValue(), BA->getSizeValue(), Bound) &&
           unifyPatterns(AA->getElement(), BA->getElement(), Bound);
  }
  if (auto *AP = llvm::dyn_cast<PointerType>(A)) {
    auto *BP = llvm::dyn_cast<PointerType>(B);
    return BP && AP->isMut() == BP->isMut() &&
           unifyPatterns(AP->getPointee(), BP->getPointee(), Bound);
  }
  const std::vector<Type *> *AArgs = nullptr, *BArgs = nullptr;
  const void *G = ASTContext::instanceOf(A, AArgs);
  if (!G || G != ASTContext::instanceOf(B, BArgs))
    return false;
  for (size_t I = 0; I != AArgs->size(); ++I)
    if (!unifyPatterns((*AArgs)[I], (*BArgs)[I], Bound))
      return false;
  return true;
}

bool ASTContext::patternsOverlap(Type *A, Type *B) {
  std::map<Type *, Type *> Bound;
  return unifyPatterns(A, B, Bound);
}

bool ASTContext::implsOverlap(const ConceptImplDecl *A, Type *ForTy,
                              const ConceptDecl *C) {
  std::map<Type *, Type *> Bound;
  if (!unifyPatterns(A->ForTy, ForTy, Bound))
    return false;
  for (size_t I = 0; A->Concept && I != C->TypeArgs.size(); ++I)
    if (!unifyPatterns(A->Concept->TypeArgs[I], C->TypeArgs[I], Bound))
      return false;
  return true;
}

ConceptImplDecl *ASTContext::genericImplFor(const ConceptDecl *C, Type *X,
                                            TypeMap &Map) {
  // `impl<T> C<T> for T`: the impl of every type, and the only one.
  if (auto All = GenericImpls.find({conceptKey(C), nullptr});
      All != GenericImpls.end())
    for (ConceptImplDecl *I : All->second)
      if (matchImpl(I, C, X, Map))
        return I;
  // `impl<V> Mul<Mat, V> for Mat`: kept under the type itself.
  if (auto Own = GenericImpls.find({conceptKey(C), X});
      Own != GenericImpls.end())
    for (ConceptImplDecl *I : Own->second)
      if (matchImpl(I, C, X, Map))
        return I;
  const void *Generic = implKey(X);
  if (!Generic)
    return nullptr;
  auto G = GenericImpls.find({conceptKey(C), Generic});
  if (G == GenericImpls.end())
    return nullptr;
  for (ConceptImplDecl *I : G->second)
    if (matchImpl(I, C, X, Map))
      return I;
  Map.clear();
  return nullptr;
}

static ASTContext::Layout layoutOfFields(llvm::ArrayRef<const Type *> Fields) {
  ASTContext::Layout L;
  for (const Type *F : Fields) {
    ASTContext::Layout FL = ASTContext::layoutOf(F);
    L.Size = llvm::alignTo(L.Size, FL.Align) + FL.Size;
    L.Align = std::max(L.Align, FL.Align);
  }
  L.Size = llvm::alignTo(L.Size, L.Align);
  return L;
}

ASTContext::Layout ASTContext::layoutOf(const Type *T) {
  switch (T->getKind()) {
  case Type::TK_Builtin: {
    // `bool` is a byte in memory.
    uint64_t Bytes =
        std::max<uint64_t>(llvm::cast<BuiltinType>(T)->getBitWidth(), 8) / 8;
    if (llvm::cast<BuiltinType>(T)->getBuiltinKind() == BuiltinType::Void)
      return {0, 1};
    return {Bytes, Bytes};
  }
  case Type::TK_Pointer:
  case Type::TK_Reference:
  case Type::TK_Function:
    return {8, 8};
  case Type::TK_Array: {
    const auto *A = llvm::cast<ArrayType>(T);
    Layout E = layoutOf(A->getElement());
    return {E.Size * static_cast<uint64_t>(A->getSize()), E.Align};
  }
  case Type::TK_HeapArray:
  case Type::TK_View:
    return {8 * (1 + uint64_t(llvm::cast<DescriptorType>(T)->getNumInts())), 8};
  case Type::TK_Struct: {
    std::vector<const Type *> Fields;
    for (const FieldDecl *F : llvm::cast<StructType>(T)->getDecl()->Fields)
      Fields.push_back(F->Ty);
    return layoutOfFields(Fields);
  }
  case Type::TK_Enum: {
    if (!T->isSum())
      return {4, 4};
    if (T->isOptionRef())
      return {8, 8};
    // A tag, then as many integers of the strictest alignment as the
    // largest variant takes.
    Layout Payload;
    for (const EnumDecl::Variant &V :
         llvm::cast<EnumType>(T)->getDecl()->Variants) {
      Layout VL = layoutOfFields(
          std::vector<const Type *>(V.Payload.begin(), V.Payload.end()));
      Payload.Size = std::max(Payload.Size, VL.Size);
      Payload.Align = std::max(Payload.Align, VL.Align);
    }
    uint64_t Units = (Payload.Size + Payload.Align - 1) / Payload.Align;
    return {llvm::alignTo(Payload.Align + Units * Payload.Align, Payload.Align),
            Payload.Align};
  }
  case Type::TK_TypeParam:
  case Type::TK_Assoc:
  case Type::TK_ConstInt:
  case Type::TK_ConstExpr:
  case Type::TK_Error:
    break;
  }
  return {0, 1};
}
