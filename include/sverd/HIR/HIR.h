//===- HIR.h - High-level intermediate representation -----------*- C++ -*-===//
//
// The HIR sits between Sema and CodeGen (plan §6.3). It is typed, desugared
// and structured: loops and array accesses keep their shape, places and
// copies are explicit, calls are resolved. Analyses, constant evaluation,
// monomorphisation and elaboration all work on it.
//
// It has two states. A generic function has type parameters in its types,
// calls that carry type arguments, and calls through a `where F: fn(...)`
// constraint. Monomorphisation (sverd/Lower/Monomorphize.h) makes the
// concrete state, the only one elaboration for CodeGen, the interpreter and
// CodeGen see.
//
//===----------------------------------------------------------------------===//
#ifndef SVERD_HIR_HIR_H
#define SVERD_HIR_HIR_H

#include "sverd/AST/AST.h"
#include "sverd/AST/ASTContext.h"
#include "sverd/Basic/Diagnostics.h"
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace sverd {
namespace hir {

class Function;

/// A parameter, a `let` variable or a loop variable.
struct Local {
  unsigned Id;
  llvm::StringRef Name;
  Type *Ty;
  bool Mutable;
  bool IsParam;
  bool MayAlias;
  /// `[[replaces]]`: the function may assign a move-only value through this
  /// `&mut` parameter, which leaves the views of the old value dangling.
  bool Replaces = false;
  /// A `bool` local that tells at run time whether this one still holds a
  /// value to destroy. Set by elaboration, for the locals whose state is
  /// not known statically at a point of destruction (plan §3.5).
  Local *DropFlag = nullptr;
  /// Set by elaboration for an immutable reference or read-only view whose
  /// memory is reached only through these read-only parameters of the
  /// function: CodeGen puts what is read through it in their alias scopes
  /// (plan §3.4, D108).
  std::vector<Local *> ReadsThrough;
};

class Expr {
public:
  enum Kind {
    // Places: expressions that designate memory.
    EK_Local,
    EK_Field,
    EK_Index,
    EK_Element,
    EK_Deref,
    EK_EnumPayload,
    EK_Materialize,
    // Values.
    EK_IntLit,
    EK_FloatLit,
    EK_BoolLit,
    EK_StringLit,
    EK_Copy,
    EK_AddrOf,
    EK_Unary,
    EK_Binary,
    EK_Cast,
    EK_Coerce,
    EK_Call,
    EK_CallIndirect,
    EK_CallValue,
    EK_FnAddr,
    EK_Select,
    EK_BlockValue,
    EK_FusedCall,
    EK_ArrayLit,
    EK_ArrayRepeat,
    EK_StructLit,
    EK_BoundsCheck,
    EK_Panic,
    EK_Math,
    EK_ArrayNew,
    EK_ArrayClone,
    EK_ViewOf,
    EK_ViewFromRaw,
    EK_Subview,
    EK_Split,
    EK_Extent,
    EK_EnumLit,
    EK_EnumMake,
    EK_EnumTag,
    /// Only in a generic function: gone after monomorphisation.
    EK_ParamValue,
    EK_TypeQuery,
  };

private:
  const Kind K;

public:
  Type *Ty;
  SourceLoc Loc;

  Expr(Kind K, Type *Ty, SourceLoc Loc) : K(K), Ty(Ty), Loc(Loc) {}
  Kind getKind() const { return K; }
  bool isPlace() const { return K <= EK_Materialize; }
};

class LocalExpr : public Expr {
public:
  Local *L;
  LocalExpr(Local *L, SourceLoc Loc) : Expr(EK_Local, L->Ty, Loc), L(L) {}
  static bool classof(const Expr *E) { return E->getKind() == EK_Local; }
};

/// A field of the struct place `Base`.
class FieldExpr : public Expr {
public:
  Expr *Base;
  FieldDecl *Field;
  FieldExpr(Expr *Base, FieldDecl *Field, SourceLoc Loc)
      : Expr(EK_Field, Field->Ty, Loc), Base(Base), Field(Field) {}
  static bool classof(const Expr *E) { return E->getKind() == EK_Field; }
};

/// Element of the array place `Base`. The index stays unlinearised.
class IndexExpr : public Expr {
public:
  Expr *Base;
  Expr *Index;
  IndexExpr(Expr *Base, Expr *Index, Type *Ty, SourceLoc Loc)
      : Expr(EK_Index, Ty, Loc), Base(Base), Index(Index) {}
  static bool classof(const Expr *E) { return E->getKind() == EK_Index; }
};

/// Element of an `Array` or of a `View` (plan §3.6). `Base` is the place
/// of the array, or the value of the view; there is one index per
/// dimension, unlinearised. With `Checked`, each index is compared to the
/// extent of its dimension.
class ElementExpr : public Expr {
public:
  Expr *Base;
  std::vector<Expr *> Indices;
  bool Checked;
  /// In a generic over the rank: the one index is the variable of a loop
  /// that stands for a nest (ForStmt::NestRank), and each instance has
  /// the indices of its nest here.
  bool NestIndices = false;
  ElementExpr(Expr *Base, std::vector<Expr *> Indices, bool Checked, Type *Ty,
              SourceLoc Loc)
      : Expr(EK_Element, Ty, Loc), Base(Base), Indices(std::move(Indices)),
        Checked(Checked) {}
  static bool classof(const Expr *E) { return E->getKind() == EK_Element; }
};

/// The place a reference value points to.
class DerefExpr : public Expr {
public:
  Expr *Ref;
  DerefExpr(Expr *Ref, Type *Ty, SourceLoc Loc)
      : Expr(EK_Deref, Ty, Loc), Ref(Ref) {}
  static bool classof(const Expr *E) { return E->getKind() == EK_Deref; }
};

/// The value number `Index` that the enum place `Base` carries when it is
/// the variant `Variant`. Only read where the tag was tested.
class EnumPayloadExpr : public Expr {
public:
  Expr *Base;
  unsigned Variant, Index;
  EnumPayloadExpr(Expr *Base, unsigned Variant, unsigned Index, Type *Ty,
                  SourceLoc Loc)
      : Expr(EK_EnumPayload, Ty, Loc), Base(Base), Variant(Variant),
        Index(Index) {}
  static bool classof(const Expr *E) { return E->getKind() == EK_EnumPayload; }
};

/// An anonymous temporary holding `Value`, used as a place (`f().x`).
class MaterializeExpr : public Expr {
public:
  Expr *Value;
  MaterializeExpr(Expr *Value, SourceLoc Loc)
      : Expr(EK_Materialize, Value->Ty, Loc), Value(Value) {}
  static bool classof(const Expr *E) { return E->getKind() == EK_Materialize; }
};

class IntLitExpr : public Expr {
public:
  uint64_t Value;
  IntLitExpr(uint64_t Value, Type *Ty, SourceLoc Loc)
      : Expr(EK_IntLit, Ty, Loc), Value(Value) {}
  static bool classof(const Expr *E) { return E->getKind() == EK_IntLit; }
};

/// The value of a value parameter of the generic function around, `N` of
/// `fn f<N: isize>`: an integer literal in each instance (plan §3.9).
class ParamValueExpr : public Expr {
public:
  TypeParamType *Param;
  ParamValueExpr(TypeParamType *Param, Type *Ty, SourceLoc Loc)
      : Expr(EK_ParamValue, Ty, Loc), Param(Param) {}
  static bool classof(const Expr *E) { return E->getKind() == EK_ParamValue; }
};

/// `sizeof(T)` or `is_copy<T>` of a type made with a type parameter of
/// the generic function around: a literal in each instance (plan §3.9).
class TypeQueryExpr : public Expr {
public:
  bool IsCopy;
  Type *Of;
  TypeQueryExpr(bool IsCopy, Type *Of, Type *Ty, SourceLoc Loc)
      : Expr(EK_TypeQuery, Ty, Loc), IsCopy(IsCopy), Of(Of) {}
  static bool classof(const Expr *E) { return E->getKind() == EK_TypeQuery; }
};

class FloatLitExpr : public Expr {
public:
  double Value;
  FloatLitExpr(double Value, Type *Ty, SourceLoc Loc)
      : Expr(EK_FloatLit, Ty, Loc), Value(Value) {}
  static bool classof(const Expr *E) { return E->getKind() == EK_FloatLit; }
};

class BoolLitExpr : public Expr {
public:
  bool Value;
  BoolLitExpr(bool Value, Type *Ty, SourceLoc Loc)
      : Expr(EK_BoolLit, Ty, Loc), Value(Value) {}
  static bool classof(const Expr *E) { return E->getKind() == EK_BoolLit; }
};

class StringLitExpr : public Expr {
public:
  llvm::StringRef Value;
  StringLitExpr(llvm::StringRef Value, Type *Ty, SourceLoc Loc)
      : Expr(EK_StringLit, Ty, Loc), Value(Value) {}
  static bool classof(const Expr *E) { return E->getKind() == EK_StringLit; }
};

/// Reads the value of a place. For a move-only type the read is a move: the
/// place, a local, no longer holds a value afterwards (plan §3.5).
class CopyExpr : public Expr {
public:
  Expr *Place;
  bool IsMove;
  /// `p.read()` (D80): the value is moved out of a raw pointer, and the
  /// program answers for what the memory holds afterwards.
  bool Raw = false;
  CopyExpr(Expr *Place, SourceLoc Loc)
      : Expr(EK_Copy, Place->Ty, Loc), Place(Place),
        IsMove(Place->Ty->isMoveOnly()) {}
  static bool classof(const Expr *E) { return E->getKind() == EK_Copy; }
};

class AddrOfExpr : public Expr {
public:
  Expr *Place;
  bool Mut;
  AddrOfExpr(Expr *Place, bool Mut, Type *Ty, SourceLoc Loc)
      : Expr(EK_AddrOf, Ty, Loc), Place(Place), Mut(Mut) {}
  static bool classof(const Expr *E) { return E->getKind() == EK_AddrOf; }
};

class UnaryExpr : public Expr {
public:
  UnaryOp Op;
  Expr *Sub;
  /// Panic on signed overflow instead of leaving it undefined.
  bool Checked = false;
  UnaryExpr(UnaryOp Op, Expr *Sub, SourceLoc Loc)
      : Expr(EK_Unary, Sub->Ty, Loc), Op(Op), Sub(Sub) {}
  static bool classof(const Expr *E) { return E->getKind() == EK_Unary; }
};

/// `&&` and `||` evaluate their right operand only when needed.
class BinaryExpr : public Expr {
public:
  BinaryOp Op;
  Expr *LHS, *RHS;
  /// Panic on signed overflow, division by zero or an out-of-range shift
  /// instead of leaving them undefined (debug checks, plan §7).
  bool Checked = false;
  BinaryExpr(BinaryOp Op, Expr *LHS, Expr *RHS, Type *Ty, SourceLoc Loc)
      : Expr(EK_Binary, Ty, Loc), Op(Op), LHS(LHS), RHS(RHS) {}
  static bool classof(const Expr *E) { return E->getKind() == EK_Binary; }
};

/// Explicit numeric conversion (`as`).
class CastExpr : public Expr {
public:
  Expr *Sub;
  /// Debug check that a floating-point value fits in the integer type.
  bool Checked = false;
  CastExpr(Expr *Sub, Type *Ty, SourceLoc Loc)
      : Expr(EK_Cast, Ty, Loc), Sub(Sub) {}
  static bool classof(const Expr *E) { return E->getKind() == EK_Cast; }
};

/// Implicit coercion that drops `mut` from a reference or pointer type.
class CoerceExpr : public Expr {
public:
  Expr *Sub;
  CoerceExpr(Expr *Sub, Type *Ty, SourceLoc Loc)
      : Expr(EK_Coerce, Ty, Loc), Sub(Sub) {}
  static bool classof(const Expr *E) { return E->getKind() == EK_Coerce; }
};

class CallExpr : public Expr {
public:
  Function *Callee;
  std::vector<Expr *> Args;
  /// Written in an `unsafe` block: the arguments are not checked against
  /// each other for aliasing (plan §3.4).
  bool InUnsafe = false;
  /// When the callee is generic: what each of its type parameters stands
  /// for. Monomorphisation replaces the callee by its instance and
  /// empties this.
  std::vector<Type *> TypeArgs;
  CallExpr(Function *Callee, std::vector<Expr *> Args, Type *Ty, SourceLoc Loc)
      : Expr(EK_Call, Ty, Loc), Callee(Callee), Args(std::move(Args)) {}
  static bool classof(const Expr *E) { return E->getKind() == EK_Call; }
};

/// Call through a value of a function type (plan §3.8).
class CallIndirectExpr : public Expr {
public:
  Expr *Callee;
  std::vector<Expr *> Args;
  bool InUnsafe = false; // as in CallExpr
  CallIndirectExpr(Expr *Callee, std::vector<Expr *> Args, Type *Ty,
                   SourceLoc Loc)
      : Expr(EK_CallIndirect, Ty, Loc), Callee(Callee), Args(std::move(Args)) {}
  static bool classof(const Expr *E) { return E->getKind() == EK_CallIndirect; }
};

/// Call of the value at the place `Callee`, whose type is a type parameter
/// with a `where F: fn(...)` constraint (plan §3.8). Generic state only:
/// monomorphisation makes it the direct call of a closure, or a call
/// through a function pointer.
class CallValueExpr : public Expr {
public:
  Expr *Callee;
  std::vector<Expr *> Args;
  bool InUnsafe = false; // as in CallExpr
  CallValueExpr(Expr *Callee, std::vector<Expr *> Args, Type *Ty, SourceLoc Loc)
      : Expr(EK_CallValue, Ty, Loc), Callee(Callee), Args(std::move(Args)) {}
  static bool classof(const Expr *E) { return E->getKind() == EK_CallValue; }
};

/// A function used as a value: a pointer to it.
class FnAddrExpr : public Expr {
public:
  Function *Fn;
  /// For a generic Fn, what its type parameters stand for: the instance
  /// is made at the monomorphisation.
  std::vector<Type *> TypeArgs;
  FnAddrExpr(Function *Fn, Type *Ty, SourceLoc Loc)
      : Expr(EK_FnAddr, Ty, Loc), Fn(Fn) {}
  static bool classof(const Expr *E) { return E->getKind() == EK_FnAddr; }
};

/// `c ? a : b`; only the chosen operand is evaluated.
class SelectExpr : public Expr {
public:
  Expr *Cond, *Then, *Else;
  SelectExpr(Expr *Cond, Expr *Then, Expr *Else, SourceLoc Loc)
      : Expr(EK_Select, Then->Ty, Loc), Cond(Cond), Then(Then), Else(Else) {}
  static bool classof(const Expr *E) { return E->getKind() == EK_Select; }
};

class ArrayLitExpr : public Expr {
public:
  std::vector<Expr *> Elements;
  ArrayLitExpr(std::vector<Expr *> Elements, Type *Ty, SourceLoc Loc)
      : Expr(EK_ArrayLit, Ty, Loc), Elements(std::move(Elements)) {}
  static bool classof(const Expr *E) { return E->getKind() == EK_ArrayLit; }
};

/// `[value; N]`, N being the size of the array type.
class ArrayRepeatExpr : public Expr {
public:
  Expr *Value;
  ArrayRepeatExpr(Expr *Value, Type *Ty, SourceLoc Loc)
      : Expr(EK_ArrayRepeat, Ty, Loc), Value(Value) {}
  static bool classof(const Expr *E) { return E->getKind() == EK_ArrayRepeat; }
};

/// Field values in declaration order.
class StructLitExpr : public Expr {
public:
  std::vector<Expr *> Fields;
  /// The fields in the order the literal wrote them, which is the order
  /// their values are computed in; empty when it is that of the struct.
  std::vector<unsigned> Order;
  StructLitExpr(std::vector<Expr *> Fields, Type *Ty, SourceLoc Loc)
      : Expr(EK_StructLit, Ty, Loc), Fields(std::move(Fields)) {}
  /// The values in the order they are computed.
  std::vector<Expr *> inOrder() const {
    if (Order.empty())
      return Fields;
    std::vector<Expr *> Out;
    for (unsigned I : Order)
      Out.push_back(Fields[I]);
    return Out;
  }
  static bool classof(const Expr *E) { return E->getKind() == EK_StructLit; }
};

/// A variant of an enum without payload.
class EnumLitExpr : public Expr {
public:
  unsigned Variant;
  EnumLitExpr(unsigned Variant, Type *Ty, SourceLoc Loc)
      : Expr(EK_EnumLit, Ty, Loc), Variant(Variant) {}
  static bool classof(const Expr *E) { return E->getKind() == EK_EnumLit; }
};

/// A value of an enum with payloads: the variant and what it carries.
class EnumMakeExpr : public Expr {
public:
  unsigned Variant;
  std::vector<Expr *> Args;
  EnumMakeExpr(unsigned Variant, std::vector<Expr *> Args, Type *Ty,
               SourceLoc Loc)
      : Expr(EK_EnumMake, Ty, Loc), Variant(Variant), Args(std::move(Args)) {}
  static bool classof(const Expr *E) { return E->getKind() == EK_EnumMake; }
};

/// The number of the variant the enum place `Place` holds, as a `u8`.
class EnumTagExpr : public Expr {
public:
  Expr *Place;
  EnumTagExpr(Expr *Place, Type *U8, SourceLoc Loc)
      : Expr(EK_EnumTag, U8, Loc), Place(Place) {}
  static bool classof(const Expr *E) { return E->getKind() == EK_EnumTag; }
};

/// The value of `Index`, after checking `0 <= Index < Extent`; a failure is
/// a panic (plan §3.6, debug checks).
class BoundsCheckExpr : public Expr {
public:
  Expr *Index;
  uint64_t Extent;
  /// In a generic function, the extent when it is the size of an array
  /// that depends on a parameter; Extent is then set in each instance.
  Type *ExtentValue = nullptr;
  BoundsCheckExpr(Expr *Index, uint64_t Extent, SourceLoc Loc)
      : Expr(EK_BoundsCheck, Index->Ty, Loc), Index(Index), Extent(Extent) {}
  static bool classof(const Expr *E) { return E->getKind() == EK_BoundsCheck; }
};

/// `panic(msg)`: prints the message and aborts. Never returns.
class PanicExpr : public Expr {
public:
  Expr *Message;
  PanicExpr(Expr *Message, Type *VoidTy, SourceLoc Loc)
      : Expr(EK_Panic, VoidTy, Loc), Message(Message) {}
  static bool classof(const Expr *E) { return E->getKind() == EK_Panic; }
};

/// A function of `math` applied to values of one numeric type, which is
/// also the type of the result (plan §11).
class MathExpr : public Expr {
public:
  MathFn Fn;
  std::vector<Expr *> Args;
  /// Debug check: `abs` of the smallest signed integer.
  bool Checked = false;
  MathExpr(MathFn Fn, std::vector<Expr *> Args, Type *Ty, SourceLoc Loc)
      : Expr(EK_Math, Ty, Loc), Fn(Fn), Args(std::move(Args)) {}
  static bool classof(const Expr *E) { return E->getKind() == EK_Math; }
};

/// `Array::<T, R>::new(n0, ...)`: allocates the elements, zeroed. A
/// negative extent panics.
class ArrayNewExpr : public Expr {
public:
  /// One per dimension, or a single `[R]isize` that holds them all.
  std::vector<Expr *> Extents;
  ArrayNewExpr(std::vector<Expr *> Extents, Type *Ty, SourceLoc Loc)
      : Expr(EK_ArrayNew, Ty, Loc), Extents(std::move(Extents)) {}
  static bool classof(const Expr *E) { return E->getKind() == EK_ArrayNew; }
};

/// A new array with the extents and the elements of the one at the place
/// `Array`: `clone(&a)` (plan §3.5).
class ArrayCloneExpr : public Expr {
public:
  Expr *Array;
  ArrayCloneExpr(Expr *Array, SourceLoc Loc)
      : Expr(EK_ArrayClone, Array->Ty, Loc), Array(Array) {}
  static bool classof(const Expr *E) { return E->getKind() == EK_ArrayClone; }
};

/// The view of all the elements of the array at the place `Array`: what
/// `a.view()` does, and passing an array for a view parameter.
class ViewOfExpr : public Expr {
public:
  Expr *Array;
  ViewOfExpr(Expr *Array, Type *ViewTy, SourceLoc Loc)
      : Expr(EK_ViewOf, ViewTy, Loc), Array(Array) {}
  static bool classof(const Expr *E) { return E->getKind() == EK_ViewOf; }
};

/// `View::<T, R>::from_raw(p, n0, ...)`: the view of the elements that
/// start at the raw pointer `Ptr`, with these extents, laid out as those
/// of an array (plan §3.6). It has no root: the guardrails know nothing
/// of the memory it designates.
class ViewFromRawExpr : public Expr {
public:
  Expr *Ptr;
  /// As those of ArrayNewExpr.
  std::vector<Expr *> Extents;
  /// Debug check: no extent is negative, and the pointer is not null
  /// unless the view has no element.
  bool Checked;
  /// `from_raw_strides`: the strides the layout of the view keeps, in
  /// elements (one for each dimension but the first; all of them for a
  /// `Strided` view), the `lda` of a matrix of Fortran. Empty for an
  /// array of its own: each stride is the product of the extents before.
  std::vector<Expr *> Strides;
  ViewFromRawExpr(Expr *Ptr, std::vector<Expr *> Extents, bool Checked,
                  Type *ViewTy, SourceLoc Loc)
      : Expr(EK_ViewFromRaw, ViewTy, Loc), Ptr(Ptr),
        Extents(std::move(Extents)), Checked(Checked) {}
  static bool classof(const Expr *E) { return E->getKind() == EK_ViewFromRaw; }
};

/// `x[i, lo..hi, ..]`: the view of the elements selected (plan §3.6).
/// `Base` is as in ElementExpr. Each dimension is either fixed by an index
/// (`Lo`, with `IsRange` false) and disappears, or kept from `Lo` (null:
/// the start) to `Hi` (null: the end).
class SubviewExpr : public Expr {
public:
  struct Dim {
    bool IsRange;
    Expr *Lo, *Hi;
    SourceLoc Loc;
  };
  Expr *Base;
  std::vector<Dim> Dims;
  bool Checked;
  SubviewExpr(Expr *Base, std::vector<Dim> Dims, bool Checked, Type *ViewTy,
              SourceLoc Loc)
      : Expr(EK_Subview, ViewTy, Loc), Base(Base), Dims(std::move(Dims)),
        Checked(Checked) {}
  static bool classof(const Expr *E) { return E->getKind() == EK_Subview; }
};

/// `x.split_at(k)` or `x.split_at(k, d)`: the two views `x[.., ..k]` and
/// `x[.., k..]`, cut along dimension `Dim` (the last one unless written),
/// as a `Split` struct (plan §3.4). `Base` is as in ElementExpr and is
/// evaluated once. With `Checked`, `0 <= k <= extent` is verified.
class SplitExpr : public Expr {
public:
  Expr *Base;
  Expr *At;
  unsigned Dim;
  bool Checked;
  /// In a generic over the rank: `Dim` is the last dimension of each
  /// instance.
  bool LastDim = false;
  SplitExpr(Expr *Base, Expr *At, unsigned Dim, bool Checked, Type *SplitTy,
            SourceLoc Loc)
      : Expr(EK_Split, SplitTy, Loc), Base(Base), At(At), Dim(Dim),
        Checked(Checked) {}
  static bool classof(const Expr *E) { return E->getKind() == EK_Split; }
};

/// `x.extent(d)`, or `x.len()` when `Dim` is null: the product of the
/// extents. `Base` is as in ElementExpr.
class ExtentExpr : public Expr {
public:
  Expr *Base;
  Expr *Dim;
  /// What is read of the descriptor: an extent (or their product, without
  /// `Dim`), the stride of a dimension in elements, or the data pointer.
  enum Query { Extent, Stride, Data } What = Extent;
  /// In a generic over the rank: `Dim` is the dimension of the loop of
  /// the nest, or of the turn of the block (BlockStmt::PerDim), being
  /// made for an instance.
  bool NestDim = false;
  ExtentExpr(Expr *Base, Expr *Dim, Type *ISizeTy, SourceLoc Loc)
      : Expr(EK_Extent, ISizeTy, Loc), Base(Base), Dim(Dim) {}
  static bool classof(const Expr *E) { return E->getKind() == EK_Extent; }
};

//===----------------------------------------------------------------------===//

class Stmt {
public:
  enum Kind {
    SK_Block,
    SK_Let,
    SK_Assign,
    SK_Expr,
    SK_If,
    SK_While,
    SK_For,
    SK_Break,
    SK_Continue,
    SK_Return,
    SK_Drop,
    SK_AliasCheck,
    SK_EnumUnpack,
  };

private:
  const Kind K;

public:
  SourceLoc Loc;
  Stmt(Kind K, SourceLoc Loc) : K(K), Loc(Loc) {}
  Kind getKind() const { return K; }
};

class BlockStmt : public Stmt {
public:
  std::vector<Stmt *> Stmts;
  /// In a generic over the rank: the statements are those of one
  /// dimension, and an instance has them once per dimension.
  Type *PerDim = nullptr;
  BlockStmt(std::vector<Stmt *> Stmts, SourceLoc Loc)
      : Stmt(SK_Block, Loc), Stmts(std::move(Stmts)) {}
  static bool classof(const Stmt *S) { return S->getKind() == SK_Block; }
};

/// Statements run for a value: `Body`, then `Value`, which reads a
/// variable of a type that is copied, which `Body` declares. The loop of `any`,
/// `all` and `count` (plan §3.6, D72), where the call is.
class BlockValueExpr : public Expr {
public:
  BlockStmt *Body;
  Expr *Value;
  BlockValueExpr(BlockStmt *Body, Expr *Value, SourceLoc Loc)
      : Expr(EK_BlockValue, Value->Ty, Loc), Body(Body), Value(Value) {}
  static bool classof(const Expr *E) { return E->getKind() == EK_BlockValue; }
};

/// The call of a function with `[[fused]]` parameters (D100), made in place
/// by the monomorphisation: no other pass meets it.
class FusedCallExpr : public Expr {
public:
  /// An argument that is an expression on arrays.
  struct Arg {
    /// The other arguments: their value; the fields below are then unused.
    Expr *Plain = nullptr;
    /// Evaluates the operands, once.
    std::vector<Stmt *> Setup;
    /// The operand whose extents are those of the expression, a view.
    Local *Shape = nullptr;
    /// The element at Index: the statements of Pre, then Value. In a
    /// generic over the rank, the last index stands for all.
    std::vector<Local *> Index;
    std::vector<Stmt *> Pre;
    Expr *Value = nullptr;
    /// The variables Pre and Value declare.
    std::vector<Local *> Own;
  };
  Function *Callee;
  std::vector<Type *> TypeArgs;
  std::vector<Arg> Args;
  FusedCallExpr(Function *Callee, std::vector<Type *> TypeArgs, Type *Ty,
                SourceLoc Loc)
      : Expr(EK_FusedCall, Ty, Loc), Callee(Callee),
        TypeArgs(std::move(TypeArgs)) {}
  static bool classof(const Expr *E) { return E->getKind() == EK_FusedCall; }
};

class LetStmt : public Stmt {
public:
  Local *L;
  /// Null for a variable that the lowering assigns before it reads it
  /// (the value of `minval` by `operator<`, a choice with a `try`).
  Expr *Init;
  LetStmt(Local *L, Expr *Init, SourceLoc Loc)
      : Stmt(SK_Let, Loc), L(L), Init(Init) {}
  static bool classof(const Stmt *S) { return S->getKind() == SK_Let; }
};

/// `place = value`, or `place op= value` when HasOp is set. The place is
/// evaluated once.
class AssignStmt : public Stmt {
public:
  Expr *Place;
  Expr *Value;
  bool HasOp;
  BinaryOp Op;
  /// As BinaryExpr::Checked, for the operation of `op=`.
  bool Checked = false;
  /// Whether the value the place held is destroyed first: always, or only
  /// if the drop flag of the local says it is still there. Set by
  /// elaboration for move-only types.
  enum DropOldKind { DO_No, DO_Yes, DO_IfLive };
  DropOldKind DropOld = DO_No;
  /// `p.write(v)` (D80): the memory is taken to hold no value, nothing is
  /// destroyed.
  bool Raw = false;
  /// The update of a variable of a `reduce`: its operation, the one of
  /// `op=` or the one that gives the value, may be reassociated with those
  /// of the other iterations (plan §3.11). When the operation is a call, of
  /// an operator that works field by field only (D111).
  bool Reduce = false;
  AssignStmt(Expr *Place, Expr *Value, bool HasOp, BinaryOp Op, SourceLoc Loc)
      : Stmt(SK_Assign, Loc), Place(Place), Value(Value), HasOp(HasOp), Op(Op) {
  }
  static bool classof(const Stmt *S) { return S->getKind() == SK_Assign; }
};

class ExprStmt : public Stmt {
public:
  Expr *E;
  ExprStmt(Expr *E, SourceLoc Loc) : Stmt(SK_Expr, Loc), E(E) {}
  static bool classof(const Stmt *S) { return S->getKind() == SK_Expr; }
};

class IfStmt : public Stmt {
public:
  Expr *Cond;
  BlockStmt *Then;
  BlockStmt *Else; // may be null
  /// An arm of a `match` on a value parameter (D79): the test is
  /// `OnParam == Value`, and an instance keeps only the branch taken. The
  /// other one may not even be well typed in it.
  TypeParamType *OnParam = nullptr;
  int64_t Value = 0;
  IfStmt(Expr *Cond, BlockStmt *Then, BlockStmt *Else, SourceLoc Loc)
      : Stmt(SK_If, Loc), Cond(Cond), Then(Then), Else(Else) {}
  static bool classof(const Stmt *S) { return S->getKind() == SK_If; }
};

class WhileStmt : public Stmt {
public:
  Expr *Cond;
  BlockStmt *Body;
  WhileStmt(Expr *Cond, BlockStmt *Body, SourceLoc Loc)
      : Stmt(SK_While, Loc), Cond(Cond), Body(Body) {}
  static bool classof(const Stmt *S) { return S->getKind() == SK_While; }
};

/// Canonical counted loop (plan §3.13). `Lo`, `Hi` and `Step` are evaluated
/// once, the trip count is fixed on entry, and `Var` is read-only in the
/// body. A multi-index `for` becomes nested ForStmt, outermost first.
class ForStmt : public Stmt {
public:
  Local *Var;
  Expr *Lo, *Hi;
  Expr *Step; // never null: 1 when the source has no `step`
  bool Inclusive;
  /// Panic if the step is zero (debug check).
  bool CheckStep = false;
  /// Debug check that the range has a length an `isize` can hold.
  bool CheckRange = false;
  /// A loop of a `parallel for`: its iterations are independent.
  bool Parallel = false;
  /// The loop came with `reduce(...)`: its variables are written by every
  /// iteration.
  bool HasReduce = false;
  /// One variable of the `reduce` clauses, on the first loop of the nest:
  /// with `-fthreads` each thread has its own, combined after the loop.
  struct Reduction {
    Local *Var;
    ReduceOp Op;
    /// The combination has the debug check of the operation.
    bool Checked = false;
    /// For a variable reduced by an operator of the program: the value a
    /// part starts from, and `Var op Part`, what the part of a thread
    /// makes of the whole. `Part` is declared by no statement: CodeGen
    /// gives it the part of each thread in turn. Null when the type has
    /// no neutral value the compiler knows of.
    Expr *Neutral = nullptr;
    Local *Part = nullptr;
    Expr *Combine = nullptr;
  };
  std::vector<Reduction> Reductions;
  /// In a generic over the rank (`View<T, R>`, D68): this loop stands for
  /// one loop per dimension, the first innermost, and `Var` for all their
  /// variables; `Hi` is the extent of each (ExtentExpr::NestDim). An
  /// instance has the nest (lib/Lower/Monomorphize.cpp).
  /// Set with a `break` that leaves a nest of loops whole: the variable
  /// it sets, which each loop around the innermost reads to stop too.
  Local *NestStop = nullptr;
  Type *NestRank = nullptr;
  BlockStmt *Body;
  ForStmt(Local *Var, Expr *Lo, Expr *Hi, Expr *Step, bool Inclusive,
          BlockStmt *Body, SourceLoc Loc)
      : Stmt(SK_For, Loc), Var(Var), Lo(Lo), Hi(Hi), Step(Step),
        Inclusive(Inclusive), Body(Body) {}
  static bool classof(const Stmt *S) { return S->getKind() == SK_For; }
};

class BreakStmt : public Stmt {
public:
  explicit BreakStmt(SourceLoc Loc) : Stmt(SK_Break, Loc) {}
  static bool classof(const Stmt *S) { return S->getKind() == SK_Break; }
};

class ContinueStmt : public Stmt {
public:
  explicit ContinueStmt(SourceLoc Loc) : Stmt(SK_Continue, Loc) {}
  static bool classof(const Stmt *S) { return S->getKind() == SK_Continue; }
};

class ReturnStmt : public Stmt {
public:
  Expr *Value; // may be null
  ReturnStmt(Expr *Value, SourceLoc Loc) : Stmt(SK_Return, Loc), Value(Value) {}
  static bool classof(const Stmt *S) { return S->getKind() == SK_Return; }
};

/// Destroys the value of a local: its destructor, then its fields (plan
/// §3.5). Inserted by elaboration at the ends of scopes.
class DropStmt : public Stmt {
public:
  Local *L;
  /// Only if the drop flag of the local is set.
  bool IfLive;
  DropStmt(Local *L, bool IfLive, SourceLoc Loc)
      : Stmt(SK_Drop, Loc), L(L), IfLive(IfLive) {}
  static bool classof(const Stmt *S) { return S->getKind() == SK_Drop; }
};

/// Panics if the targets of the reference parameters `A` and `B` overlap
/// (`-fcheck-alias`, plan §3.4). Placed at the entry of a function, for
/// each pair of parameters of which one at least is mutable.
class AliasCheckStmt : public Stmt {
public:
  Local *A, *B;
  AliasCheckStmt(Local *A, Local *B, SourceLoc Loc)
      : Stmt(SK_AliasCheck, Loc), A(A), B(B) {}
  static bool classof(const Stmt *S) { return S->getKind() == SK_AliasCheck; }
};

//===----------------------------------------------------------------------===//

/// Takes apart the enum held in `Src`, known to be the variant `Variant`:
/// each value it carries moves to the local of `Binds` at its rank, or is
/// destroyed where that is null. `Src` holds nothing afterwards.
class EnumUnpackStmt : public Stmt {
public:
  Local *Src;
  unsigned Variant;
  std::vector<Local *> Binds;
  EnumUnpackStmt(Local *Src, unsigned Variant, std::vector<Local *> Binds,
                 SourceLoc Loc)
      : Stmt(SK_EnumUnpack, Loc), Src(Src), Variant(Variant),
        Binds(std::move(Binds)) {}
  static bool classof(const Stmt *S) { return S->getKind() == SK_EnumUnpack; }
};

/// Internal: of this object only. External: defined here for every
/// object, or declared here and defined in another. LinkOnce: an instance
/// of a generic, that each object which needs it defines, the linker
/// keeping one. Available: defined in the object of its module, its body
/// here only to be inlined.
enum class Linkage { Internal, External, LinkOnce, Available };

/// What the body of a function does, read from its elaborated HIR, debug
/// checks and destructions included, and from what it calls (plan §7).
/// A reference or a view through which nothing is written, not even by
/// what it holds: a parameter of this type has an alias scope (D108).
inline bool readsOnly(const Type *T) {
  if (const auto *R = llvm::dyn_cast<ReferenceType>(T))
    return !R->isMut() && !R->getPointee()->hasMutBorrow();
  if (const auto *V = llvm::dyn_cast<ViewType>(T))
    return !V->isMut() && !V->getElement()->hasMutBorrow();
  return false;
}

struct Effects {
  /// Filled by analyzeEffects.
  bool Known = false;
  /// A path ends in a panic.
  bool Panics = false;
  /// Writes memory that is not one of its variables: through a pointer,
  /// to the heap, or by giving memory back.
  bool Writes = false;
  /// Calls something whose body is not here.
  bool Unknown = false;
  /// Calls code of another language, or something whose body is not here
  /// and that may: all of `Unknown` but the memory functions of the
  /// runtime (`sverd_mem_*`), which touch only the blocks given to them,
  /// and its panics, which do not come back.
  /// What it writes is outside the aliasing contract (D108).
  bool Foreign = false;
  /// Memory read that is not one of its variables: none, what its
  /// arguments point to, anything.
  enum ReadKind { None, Args, Any };
  ReadKind Reads = None;
  /// Always comes back: no panic, no `while`, no recursion.
  bool Returns = false;
};

class Function {
public:
  llvm::StringRef Name; // source name
  std::string Symbol;   // linker name
  FunctionType *Ty = nullptr;
  std::vector<Local *> Params;
  /// Every local of the function, parameters first.
  std::vector<Local *> Locals;
  BlockStmt *Body = nullptr; // null for a declaration
  Linkage Link = Linkage::Internal;
  /// Uses the C ABI of the platform instead of the internal one.
  bool IsExternC = false;
  InlineKind Inline = InlineKind::Default;
  bool IsCold = false;
  /// Declared `[[pure]]`, or the body of a lambda of such a function.
  bool IsPure = false;
  /// A function of an impl of the prelude (`zero` of `f64`): kept only
  /// when an instance calls it as a witness (`Used`, set by the
  /// monomorphisation).
  bool PreludeWitness = false;
  /// A function of the prelude that is not generic (`len` of a `str`):
  /// kept only when something that is kept calls it. `PreludeCalls` are
  /// those this function calls, noted by the monomorphisation.
  bool PreludeFn = false;
  std::vector<Function *> PreludeCalls;
  /// A generic function of the prelude that panics (`unwrap`): each call
  /// has its own instance, whose panic is located at the call.
  bool PanicsAtCaller = false;
  bool Used = false;
  /// For each declared parameter, `[[may_alias]]` and `[[replaces]]`: what
  /// a call needs to know, also of a function without a body, which has
  /// no `Params`.
  std::vector<bool> ParamMayAlias, ParamReplaces;
  Effects Fx;
  /// The body of a lambda whose captures are all references: its first
  /// parameter, the closure, holds no value a result could point into.
  bool EnvOnlyBorrows = false;
  /// The type parameters of a generic function; empty for a concrete one.
  std::vector<TypeParamType *> TypeParams;
  bool isGeneric() const { return !TypeParams.empty(); }
  /// For a slot, a function that only generic HIR calls: the requirement
  /// number SlotIndex of the concept SlotConcept for the type parameter
  /// SlotSelf. Monomorphisation replaces its call with that of the witness
  /// of the type SlotSelf stands for (plan §3.9).
  const ConceptDecl *SlotConcept = nullptr;
  unsigned SlotIndex = 0;
  Type *SlotSelf = nullptr;
  SourceLoc Loc;
};

struct Module {
  llvm::StringRef Name;
  std::vector<Function *> Functions;
  /// One object per module (plan §3.14): what several objects define must
  /// have the same name and the same content in each.
  bool Separate = false;
  /// C source of the thunks of the C and Fortran functions the program
  /// declares that pass a complex number by value (plan §6.7): the driver
  /// has Clang compile it into the module.
  std::string ExternThunks;
  /// The destructor of each struct that has one.
  std::map<const StructDecl *, Function *> Destructors;
  /// That of a generic struct, a generic function: each instance of the
  /// struct gets its own at the monomorphisation (D63).
  std::map<const StructDecl *, Function *> GenericDestructors;
  /// The body of the lambda of each closure type.
  std::map<const StructDecl *, Function *> ClosureFns;
  /// The function of each declaration that can be the witness of a
  /// requirement of a concept.
  std::map<const FunctionDecl *, Function *> Decls;
  /// Whether the debug checks are on: an operator of the language that
  /// stands for a requirement gets them as any other.
  bool Checks = false;
};

/// Checks moves and inserts destructions (plan §3.5, §6.3): reports the use
/// of a moved value and the moves that are not allowed, then adds the
/// `drop` statements on every way out of a scope, with drop flags where a
/// move is conditional. The same walk follows what references and views
/// point into and applies the guardrails of plan §3.4. Returns false if
/// errors were reported.
bool elaborate(Module &M, ASTContext &Ctx, DiagnosticEngine &Diags);

/// Evaluates at compile time the body of \p F, a function without
/// parameters, and gives the value it returns (plan §3.10). What would be
/// undefined or a panic at run time is reported as an error, as are a
/// computation that does not seem to end and a recursion too deep. If the
/// evaluation meets a call to a function that has no body, it stops without
/// a diagnostic and \p Blocked is that function.
/// \p Values gives the value parameters the body mentions: a predicate
/// of a `where` clause is evaluated for those of a call (plan §3.9).
std::optional<ConstValue> evaluate(const Function &F, DiagnosticEngine &Diags,
                                   const Function *&Blocked,
                                   const TypeMap *Values = nullptr,
                                   ASTContext *Ctx = nullptr);

/// Checks the functions declared `[[pure]]` and computes the effects of
/// every function (plan §3.16, §7), on the elaborated module. Returns false
/// after an error.
bool analyzeEffects(Module &M, DiagnosticEngine &Diags);

/// The tiles of `-ftile`, set by `-ftile-size=`. Not measured yet: 64
/// columns of 2048 bytes are a block of 128 KiB, a fraction of a
/// second-level cache.
struct TileSizes {
  /// Of every loop but the innermost, in iterations.
  uint64_t Outer = 64;
  /// Of the innermost loop, in bytes of elements.
  uint64_t InnerBytes = 2048;
};

/// Cache blocking (`-ftile`, plan §7): tiles the perfect nests that read a
/// block of an array at each turn of a loop around it (lib/HIR/Tile.cpp).
/// With \p Threads, the loop of a `parallel for` that is shared out stays
/// the outermost.
void tileLoops(Module &M, ASTContext &Ctx, bool Threads, TileSizes Sizes);

/// Loop interchange (`-finterchange`, plan §3.13): in a perfect nest of a
/// `parallel for` without `reduce`, puts innermost the loop whose variable
/// is the first index of the most elements (lib/HIR/Interchange.cpp).
void interchangeLoops(Module &M);

/// Inlining in the HIR, for the passes on loops (`-ffuse`, D109): calls
/// of functions that call none and only compute, small ones, are replaced
/// with their bodies, where the caller knows its arguments apart as the
/// callee assumed them (lib/HIR/Inline.cpp). \p NoAlias as for fuseLoops.
void inlineCalls(Module &M, ASTContext &Ctx, bool NoAlias);

/// Loop fusion (`-ffuse`, plan §3.6, D109): a nest of loops that comes
/// right after another one over the same iterations, and touches the
/// elements the first one writes at the same iterations, runs in it; one
/// that reads their neighbours (a stencil) runs a few turns behind it
/// (lib/HIR/Fuse.cpp). \p NoAlias: the parameters do not overlap where the
/// function writes (D10). \p Threads: `-fthreads`, whose `parallel for`
/// keep their turns apart.
void fuseLoops(Module &M, ASTContext &Ctx, bool NoAlias, bool Threads);

/// Prints the module in a stable textual form (`sverdc --emit-hir`).
void print(const Module &M, llvm::raw_ostream &OS);

/// Checks the invariants CodeGen relies on. Reports through \p Diags and
/// returns false if any is broken; that is a compiler bug, not a user error.
bool verify(const Module &M, DiagnosticEngine &Diags);

} // namespace hir
} // namespace sverd

#endif
