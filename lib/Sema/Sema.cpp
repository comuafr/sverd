#include "sverd/Sema/Sema.h"
#include <set>

using namespace sverd;
using llvm::cast;
using llvm::dyn_cast;
using llvm::dyn_cast_or_null;
using llvm::isa;
using llvm::Twine;

static std::string quote(const Type *T) { return "'" + T->str() + "'"; }

static const Expr *ignoreParens(const Expr *E) {
  while (const auto *P = dyn_cast<ParenExpr>(E))
    E = P->Sub;
  return E;
}

/// Type reached through any number of references: `&&mut T` gives `T`.
static Type *stripReferences(Type *T) {
  while (auto *R = dyn_cast<ReferenceType>(T))
    T = R->getPointee();
  return T;
}

//===----------------------------------------------------------------------===//
// Constant expressions
//===----------------------------------------------------------------------===//

std::optional<int64_t> Sema::evalConstInt(const Expr *E) {
  E = ignoreParens(E);
  if (const auto *I = dyn_cast<IntLitExpr>(E)) {
    if (I->Value > static_cast<uint64_t>(INT64_MAX))
      return std::nullopt;
    return static_cast<int64_t>(I->Value);
  }
  if (const auto *U = dyn_cast<UnaryExpr>(E)) {
    auto V = evalConstInt(U->Sub);
    if (!V || U->Op != UnaryOp::Neg)
      return std::nullopt;
    return -*V;
  }
  if (const auto *B = dyn_cast<BinaryExpr>(E)) {
    auto L = evalConstInt(B->LHS), R = evalConstInt(B->RHS);
    if (!L || !R)
      return std::nullopt;
    int64_t Result;
    switch (B->Op) {
    case BinaryOp::Add:
      if (__builtin_add_overflow(*L, *R, &Result))
        return std::nullopt;
      return Result;
    case BinaryOp::Sub:
      if (__builtin_sub_overflow(*L, *R, &Result))
        return std::nullopt;
      return Result;
    case BinaryOp::Mul:
      if (__builtin_mul_overflow(*L, *R, &Result))
        return std::nullopt;
      return Result;
    case BinaryOp::Div:
      if (*R == 0 || (*L == INT64_MIN && *R == -1))
        return std::nullopt;
      return *L / *R;
    case BinaryOp::Rem:
      if (*R == 0 || (*L == INT64_MIN && *R == -1))
        return std::nullopt;
      return *L % *R;
    default:
      return std::nullopt;
    }
  }
  return std::nullopt;
}

namespace {
enum class LitClass { None, Int, Float };
}

/// Whether \p E is built only from unsuffixed literals, so that its type is
/// free to follow the context.
static LitClass literalClass(const Expr *E) {
  E = ignoreParens(E);
  if (const auto *I = dyn_cast<IntLitExpr>(E))
    return I->Suffix.empty() ? LitClass::Int : LitClass::None;
  if (const auto *F = dyn_cast<FloatLitExpr>(E))
    return F->Suffix.empty() ? LitClass::Float : LitClass::None;
  if (const auto *U = dyn_cast<UnaryExpr>(E))
    return U->Op == UnaryOp::Not ? LitClass::None : literalClass(U->Sub);
  if (const auto *B = dyn_cast<BinaryExpr>(E)) {
    if (isComparison(B->Op) || isLogical(B->Op))
      return LitClass::None;
    LitClass L = literalClass(B->LHS);
    return L == literalClass(B->RHS) ? L : LitClass::None;
  }
  return LitClass::None;
}

//===----------------------------------------------------------------------===//
// Declarations
//===----------------------------------------------------------------------===//

Type *Sema::resolveType(const TypeRepr *T, bool AllowVoid) {
  switch (T->K) {
  case TypeRepr::Named: {
    if (Type *B = Ctx.lookupBuiltin(T->Name)) {
      if (B->isVoid() && !AllowVoid) {
        Diags.error(T->Loc, "'void' is only allowed as a return type");
        return Ctx.getError();
      }
      return B;
    }
    auto It = Structs.find(T->Name);
    if (It != Structs.end())
      return It->second->Ty;
    auto EnumIt = Enums.find(T->Name);
    if (EnumIt != Enums.end())
      return EnumIt->second->Ty;
    if (T->Name == "f16" || T->Name == "bf16" || T->Name == "complex" ||
        T->Name == "View" || T->Name == "Array")
      Diags.error(T->Loc, "type '" + T->Name + "' is not supported yet");
    else if (T->Name != "<error>")
      Diags.error(T->Loc, "unknown type '" + T->Name + "'");
    return Ctx.getError();
  }
  case TypeRepr::Array: {
    Type *Elem = resolveType(T->Inner);
    auto N = evalConstInt(T->Size);
    if (!N || *N < 0) {
      Diags.error(T->Size->Loc,
                  "array size must be a non-negative integer constant");
      return Ctx.getError();
    }
    if (Elem->isError())
      return Elem;
    return Ctx.getArray(Elem, *N);
  }
  case TypeRepr::Reference: {
    Type *Pointee = resolveType(T->Inner);
    return Pointee->isError() ? Pointee : Ctx.getReference(Pointee, T->Mut);
  }
  case TypeRepr::Pointer: {
    Type *Pointee = resolveType(T->Inner, /*AllowVoid=*/true);
    return Pointee->isError() ? Pointee : Ctx.getPointer(Pointee, T->Mut);
  }
  }
  return Ctx.getError();
}

