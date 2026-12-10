#include "sverd/AST/ASTContext.h"
#include "sverd/AST/AST.h"
#include <cassert>
#include <set>

using namespace sverd;

ASTContext::ASTContext()
    : Builtins{
          BuiltinType(BuiltinType::I8),    BuiltinType(BuiltinType::I16),
          BuiltinType(BuiltinType::I32),   BuiltinType(BuiltinType::I64),
          BuiltinType(BuiltinType::ISize), BuiltinType(BuiltinType::U8),
          BuiltinType(BuiltinType::U16),   BuiltinType(BuiltinType::U32),
          BuiltinType(BuiltinType::U64),   BuiltinType(BuiltinType::USize),
          BuiltinType(BuiltinType::F32),   BuiltinType(BuiltinType::F64),
          BuiltinType(BuiltinType::Bool),  BuiltinType(BuiltinType::Void)} {}

ASTContext::~ASTContext() {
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
  ArrayType *&T = Arrays[{Element, Size}];
  if (!T)
    T = make<ArrayType>(Element, Size);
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
  D = make<StructDecl>(Generic->Loc, intern(Name + ">"));
  D->IsPub = Generic->IsPub;
  D->GenericOf = Generic;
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
  for (const FieldDecl *F : G->Fields) {
    auto *Field = make<FieldDecl>(F->Loc, F->Name, F->TyRepr, F->Index);
    Field->Ty = F->Ty ? substitute(F->Ty, Map) : getError();
    D->Fields.push_back(Field);
    D->IsMoveOnly |= Field->Ty->isMoveOnly();
  }
  --InstanceDepth;
}

void ASTContext::completeInstances() {
  // Completing one may make others.
  while (!Incomplete.empty()) {
    StructDecl *D = Incomplete.back();
    Incomplete.pop_back();
    if (!D->FieldsResolved && D->GenericOf->FieldsResolved)
      completeInstance(D);
  }
}

Type *ASTContext::substitute(Type *T, const TypeMap &Map) {
  if (Map.empty())
    return T;
  switch (T->getKind()) {
  case Type::TK_Builtin:
  case Type::TK_Enum:
  case Type::TK_Error:
    return T;
  case Type::TK_TypeParam: {
    auto It = Map.find(llvm::cast<TypeParamType>(T));
    return It == Map.end() ? T : It->second;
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
    return getArray(substitute(A->getElement(), Map), A->getSize());
  }
  case Type::TK_HeapArray: {
    auto *A = llvm::cast<HeapArrayType>(T);
    return getHeapArray(substitute(A->getElement(), Map), A->getRank());
  }
  case Type::TK_View: {
    auto *V = llvm::cast<ViewType>(T);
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
  case Type::TK_Enum:
  case Type::TK_Error:
  case Type::TK_TypeParam:
    return "";
  case Type::TK_Pointer:
    return findInvalid(llvm::cast<PointerType>(T)->getPointee(), Seen);
  case Type::TK_Reference:
    return findInvalid(llvm::cast<ReferenceType>(T)->getPointee(), Seen);
  case Type::TK_Array:
    return findInvalid(llvm::cast<ArrayType>(T)->getElement(), Seen);
  case Type::TK_HeapArray:
  case Type::TK_View: {
    const Type *Elem = llvm::cast<DescriptorType>(T)->getElement();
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
    if (!D->GenericOf)
      return "";
    for (const FieldDecl *F : D->Fields) {
      if (F->Ty->isReference())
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
