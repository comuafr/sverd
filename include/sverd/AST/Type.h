//===- Type.h - Semantic types ----------------------------------*- C++ -*-===//
//
// Types are uniqued by the ASTContext: two types are equal exactly when their
// pointers are equal.
//
//===----------------------------------------------------------------------===//
#ifndef SVERD_AST_TYPE_H
#define SVERD_AST_TYPE_H

#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/Support/Casting.h"
#include <cstdint>
#include <string>
#include <vector>

namespace sverd {

class StructDecl;
class EnumDecl;

class Type {
public:
  enum Kind {
    TK_Builtin,
    TK_Pointer,
    TK_Reference,
    TK_Array,
    TK_HeapArray,
    TK_View,
    TK_Struct,
    TK_Enum,
    TK_Function,
    /// Abstract type parameter of a generic (plan §3.9).
    TK_TypeParam,
    /// Type of an expression that failed to check; silences follow-up errors.
    TK_Error,
  };

private:
  const Kind K;

protected:
  explicit Type(Kind K) : K(K) {}

public:
  Kind getKind() const { return K; }

  bool isError() const { return K == TK_Error; }
  bool isVoid() const;
  bool isBool() const;
  bool isInteger() const;
  bool isSignedInteger() const;
  bool isFloat() const;
  bool isNumeric() const { return isInteger() || isFloat(); }
  bool isReference() const { return K == TK_Reference; }
  bool isPointer() const { return K == TK_Pointer; }
  bool isEnum() const { return K == TK_Enum; }
  /// Structs and arrays: values that live in memory rather than in a register.
  bool isAggregate() const {
    return K == TK_Struct || K == TK_Array || isDescriptor();
  }
  /// `Array<T, R>` and `View<T, R>`: a pointer to the elements followed by
  /// extents, and strides for a view (plan §3.6).
  bool isDescriptor() const { return K == TK_HeapArray || K == TK_View; }

  /// Whether values of this type are moved rather than copied: the type has
  /// a destructor, or contains one that has (plan §3.5). A type parameter
  /// is, as long as no constraint says its values can be copied.
  bool isMoveOnly() const;

  /// Whether the type mentions a type parameter: it belongs to the body or
  /// to the signature of a generic.
  bool isDependent() const;

  /// Whether a value of this type holds a reference or a view, and so
  /// depends on memory it does not own (plan §3.4). Raw pointers do not
  /// count: they are outside the guardrails. A type parameter may stand for
  /// such a type.
  bool hasBorrow() const;
  /// The same, for a reference or a view that allows writing.
  bool hasMutBorrow() const;

  /// Source spelling of the type, as used in diagnostics and in the HIR.
  std::string str() const;
};

class BuiltinType : public Type {
public:
  enum BuiltinKind {
    I8,
    I16,
    I32,
    I64,
    ISize,
    U8,
    U16,
    U32,
    U64,
    USize,
    F32,
    F64,
    Bool,
    Void,
  };

private:
  BuiltinKind BK;

public:
  explicit BuiltinType(BuiltinKind BK) : Type(TK_Builtin), BK(BK) {}

  BuiltinKind getBuiltinKind() const { return BK; }
  const char *getName() const;
  /// Width in bits; `isize` and `usize` are 64 bits on every supported target.
  unsigned getBitWidth() const;