void Sema::declareEnums(TranslationUnit &TU) {
  for (EnumDecl *E : TU.Enums) {
    if (Ctx.lookupBuiltin(E->Name)) {
      Diags.error(E->Loc, "'" + E->Name + "' is a builtin type");
      continue;
    }
    auto [It, Inserted] = Enums.emplace(E->Name, E);
    if (!Inserted) {
      Diags.error(E->Loc, "redefinition of enum '" + E->Name + "'");
      Diags.note(It->second->Loc, "previous definition is here");
      continue;
    }
    E->Ty = Ctx.make<EnumType>(E);
    if (E->Variants.empty())
      Diags.error(E->Loc, "enum '" + E->Name + "' has no variant");
    std::set<llvm::StringRef> Seen;
    for (const auto &V : E->Variants)
      if (!Seen.insert(V.Name).second)
        Diags.error(V.Loc, "duplicate variant '" + V.Name + "'");
  }
}

void Sema::declareStructs(TranslationUnit &TU) {
  for (StructDecl *S : TU.Structs) {
    if (Ctx.lookupBuiltin(S->Name)) {
      Diags.error(S->Loc, "'" + S->Name + "' is a builtin type");
      continue;
    }
    auto EnumIt = Enums.find(S->Name);
    if (EnumIt != Enums.end()) {
      Diags.error(S->Loc, "'" + S->Name + "' is already defined as an enum");
      Diags.note(EnumIt->second->Loc, "previous definition is here");
      continue;
    }
    auto [It, Inserted] = Structs.emplace(S->Name, S);
    if (!Inserted) {
      Diags.error(S->Loc, "redefinition of struct '" + S->Name + "'");
      Diags.note(It->second->Loc, "previous definition is here");
      continue;
    }
    S->Ty = Ctx.make<StructType>(S);
  }
  for (StructDecl *S : TU.Structs) {
    std::set<llvm::StringRef> Seen;
    for (FieldDecl *F : S->Fields) {
      F->Ty = resolveType(F->TyRepr);
      if (!Seen.insert(F->Name).second)
        Diags.error(F->Loc, "duplicate field '" + F->Name + "'");
      // Plan §3.4, guard 4.
      if (F->Ty->isReference())
        Diags.error(F->Loc, "a field cannot have a reference type");
    }
  }

  // A struct cannot contain itself by value.
  enum State { Unvisited, InProgress, Done };
  std::map<StructDecl *, State> States;
  auto Visit = [&](auto &&Self, StructDecl *S) -> void {
    State &St = States[S];
    if (St == Done)
      return;
    if (St == InProgress) {
      Diags.error(S->Loc, "struct '" + S->Name + "' contains itself");
      return;
    }
    St = InProgress;
    for (FieldDecl *F : S->Fields) {
      Type *T = F->Ty;
      while (auto *A = dyn_cast<ArrayType>(T))
        T = A->getElement();
      if (auto *ST = dyn_cast<StructType>(T))
        Self(Self, ST->getDecl());
    }
    States[S] = Done;
  };
  for (StructDecl *S : TU.Structs)
    if (S->Ty)
      Visit(Visit, S);
}

void Sema::declareFunctions(TranslationUnit &TU) {
  for (FunctionDecl *F : TU.Functions) {
    std::vector<Type *> Params;
    std::set<llvm::StringRef> Seen;
    for (VarDecl *P : F->Params) {
      P->Ty = resolveType(P->TyRepr);
      Params.push_back(P->Ty);
      if (!Seen.insert(P->Name).second)
        Diags.error(P->Loc, "duplicate parameter '" + P->Name + "'");
      if (P->MayAlias && !P->Ty->isReference() && !P->Ty->isError())
        Diags.error(P->Loc, "'may_alias' applies to a reference parameter");
      if (F->IsExternC && P->Ty->isAggregate())
        Diags.error(P->Loc, "passing " + quote(P->Ty) +
                                " by value to C is not supported yet");
    }
    Type *Ret = F->RetRepr ? resolveType(F->RetRepr, /*AllowVoid=*/true)
                           : Ctx.getVoid();
    if (F->IsExternC && Ret->isAggregate())
      Diags.error(F->Loc, "returning " + quote(Ret) +
                              " by value from C is not supported yet");
    F->Ty = Ctx.getFunction(std::move(Params), Ret, F->IsVariadic);

    if (F->Name == "main" && !F->IsExternC &&
        (!F->Params.empty() || Ret != Ctx.getBuiltin(BuiltinType::I32)))
      Diags.error(F->Loc, "'main' must be declared as 'fn main() -> i32'");

    std::vector<FunctionDecl *> &Set = Functions[F->Name];
    for (FunctionDecl *Other : Set) {
      bool BothC = F->IsExternC && Other->IsExternC;
      bool Identical = F->Ty->getParams() == Other->Ty->getParams();
      if (BothC && F->Ty == Other->Ty && !F->Body && !Other->Body)
        continue; // repeated identical declaration
      if (Identical || F->IsExternC || Other->IsExternC || F->Name == "main") {
        Diags.error(F->Loc, Identical
                                ? "redefinition of function '" + F->Name + "'"
                                : "function '" + F->Name +
                                      "' with C linkage cannot be overloaded");
        Diags.note(Other->Loc, "previous declaration is here");
        break;
      }
    }
    Set.push_back(F);
  }
}

