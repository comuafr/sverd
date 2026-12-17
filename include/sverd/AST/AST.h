//===- AST.h - Abstract syntax tree -----------------------------*- C++ -*-===//
//
// The parser builds these nodes; Sema fills in the fields marked "set by
// Sema" (types and resolved declarations).
//
//===----------------------------------------------------------------------===//
#ifndef SVERD_AST_AST_H
#define SVERD_AST_AST_H

#include "sverd/AST/Type.h"
#include "sverd/Basic/SourceManager.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/Support/raw_ostream.h"
#include <map>
#include <vector>

namespace sverd {

class Expr;
class BlockStmt;
class FunctionDecl;
class StructDecl;
class ConceptDecl;
class ConceptImplDecl;
namespace hir {
class Function;
}
class EnumDecl;
class FieldDecl;
class VarDecl;
class LambdaExpr;
class ConstDecl;

enum class UnaryOp { Neg, Not, BitNot };
enum class BinaryOp;
/// Whether \p Op applies element by element in an expression on arrays
/// (plan §3.6): all of them do.
bool isElementOp(BinaryOp Op);
enum class BinaryOp {
  Mul,
  Div,
  Rem,
  Add,
  Sub,
  Shl,
  Shr,
  BitAnd,
  BitXor,
  BitOr,
  Lt,
  Le,
  Gt,
  Ge,
  Eq,
  Ne,
  LogAnd,
  LogOr,
};
const char *getSpelling(UnaryOp Op);
const char *getSpelling(BinaryOp Op);
inline bool isComparison(BinaryOp Op) {
  return Op >= BinaryOp::Lt && Op <= BinaryOp::Ne;
}
inline bool isLogical(BinaryOp Op) {
  return Op == BinaryOp::LogAnd || Op == BinaryOp::LogOr;
}

//===----------------------------------------------------------------------===//
// Types as written
//===----------------------------------------------------------------------===//

struct TypeRepr {
  /// `Generic` is `Array<T, R>`, `View<T, R>` or `Split<T, R>`; `Instance`
  /// is a generic struct with its arguments, `Pair<i32, f64>`. `Value` is
  /// not a type but a value among generic arguments, `Matrix<f64, 2 * N>`:
  /// Size is its expression. An argument that is a lone name is `Named`,
  /// whether it names a type or a value.
  enum Kind {
    Named,
    Array,
    Reference,
    Pointer,
    Generic,
    Instance,
    Function,
    Value,
    /// `T::Real`: Name is the type parameter, Member the associated type.
    Assoc
  };
  Kind K;
  SourceLoc Loc;
  llvm::StringRef Name;      // Named
  Expr *Size = nullptr;      // Array
  TypeRepr *Inner = nullptr; // Array element, or pointee
  bool Mut = false;          // Reference, Pointer
  // Generic: `Array<T, R>` or `View<[mut] T, R[, Layout]>`. Name is the
  // constructor, Inner the element, Mut its qualifier, Size the rank.
  llvm::StringRef Layout;
  SourceLoc LayoutLoc;
  unsigned NumArgs = 0;
  // Function: `fn(A, B) -> C`; Inner is the result, null for none.
  std::vector<TypeRepr *> Params;
  llvm::StringRef Member; // Assoc
  SourceLoc MemberLoc;
  // Instance: Name is the struct, these are its arguments.
  std::vector<TypeRepr *> Args;

  TypeRepr(Kind K, SourceLoc Loc) : K(K), Loc(Loc) {}
};

//===----------------------------------------------------------------------===//
// Expressions
//===----------------------------------------------------------------------===//

class Expr {
public:
  enum Kind {
    EK_IntLit,
    EK_FloatLit,
    EK_BoolLit,
    EK_StringLit,
    EK_Name,
    EK_Path,
    EK_Paren,
    EK_TypeQuery,
    EK_Unary,
    EK_Binary,
    EK_Assign,
    EK_Ternary,
    EK_Call,
    EK_Index,
    EK_Range,
    EK_Field,
    EK_Cast,
    EK_AddrOf,
    EK_Deref,
    EK_Try,
    EK_ArrayLit,
    EK_ArrayRepeat,
    EK_StructLit,
    EK_Lambda,
  };

private:
  const Kind K;

public:
  SourceLoc Loc;
  /// Set by Sema.
  /// Set by Sema: an array or a view whose elements are the operands of
  /// an element-wise assignment; its type stays the one of the array.
  bool Elementwise = false;
  /// Set by Sema: a `try` comes after this expression in its statement, so
  /// its value goes to a variable ahead of the statement, in the order of
  /// the source, before the test of the `try`.
  bool Spill = false;
  /// Set by Sema on a temporary array used in place (`make().len()`,
  /// `make()[1..3]`, D88): its value goes to a variable ahead of the
  /// statement, which `Spill` then says.
  bool HeldTemp = false;
  /// Set by Sema on `c ? x : y`, `a && b` or `a || b` when an operand
  /// that is not always evaluated has a `try`: the whole choice is made
  /// ahead of the statement, each `try` in its branch.
  bool LazyTry = false;
  /// Set by Sema on the value of a `let` or a `return` that makes an
  /// array (D71): the assignment of the expression to that array.
  class AssignExpr *MakesArray = nullptr;
  Type *Ty = nullptr;

