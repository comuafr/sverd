#include "sverd/AST/ASTContext.h"
#include "sverd/AST/AST.h"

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