void Sema::declareVar(VarDecl *V) {
  auto [It, Inserted] = Scopes.back().emplace(V->Name, V);
  if (!Inserted) {
    Diags.error(V->Loc, "redeclaration of '" + V->Name + "' in the same scope");
    Diags.note(It->second->Loc, "previous declaration is here");
  }
}

VarDecl *Sema::lookupVar(llvm::StringRef Name) const {
  for (auto It = Scopes.rbegin(), E = Scopes.rend(); It != E; ++It) {
    auto Found = It->find(Name);
    if (Found != It->end())
      return Found->second;
  }
  return nullptr;
}

static bool blockHasBreak(const Stmt *S) {
  if (isa<BreakStmt>(S))
    return true;
  if (const auto *B = dyn_cast<BlockStmt>(S)) {
    for (const Stmt *Sub : B->Stmts)
      if (blockHasBreak(Sub))
        return true;
  } else if (const auto *I = dyn_cast<IfStmt>(S)) {
    return blockHasBreak(I->Then) || (I->Else && blockHasBreak(I->Else));
  }
  // A break inside a nested loop leaves that loop, not this one.
  return false;
}

/// Whether control can never reach the end of \p S.
static bool alwaysReturns(const Stmt *S) {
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
  return false;
}

void Sema::checkFunction(FunctionDecl *F) {
  if (!F->Body)
    return;
  CurFn = F;
  LoopDepth = 0;
  UnsafeDepth = 0;
  Scopes.emplace_back();
  for (VarDecl *P : F->Params)
    Scopes.back().emplace(P->Name, P);
  checkBlock(F->Body);
  Scopes.pop_back();
  if (!F->Ty->getResult()->isVoid() && !F->Ty->getResult()->isError() &&
      !alwaysReturns(F->Body))
    Diags.error(F->Loc, "function '" + F->Name +
                            "' does not return a value on all paths");
  CurFn = nullptr;
}

bool Sema::check(TranslationUnit &TU) {
  declareEnums(TU);
  declareStructs(TU);
  declareFunctions(TU);
  for (FunctionDecl *F : TU.Functions)
    checkFunction(F);
  return !Diags.hasErrors();
}

//===----------------------------------------------------------------------===//
// Statements
//===----------------------------------------------------------------------===//

void Sema::checkBlock(BlockStmt *B) {
  Scopes.emplace_back();
  for (Stmt *S : B->Stmts)
    checkStmt(S);
  Scopes.pop_back();
}

void Sema::checkStmt(Stmt *S) {
  switch (S->getKind()) {
  case Stmt::SK_Block: {
    bool IsUnsafe = cast<BlockStmt>(S)->IsUnsafe;
    UnsafeDepth += IsUnsafe;
    checkBlock(cast<BlockStmt>(S));
    UnsafeDepth -= IsUnsafe;
    return;
  }
  case Stmt::SK_Let: {
    VarDecl *V = cast<LetStmt>(S)->Var;
    Type *Declared = V->TyRepr ? resolveType(V->TyRepr) : nullptr;
    if (!V->Init) {
      Diags.error(V->Loc, "a variable without an initializer is not "
                          "supported yet");
      V->Ty = Declared ? Declared : Ctx.getError();
    } else if (Declared) {
      expectType(V->Init, Declared);
      V->Ty = Declared;
    } else {
      V->Ty = check(V->Init, nullptr);
      if (V->Ty->isVoid()) {
        Diags.error(V->Init->Loc, "initializer has no value");
        V->Ty = Ctx.getError();
      }
    }
    declareVar(V);
    return;
  }
  case Stmt::SK_Expr:
    check(cast<ExprStmt>(S)->E, nullptr);
    return;
  case Stmt::SK_Return: {
    auto *R = cast<ReturnStmt>(S);
    Type *Ret = CurFn->Ty->getResult();
    if (!R->Value) {
      if (!Ret->isVoid() && !Ret->isError())
        Diags.error(R->Loc, "function '" + CurFn->Name + "' must return a " +
                                quote(Ret));
    } else if (Ret->isVoid()) {
      check(R->Value, nullptr);
      Diags.error(R->Value->Loc,
                  "function '" + CurFn->Name + "' does not return a value");
    } else {
      expectType(R->Value, Ret);
    }
    return;
  }
  case Stmt::SK_Break:
  case Stmt::SK_Continue:
    if (LoopDepth == 0)
      Diags.error(S->Loc, Twine("'") +
                              (isa<BreakStmt>(S) ? "break" : "continue") +
                              "' outside of a loop");
    return;
  case Stmt::SK_If: {
    auto *I = cast<IfStmt>(S);
    expectType(I->Cond, Ctx.getBool());
    checkBlock(I->Then);
    if (I->Else)
      checkStmt(I->Else);
    return;
  }
  case Stmt::SK_While: {
    auto *W = cast<WhileStmt>(S);
    expectType(W->Cond, Ctx.getBool());
    ++LoopDepth;
    checkBlock(W->Body);
    --LoopDepth;
    return;
  }
  case Stmt::SK_For:
    checkFor(cast<ForStmt>(S), 0);
    return;
  }
}