  Expr(Kind K, SourceLoc Loc) : K(K), Loc(Loc) {}
  Kind getKind() const { return K; }
};

class IntLitExpr : public Expr {
public:
  uint64_t Value;
  llvm::StringRef Suffix; // empty, or a type name such as "u8"
  IntLitExpr(SourceLoc Loc, uint64_t Value, llvm::StringRef Suffix)
      : Expr(EK_IntLit, Loc), Value(Value), Suffix(Suffix) {}
  static bool classof(const Expr *E) { return E->getKind() == EK_IntLit; }
};

class FloatLitExpr : public Expr {
public:
  double Value;
  llvm::StringRef Suffix;
  /// The digits as written, without `_` nor suffix.
  llvm::StringRef Digits;
  FloatLitExpr(SourceLoc Loc, double Value, llvm::StringRef Suffix)
      : Expr(EK_FloatLit, Loc), Value(Value), Suffix(Suffix) {}
  static bool classof(const Expr *E) { return E->getKind() == EK_FloatLit; }
};

class BoolLitExpr : public Expr {
public:
  bool Value;
  BoolLitExpr(SourceLoc Loc, bool Value)
      : Expr(EK_BoolLit, Loc), Value(Value) {}
  static bool classof(const Expr *E) { return E->getKind() == EK_BoolLit; }
};

class StringLitExpr : public Expr {
public:
  /// Decoded bytes, without the terminating NUL.
  llvm::StringRef Value;
  StringLitExpr(SourceLoc Loc, llvm::StringRef Value)
      : Expr(EK_StringLit, Loc), Value(Value) {}
  static bool classof(const Expr *E) { return E->getKind() == EK_StringLit; }
};

class NameExpr : public Expr {
public:
  llvm::StringRef Name;
  /// `f::<i32>`: the type arguments, when written.
  std::vector<TypeRepr *> TypeArgs;
  /// Set by Sema when the name is a variable.
  VarDecl *Var = nullptr;
  /// Set by Sema when the name is a function used as a value.
  FunctionDecl *Fn = nullptr;
  /// What the type parameters of a generic Fn stand for.
  std::vector<Type *> FnTypeArgs;
  /// Set by Sema when the name is a constant.
  ConstDecl *Const = nullptr;
  /// Set by Sema when the name is a value parameter of the generic around.
  TypeParamType *ValueParam = nullptr;
  NameExpr(SourceLoc Loc, llvm::StringRef Name)
      : Expr(EK_Name, Loc), Name(Name) {}
  static bool classof(const Expr *E) { return E->getKind() == EK_Name; }
};

/// `Qualifier::Name`: an enum variant, or a function of an `impl` block
/// when it is the callee of a call.
class PathExpr : public Expr {
public:
  llvm::StringRef Qualifier;
  /// `Array::<f64, 2>::new`: the type the qualifier spells.
  TypeRepr *QualRepr = nullptr;
  llvm::StringRef Name;
  SourceLoc NameLoc;
  /// `Type::f::<i32>`: the type arguments of the function, when written.
  std::vector<TypeRepr *> TypeArgs;
  /// Set by Sema when the path names an enum variant.
  EnumDecl *Enum = nullptr;
  /// Set by Sema when the path is a function used as a value.
  FunctionDecl *Fn = nullptr;
  /// What the type parameters of a generic Fn stand for.
  std::vector<Type *> FnTypeArgs;
  /// Set by Sema when the path is a constant of a module: `geom::N`.
  ConstDecl *Const = nullptr;
  unsigned Variant = 0;
  PathExpr(SourceLoc Loc, llvm::StringRef Qualifier, llvm::StringRef Name,
           SourceLoc NameLoc)
      : Expr(EK_Path, Loc), Qualifier(Qualifier), Name(Name), NameLoc(NameLoc) {
  }
  static bool classof(const Expr *E) { return E->getKind() == EK_Path; }
};

class ParenExpr : public Expr {
public:
  Expr *Sub;
  ParenExpr(SourceLoc Loc, Expr *Sub) : Expr(EK_Paren, Loc), Sub(Sub) {}
  static bool classof(const Expr *E) { return E->getKind() == EK_Paren; }
};

/// `sizeof(T)`, an `isize`, and `is_copy<T>`, a `bool`: what the compiler
/// knows of a type, a constant (plan §3.9).
class TypeQueryExpr : public Expr {
public:
  enum Query { SizeOf, IsCopy } Q;
  TypeRepr *Repr;
  /// Set by Sema.
  Type *Of = nullptr;
  TypeQueryExpr(SourceLoc Loc, Query Q, TypeRepr *Repr)
      : Expr(EK_TypeQuery, Loc), Q(Q), Repr(Repr) {}
  static bool classof(const Expr *E) { return E->getKind() == EK_TypeQuery; }
};

class UnaryExpr : public Expr {
public:
  UnaryOp Op;
  Expr *Sub;
  /// Set by Sema when the operator is a user function (plan §3.7).
  FunctionDecl *OpTarget = nullptr;
  /// What the type parameters of a generic OpTarget stand for.
  std::vector<Type *> OpTypeArgs;
  UnaryExpr(SourceLoc Loc, UnaryOp Op, Expr *Sub)
      : Expr(EK_Unary, Loc), Op(Op), Sub(Sub) {}
  static bool classof(const Expr *E) { return E->getKind() == EK_Unary; }
};

class BinaryExpr : public Expr {
public:
  BinaryOp Op;
  Expr *LHS, *RHS;
  /// Set by Sema when the operator is a user function (plan §3.7).
  FunctionDecl *OpTarget = nullptr;
  /// What the type parameters of a generic OpTarget stand for.
  std::vector<Type *> OpTypeArgs;
  BinaryExpr(SourceLoc Loc, BinaryOp Op, Expr *LHS, Expr *RHS)
      : Expr(EK_Binary, Loc), Op(Op), LHS(LHS), RHS(RHS) {}
  static bool classof(const Expr *E) { return E->getKind() == EK_Binary; }
};

/// `a = b`, or `a op= b` when HasOp is set. Its type is void.
class AssignExpr : public Expr {
public:
  bool HasOp;
  BinaryOp Op;
  Expr *LHS, *RHS;
  /// Set by Sema for `a op= b` on a user type: either `operator op=`
  /// (OpIsCompound), or `operator op`, the statement then meaning
  /// `a = a op b`.
  FunctionDecl *OpTarget = nullptr;
  /// What the type parameters of a generic OpTarget stand for.
  std::vector<Type *> OpTypeArgs;
  bool OpIsCompound = false;
  /// Set by Sema: the update of a variable of the `reduce` of a loop around;
  /// its operation may be reassociated (plan §3.11).
  bool Reduce = false;
  /// Set by Sema: an assignment of the elements of an array or of a view,
  /// one by one (plan §3.6, D19), and how the elements are visited so that
  /// the right-hand side is read before it is written: in order, in
  /// reverse order along the dimension `ArrayDim`, or through a temporary.
  enum ArrayKind { AK_None, AK_Forward, AK_Backward, AK_Temporary };
  ArrayKind Array = AK_None;
  unsigned ArrayDim = 0;
  /// Set by Sema for an array assignment in a `where` (D75): the mask,
  /// and whether the elements written are those for which it is false.
  const Expr *Mask = nullptr;
  bool MaskNot = false;
  /// `v => w`: the view `v` designates what `w` does from now on; no
  /// element is copied (plan §3.6, D36).
  bool Rebind = false;
  AssignExpr(SourceLoc Loc, Expr *LHS, Expr *RHS)
      : Expr(EK_Assign, Loc), HasOp(false), Op(BinaryOp::Add), LHS(LHS),
        RHS(RHS) {}
  AssignExpr(SourceLoc Loc, BinaryOp Op, Expr *LHS, Expr *RHS)
      : Expr(EK_Assign, Loc), HasOp(true), Op(Op), LHS(LHS), RHS(RHS) {}
  static bool classof(const Expr *E) { return E->getKind() == EK_Assign; }
};

class TernaryExpr : public Expr {
public:
  Expr *Cond, *Then, *Else;
  /// Set by Sema in an expression on arrays: the condition has an array,
  /// and the choice is made for each element. Else the choice is made
  /// once, and the expression is an operand like another.
  bool PerElement = false;
  TernaryExpr(SourceLoc Loc, Expr *Cond, Expr *Then, Expr *Else)
      : Expr(EK_Ternary, Loc), Cond(Cond), Then(Then), Else(Else) {}
  static bool classof(const Expr *E) { return E->getKind() == EK_Ternary; }
};

/// Functions the compiler provides until the standard library does.
enum class BuiltinFn {
  None,
  Panic,
  Assert,
  Drop,
  Math,
  Clone, // clone(&x), when the program has no `clone` for the type
  // The operations of `Array` and `View` (plan §3.6).
  ArrayNew,           // Array::<T, R>::new(n0, ...)
  ArrayLike,          // Array::<T, R>::like(v)
  ViewFromRaw,        // View::<T, R>::from_raw(p, n0, ...)
  ViewFromRawLike,    // View::<T, R>::from_raw_like(p, v)
  ViewFromRawStrides, // View::<T, R>::from_raw_strides(p, n0, ..., s1, ...)
  Len,                // x.len()
  Extent,             // x.extent(d)
  View,               // x.view()
  ViewMut,            // x.view_mut()
  SplitAt,            // x.split_at(k)
  Stride,             // x.stride(d)
  AsPtr,              // x.as_ptr()
  AsMutPtr,           // x.as_mut_ptr()
  PtrOffset,          // p.offset(n), on a raw pointer
  PtrRead,            // p.read(): the value, moved out without a trace
  PtrWrite,           // p.write(v): stored, what was there is not destroyed
};

/// A function on numbers, whose arguments all have the type of the result
/// (plan §11): one that the library declares in an `extern "llvm"` or
/// `extern "libm"` block (lib/Driver/Math.inc), or `abs`, `min` and `max`,
/// which are of the compiler.
struct MathFn {
  enum Kind { Declared, Abs, Min, Max };
  Kind K;
  const FunctionDecl *Decl = nullptr; // Declared
  MathFn(Kind K) : K(K) {}
  MathFn(const FunctionDecl *Decl) : K(Declared), Decl(Decl) {}
  bool operator==(Kind Other) const { return K == Other; }
  bool operator!=(Kind Other) const { return K != Other; }
  llvm::StringRef getName() const;
  unsigned getArity() const;
  /// Whether it is also computed at compile time: rounded exactly.
  bool isConst() const;
};

class CallExpr : public Expr {
public:
  Expr *Callee;
  std::vector<Expr *> Args;
  /// Set by Sema: the overload chosen.
  FunctionDecl *Target = nullptr;
  /// Set by Sema when Target is generic: the type each of its parameters
  /// stands for in this call, written or deduced (plan §3.9).
  std::vector<Type *> TypeArgs;
  /// Set by Sema: the callee is a value whose type is a type parameter,
  /// called with this signature, as its `where F: fn(...)` constraint
  /// allows.
  FunctionType *CallableSig = nullptr;
  /// Set by Sema: `panic(msg)`, `assert(cond)` or `std::drop(x)`; Target is
  /// then null.
  BuiltinFn Builtin = BuiltinFn::None;
  /// Set by Sema when Builtin is SplitAt: the dimension that is cut.
  unsigned SplitDim = 0;
  /// Set by Sema when the rank is a parameter and no dimension is given:
  /// the last one of each instance.
  bool SplitLast = false;
  /// Set by Sema when Builtin is Math.
  MathFn Math = MathFn::Abs;
  /// Set by Sema when a parameter of Target is `[[fused]]` (D100): for such
  /// an argument, the assignment of its elements to an array that is never
  /// made, as for MakesArray; null for the others. Empty when none is.
  std::vector<class AssignExpr *> Fused;
  /// Set by Sema in an expression on arrays: the call of an
  /// `[[elemental]]` function with an array among its arguments, made for
  /// each element.
  bool PerElement = false;
  /// Set by Sema for `x.f(y)`: the receiver has become the first argument.
  bool IsMethodCall = false;
  /// Set by the parser: the call that writes a hole of an interpolated
  /// string, `__fmt_arg(acc, value, width, format)` (D83). Sema passes the
  /// value by reference when it is a place, else calls `__fmt_val`.
  bool FmtHole = false;
  /// Set by Sema: the callee is a value of a function type (plan §3.8).
  bool IsIndirect = false;
  /// Set by Sema: the callee is a closure, made by this lambda; the call
  /// is direct.
  LambdaExpr *Closure = nullptr;
  /// Set by Sema for `E::V(a, b)`: not a call, but the value of the variant
  /// Variant of this enum, made of the arguments.
  EnumDecl *VariantOf = nullptr;
  unsigned Variant = 0;
  CallExpr(SourceLoc Loc, Expr *Callee, std::vector<Expr *> Args)
      : Expr(EK_Call, Loc), Callee(Callee), Args(std::move(Args)) {}
  static bool classof(const Expr *E) { return E->getKind() == EK_Call; }
};

class IndexExpr : public Expr {
public:
  Expr *Base;
  std::vector<Expr *> Indices;
  /// Set by Sema when this is a call to a user `operator[]`.
  FunctionDecl *OpTarget = nullptr;
  /// What the type parameters of a generic OpTarget stand for.
  std::vector<Type *> OpTypeArgs;
  /// One index at least is a range: the expression is a sub-view.
  bool isSubview() const {
    for (const Expr *I : Indices)
      if (I->getKind() == EK_Range)
        return true;
    return false;
  }
  IndexExpr(SourceLoc Loc, Expr *Base, std::vector<Expr *> Indices)
      : Expr(EK_Index, Loc), Base(Base), Indices(std::move(Indices)) {}
  static bool classof(const Expr *E) { return E->getKind() == EK_Index; }
};

/// `lo..hi` as an index: the part of a dimension a sub-view keeps (plan
/// §3.6). Each bound may be omitted.
class RangeExpr : public Expr {
public:
  Expr *Lo, *Hi;
  RangeExpr(SourceLoc Loc, Expr *Lo, Expr *Hi)
      : Expr(EK_Range, Loc), Lo(Lo), Hi(Hi) {}
  static bool classof(const Expr *E) { return E->getKind() == EK_Range; }
};

class FieldExpr : public Expr {
public:
  Expr *Base;
  llvm::StringRef Name;
  SourceLoc NameLoc = {};
  /// Set by Sema.
  FieldDecl *Field = nullptr;
  FieldExpr(SourceLoc Loc, Expr *Base, llvm::StringRef Name)
      : Expr(EK_Field, Loc), Base(Base), Name(Name) {}
  static bool classof(const Expr *E) { return E->getKind() == EK_Field; }
};

class CastExpr : public Expr {
public:
  Expr *Sub;
  TypeRepr *To;
  CastExpr(SourceLoc Loc, Expr *Sub, TypeRepr *To)
      : Expr(EK_Cast, Loc), Sub(Sub), To(To) {}
  static bool classof(const Expr *E) { return E->getKind() == EK_Cast; }
};

class AddrOfExpr : public Expr {
public:
  bool Mut;
  Expr *Sub;
  /// `&make()` (D88): the value borrowed is not a place. It is put in a
  /// variable ahead of the statement (`Sub->Spill`), which lives to the
  /// end of the block; `Hoisted` once `Sema::tryOrder` has placed it.
  bool Temp = false;
  bool Hoisted = false;
  AddrOfExpr(SourceLoc Loc, bool Mut, Expr *Sub)
      : Expr(EK_AddrOf, Loc), Mut(Mut), Sub(Sub) {}
  static bool classof(const Expr *E) { return E->getKind() == EK_AddrOf; }
};

class DerefExpr : public Expr {
public:
  Expr *Sub;
  DerefExpr(SourceLoc Loc, Expr *Sub) : Expr(EK_Deref, Loc), Sub(Sub) {}
  static bool classof(const Expr *E) { return E->getKind() == EK_Deref; }
};

/// `try e` (plan §3.12): the value an `Option` or a `Result` holds, or the
/// return of its `None` or `Err` from the function.
class TryExpr : public Expr {
public:
  Expr *Sub;
  /// Set by Sema: the instance of `Option` or `Result` of the operand.
  EnumDecl *Enum = nullptr;
  /// Set by Sema: the variant that holds the value; the other one returns.
  unsigned OkVariant = 0;
  /// Set by Sema: the type the function returns.
  Type *RetTy = nullptr;
  /// Set by Sema: nothing with an effect is evaluated before it in its
  /// statement, so the test can be made ahead of the statement.
  bool Hoisted = false;
  /// Set by Sema: the expressions evaluated before it that are spilled.
  std::vector<const Expr *> Before;
  TryExpr(SourceLoc Loc, Expr *Sub) : Expr(EK_Try, Loc), Sub(Sub) {}
  static bool classof(const Expr *E) { return E->getKind() == EK_Try; }
};

class ArrayLitExpr : public Expr {
public:
  std::vector<Expr *> Elements;
  ArrayLitExpr(SourceLoc Loc, std::vector<Expr *> Elements)
      : Expr(EK_ArrayLit, Loc), Elements(std::move(Elements)) {}
  static bool classof(const Expr *E) { return E->getKind() == EK_ArrayLit; }
};

/// `[value; count]`.
class ArrayRepeatExpr : public Expr {
public:
  Expr *Value;
  Expr *Count;
  ArrayRepeatExpr(SourceLoc Loc, Expr *Value, Expr *Count)
      : Expr(EK_ArrayRepeat, Loc), Value(Value), Count(Count) {}
  static bool classof(const Expr *E) { return E->getKind() == EK_ArrayRepeat; }
};

class StructLitExpr : public Expr {
public:
  struct FieldInit {
    SourceLoc Loc;
    llvm::StringRef Name;
    Expr *Value;
  };
  llvm::StringRef Name;
  /// `geom::Point { ... }`: the module, when written.
  llvm::StringRef Qualifier;
  /// `Pair::<i32, f64> { ... }`: the type arguments, when written.
  std::vector<TypeRepr *> TypeArgs;
  std::vector<FieldInit> Fields;
  /// Set by Sema; for a generic struct, the instance.
  StructDecl *Struct = nullptr;
  StructLitExpr(SourceLoc Loc, llvm::StringRef Name,
                std::vector<FieldInit> Fields)
      : Expr(EK_StructLit, Loc), Name(Name), Fields(std::move(Fields)) {}
  static bool classof(const Expr *E) { return E->getKind() == EK_StructLit; }
};

//===----------------------------------------------------------------------===//
// Statements
//===----------------------------------------------------------------------===//

class Stmt {
public:
  enum Kind {
    SK_Block,
    SK_Let,
    SK_Expr,
    SK_Return,
    SK_Break,
    SK_Continue,
    SK_If,
    SK_While,
    SK_For,
    SK_Match,
    SK_Where,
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
  /// `unsafe { ... }` (plan §3.17).
  bool IsUnsafe = false;
  BlockStmt(SourceLoc Loc, std::vector<Stmt *> Stmts)
      : Stmt(SK_Block, Loc), Stmts(std::move(Stmts)) {}
  static bool classof(const Stmt *S) { return S->getKind() == SK_Block; }
};

class LetStmt : public Stmt {
public:
  VarDecl *Var;
  LetStmt(SourceLoc Loc, VarDecl *Var) : Stmt(SK_Let, Loc), Var(Var) {}
  static bool classof(const Stmt *S) { return S->getKind() == SK_Let; }
};

class ExprStmt : public Stmt {
public:
  Expr *E;
  ExprStmt(SourceLoc Loc, Expr *E) : Stmt(SK_Expr, Loc), E(E) {}
  static bool classof(const Stmt *S) { return S->getKind() == SK_Expr; }
};

class ReturnStmt : public Stmt {
public:
  Expr *Value; // may be null
  ReturnStmt(SourceLoc Loc, Expr *Value) : Stmt(SK_Return, Loc), Value(Value) {}
  static bool classof(const Stmt *S) { return S->getKind() == SK_Return; }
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

class IfStmt : public Stmt {
public:
  Expr *Cond;
  BlockStmt *Then;
  Stmt *Else; // null, a BlockStmt, or another IfStmt
  IfStmt(SourceLoc Loc, Expr *Cond, BlockStmt *Then, Stmt *Else)
      : Stmt(SK_If, Loc), Cond(Cond), Then(Then), Else(Else) {}
  static bool classof(const Stmt *S) { return S->getKind() == SK_If; }
};

/// `where m { x = sqrt(a); } else { x = 0.0; }` (D75; plan §3.6): array
/// assignments that write the elements for which the mask is true, and
/// in the `else` those for which it is false.
class WhereStmt : public Stmt {
public:
  Expr *Mask;
  BlockStmt *Then;
  BlockStmt *Else; // may be null
  WhereStmt(SourceLoc Loc, Expr *Mask, BlockStmt *Then, BlockStmt *Else)
      : Stmt(SK_Where, Loc), Mask(Mask), Then(Then), Else(Else) {}
  static bool classof(const Stmt *S) { return S->getKind() == SK_Where; }
};

class WhileStmt : public Stmt {
public:
  Expr *Cond;
  BlockStmt *Body;
  WhileStmt(SourceLoc Loc, Expr *Cond, BlockStmt *Body)
      : Stmt(SK_While, Loc), Cond(Cond), Body(Body) {}
  static bool classof(const Stmt *S) { return S->getKind() == SK_While; }
};

/// `match e { Shape::Circle(r) => { ... } _ => { ... } }` (plan §3.12).
/// The first arm whose pattern fits runs; Sema checks that one always does.
class MatchStmt : public Stmt {
public:
  /// A name a pattern gives to a value the variant carries, or `_`.
  struct Binding {
    SourceLoc Loc;
    llvm::StringRef Name;
    /// Set by Sema; null for `_`.
    VarDecl *Var = nullptr;
  };
  struct Arm {
    enum Kind { Wildcard, Literal, Variant } K = Wildcard;
    SourceLoc Loc;
    /// Literal: an integer, possibly negated, or a bool.
    Expr *Lit = nullptr;
    /// Variant: `Qualifier::Name(bindings)`.
    llvm::StringRef Qualifier, Name;
    SourceLoc NameLoc;
    bool HasParens = false;
    std::vector<Binding> Bindings;
    BlockStmt *Body = nullptr;
    /// Set by Sema for a Variant.
    unsigned Index = 0;
    /// Set by Sema for a Literal of a match on a value parameter: in the
    /// arm the parameter is `Number`.
    bool Refines = false;
    int64_t Number = 0;
  };
  /// How the names of the patterns get what the variant carries: `match e`
  /// takes the values, `match &e` and `match &mut e` refer to them.
  enum ModeKind { ByValue, ByRef, ByMutRef };

