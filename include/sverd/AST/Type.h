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
    TK_Struct,
    TK_Enum,
    TK_Function,
    /// Abstract type parameter of a generic. Unused before M3, but present
    /// from M0 so the type checker is written around it (plan §6.4).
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
  bool isAggregate() const { return K == TK_Struct || K == TK_Array; }

  /// Whether values of this type are moved rather than copied: the type has
  /// a destructor, or contains one that has (plan §3.5).
  bool isMoveOnly() const;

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

class TypeParamType : public Type {
  llvm::StringRef Name;

public:
  explicit TypeParamType(llvm::StringRef Name)
      : Type(TK_TypeParam), Name(Name) {}
  llvm::StringRef getName() const { return Name; }
  static bool classof(const Type *T) { return T->getKind() == TK_TypeParam; }
};

class ErrorType : public Type {
public:
  ErrorType() : Type(TK_Error) {}
  static bool classof(const Type *T) { return T->getKind() == TK_Error; }
};

} // namespace sverd

#endif
