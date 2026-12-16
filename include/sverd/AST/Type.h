//===- Type.h - Semantic types ----------------------------------*- C++ -*-===//
//
// Types are uniqued by the ASTContext: two types are equal exactly when their
// pointers are equal.
//
//===----------------------------------------------------------------------===//
#ifndef SVERD_AST_TYPE_H
#define SVERD_AST_TYPE_H

#include "sverd/Basic/SourceManager.h"
#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/Support/Casting.h"
#include <cassert>
#include <cstdint>
#include <string>
#include <vector>

namespace sverd {

class StructDecl;
class EnumDecl;
class ConceptDecl;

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
    /// `T::Real`: the associated type a concept of a type parameter
    /// declares (plan §3.9).
    TK_Assoc,
    /// A value in the place of a generic argument or of an array size: an
    /// integer, or an expression on value parameters (plan §3.9).
    TK_ConstInt,
    TK_ConstExpr,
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
  /// An enum without payload: a small integer (plan §3.12).
  bool isEnum() const;
  /// An enum one of whose variants carries values: a tag followed by the
  /// payload of the variant, in memory like a struct.
  bool isSum() const;
  /// `Option<&T>` or `Option<&mut T>`: a sum held in one pointer, null for
  /// `None`, which C sees as a pointer (plan §3.12).
  bool isOptionRef() const;
  /// Not a type but a compile-time value, where the arguments of a generic
  /// mix both: `Matrix<f64, 3, N + 1>`. Its type is `isize`.
  bool isValue() const;
  /// Structs and arrays: values that live in memory rather than in a register.
  bool isAggregate() const {
    return K == TK_Struct || K == TK_Array || isDescriptor() ||
           (isSum() && !isOptionRef());
  }
  /// `Array<T, R>` and `View<T, R>`: a pointer to the elements followed by
  /// extents, and strides for a view (plan §3.6).
  bool isDescriptor() const { return K == TK_HeapArray || K == TK_View; }

  /// Whether values of this type are moved rather than copied: the type has
  /// a destructor, or contains one that has (plan §3.5). A type parameter
  /// is, unless its `Copy` constraint says its values can be copied.
  bool isMoveOnly() const;

  /// Whether the type mentions a generic parameter, of type or of value:
  /// it belongs to the body or to the signature of a generic.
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
  Type *Size;

public:
  ArrayType(Type *Element, Type *Size)
      : Type(TK_Array), Element(Element), Size(Size) {}
  Type *getElement() const { return Element; }
  /// The size as a value: an integer, or in a generic an expression on
  /// value parameters, `[M * N]T`.
  Type *getSizeValue() const { return Size; }
  /// Whether the size is a number, which it is outside generics.
  bool hasKnownSize() const;
  uint64_t getSize() const;
  static bool classof(const Type *T) { return T->getKind() == TK_Array; }
};