  Expr *Subject;
  std::vector<Arm> Arms;
  /// Set by Sema.
  ModeKind Mode = ByValue;
  /// Set by Sema: a name takes a move-only value, so the match takes the
  /// whole subject.
  bool Consumes = false;
  /// Set by Sema: the subject designates memory, and is matched in place.
  bool SubjectIsPlace = false;
  /// Set by Sema: the type matched on, behind the reference if any.
  Type *MatchedTy = nullptr;
  /// Set by Sema: the subject is this value parameter of the generic
  /// (D79). An instance keeps the one arm of its value, and in the arm of
  /// a literal the parameter is that number.
  TypeParamType *OnParam = nullptr;
  MatchStmt(SourceLoc Loc, Expr *Subject)
      : Stmt(SK_Match, Loc), Subject(Subject) {}
  static bool classof(const Stmt *S) { return S->getKind() == SK_Match; }
};

/// The operation of `reduce(op: ...)` (plan §3.13).
enum class ReduceOp { Add, Mul, Min, Max, And, Or, Xor, LogAnd, LogOr };
const char *getSpelling(ReduceOp Op);

/// `for i in a..b step s, j in ... { }`; the first iterator is the outermost.
class ForStmt : public Stmt {
public:
  /// One variable of `reduce(+: s, t) reduce(min: lo)` ahead of the loop,
  /// with the operation of its clause.
  struct Reduction {
    SourceLoc Loc;
    llvm::StringRef Name;
    /// Set by Sema.
    VarDecl *Var = nullptr;
    ReduceOp Op = ReduceOp::Add;
    /// Set by Sema for a variable that is no number of the language, in a
    /// `parallel for`: the `zero()` or `one()` of its type and its
    /// operator, when it has both. With them each thread reduces a part
    /// of its own (plan §3.13); without, the loop runs on one.
    FunctionDecl *Neutral = nullptr;
    FunctionDecl *Combine = nullptr;
    std::vector<Type *> CombineTypeArgs;
  };
  bool HasReduce = false;
  std::vector<Reduction> Reductions;
  /// Set by Sema for `for x in v`: a `break` of the body leaves it, and so
  /// the whole nest.
  bool BreaksOut = false;
  /// `parallel for`: the iterations are independent (plan §3.13).
  bool IsParallel = false;
  struct Iter {
    VarDecl *Var;
    Expr *Lo, *Hi;
    Expr *Step; // null when absent
    bool Inclusive;
    /// `for x in v`: `Lo` is an `Array` or a `View`, and the variable is
    /// each of its elements in turn, the first index fastest (D68).
    bool Elements = false;
  };
  std::vector<Iter> Iters;
  BlockStmt *Body;
  /// Made by the parser for `for x in e`: what the loop is when `e` is not
  /// an array but a value with a `next` (D84),
  /// `{ let mut it = e; while true { match next(&mut it) {
  /// Option::Some(x) => body  Option::None => { break; } } } }`, the body
  /// being shared; `IterNext` is the call in it. Sema sets `OverIterator`
  /// when the loop is that one, and the lowering then reads nothing else.
  BlockStmt *AsIterator = nullptr;
  CallExpr *IterNext = nullptr;
  bool OverIterator = false;
  ForStmt(SourceLoc Loc, std::vector<Iter> Iters, BlockStmt *Body)
      : Stmt(SK_For, Loc), Iters(std::move(Iters)), Body(Body) {}
  static bool classof(const Stmt *S) { return S->getKind() == SK_For; }
};

//===----------------------------------------------------------------------===//
// Declarations
//===----------------------------------------------------------------------===//

/// Local variable, loop variable or parameter.
/// `[k, &acc, &mut out](x: f64) -> f64 { ... }` (plan §3.8). Its value is
/// a closure: a struct of the captures, of a type that only this lambda
/// has. The body sees the captures and the parameters, nothing else of the
/// enclosing function.
class LambdaExpr : public Expr {
public:
  enum CaptureKind { ByCopy, ByRef, ByMutRef };
  struct Capture {
    SourceLoc Loc;
    llvm::StringRef Name;
    CaptureKind Kind;
    /// Set by Sema: the variable captured, and the one that stands for it
    /// in the body (of the same type, or a reference to it).
    VarDecl *Outer = nullptr;
    VarDecl *Inner = nullptr;
  };
  std::vector<Capture> Captures;
  /// Parameters, result and body.
  FunctionDecl *Fn;
  /// Set by Sema: the type of the closure, one field per capture.
  StructDecl *Closure = nullptr;
  LambdaExpr(SourceLoc Loc, std::vector<Capture> Captures, FunctionDecl *Fn)
      : Expr(EK_Lambda, Loc), Captures(std::move(Captures)), Fn(Fn) {}
  static bool classof(const Expr *E) { return E->getKind() == EK_Lambda; }
};

class VarDecl {
public:
  SourceLoc Loc;
  llvm::StringRef Name;
  TypeRepr *TyRepr; // null when the type is inferred
  Expr *Init;       // null for parameters and loop variables
  bool Mutable = false;
  bool IsParam = false;
  bool IsLoopVar = false;
  /// `[[may_alias]]` on a parameter (plan §3.4).
  bool MayAlias = false;
  /// `[[replaces]]` on a `&mut` parameter (plan §3.4): the function may
  /// assign a move-only value through it.
  bool Replaces = false;
  /// `[[fused]]` on a parameter `View<T, R>` (D100): the argument may be an
  /// expression on arrays, whose elements are computed where the body reads
  /// them. The calls are then made in place.
  bool Fused = false;
  /// Set by Sema.
  Type *Ty = nullptr;