  static bool classof(const Type *T) { return T->getKind() == TK_Builtin; }
};

/// Raw pointer: `*T` or `*mut T`.
class PointerType : public Type {
  Type *Pointee;
  bool Mut;

public:
  PointerType(Type *Pointee, bool Mut)
      : Type(TK_Pointer), Pointee(Pointee), Mut(Mut) {}
  Type *getPointee() const { return Pointee; }
  bool isMut() const { return Mut; }
  static bool classof(const Type *T) { return T->getKind() == TK_Pointer; }
};

/// Reference: `&T` or `&mut T`.
class ReferenceType : public Type {
  Type *Pointee;
  bool Mut;

public:
  ReferenceType(Type *Pointee, bool Mut)
      : Type(TK_Reference), Pointee(Pointee), Mut(Mut) {}
  Type *getPointee() const { return Pointee; }
  bool isMut() const { return Mut; }
  static bool classof(const Type *T) { return T->getKind() == TK_Reference; }
};

/// Stack array `[N]T`.
class ArrayType : public Type {
  Type *Element;
  uint64_t Size;

public:
  ArrayType(Type *Element, uint64_t Size)
      : Type(TK_Array), Element(Element), Size(Size) {}
  Type *getElement() const { return Element; }
  uint64_t getSize() const { return Size; }
  static bool classof(const Type *T) { return T->getKind() == TK_Array; }
};

/// What `Array<T, R>` and `View<T, R>` share: a rank, an element type and
/// a representation made of a data pointer followed by `isize` values.
class DescriptorType : public Type {
  Type *Element;
  unsigned Rank;
  Type *DataPtr;
  Type *IndexTy;

protected:
  DescriptorType(Kind K, Type *Element, unsigned Rank, Type *DataPtr,
                 Type *IndexTy)
      : Type(K), Element(Element), Rank(Rank), DataPtr(DataPtr),
        IndexTy(IndexTy) {}

public:
  Type *getElement() const { return Element; }
  unsigned getRank() const { return Rank; }
  /// Type of the first leaf, a raw pointer to the elements.
  Type *getDataPointer() const { return DataPtr; }
  /// `isize`, the type of the other leaves.
  Type *getIndexType() const { return IndexTy; }
  /// Number of `isize` leaves: the extents, then for a view its dynamic
  /// strides.
  unsigned getNumInts() const;
  static bool classof(const Type *T) { return T->isDescriptor(); }
};

/// How the elements of a view are laid out (plan §3.6). `ColMajor`: the
/// stride of the first dimension is statically 1, the others are dynamic.
/// `Strided`: every stride is dynamic.
enum class ViewLayout { ColMajor, Strided };

/// Heap array `Array<T, R>`: owns its elements, move-only.
class HeapArrayType : public DescriptorType {
public:
  HeapArrayType(Type *Element, unsigned Rank, Type *DataPtr, Type *IndexTy)
      : DescriptorType(TK_HeapArray, Element, Rank, DataPtr, IndexTy) {}
  static bool classof(const Type *T) { return T->getKind() == TK_HeapArray; }
};

/// `View<T, R, Layout>` or `View<mut T, R, Layout>`: does not own its
/// elements, Copy.
class ViewType : public DescriptorType {
  bool Mut;
  ViewLayout Layout;

public:
  ViewType(Type *Element, bool Mut, unsigned Rank, ViewLayout Layout,
           Type *DataPtr, Type *IndexTy)
      : DescriptorType(TK_View, Element, Rank, DataPtr, IndexTy), Mut(Mut),
        Layout(Layout) {}
  bool isMut() const { return Mut; }
  ViewLayout getLayout() const { return Layout; }
  bool isStrided() const { return Layout == ViewLayout::Strided; }
  static bool classof(const Type *T) { return T->getKind() == TK_View; }
};

inline unsigned DescriptorType::getNumInts() const {
  if (getKind() == TK_View)
    return static_cast<const ViewType *>(this)->isStrided() ? 2 * Rank
                                                            : 2 * Rank - 1;
  return Rank;
}

class StructType : public Type {
  StructDecl *Decl;

public:
  explicit StructType(StructDecl *Decl) : Type(TK_Struct), Decl(Decl) {}
  StructDecl *getDecl() const { return Decl; }
  static bool classof(const Type *T) { return T->getKind() == TK_Struct; }
};

/// Enum without payload: a small integer with named values (plan §3.12).
class EnumType : public Type {
  EnumDecl *Decl;

public:
  explicit EnumType(EnumDecl *Decl) : Type(TK_Enum), Decl(Decl) {}
  EnumDecl *getDecl() const { return Decl; }
  static bool classof(const Type *T) { return T->getKind() == TK_Enum; }
};

class FunctionType : public Type {
  std::vector<Type *> Params;
  Type *Result;
  bool Variadic;

public:
  FunctionType(std::vector<Type *> Params, Type *Result, bool Variadic)
      : Type(TK_Function), Params(std::move(Params)), Result(Result),
        Variadic(Variadic) {}
  llvm::ArrayRef<Type *> getParams() const { return Params; }
  Type *getResult() const { return Result; }
  bool isVariadic() const { return Variadic; }
  static bool classof(const Type *T) { return T->getKind() == TK_Function; }
};

/// A type parameter of a generic function or struct. Each declaration has
/// its own: two parameters named `T` are different types.
class TypeParamType : public Type {
  llvm::StringRef Name;
  unsigned Index;

public:
  TypeParamType(llvm::StringRef Name, unsigned Index)
      : Type(TK_TypeParam), Name(Name), Index(Index) {}
  llvm::StringRef getName() const { return Name; }
  /// Position among the parameters of the declaration.
  unsigned getIndex() const { return Index; }
  static bool classof(const Type *T) { return T->getKind() == TK_TypeParam; }
};

class ErrorType : public Type {
public:
  ErrorType() : Type(TK_Error) {}
  static bool classof(const Type *T) { return T->getKind() == TK_Error; }
};

} // namespace sverd

#endif
