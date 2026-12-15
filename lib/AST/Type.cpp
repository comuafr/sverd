#include "sverd/AST/Type.h"
#include "sverd/AST/AST.h"

using namespace sverd;
using llvm::cast;
using llvm::dyn_cast;
using llvm::isa;

const char *BuiltinType::getName() const {
  static const char *const Names[] = {"i8",  "i16", "i32",  "i64", "isize",
                                      "u8",  "u16", "u32",  "u64", "usize",
                                      "f32", "f64", "bool", "void"};
  return Names[BK];
}

unsigned BuiltinType::getBitWidth() const {
  switch (BK) {
  case I8:
  case U8:
    return 8;
  case I16:
  case U16:
    return 16;
  case I32:
  case U32:
  case F32:
    return 32;
  case I64:
  case U64:
  case ISize:
  case USize:
  case F64:
    return 64;
  case Bool:
    return 1;
  case Void:
    return 0;
  }
  return 0;
}

static bool isBuiltin(const Type *T, BuiltinType::BuiltinKind Lo,
                      BuiltinType::BuiltinKind Hi) {
  const auto *B = dyn_cast<BuiltinType>(T);
  return B && B->getBuiltinKind() >= Lo && B->getBuiltinKind() <= Hi;
}

bool Type::isVoid() const {
  return isBuiltin(this, BuiltinType::Void, BuiltinType::Void);
}
bool Type::isBool() const {
  return isBuiltin(this, BuiltinType::Bool, BuiltinType::Bool);
}
bool Type::isInteger() const {
  return isBuiltin(this, BuiltinType::I8, BuiltinType::USize);
}
bool Type::isSignedInteger() const {
  return isBuiltin(this, BuiltinType::I8, BuiltinType::ISize);
}
bool Type::isFloat() const {
  return isBuiltin(this, BuiltinType::F32, BuiltinType::F64);
}

bool Type::isEnum() const {
  return K == TK_Enum && !cast<EnumType>(this)->hasPayload();
}
bool Type::isSum() const {
  return K == TK_Enum && cast<EnumType>(this)->hasPayload();
}

bool Type::isOptionRef() const {
  const auto *E = dyn_cast<EnumType>(this);
  return E && E->getDecl()->GenericOf && E->getDecl()->GenericOf->IsOption &&
         E->getDecl()->TypeArgs[0]->isReference();
}

bool Type::isMoveOnly() const {
  if (const auto *E = dyn_cast<EnumType>(this))
    return E->getDecl()->IsMoveOnly;
  if (const auto *A = dyn_cast<ArrayType>(this))
    return A->getElement()->isMoveOnly();
  if (const auto *S = dyn_cast<StructType>(this))
    return S->getDecl()->IsMoveOnly;
  if (const auto *P = dyn_cast<TypeParamType>(this))
    return !P->isValueParam() && !P->isCopy();
  // An associated type is, unless the concept declares it `Copy`.
  if (const auto *A = dyn_cast<AssocType>(this))
    return !A->isCopy();
  return K == TK_HeapArray;
}

TypeParamType *AssocType::getRoot() const {
  const AssocType *A = this;
  while (auto *B = dyn_cast<AssocType>(A->Base))
    A = B;
  return cast<TypeParamType>(A->Base);
}

bool AssocType::isCopy() const { return Concept->AssocTypes[Index].IsCopy; }

bool Type::isValue() const {
  if (const auto *P = dyn_cast<TypeParamType>(this))
    return P->isValueParam();
  return K == TK_ConstInt || K == TK_ConstExpr;
}

bool Type::isDependent() const {
  switch (K) {
  case TK_Builtin:
  case TK_Error:
  case TK_ConstInt:
    return false;
  case TK_Enum:
    for (const Type *A : cast<EnumType>(this)->getDecl()->TypeArgs)
      if (A->isDependent())
        return true;
    return false;
  case TK_TypeParam:
  case TK_Assoc:
    return true;
  case TK_ConstExpr: {
    const auto *X = cast<ConstExprType>(this);
    return X->getLHS()->isDependent() ||
           (X->getRHS() && X->getRHS()->isDependent());
  }
  case TK_Pointer:
    return cast<PointerType>(this)->getPointee()->isDependent();
  case TK_Reference:
    return cast<ReferenceType>(this)->getPointee()->isDependent();
  case TK_Array:
    return cast<ArrayType>(this)->getElement()->isDependent() ||
           cast<ArrayType>(this)->getSizeValue()->isDependent();
  case TK_HeapArray:
  case TK_View:
    return (cast<DescriptorType>(this)->getRankParam() &&
            cast<DescriptorType>(this)->getRankParam()->isDependent()) ||
           cast<DescriptorType>(this)->getElement()->isDependent();
  case TK_Struct:
    // `Split<T, R>` is what its halves are.
    if (const ViewType *Half = cast<StructType>(this)->getDecl()->SplitOf)
      return Half->isDependent();
    for (const Type *A : cast<StructType>(this)->getDecl()->TypeArgs)
      if (A->isDependent())
        return true;
    return false;
  case TK_Function: {
    const auto *F = cast<FunctionType>(this);
    for (const Type *P : F->getParams())
      if (P->isDependent())
        return true;
    return F->getResult()->isDependent();
  }
  }
  return false;
}