  VarDecl(SourceLoc Loc, llvm::StringRef Name, TypeRepr *TyRepr, Expr *Init)
      : Loc(Loc), Name(Name), TyRepr(TyRepr), Init(Init) {}
};

enum class InlineKind { Default, Always, Never };

/// A parameter of a generic: `T`, or `N: isize` for a value (plan §3.9).
struct GenericParam {
  SourceLoc Loc;
  llvm::StringRef Name;
  /// The type of a value parameter; null for a type parameter.
  TypeRepr *ValueTy = nullptr;
  /// Set by Sema: what stands for the parameter, a type or a value.
  TypeParamType *Ty = nullptr;
  bool isValue() const { return ValueTy != nullptr; }
  /// Set by Sema: where the `where` clause constrains the parameter, with
  /// `fn(...)` and with `Copy`.
  SourceLoc ConstraintLoc;
  SourceLoc CopyLoc;
};

/// One predicate of a `where` clause: `Param: Bound`, the bound being a
/// function type or a concept, or else a constant condition.
struct WherePredicate {
  SourceLoc Loc;
  llvm::StringRef Param;
  TypeRepr *Bound = nullptr;
  Expr *Cond = nullptr;
  /// Set by Sema for a condition that checked: the function that computes
  /// it, the value parameters being given to the interpreter.
  hir::Function *CondFn = nullptr;
  /// Set by Sema: the condition asks something of a type (`sizeof(T)`,
  /// `is_copy<T>`), so the type parameters must be known to compute it.
  bool OnTypes = false;
};

/// A module of the program: a file (plan §3.14).
struct ModuleInfo {
  llvm::StringRef Name;
  /// `import foo;`, resolved by the driver.
  struct Import {
    SourceLoc Loc;
    llvm::StringRef Name;
    const ModuleInfo *Module = nullptr;
    /// `import c "header.h";`: Name is the header (plan §3.15).
    bool IsC = false;
    /// `import io::raw;` (D87): the module is `raw`, and `io` the directory
    /// its file is in, `io/raw.sverd`. Empty for `import raw;`.
    llvm::StringRef Dir = {};
  };
  std::vector<Import> Imports;
  /// Read from its interface, the declarations another compilation wrote
  /// for those that import it: its functions are in another object.
  bool IsInterface = false;
  bool imports(const ModuleInfo *M) const {
    for (const Import &I : Imports)
      if (I.Module == M)
        return true;
    return false;
  }
};

class FunctionDecl {
public:
  SourceLoc Loc;
  llvm::StringRef Name;
  /// The module that declares it; null for the prelude.
  const ModuleInfo *Module = nullptr;
  std::vector<VarDecl *> Params;
  TypeRepr *RetRepr = nullptr; // null: returns void
  BlockStmt *Body = nullptr;   // null for a declaration
  bool IsPub = false;
  /// Declared in an `extern "C"` block, or defined with `extern "C" fn`.
  bool IsExternC = false;
  /// Declared in an `extern "fortran"` block (plan §3.15): also IsExternC,
  /// with the symbol and the hidden arguments of Fortran.
  bool IsFortran = false;
  bool IsVariadic = false;
  /// Declared in an `extern "libm"` block of the library, else "llvm".
  bool IsLibm = false;
  InlineKind Inline = InlineKind::Default;
  bool IsCold = false;
  /// `[[pure]]` (plan §3.16); a lambda takes it from its function.
  bool IsPure = false;
  /// `[[elemental]]` (D74): given arrays in an expression on arrays, the
  /// function is applied to each of their elements.
  bool IsElemental = false;
  llvm::StringRef ExportName; // `[[export_name("...")]]`, else empty
  /// Set by Sema: `fn drop(x: &mut T)`, the destructor of T (plan §3.5).
  bool IsDestructor = false;
  /// `fn operator+(...)`: the name is then "operator+".
  bool IsOperator = false;
  /// The type of the enclosing `impl` block, if any: the function is then
  /// named `Type::name` (plan §3.7).
  TypeRepr *ImplOf = nullptr;
  /// Set by Sema.
  Type *ImplTy = nullptr;
  FunctionType *Ty = nullptr;
  /// The lambda this is the body of, if any.
  LambdaExpr *Lambda = nullptr;
  /// `const fn`: can be evaluated at compile time (plan §3.10).
  bool IsConst = false;
  /// `fn f<T, U>(...)`. For a function of `impl<T> ...`, the parameters of
  /// the impl block come first; NumImplGenerics counts them.
  std::vector<GenericParam> Generics;
  unsigned NumImplGenerics = 0;
  std::vector<WherePredicate> Where;
  bool isGeneric() const { return !Generics.empty(); }
  /// Set by Sema for a slot: the requirement number SlotIndex of the
  /// concept SlotConcept, for the type parameter SlotSelf. A call to it is
  /// bound in each instance to the function of the type SlotSelf stands
  /// for, its witness (plan §3.9).
  const ConceptDecl *SlotConcept = nullptr;
  unsigned SlotIndex = 0;
  /// For a requirement of a concept: a parameter mentions the type of
  /// the concept; else the function is called as `T::name(...)`.
  bool TakesSelf = false;
  Type *SlotSelf = nullptr;
  /// The `impl Concept<X> for X` block the function is in, if any.
  ConceptImplDecl *ConceptImpl = nullptr;
  /// Set by Sema: the conditions of the `where` clause are checked.
  bool PredicatesDone = false;
  /// Set by Sema: the signature uses what generics do not have yet; the
  /// function is neither checked nor callable.
  bool Unsupported = false;
  /// Set by Sema: where the check of the body stands, and whether it
  /// reported errors. A body is evaluated at compile time only once
  /// checked without errors.
  enum BodyStateKind { Unchecked, Checking, Checked };
  BodyStateKind BodyState = Unchecked;
  bool BodyHasErrors = false;
  /// Where the declaration starts, attributes and `pub` included, where
  /// its body does, and where it ends: what an interface keeps of it.
  SourceLoc Begin, BodyBegin, End;
  /// In an interface, a declaration without its body: the function is in
  /// the object of its module.
  bool IsImported = false;
  /// What the function does, as the compilation of its module found it
  /// (`[[fx("...")]]` in an interface).
  llvm::StringRef FxText;
  /// Set by the driver when it writes the interface of the module: code of
  /// another object may call the function, whether it is `pub` or not.
  bool Exported = false;
  /// Set by the driver on the wrapper `import c` writes around the thunk
  /// of a C function: calling it is calling C, in `unsafe`, and every
  /// object that uses it has its own copy.
  bool IsCWrapper = false;
  /// Set by Sema on a C or Fortran function that takes or returns a
  /// `complex<T>` by value (plan §6.7): the call goes through a C thunk
  /// that takes and gives the complex numbers by pointer.
  bool PassesComplex = false;
  /// Its body is part of the interface of its module: other modules
  /// instantiate it, evaluate it or inline it.
  bool keptInInterface() const {
    return Body &&
           (isGeneric() || IsConst || fuses() || Inline == InlineKind::Always);
  }
  /// Whether a parameter is `[[fused]]`.
  bool fuses() const {
    for (const VarDecl *P : Params)
      if (P->Fused)
        return true;
    return false;
  }