/// Checks iterator \p IterIndex and what it encloses. Each iterator opens a
/// scope, so an inner bound may use an outer loop variable.
void Sema::checkFor(ForStmt *F, size_t IterIndex) {
  if (IterIndex == F->Iters.size()) {
    ++LoopDepth;
    checkBlock(F->Body);
    --LoopDepth;
    return;
  }
  ForStmt::Iter &It = F->Iters[IterIndex];
  expectType(It.Lo, Ctx.getISize());
  expectType(It.Hi, Ctx.getISize());
  if (It.Step) {
    expectType(It.Step, Ctx.getISize());
    if (evalConstInt(It.Step) == std::optional<int64_t>(0))
      Diags.error(It.Step->Loc, "loop step cannot be zero");
  }
  It.Var->Ty = Ctx.getISize();
  It.Var->Mutable = false;
  It.Var->IsLoopVar = true;
  Scopes.emplace_back();
  declareVar(It.Var);
  checkFor(F, IterIndex + 1);
  Scopes.pop_back();
}

//===----------------------------------------------------------------------===//
// Expressions
//===----------------------------------------------------------------------===//

bool Sema::isCoercible(Type *From, Type *To) const {
  if (From == To || From->isError() || To->isError())
    return true;
  // The only implicit conversions drop mutability of a target (plan §3.2).
  if (auto *FR = dyn_cast<ReferenceType>(From))
    if (auto *TR = dyn_cast<ReferenceType>(To))
      return FR->getPointee() == TR->getPointee() && FR->isMut() &&
             !TR->isMut();
  if (auto *FP = dyn_cast<PointerType>(From))
    if (auto *TP = dyn_cast<PointerType>(To))
      return FP->getPointee() == TP->getPointee() && FP->isMut() &&
             !TP->isMut();
  return false;
}

bool Sema::expectType(Expr *E, Type *Expected) {
  Type *Actual = check(E, Expected);
  if (isCoercible(Actual, Expected))
    return true;
  Diags.error(E->Loc,
              "expected " + quote(Expected) + ", found " + quote(Actual));
  return false;
}

Type *Sema::check(Expr *E, Type *Hint) {
  E->Ty = checkImpl(E, Hint);
  return E->Ty;
}

Type *Sema::checkIntLit(IntLitExpr *E, Type *Hint, bool Negated) {
  Type *T = Ctx.getISize();
  if (!E->Suffix.empty()) {
    T = Ctx.lookupBuiltin(E->Suffix);
    if (!T || !T->isInteger()) {
      Diags.error(E->Loc, "invalid integer literal suffix '" + E->Suffix + "'");
      return Ctx.getError();
    }
  } else if (Hint && Hint->isInteger()) {
    T = Hint;
  }
  unsigned Bits = cast<BuiltinType>(T)->getBitWidth();
  uint64_t Max;
  if (T->isSignedInteger())
    Max = (uint64_t(1) << (Bits - 1)) - (Negated ? 0 : 1);
  else
    Max = Bits == 64 ? UINT64_MAX : (uint64_t(1) << Bits) - 1;
  if (E->Value > Max)
    Diags.error(E->Loc, "integer literal does not fit in " + quote(T));
  return T;
}

Sema::PlaceKind Sema::classifyPlace(const Expr *E) const {
  E = ignoreParens(E);
  if (const auto *N = dyn_cast<NameExpr>(E)) {
    if (!N->Var)
      return PlaceKind::NotPlace;
    return N->Var->Mutable ? PlaceKind::Mutable : PlaceKind::Immutable;
  }
  if (const auto *D = dyn_cast<DerefExpr>(E)) {
    bool Mut = false;
    if (auto *R = dyn_cast_or_null<ReferenceType>(D->Sub->Ty))
      Mut = R->isMut();
    else if (auto *P = dyn_cast_or_null<PointerType>(D->Sub->Ty))
      Mut = P->isMut();
    return Mut ? PlaceKind::Mutable : PlaceKind::Immutable;
  }
  const Expr *Base = nullptr;
  if (const auto *F = dyn_cast<FieldExpr>(E))
    Base = F->Base;
  else if (const auto *I = dyn_cast<IndexExpr>(E))
    Base = I->Base;
  if (!Base || !Base->Ty)
    return PlaceKind::NotPlace;
  // Through references, the innermost-reached target is writable only if
  // every reference on the way is `&mut`.
  if (isa<ReferenceType>(Base->Ty)) {
    for (Type *T = Base->Ty; auto *R = dyn_cast<ReferenceType>(T);
         T = R->getPointee())
      if (!R->isMut())
        return PlaceKind::Immutable;
    return PlaceKind::Mutable;
  }
  return classifyPlace(Base);
}

