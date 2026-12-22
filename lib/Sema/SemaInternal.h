//===- SemaInternal.h - Helpers shared by the Sema sources ----*- C++ -*-===//
//
// File-local helpers of the semantic analysis that more than one of the
// lib/Sema/Sema*.cpp files uses.
//
//===----------------------------------------------------------------------===//

#ifndef SVERD_LIB_SEMA_SEMAINTERNAL_H
#define SVERD_LIB_SEMA_SEMAINTERNAL_H

#include "sverd/Sema/Sema.h"
#include <set>
#include <string>

namespace sverd {

using llvm::cast;
using llvm::dyn_cast;
using llvm::isa;

inline std::string quote(const Type *T) { return "'" + T->str() + "'"; }

inline const Expr *ignoreParens(const Expr *E) {
  while (const auto *P = dyn_cast<ParenExpr>(E))
    E = P->Sub;
  return E;
}

inline Expr *ignoreParens(Expr *E) {
  return const_cast<Expr *>(ignoreParens(static_cast<const Expr *>(E)));
}

/// Type reached through any number of references: `&&mut T` gives `T`.
inline Type *stripReferences(Type *T) {
  while (auto *R = dyn_cast<ReferenceType>(T))
    T = R->getPointee();
  return T;
}

/// Whether \p E is built only from unsuffixed literals, so that its type is
/// free to follow the context.
inline LitClass literalClass(const Expr *E) {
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

/// `T::Real`: the associated type `Real` of a concept that constrains the
/// type parameter `T`, or of one it requires (plan §3.9).
/// How the type before the last `::` of \p T is written.
inline std::string assocBase(const TypeRepr *T) {
  return T->Inner ? assocBase(T->Inner) + "::" + T->Inner->Member.str()
                  : T->Name.str();
}

/// Whether \p T, possibly behind references, is a type a program can define
/// operators for: anything but the scalars, whose operators are fixed.
inline bool isUserOperand(Type *T) {
  T = stripReferences(T);
  // A type parameter has the operators its concepts require.
  return T->isAggregate() || T->isEnum() || isa<TypeParamType>(T) ||
         isa<AssocType>(T);
}

/// Whether the language itself gives \p Op to two operands of type \p T.
inline bool isBuiltinBinary(BinaryOp Op, const Type *T) {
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

inline bool isBuiltinUnary(UnaryOp Op, const Type *T) {
  return Op == UnaryOp::Neg   ? (T->isSignedInteger() || T->isFloat())
         : Op == UnaryOp::Not ? T->isBool()
                              : T->isInteger();
}

/// The name of the requirement \p R with its own parameters, as it is
/// written: `fold<R>`, `make<N: isize>`.
inline std::string requirementName(const FunctionDecl *R) {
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
inline bool isAssociated(const FunctionDecl *Requirement) {
  return !Requirement->TakesSelf;
}

/// The bytes a value of type \p T takes where it is declared, roughly;
/// saturates at \p Cap, 0 when it depends on a parameter.
inline uint64_t roughSize(const Type *T, uint64_t Cap, unsigned Depth = 0) {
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
inline bool holdsMutRef(const Type *T, std::set<const Type *> &Seen) {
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
inline bool lendsWrites(const Type *T) {
  if (!T)
    return false;
  std::set<const Type *> Seen;
  if (auto *RT = dyn_cast<ReferenceType>(T);
      RT && isa<DescriptorType>(RT->getPointee()))
    return holdsMutRef(RT->getPointee(), Seen);
  return holdsMutRef(T, Seen);
}

inline bool blockHasBreak(const Stmt *S) {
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
inline bool alwaysReturns(const Stmt *S) {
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

/// Where the fields of \p S without `pub` are visible, for a diagnostic.
inline std::string privateTo(const StructDecl *S) {
  const ModuleInfo *M = S->origin()->Module;
  return M ? "module '" + M->Name.str() + "'" : "the standard library";
}

/// Whether \p E is made of literals, names and operators only: what can be
/// evaluated before the structs and the functions are declared.
inline bool isSimpleConstExpr(const Expr *E) {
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

/// Checks iterator \p IterIndex and what it encloses. Each iterator opens a
/// scope, so an inner bound may use an outer loop variable.
/// How a variable of `reduce(op: v)` is updated in the loop.
inline std::string reduceForm(ReduceOp Op, llvm::StringRef V) {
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

/// Whether \p T mentions an associated type of one of \p Generics.
inline bool namesAssoc(const TypeRepr *T,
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

/// Whether `LT op RT` is resolved among the user-defined operators rather
/// than by the builtin rules.
inline bool needsOperatorFn(BinaryOp Op, Type *LT, Type *RT) {
  if (LT->isError() || RT->isError())
    return false;
  // Enums compare for equality on their own.
  if (LT == RT && LT->isEnum() && (Op == BinaryOp::Eq || Op == BinaryOp::Ne))
    return false;
  return isUserOperand(LT) || isUserOperand(RT);
}

/// Name of the variable at the root of a place, for diagnostics.
inline const NameExpr *rootName(const Expr *E) {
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

} // namespace sverd

#endif // SVERD_LIB_SEMA_SEMAINTERNAL_H