  FunctionDecl(SourceLoc Loc, llvm::StringRef Name) : Loc(Loc), Name(Name) {}
};

class FieldDecl {
public:
  SourceLoc Loc;
  llvm::StringRef Name;
  TypeRepr *TyRepr;
  unsigned Index;
  /// `pub`: other modules may name the field (plan §3.14).
  bool IsPub = false;
  /// Set by Sema.
  Type *Ty = nullptr;

  FieldDecl(SourceLoc Loc, llvm::StringRef Name, TypeRepr *TyRepr,
            unsigned Index)
      : Loc(Loc), Name(Name), TyRepr(TyRepr), Index(Index) {}
};

/// What a struct and an enum share as declarations that may be generic:
/// their parameters and their `where` clause (plan §3.9).
class TypeDecl {
public:
  SourceLoc Loc;
  llvm::StringRef Name;
  const ModuleInfo *Module = nullptr; // as in FunctionDecl
  const bool IsEnum;
  /// `struct Pair<T, U>`, `enum Option<T>`: the generic itself, whose
  /// TypeArgs are then its own parameters.
  std::vector<GenericParam> Generics;
  std::vector<WherePredicate> Where;
  /// Set by Sema: the conditions of the `where` clause are checked.
  bool PredicatesDone = false;
  /// Set by Sema: the declaration uses what generics do not have yet.
  bool Unsupported = false;
  /// A field or a payload names an associated type of a parameter
  /// (`T::Real`): resolved once the `where` clause is bound, and the
  /// instances completed once the impls of the concepts are known.
  bool LateFields = false;
  /// Set by Sema while the declarations are made: whether the types of
  /// the fields or payloads are being resolved, or are. A `sizeof` in the
  /// type of a field asks for those of another type first.
  enum LayoutState { LayPending, LayResolving, LayDone };
  LayoutState Lay = LayPending;
  bool isGeneric() const { return !Generics.empty(); }
  const char *kind() const { return IsEnum ? "enum" : "struct"; }

protected:
  TypeDecl(SourceLoc Loc, llvm::StringRef Name, bool IsEnum)
      : Loc(Loc), Name(Name), IsEnum(IsEnum) {}
};

class StructDecl : public TypeDecl {
public:
  std::vector<FieldDecl *> Fields;
  bool IsPub = false;
  /// Set by the parser's caller (the ASTContext owns the type).
  StructType *Ty = nullptr;
  /// Set by Sema: the destructor, if the struct has one.
  FunctionDecl *Drop = nullptr;
  /// Set by Sema: the struct has a destructor or a move-only field.
  bool IsMoveOnly = false;
  /// For `Split<T, R>`, which the compiler defines: the type of its two
  /// fields `left` and `right`, views that share no element (plan §3.4).
  ViewType *SplitOf = nullptr;
  /// For the type of a closure, which the compiler defines: its lambda,
  /// and the rank of the lambda in the unit, which tells closure types
  /// apart in linker names.
  LambdaExpr *ClosureOf = nullptr;
  unsigned ClosureId = 0;
  /// For an instance such as `Pair<i32, f64>`, which the ASTContext makes:
  /// the generic and the arguments. The fields have the types of those of
  /// the generic, after substitution.
  StructDecl *GenericOf = nullptr;
  std::vector<Type *> TypeArgs;
  /// The generic an instance comes from, or the struct itself.
  const StructDecl *origin() const { return GenericOf ? GenericOf : this; }
  /// The types of the fields are known. An instance made before those of
  /// its generic are gets its fields then.
  bool FieldsResolved = false;
  /// The instance needs instances without end, as `struct A<T> { a:
  /// *A<[2]T> }` does.
  bool Endless = false;