/// Name of the variable at the root of a place, for diagnostics.
static const NameExpr *rootName(const Expr *E) {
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

/// If the immutable place \p E is reached through a `&` reference or a `*`
/// pointer, as opposed to being part of an immutable variable, returns "&"
/// or "*"; else null.
static const char *sharedIndirection(const Expr *E) {
  for (;;) {
    E = ignoreParens(E);
    const Expr *Base;
    if (const auto *D = dyn_cast<DerefExpr>(E))
      return D->Sub->Ty && D->Sub->Ty->isPointer() ? "*" : "&";
    else if (const auto *F = dyn_cast<FieldExpr>(E))
      Base = F->Base;
    else if (const auto *I = dyn_cast<IndexExpr>(E))
      Base = I->Base;
    else
      return nullptr;
    if (Base->Ty && isa<ReferenceType>(Base->Ty))
      return "&";
    E = Base;
  }
}

bool Sema::requireMutablePlace(const Expr *E, bool IsAssignment) {
  const char *Verb = IsAssignment ? "assign" : "take a mutable reference";
  switch (classifyPlace(E)) {
  case PlaceKind::Mutable:
    return true;
  case PlaceKind::NotPlace:
    Diags.error(E->Loc, Twine("cannot ") + Verb +
                            " to an expression that is not a place");
    return false;
  case PlaceKind::Immutable: {
    if (const char *Sigil = sharedIndirection(E)) {
      Diags.error(E->Loc, Twine("cannot ") + Verb + " through a '" + Sigil +
                              (Sigil[0] == '&' ? "' reference" : "' pointer") +
                              "; it needs '" + Sigil + "mut'");
      return false;
    }
    const NameExpr *Root = rootName(E);
    const char *Why = Root->Var->IsLoopVar ? "', a loop variable"
                      : Root->Var->IsParam ? "', a parameter"
                                           : "', which is not declared 'mut'";
    Diags.error(E->Loc, Twine("cannot ") + Verb + " to '" + Root->Name + Why);
    Diags.note(Root->Var->Loc, "declared here");
    return false;
  }
  }
  return false;
}

Type *Sema::checkBinaryOperands(SourceLoc Loc, BinaryOp Op, Type *LT,
                                Type *RT) {
  if (LT->isError() || RT->isError())
    return Ctx.getError();
  if (LT != RT) {
    Diags.error(Loc, Twine("operands of '") + getSpelling(Op) +
                         "' have different types " + quote(LT) + " and " +
                         quote(RT));
    return Ctx.getError();
  }
  bool Ok;
  switch (Op) {
  case BinaryOp::Add:
  case BinaryOp::Sub:
  case BinaryOp::Mul:
  case BinaryOp::Div:
    Ok = LT->isNumeric();
    break;
  case BinaryOp::Rem:
  case BinaryOp::Shl:
  case BinaryOp::Shr:
  case BinaryOp::BitAnd:
  case BinaryOp::BitOr:
  case BinaryOp::BitXor:
    Ok = LT->isInteger();
    break;
  case BinaryOp::Lt:
  case BinaryOp::Le:
  case BinaryOp::Gt:
  case BinaryOp::Ge:
    Ok = LT->isNumeric();
    break;
  case BinaryOp::Eq:
  case BinaryOp::Ne:
    Ok = LT->isNumeric() || LT->isBool() || LT->isPointer() || LT->isEnum();
    break;
  case BinaryOp::LogAnd:
  case BinaryOp::LogOr:
    Ok = LT->isBool();
    break;
  }
  if (!Ok) {
    Diags.error(Loc, Twine("operator '") + getSpelling(Op) +
                         "' does not apply to " + quote(LT));
    return Ctx.getError();
  }
  return isComparison(Op) ? Ctx.getBool() : LT;
}

Type *Sema::checkBinary(BinaryExpr *E, Type *Hint) {
  if (isLogical(E->Op)) {
    expectType(E->LHS, Ctx.getBool());
    expectType(E->RHS, Ctx.getBool());
    return Ctx.getBool();
  }
  if (isComparison(E->Op))
    Hint = nullptr;
  // An unsuffixed literal takes the type of the other operand.
  Type *LT, *RT;
  if (literalClass(E->LHS) != LitClass::None &&
      literalClass(E->RHS) == LitClass::None) {
    RT = check(E->RHS, Hint);
    LT = check(E->LHS, RT);
  } else {
    LT = check(E->LHS, Hint);
    RT = check(E->RHS, LT);
  }
  return checkBinaryOperands(E->Loc, E->Op, LT, RT);
}

Type *Sema::checkImpl(Expr *E, Type *Hint) {
  switch (E->getKind()) {
  case Expr::EK_IntLit:
    return checkIntLit(cast<IntLitExpr>(E), Hint, /*Negated=*/false);
  case Expr::EK_FloatLit: {
    auto *F = cast<FloatLitExpr>(E);
    if (!F->Suffix.empty()) {
      Type *T = Ctx.lookupBuiltin(F->Suffix);
      if (T && T->isFloat())
        return T;
      Diags.error(E->Loc,
                  "invalid floating-point literal suffix '" + F->Suffix + "'");
      return Ctx.getError();
    }
    return Hint && Hint->isFloat() ? Hint : Ctx.getF64();
  }
  case Expr::EK_BoolLit:
    return Ctx.getBool();
  case Expr::EK_StringLit:
    return Ctx.getPointer(Ctx.getU8(), /*Mut=*/false);
  case Expr::EK_Name: {
    auto *N = cast<NameExpr>(E);
    if (VarDecl *V = lookupVar(N->Name)) {
      N->Var = V;
      return V->Ty;
    }
    if (Functions.count(N->Name))
      Diags.error(E->Loc, "using function '" + N->Name +
                              "' as a value is not supported yet");
    else
      Diags.error(E->Loc, "use of undeclared identifier '" + N->Name + "'");
    return Ctx.getError();
  }
  case Expr::EK_Path: {
    auto *P = cast<PathExpr>(E);
    auto It = Enums.find(P->Qualifier);
    if (It == Enums.end()) {
      if (Structs.count(P->Qualifier) || Ctx.lookupBuiltin(P->Qualifier))
        Diags.error(P->NameLoc,
                    "'" + P->Qualifier + "::" + P->Name + "' is not a value");
      else
        Diags.error(E->Loc, "unknown type '" + P->Qualifier + "'");
      return Ctx.getError();
    }
    int Index = It->second->findVariant(P->Name);
    if (Index < 0) {
      Diags.error(P->NameLoc, "no variant '" + P->Name + "' in enum '" +
                                  P->Qualifier + "'");
      return Ctx.getError();
    }
    P->Enum = It->second;
    P->Variant = Index;
    return It->second->Ty;
  }
  case Expr::EK_Paren:
    return check(cast<ParenExpr>(E)->Sub, Hint);
  case Expr::EK_Unary: {
    auto *U = cast<UnaryExpr>(E);
    Type *T;
    if (U->Op == UnaryOp::Neg && isa<IntLitExpr>(U->Sub))
      T = U->Sub->Ty = checkIntLit(cast<IntLitExpr>(U->Sub), Hint, true);
    else
      T = check(U->Sub, U->Op == UnaryOp::Not ? Ctx.getBool() : Hint);
    if (T->isError())
      return T;
    bool Ok = U->Op == UnaryOp::Neg   ? (T->isSignedInteger() || T->isFloat())
              : U->Op == UnaryOp::Not ? T->isBool()
                                      : T->isInteger();
    if (!Ok) {
      Diags.error(E->Loc, Twine("operator '") + getSpelling(U->Op) +
                              "' does not apply to " + quote(T));
      return Ctx.getError();
    }
    return T;
  }
  case Expr::EK_Binary:
    return checkBinary(cast<BinaryExpr>(E), Hint);
  case Expr::EK_Assign: {
    auto *A = cast<AssignExpr>(E);
    Type *LT = check(A->LHS, nullptr);
    if (!LT->isError())
      requireMutablePlace(A->LHS, /*IsAssignment=*/true);
    if (!A->HasOp) {
      expectType(A->RHS, LT);
    } else {
      Type *RT = check(A->RHS, LT);
      checkBinaryOperands(A->Loc, A->Op, LT, RT);
    }
    return Ctx.getVoid();
  }
  case Expr::EK_Ternary: {
    auto *T = cast<TernaryExpr>(E);
    expectType(T->Cond, Ctx.getBool());
    if (literalClass(T->Then) != LitClass::None &&
        literalClass(T->Else) == LitClass::None) {
      Type *ElseTy = check(T->Else, Hint);
      expectType(T->Then, ElseTy);
      return ElseTy;
    }
    Type *ThenTy = check(T->Then, Hint);
    if (ThenTy->isVoid()) {
      Diags.error(T->Then->Loc, "operand of '?:' has no value");
      return Ctx.getError();
    }
    expectType(T->Else, ThenTy);
    return ThenTy;
  }
  case Expr::EK_Call:
    return checkCall(cast<CallExpr>(E));
  case Expr::EK_Index: {
    auto *I = cast<IndexExpr>(E);
    Type *BaseTy = check(I->Base, nullptr);
    for (Expr *Idx : I->Indices)
      expectType(Idx, Ctx.getISize());
    if (BaseTy->isError())
      return BaseTy;
    auto *A = dyn_cast<ArrayType>(stripReferences(BaseTy));
    if (!A) {
      Diags.error(E->Loc, "type " + quote(BaseTy) + " cannot be indexed");
      return Ctx.getError();
    }
    if (I->Indices.size() != 1) {
      Diags.error(E->Loc, "a stack array takes exactly one index");
      return Ctx.getError();
    }
    if (auto C = evalConstInt(I->Indices[0]))
      if (*C < 0 || static_cast<uint64_t>(*C) >= A->getSize())
        Diags.error(I->Indices[0]->Loc,
                    "index " + Twine(*C) + " is out of bounds for " + quote(A));
    return A->getElement();
  }
  case Expr::EK_Field: {
    auto *F = cast<FieldExpr>(E);
    Type *BaseTy = check(F->Base, nullptr);
    if (BaseTy->isError())
      return BaseTy;
    auto *S = dyn_cast<StructType>(stripReferences(BaseTy));
    if (!S) {
      Diags.error(E->Loc, "type " + quote(BaseTy) + " has no fields");
      return Ctx.getError();
    }
    F->Field = S->getDecl()->findField(F->Name);
    if (!F->Field) {
      Diags.error(E->Loc, "no field '" + F->Name + "' in struct '" +
                              S->getDecl()->Name + "'");
      return Ctx.getError();
    }
    return F->Field->Ty;
  }
  case Expr::EK_Cast: {
    return checkCast(cast<CastExpr>(E));
  }
  case Expr::EK_AddrOf: {
    auto *A = cast<AddrOfExpr>(E);
    auto *HintRef = dyn_cast_or_null<ReferenceType>(Hint);
    Type *T = check(A->Sub, HintRef ? HintRef->getPointee() : nullptr);
    if (T->isError())
      return T;
    if (A->Mut)
      requireMutablePlace(A->Sub, /*IsAssignment=*/false);
    else if (classifyPlace(A->Sub) == PlaceKind::NotPlace)
      Diags.error(E->Loc, "cannot take the address of a temporary value");
    return Ctx.getReference(T, A->Mut);
  }
  case Expr::EK_Deref: {
    auto *D = cast<DerefExpr>(E);
    Type *T = check(D->Sub, nullptr);
    if (T->isError())
      return T;
    if (auto *R = dyn_cast<ReferenceType>(T))
      return R->getPointee();
    if (auto *P = dyn_cast<PointerType>(T)) {
      requireUnsafe(E->Loc, "dereferencing a raw pointer");
      if (P->getPointee()->isVoid()) {
        Diags.error(E->Loc, "cannot dereference a " + quote(T));
        return Ctx.getError();
      }
      return P->getPointee();
    }
    Diags.error(E->Loc, "cannot dereference a value of type " + quote(T));
    return Ctx.getError();
  }
  case Expr::EK_ArrayLit: {
    auto *A = cast<ArrayLitExpr>(E);
    auto *HintArr = dyn_cast_or_null<ArrayType>(Hint);
    Type *Elem = HintArr ? HintArr->getElement() : nullptr;
    if (A->Elements.empty()) {
      if (Elem)
        return Ctx.getArray(Elem, 0);
      Diags.error(E->Loc, "cannot infer the element type of an empty array");
      return Ctx.getError();
    }
    Type *First = check(A->Elements[0], Elem);
    for (size_t I = 1; I != A->Elements.size(); ++I)
      expectType(A->Elements[I], First);
    if (First->isError())
      return First;
    if (First->isVoid()) {
      Diags.error(A->Elements[0]->Loc, "array element has no value");
      return Ctx.getError();
    }
    return Ctx.getArray(First, A->Elements.size());
  }
  case Expr::EK_ArrayRepeat: {
    auto *A = cast<ArrayRepeatExpr>(E);
    auto *HintArr = dyn_cast_or_null<ArrayType>(Hint);
    Type *Elem = check(A->Value, HintArr ? HintArr->getElement() : nullptr);
    check(A->Count, Ctx.getISize());
    auto N = evalConstInt(A->Count);
    if (!N || *N < 0) {
      Diags.error(A->Count->Loc,
                  "array size must be a non-negative integer constant");
      return Ctx.getError();
    }
    if (Elem->isError())
      return Elem;
    if (Elem->isVoid()) {
      Diags.error(A->Value->Loc, "array element has no value");
      return Ctx.getError();
    }
    return Ctx.getArray(Elem, *N);
  }
  case Expr::EK_StructLit: {
    auto *L = cast<StructLitExpr>(E);
    auto It = Structs.find(L->Name);
    if (It == Structs.end()) {
      Diags.error(E->Loc, "unknown struct '" + L->Name + "'");
      for (auto &F : L->Fields)
        check(F.Value, nullptr);
      return Ctx.getError();
    }
    L->Struct = It->second;
    std::set<llvm::StringRef> Seen;
    for (auto &F : L->Fields) {
      FieldDecl *FD = L->Struct->findField(F.Name);
      if (!FD) {
        Diags.error(F.Loc,
                    "no field '" + F.Name + "' in struct '" + L->Name + "'");
        check(F.Value, nullptr);
      } else if (!Seen.insert(F.Name).second) {
        Diags.error(F.Loc, "field '" + F.Name + "' is initialized twice");
        check(F.Value, nullptr);
      } else {
        expectType(F.Value, FD->Ty);
      }
    }
    for (FieldDecl *FD : L->Struct->Fields)
      if (!Seen.count(FD->Name))
        Diags.error(E->Loc, "missing field '" + FD->Name +
                                "' in initializer of '" + L->Name + "'");
    return L->Struct->Ty;
  }
  }
  return Ctx.getError();
}

bool Sema::requireUnsafe(SourceLoc Loc, const Twine &What) {
  if (UnsafeDepth != 0)
    return true;
  Diags.error(Loc, What + " requires an 'unsafe' block");
  return false;
}

Type *Sema::checkCast(CastExpr *E) {
  Type *To = resolveType(E->To);
  Type *From = check(E->Sub, nullptr);
  if (To->isError() || From->isError())
    return To;
  if (From == To)
    return To;
  // An enum converts to its variant number; the reverse could make a value
  // that names no variant, and is not offered.
  if ((From->isNumeric() && To->isNumeric()) ||
      ((From->isBool() || From->isEnum()) && To->isInteger()))
    return To;

  // Conversions to and from raw pointers (plan §3.17).
  Type *USize = Ctx.getBuiltin(BuiltinType::USize);
  if (auto *TP = dyn_cast<PointerType>(To)) {
    // A reference decays to a pointer to its target, or to the first element
    // of the array it refers to. Nothing can go wrong until the pointer is
    // used, so this needs no `unsafe`.
    if (auto *FR = dyn_cast<ReferenceType>(From)) {
      Type *Target = FR->getPointee();
      auto *Arr = dyn_cast<ArrayType>(Target);
      bool SameTarget = Target == TP->getPointee() ||
                        (Arr && Arr->getElement() == TP->getPointee());
      if (SameTarget && (FR->isMut() || !TP->isMut()))
        return To;
    } else if (From->isPointer() || From == USize) {
      requireUnsafe(E->Loc, "converting " + quote(From) + " to " + quote(To));
      return To;
    }
  } else if (From->isPointer() && To == USize) {
    requireUnsafe(E->Loc, "converting " + quote(From) + " to " + quote(To));
    return To;
  }
  Diags.error(E->Loc, "cannot cast " + quote(From) + " to " + quote(To));
  return Ctx.getError();
}

//===----------------------------------------------------------------------===//
// Calls and overload resolution
//===----------------------------------------------------------------------===//

/// Checks the arguments of a call to \p F, the only candidate, and reports
/// mismatches.
bool Sema::checkArgs(CallExpr *E, FunctionDecl *F) {
  size_t NumParams = F->Params.size();
  if (E->Args.size() < NumParams ||
      (E->Args.size() > NumParams && !F->IsVariadic)) {
    Diags.error(E->Loc, "function '" + F->Name + "' expects " +
                            Twine(NumParams) +
                            (F->IsVariadic ? " or more" : "") +
                            (NumParams == 1 ? " argument, " : " arguments, ") +
                            Twine(E->Args.size()) + " given");
    Diags.note(F->Loc, "declared here");
    for (Expr *A : E->Args)
      check(A, nullptr);
    return false;
  }
  bool Ok = true;
  for (size_t I = 0; I != E->Args.size(); ++I) {
    if (I < NumParams) {
      Ok &= expectType(E->Args[I], F->Params[I]->Ty);
      continue;
    }
    // Variadic part: C default promotions are not applied implicitly.
    Type *T = check(E->Args[I], nullptr);
    auto *B = dyn_cast<BuiltinType>(T);
    bool Passable =
        T->isError() || T->isPointer() || T->isReference() ||
        (B && B->getBitWidth() >= 32 && B != Ctx.getBuiltin(BuiltinType::F32));
    if (!Passable) {
      Diags.error(E->Args[I]->Loc, "cannot pass " + quote(T) +
                                       " to a variadic function; cast it "
                                       "to a 32-bit or 64-bit type");
      Ok = false;
    }
  }
  return Ok;
}

Type *Sema::checkCall(CallExpr *E) {
  auto *Name = dyn_cast<NameExpr>(ignoreParens(E->Callee));
  auto CheckArgsOnly = [&] {
    for (Expr *A : E->Args)
      check(A, nullptr);
    return Ctx.getError();
  };
  if (!Name) {
    Diags.error(E->Loc, "calling the result of an expression is not "
                        "supported yet");
    check(E->Callee, nullptr);
    return CheckArgsOnly();
  }
  if (lookupVar(Name->Name)) {
    Diags.error(E->Loc, "'" + Name->Name + "' is a variable, not a function");
    return CheckArgsOnly();
  }
  auto It = Functions.find(Name->Name);
  if (It == Functions.end() &&
      (Name->Name == "panic" || Name->Name == "assert")) {
    // Compiler builtins (plan §3.12), unless the program defines the name.
    bool IsPanic = Name->Name == "panic";
    E->Builtin = IsPanic ? BuiltinFn::Panic : BuiltinFn::Assert;
    if (E->Args.size() != 1) {
      Diags.error(E->Loc, "'" + Name->Name + "' expects 1 argument, " +
                              Twine(E->Args.size()) + " given");
      CheckArgsOnly();
    } else {
      expectType(E->Args[0],
                 IsPanic ? Ctx.getPointer(Ctx.getU8(), false) : Ctx.getBool());
    }
    return Ctx.getVoid();
  }
  if (It == Functions.end()) {
    Diags.error(Name->Loc, "use of undeclared function '" + Name->Name + "'");
    return CheckArgsOnly();
  }
  std::vector<FunctionDecl *> &Candidates = It->second;
  if (Candidates.size() == 1) {
    E->Target = Candidates[0];
    checkArgs(E, E->Target);
    if (E->Target->IsExternC && !E->Target->Body)
      requireUnsafe(E->Loc, "calling the extern function '" + Name->Name + "'");
    return E->Target->Ty->getResult();
  }

  // Overloads: with no implicit numeric conversion, a candidate is viable
  // when each argument has exactly the parameter type (or coerces by
  // dropping `mut`). Only unsuffixed literals are flexible; a candidate that
  // takes them at their default type is preferred.
  std::vector<LitClass> Classes;
  for (Expr *A : E->Args) {
    Classes.push_back(literalClass(A));
    if (Classes.back() == LitClass::None)
      check(A, nullptr);
  }
  FunctionDecl *Best = nullptr;
  unsigned BestCost = ~0u;
  bool Ambiguous = false;
  for (FunctionDecl *F : Candidates) {
    if (F->Params.size() != E->Args.size())
      continue;
    unsigned Cost = 0;
    bool Viable = true;
    for (size_t I = 0; I != E->Args.size() && Viable; ++I) {
      Type *P = F->Params[I]->Ty;
      if (Classes[I] == LitClass::Int) {
        Viable = P->isInteger();
        Cost += P != Ctx.getISize();
      } else if (Classes[I] == LitClass::Float) {
        Viable = P->isFloat();
        Cost += P != Ctx.getF64();
      } else {
        Viable = isCoercible(E->Args[I]->Ty, P);
        Cost += E->Args[I]->Ty != P;
      }
    }
    if (!Viable)
      continue;
    if (Cost < BestCost) {
      Best = F;
      BestCost = Cost;
      Ambiguous = false;
    } else if (Cost == BestCost) {
      Ambiguous = true;
    }
  }
  if (!Best || Ambiguous) {
    for (size_t I = 0; I != E->Args.size(); ++I)
      if (Classes[I] != LitClass::None)
        check(E->Args[I], nullptr);
    std::string Types;
    for (size_t I = 0; I != E->Args.size(); ++I)
      Types += (I ? ", " : "") + E->Args[I]->Ty->str();
    Diags.error(E->Loc,
                Twine(Best ? "ambiguous call to '" : "no overload of '") +
                    Name->Name + (Best ? "' with" : "' accepts") +
                    " arguments (" + Types + ")");
    for (FunctionDecl *F : Candidates)
      Diags.note(F->Loc, "candidate: " + F->Ty->str());
    return Ctx.getError();
  }
  E->Target = Best;
  for (size_t I = 0; I != E->Args.size(); ++I)
    if (Classes[I] != LitClass::None)
      check(E->Args[I], Best->Params[I]->Ty);
  return Best->Ty->getResult();
}