/// What `Array<T, R>` and `View<T, R>` share: a rank, an element type and
/// a representation made of a data pointer followed by `isize` values.
class DescriptorType : public Type {
  Type *Element;
  unsigned Rank;
  Type *DataPtr;
  Type *IndexTy;
  /// `View<T, R>` in a generic over the rank: the value parameter `R`.
  /// The rank is then 0, and only an instance has a layout.
  Type *RankParam = nullptr;

protected:
  DescriptorType(Kind K, Type *Element, unsigned Rank, Type *DataPtr,
                 Type *IndexTy)
      : Type(K), Element(Element), Rank(Rank), DataPtr(DataPtr),
        IndexTy(IndexTy) {}

public:
  Type *getElement() const { return Element; }
  unsigned getRank() const { return Rank; }
  Type *getRankParam() const { return RankParam; }
  void setRankParam(Type *R) { RankParam = R; }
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

/// An enum (plan §3.12). Without payload, a small integer with named
/// values; with one, a tag and the values of the variant.
class EnumType : public Type {
  EnumDecl *Decl;
  bool Sum;

public:
  EnumType(EnumDecl *Decl, bool Sum) : Type(TK_Enum), Decl(Decl), Sum(Sum) {}
  EnumDecl *getDecl() const { return Decl; }
  bool hasPayload() const { return Sum; }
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

/// A parameter of a generic function or struct: a type `T`, or a value
/// `N: isize`. Each declaration has its own: two parameters named `T` are
/// different types.
class TypeParamType : public Type {
  llvm::StringRef Name;
  unsigned Index;
  bool Value;
  bool Copy = false;
  bool Concept = false;
  Type *ValueTy = nullptr;

public:
  TypeParamType(llvm::StringRef Name, unsigned Index, bool Value = false)
      : Type(TK_TypeParam), Name(Name), Index(Index), Value(Value) {}
  llvm::StringRef getName() const { return Name; }
  /// `N: isize`: stands for a value, not for a type.
  bool isValueParam() const { return Value; }
  /// The type of a value parameter that is not an `isize` (`K: i32`,
  /// `B: bool`); null for an `isize` and for a type parameter.
  Type *getValueTy() const { return ValueTy; }
  void setValueTy(Type *T) { ValueTy = T; }
  /// `where T: Copy`: only stands for types whose values are copied, so a
  /// value of the type is (plan §3.5).
  bool isCopy() const { return Copy; }
  void setCopy() { Copy = true; }
  /// Constrained by a declared concept (`where T: Numeric`): the types it
  /// stands for hold no reference nor view (plan §3.9).
  bool hasConcept() const { return Concept; }
  void setHasConcept() { Concept = true; }
  /// Position among the parameters of the declaration.
  unsigned getIndex() const { return Index; }
  /// Where it is declared.
  SourceLoc Loc;
  static bool classof(const Type *T) { return T->getKind() == TK_TypeParam; }
};

/// `T::Real`: the type that the impl of a concept gives under the name
/// `Real` for the type `T` stands for (plan §3.9). Nothing is known of it
/// in the body of a generic but that it holds no reference nor view; an
/// instance has the type itself.
class AssocType : public Type {
  /// A type parameter, or an associated type again (`T::Real::Real`).
  Type *Base;
  const ConceptDecl *Concept;
  unsigned Index;
  llvm::StringRef Name;

public:
  AssocType(Type *Base, const ConceptDecl *Concept, unsigned Index,
            llvm::StringRef Name)
      : Type(TK_Assoc), Base(Base), Concept(Concept), Index(Index), Name(Name) {
  }
  Type *getBase() const { return Base; }
  /// The type parameter it all starts from.
  TypeParamType *getRoot() const;
  /// The concept that declares it, and its position there.
  const ConceptDecl *getConcept() const { return Concept; }
  unsigned getIndex() const { return Index; }
  llvm::StringRef getName() const { return Name; }
  /// Declared `type Name: Copy;`.
  bool isCopy() const;
  static bool classof(const Type *T) { return T->getKind() == TK_Assoc; }
};

/// An `isize` known at compile time, as a generic argument or as the size
/// of an array.
class ConstIntType : public Type {
  int64_t Value;
  Type *Ty;

public:
  explicit ConstIntType(int64_t Value, Type *Ty = nullptr)
      : Type(TK_ConstInt), Value(Value), Ty(Ty) {}
  int64_t getValue() const { return Value; }
  /// The type of the value when it is not an `isize`: another integer
  /// type or `bool`, for a value parameter of that type. Null otherwise.
  Type *getValueTy() const { return Ty; }
  static bool classof(const Type *T) { return T->getKind() == TK_ConstInt; }
};

/// An `isize` expression on value parameters: `M * N`, `N + 1`. Uniqued by
/// its shape: two expressions are the same value when they are written the
/// same, once the constant parts are computed. Without a parameter left,
/// it is an operation that has no value, such as a division by zero.
class ConstExprType : public Type {
public:
  enum Op { Add, Sub, Mul, Div, Rem, Neg };

private:
  Op O;
  Type *LHS, *RHS;

public:
  ConstExprType(Op O, Type *LHS, Type *RHS)
      : Type(TK_ConstExpr), O(O), LHS(LHS), RHS(RHS) {}
  Op getOp() const { return O; }
  /// The operand of `Neg` is the left one.
  Type *getLHS() const { return LHS; }
  Type *getRHS() const { return RHS; }
  static bool classof(const Type *T) { return T->getKind() == TK_ConstExpr; }
};

inline bool ArrayType::hasKnownSize() const {
  return Size->getKind() == TK_ConstInt &&
         static_cast<const ConstIntType *>(Size)->getValue() >= 0;
}
inline uint64_t ArrayType::getSize() const {
  assert(hasKnownSize() && "the size of the array depends on a parameter");
  return static_cast<const ConstIntType *>(Size)->getValue();
}

class ErrorType : public Type {
public:
  ErrorType() : Type(TK_Error) {}
  static bool classof(const Type *T) { return T->getKind() == TK_Error; }
};

} // namespace sverd

#endif