  StructDecl(SourceLoc Loc, llvm::StringRef Name)
      : TypeDecl(Loc, Name, /*IsEnum=*/false) {}
  FieldDecl *findField(llvm::StringRef FieldName) const {
    for (FieldDecl *F : Fields)
      if (F->Name == FieldName)
        return F;
    return nullptr;
  }
};

/// `enum E { A, B(f64, i32) }`: variants are numbered from 0 in declaration
/// order. A variant may carry values, its payload (plan §3.12). Without
/// payloads a variant may give its value, `enum E { A = 1, B = 4 }`.
class EnumDecl : public TypeDecl {
public:
  struct Variant {
    SourceLoc Loc;
    llvm::StringRef Name;
    std::vector<TypeRepr *> PayloadReprs;
    /// Set by Sema: the types of the payload.
    std::vector<Type *> Payload;
    /// What a variant without payload is in memory and as an integer:
    /// written (`Red = 4`), or one more than the previous one, from 0.
    int64_t Value = 0;
    bool HasValue = false;
  };
  std::vector<Variant> Variants;
  bool IsPub = false;
  /// Set by Sema.
  EnumType *Ty = nullptr;
  /// Set by Sema: a payload is move-only, so the enum is (plan §3.5).
  bool IsMoveOnly = false;
  /// For an instance such as `Option<f64>`, which the ASTContext makes:
  /// the generic and the arguments. The variants carry what those of the
  /// generic do, after substitution.
  EnumDecl *GenericOf = nullptr;
  std::vector<Type *> TypeArgs;
  const EnumDecl *origin() const { return GenericOf ? GenericOf : this; }
  /// The types of the payloads are known. An instance made before those
  /// of its generic are gets them then.
  bool PayloadsResolved = false;
  /// The instance needs instances without end.
  bool Endless = false;
  /// Set by Sema: the `Option` of the prelude. Its instance for a
  /// reference is a pointer, null for `None` (plan §3.12).
  bool IsOption = false;

