//===- Sema.h - Name resolution and type checking ---------------*- C++ -*-===//
#ifndef SVERD_SEMA_SEMA_H
#define SVERD_SEMA_SEMA_H

#include "sverd/AST/AST.h"
#include "sverd/AST/ASTContext.h"
#include "sverd/Basic/Diagnostics.h"
#include <map>
#include <optional>

namespace sverd {

/// What is known about the type parameters in scope: which concepts they
/// satisfy, which constant predicates hold. Always empty before generics
/// (M3); it exists now so that expression checking is written against it from
/// the start (plan §6.4).
class ConstraintEnv {
public:
  bool empty() const { return true; }
};

class Sema {
  ASTContext &Ctx;
  DiagnosticEngine &Diags;

  std::map<llvm::StringRef, StructDecl *> Structs;
  std::map<llvm::StringRef, EnumDecl *> Enums;
  /// Free functions, by name.
  std::map<llvm::StringRef, std::vector<FunctionDecl *>> Functions;
  /// Functions of `impl` blocks, by type and name: `Type::name`.
  std::map<std::pair<Type *, llvm::StringRef>, std::vector<FunctionDecl *>>
      ImplFunctions;
  /// The same functions by name alone, for `x.f(y)` and for operators.
  std::map<llvm::StringRef, std::vector<FunctionDecl *>> Methods;
  std::vector<std::map<llvm::StringRef, VarDecl *>> Scopes;
  [[maybe_unused]] ConstraintEnv Env;
  /// The scopes of the functions enclosing the lambda being checked: its
  /// body does not see them (plan §3.8).
  std::vector<std::vector<std::map<llvm::StringRef, VarDecl *>>> Hidden;
  TranslationUnit *Unit = nullptr;
  FunctionDecl *CurFn = nullptr;
  unsigned LoopDepth = 0;
  /// Number of enclosing `unsafe` blocks.
  unsigned UnsafeDepth = 0;

  enum class PlaceKind { NotPlace, Immutable, Mutable };

  // Declarations.
  Type *resolveType(const TypeRepr *T, bool AllowVoid = false);
  void declareStructs(TranslationUnit &TU);
  void declareEnums(TranslationUnit &TU);
  void declareFunctions(TranslationUnit &TU);
  void declareDestructor(FunctionDecl *F);
  void computeMoveOnly(TranslationUnit &TU);
  void checkFunction(FunctionDecl *F);
  void declareVar(VarDecl *V);
  VarDecl *lookupVar(llvm::StringRef Name) const;

  // Statements.
  void checkBlock(BlockStmt *B);
  void checkStmt(Stmt *S);
  void checkFor(ForStmt *F, size_t IterIndex);

  // Expressions. `Hint` is the type the context expects, if any; it only
  // steers the type of unsuffixed literals.
  Type *check(Expr *E, Type *Hint);
  Type *checkImpl(Expr *E, Type *Hint);
  bool expectType(Expr *E, Type *Expected);
  void mismatch(Expr *E, Type *Expected, Type *Actual);
  bool isCoercible(Type *From, Type *To) const;
  Type *checkIntLit(IntLitExpr *E, Type *Hint, bool Negated);
  Type *checkBinary(BinaryExpr *E, Type *Hint);
  Type *checkMath(CallExpr *E, MathFn Fn, Type *Hint);
  Type *resolveGeneric(const TypeRepr *T);
  /// Element types seen before the move-only structs are known; checked
  /// once they are.
  std::vector<std::pair<SourceLoc, Type *>> PendingElements;
  bool MoveOnlyKnown = false;
  bool checkElementType(SourceLoc Loc, Type *Elem);
  Type *checkArrayNew(CallExpr *E, PathExpr *Path);
  Type *checkFunctionValue(SourceLoc Loc, llvm::StringRef Name,
                           llvm::ArrayRef<FunctionDecl *> Candidates,
                           Type *Hint, FunctionDecl *&Chosen);
  Type *checkIndirectCall(CallExpr *E, Type *CalleeTy);
  Type *checkLambda(LambdaExpr *L);
  Type *checkElementOrSubview(IndexExpr *I, DescriptorType *D);
  Type *checkDescriptorMethod(CallExpr *E, FieldExpr *Callee,
                              DescriptorType *D);
  bool isMutableContainer(const Expr *E) const;
  bool canViewArg(const Expr *Arg, Type *Param, bool &NeedsMut) const;
  bool expectArg(Expr *E, Type *Param);
  Type *checkBinaryOperands(SourceLoc Loc, BinaryOp Op, Type *LT, Type *RT);
  Type *checkCall(CallExpr *E, Type *Hint);
  Type *lookupNamedType(llvm::StringRef Name) const;
  void checkOperatorDecl(FunctionDecl *F);
  std::vector<FunctionDecl *> visibleFunctions(llvm::StringRef Name) const;
  FunctionDecl *resolveOverload(SourceLoc Loc, llvm::StringRef Name,
                                llvm::ArrayRef<FunctionDecl *> Candidates,
                                std::vector<Expr *> &Args, bool AutoRef,
                                bool Diagnose);
  bool canAutoRef(const Expr *Arg, Type *Param) const;
  Type *checkOperator(SourceLoc Loc, llvm::StringRef Op,
                      std::vector<Expr *> Args, FunctionDecl *&Target,
                      bool Diagnose = true);
  Type *checkIndex(IndexExpr *E);
  Type *checkAssign(AssignExpr *E);
  Type *checkCast(CastExpr *E);
  bool requireUnsafe(SourceLoc Loc, const llvm::Twine &What);
  bool checkArgs(CallExpr *E, FunctionDecl *F);
  PlaceKind classifyPlace(const Expr *E) const;
  bool requireMutablePlace(const Expr *E, bool IsAssignment);

public:
  Sema(ASTContext &Ctx, DiagnosticEngine &Diags) : Ctx(Ctx), Diags(Diags) {}

  /// Checks the whole unit. Returns false if errors were reported.
  bool check(TranslationUnit &TU);

  /// Value of an integer constant expression (literals and arithmetic on
  /// them), if \p E is one. The full constant evaluator comes in M3.
  static std::optional<int64_t> evalConstInt(const Expr *E);
};

} // namespace sverd

#endif