static bool findBorrow(const Type *T, bool MutOnly) {
  if (const auto *P = dyn_cast<TypeParamType>(T))
    return !P->isValueParam() && !P->hasConcept();
  if (const auto *R = dyn_cast<ReferenceType>(T))
    return !MutOnly || R->isMut() || findBorrow(R->getPointee(), MutOnly);
  if (const auto *V = dyn_cast<ViewType>(T))
    return !MutOnly || V->isMut() || findBorrow(V->getElement(), MutOnly);
  if (const auto *A = dyn_cast<ArrayType>(T))
    return findBorrow(A->getElement(), MutOnly);
  if (const auto *H = dyn_cast<HeapArrayType>(T))
    return findBorrow(H->getElement(), MutOnly);
  if (const auto *S = dyn_cast<StructType>(T)) {
    for (const FieldDecl *F : S->getDecl()->Fields)
      if (F->Ty && findBorrow(F->Ty, MutOnly))
        return true;
  }
  if (const auto *E = dyn_cast<EnumType>(T))
    for (const EnumDecl::Variant &V : E->getDecl()->Variants)
      for (const Type *P : V.Payload)
        if (P && findBorrow(P, MutOnly))
          return true;
  return false;
}

bool Type::hasBorrow() const { return findBorrow(this, false); }
bool Type::hasMutBorrow() const { return findBorrow(this, true); }

std::string Type::str() const {
  switch (K) {
  case TK_Builtin:
    return cast<BuiltinType>(this)->getName();
  case TK_Pointer: {
    const auto *P = cast<PointerType>(this);
    return (P->isMut() ? "*mut " : "*") + P->getPointee()->str();
  }
  case TK_Reference: {
    const auto *R = cast<ReferenceType>(this);
    return (R->isMut() ? "&mut " : "&") + R->getPointee()->str();
  }
  case TK_Array: {
    const auto *A = cast<ArrayType>(this);
    return "[" + A->getSizeValue()->str() + "]" + A->getElement()->str();
  }
  case TK_HeapArray: {
    const auto *A = cast<HeapArrayType>(this);
    return "Array<" + A->getElement()->str() + ", " +
           (A->getRankParam() ? A->getRankParam()->str()
                              : std::to_string(A->getRank())) +
           ">";
  }
  case TK_View: {
    const auto *V = cast<ViewType>(this);
    return std::string("View<") + (V->isMut() ? "mut " : "") +
           V->getElement()->str() + ", " +
           (V->getRankParam() ? V->getRankParam()->str()
                              : std::to_string(V->getRank())) +
           (V->isStrided() ? ", Strided>" : ">");
  }
  case TK_Struct: {
    // An instance has its arguments in its name; the generic itself is
    // shown with its parameters.
    const StructDecl *D = cast<StructType>(this)->getDecl();
    std::string S = D->Name.str();
    // A closure is named by the signature of its lambda.
    for (size_t I = 0; I != D->Generics.size() && !D->ClosureOf; ++I)
      S += (I ? ", " : "<") + D->Generics[I].Name.str() +
           (I + 1 == D->Generics.size() ? ">" : "");
    return S;
  }
  case TK_ConstInt:
    if (const Type *VT = cast<ConstIntType>(this)->getValueTy();
        VT && VT->isBool())
      return cast<ConstIntType>(this)->getValue() ? "true" : "false";
    return std::to_string(cast<ConstIntType>(this)->getValue());
  case TK_ConstExpr: {
    const auto *X = cast<ConstExprType>(this);
    auto Prec = [](const Type *T) {
      const auto *E = dyn_cast<ConstExprType>(T);
      if (!E)
        return isa<ConstIntType>(T) && cast<ConstIntType>(T)->getValue() < 0
                   ? 3
                   : 4;
      return E->getOp() == ConstExprType::Neg   ? 3
             : E->getOp() >= ConstExprType::Mul ? 2
                                                : 1;
    };
    auto Operand = [&](const Type *T, int Min) {
      return Prec(T) < Min ? "(" + T->str() + ")" : T->str();
    };
    if (X->getOp() == ConstExprType::Neg)
      return "-" + Operand(X->getLHS(), 4);
    int P = Prec(X);
    return Operand(X->getLHS(), P) + " " + "+-*/%"[X->getOp()] + " " +
           Operand(X->getRHS(), P + 1);
  }
  case TK_Enum:
    return cast<EnumType>(this)->getDecl()->Name.str();
  case TK_Function: {
    const auto *F = cast<FunctionType>(this);
    std::string S = "fn(";
    for (size_t I = 0; I != F->getParams().size(); ++I)
      S += (I ? ", " : "") + F->getParams()[I]->str();
    if (F->isVariadic())
      S += F->getParams().empty() ? "..." : ", ...";
    S += ")";
    if (!F->getResult()->isVoid())
      S += " -> " + F->getResult()->str();
    return S;
  }
  case TK_TypeParam:
    return cast<TypeParamType>(this)->getName().str();
  case TK_Assoc:
    return cast<AssocType>(this)->getBase()->str() +
           "::" + cast<AssocType>(this)->getName().str();
  case TK_Error:
    return "<error>";
  }
  return "";
}