  EnumDecl(SourceLoc Loc, llvm::StringRef Name)
      : TypeDecl(Loc, Name, /*IsEnum=*/true) {}
  bool hasPayload() const {
    for (const Variant &V : Variants)
      if (!V.PayloadReprs.empty())
        return true;
    return false;
  }
  int findVariant(llvm::StringRef VariantName) const {
    for (size_t I = 0; I != Variants.size(); ++I)
      if (Variants[I].Name == VariantName)
        return I;
    return -1;
  }
};

/// A value computed at compile time (plan §3.10). An integer, a bool or an
/// enum variant is in `Int`, sign- or zero-extended to 64 bits as its type
/// says; a float is in `Float`; an array or a struct is in `Elems`.
struct ConstValue {
  enum Kind { Void, Integer, Floating, Aggregate };
  Kind K = Void;
  uint64_t Int = 0;
  double Float = 0;
  std::vector<ConstValue> Elems;

  static ConstValue getInt(uint64_t V) {
    ConstValue R;
    R.K = Integer;
    R.Int = V;
    return R;
  }
  static ConstValue getFloat(double V) {
    ConstValue R;
    R.K = Floating;
    R.Float = V;
    return R;
  }
  static ConstValue getAggregate(std::vector<ConstValue> Elems) {
    ConstValue R;
    R.K = Aggregate;
    R.Elems = std::move(Elems);
    return R;
  }
};

/// `const X: T = expr;`: a constant computed at compile time (plan §3.10).
class ConstDecl {
public:
  SourceLoc Loc;
  llvm::StringRef Name;
  const ModuleInfo *Module = nullptr; // as in FunctionDecl
  TypeRepr *TyRepr;
  Expr *Init;
  bool IsPub = false;
  /// Set by Sema, when the constant is first needed.
  Type *Ty = nullptr;
  enum StateKind { Unevaluated, Evaluating, Evaluated, Failed };
  StateKind State = Unevaluated;
  ConstValue Value;

  ConstDecl(SourceLoc Loc, llvm::StringRef Name, TypeRepr *TyRepr, Expr *Init)
      : Loc(Loc), Name(Name), TyRepr(TyRepr), Init(Init) {}
};

/// One source file.
/// `concept Name<T> requires Other<T> { fn ...; }`: what a type must have
/// to stand for a type parameter constrained with `where T: Name` (plan
/// §3.9).
class ConceptDecl {
public:
  /// `requires Other<T>`: a concept the type must satisfy too.
  struct Required {
    SourceLoc Loc;
    llvm::StringRef Name;
    std::vector<TypeRepr *> Args;
    /// Set by Sema: the concept, or `Copy`.
    ConceptDecl *Concept = nullptr;
    bool IsCopy = false;
  };
  SourceLoc Loc;
  llvm::StringRef Name;
  const ModuleInfo *Module = nullptr; // as in FunctionDecl
  bool IsPub = false;
  std::vector<GenericParam> Generics;
  std::vector<Required> Requires;
  /// The functions and operators required, declarations without a body
  /// whose types mention the parameter of the concept.
  std::vector<FunctionDecl *> Requirements;
  /// `type Real;`: a type that each type satisfying the concept names in
  /// its impl, `T::Real` in the requirements and in a generic.
  struct Associated {
    SourceLoc Loc;
    llvm::StringRef Name;
    /// `type Real: Copy;`: only a type whose values are copied (plan
    /// §3.5), so a value of type `T::Real` is.
    bool IsCopy = false;
    /// `type Real: Numeric, Ordered;`: the concepts the type must
    /// satisfy; `T::Real` has what they require.
    struct Bound {
      SourceLoc Loc;
      llvm::StringRef Name;
      /// Set by Sema.
      ConceptDecl *Concept = nullptr;
      /// `type S: Scaled<f64>;`: the other arguments of a concept of
      /// several parameters (D67).
      std::vector<TypeRepr *> Args;
    };
    std::vector<Bound> Bounds;
  };
  std::vector<Associated> AssocTypes;
  /// Set by Sema: the declaration has an error or uses what is not
  /// supported yet; a constraint with it says nothing more.
  bool Unsupported = false;
  /// Set by Sema once the requirements have their types.
  bool Declared = false;
  /// `Mul<T, Rhs>` takes more than the type that satisfies it: a
  /// constraint or an impl names it with the others, `M: Mul<V>`, which
  /// is a concept of one parameter made from it
  /// (ASTContext::getConceptInstance), with these arguments.
  ConceptDecl *GenericOf = nullptr;
  std::vector<Type *> TypeArgs;
  /// Whether it is such a concept, before it has its arguments.
  bool takesArgs() const { return !GenericOf && Generics.size() > 1; }
  /// The concept as a constraint is written: `Mul<Vec>`.
  std::string str() const;
  /// And as an impl names it for the type written \p X: `Mul<Mat, Vec>`.
  std::string of(const std::string &X) const;

  ConceptDecl(SourceLoc Loc, llvm::StringRef Name) : Loc(Loc), Name(Name) {}
};

/// `impl Concept<X> for X { fn ... }`: the functions that make the type X
/// satisfy the concept when it does not have them of its own (plan §3.9).
/// They are called through the concept only.
class ConceptImplDecl {
public:
  SourceLoc Loc;
  const ModuleInfo *Module = nullptr; // as in FunctionDecl
  /// `Concept<X>`, as written: an `Instance`, or what stands there.
  TypeRepr *ConceptRepr;
  TypeRepr *ForRepr;
  std::vector<FunctionDecl *> Functions;
  /// `type Real = f64;`: an associated type of the concept, for this type.
  struct Associated {
    SourceLoc Loc;
    llvm::StringRef Name;
    TypeRepr *Repr;
  };
  std::vector<Associated> AssocTypes;
  /// `impl<T> Concept<S<T>> for S<T> where T: Other`: the parameters of
  /// the block and its `where` clause, which each function has too.
  /// PredicatesDone: its conditions on values are checked and lowered.
  bool PredicatesDone = false;
  std::vector<GenericParam> Generics;
  std::vector<WherePredicate> Where;
  bool isGeneric() const { return !Generics.empty(); }
  /// Set by Sema for a generic impl: the associated types, in the order
  /// of the concept, on the parameters of the block.
  std::vector<Type *> AssocGiven;
  /// Set by Sema; null when the impl has an error.
  ConceptDecl *Concept = nullptr;
  Type *ForTy = nullptr;
  /// Set by Sema: for each requirement of the concept, the function of
  /// the block that gives it, or null.
  std::vector<FunctionDecl *> Given;

  ConceptImplDecl(SourceLoc Loc, TypeRepr *ConceptRepr, TypeRepr *ForRepr)
      : Loc(Loc), ConceptRepr(ConceptRepr), ForRepr(ForRepr) {}
};

struct TranslationUnit {
  llvm::StringRef ModuleName;
  /// An item that has errors of syntax: what the parser made of it, if
  /// anything, is not what was meant.
  struct Damage {
    SourceLoc Begin, End;
    /// A function, whose signature may be right; else null.
    FunctionDecl *Fn = nullptr;
    /// Where the statements that hold the first error of the body start,
    /// the innermost last.
    std::vector<SourceLoc> Stmts;
    /// What it declares is not known: no function, or half a signature.
    bool Lost = false;
  };
  std::vector<Damage> Damages;
  /// The errors that are in Damages.
  unsigned SyntaxErrors = 0;
  /// The module compiled, and with it those it imports, each before the
  /// modules that import it. The declarations of all of them are below.
  std::vector<ModuleInfo *> Modules;
  /// What the parser found in the file it has just read.
  std::vector<ModuleInfo::Import> Imports;
  /// The declarations of imported C headers the language cannot express
  /// yet, and why: said when one is used.
  std::map<std::string, std::string> CSkipped;
  /// The thunks of the C functions that pass structs by value, one C
  /// source per header, with the directories its header is looked up in.
  struct CThunkSource {
    std::string Source;
    std::vector<std::string> Dirs;
  };
  std::vector<CThunkSource> CThunks;
  std::vector<ConceptDecl *> Concepts;
  /// Their functions are in Functions too.
  std::vector<ConceptImplDecl *> ConceptImpls;
  /// Set by Sema: the requirements of concepts as each constrained type
  /// parameter sees them, functions without a body that monomorphisation
  /// replaces with those of the type.
  std::vector<FunctionDecl *> Slots;
  std::vector<ConstDecl *> Consts;
  std::vector<StructDecl *> Structs;
  std::vector<EnumDecl *> Enums;
  std::vector<FunctionDecl *> Functions;
  /// Set by Sema: the bodies of the lambdas, innermost first.
  std::vector<FunctionDecl *> Lambdas;
};

/// For `complex<f32>` or `complex<f64>` of the library (D89), the type of
/// its parts; null for any other type.
inline Type *complexElementOf(const Type *T) {
  const auto *S = T ? llvm::dyn_cast<StructType>(T) : nullptr;
  if (!S)
    return nullptr;
  const StructDecl *D = S->getDecl();
  if (!D->GenericOf || !D->GenericOf->Loc.isPrelude() ||
      D->GenericOf->Name != "complex" || D->TypeArgs.size() != 1)
    return nullptr;
  return D->TypeArgs[0];
}

/// Prints the tree as indented S-expressions (`sverdc --emit-ast`).
void printAST(const TranslationUnit &TU, llvm::raw_ostream &OS);

} // namespace sverd

#endif
