//===- SemaGenerics.cpp - Generics ----------------------------------------===//
//
// Generics (plan §3.9): their parameters, generic arguments and values,
// struct literals and enum variants.
//
//===----------------------------------------------------------------------===//

#include "SemaInternal.h"
#include "llvm/Support/SaveAndRestore.h"
#include <cmath>
#include <set>

using namespace sverd;
using llvm::cast;
using llvm::cast_or_null;
using llvm::dyn_cast;
using llvm::dyn_cast_or_null;
using llvm::isa;
using llvm::Twine;

/// Gives each parameter of a generic its type.
void Sema::declareGenerics(std::vector<GenericParam> &Params,
                           bool &Unsupported) {
  std::set<llvm::StringRef> Seen;
  unsigned Index = 0;
  for (GenericParam &P : Params) {
    if (!Seen.insert(P.Name).second)
      Diags.error(P.Loc, "duplicate generic parameter '" + P.Name + "'");
    else if (Ctx.lookupBuiltin(P.Name))
      Diags.error(P.Loc, "'" + P.Name + "' is a builtin type");
    // A value parameter is of an integer type or a `bool`.
    Type *ValueTy = nullptr;
    if (P.ValueTy) {
      ValueTy = P.ValueTy->K == TypeRepr::Named
                    ? Ctx.lookupBuiltin(P.ValueTy->Name)
                    : nullptr;
      if (!ValueTy || !(ValueTy->isInteger() || ValueTy->isBool())) {
        Diags.error(P.ValueTy->Loc, "a value parameter is of an integer type "
                                    "or a 'bool'");
        Unsupported = true;
        ValueTy = nullptr;
      }
    }
    P.Ty = Ctx.make<TypeParamType>(P.Name, Index++, P.isValue());
    P.Ty->Loc = P.Loc;
    if (ValueTy && ValueTy != Ctx.getISize())
      P.Ty->setValueTy(ValueTy);
  }
}

void Sema::enterGenerics(const std::vector<GenericParam> &Params) {
  TypeScope.clear();
  // A declaration refused before its parameters were made has none.
  for (const GenericParam &P : Params)
    if (P.Ty)
      TypeScope[P.Name] = P.Ty;
}

/// Reports a type an instantiation made and the language has not, such as
/// a view of references.
bool Sema::checkTypeValid(SourceLoc Loc, Type *T) {
  if (!MoveOnlyKnown) {
    PendingTypes.push_back({Loc, T});
    return true;
  }
  std::string Why = Ctx.findInvalidType(T);
  if (Why.empty())
    return true;
  Diags.error(Loc, Why);
  return false;
}

/// `Pair<i32, f64>`: an instance of a generic struct.
Type *Sema::resolveInstance(const TypeRepr *T, EnumDecl *QualEnum,
                            StructDecl *QualStruct) {
  // Named through its module, `geom::Pair<i32>`: the generic is known.
  std::string Shown = QualEnum || QualStruct
                          ? (T->Name + "::" + T->Member).str()
                          : T->Name.str();
  std::vector<Type *> Args;
  bool Ok = true;
  for (const TypeRepr *A : T->Args) {
    Args.push_back(resolveGenericArg(A));
    Ok &= !Args.back()->isError();
  }
  auto EIt = Enums.find(T->Name);
  if (QualEnum || (!QualStruct && EIt != Enums.end() &&
                   !TypeScope.count(T->Name) && EIt->second->isGeneric())) {
    EnumDecl *G = QualEnum ? QualEnum : EIt->second;
    if (G->Unsupported)
      return Ctx.getError();
    if (Args.size() != G->Generics.size()) {
      Diags.error(T->Loc, "'" + Shown + "' takes " + Twine(G->Generics.size()) +
                              " type argument" +
                              (G->Generics.size() == 1 ? "" : "s") + ", " +
                              Twine(T->Args.size()) + " given");
      Diags.note(G->Loc, "declared here");
      return Ctx.getError();
    }
    if (!Ok)
      return Ctx.getError();
    for (size_t I = 0; I != Args.size(); ++I)
      if (!checkArgKind(T->Args[I]->Loc, G->Generics[I], Args[I], true))
        return Ctx.getError();
    EnumDecl *D = Ctx.getEnumInstance(G, std::move(Args));
    if (!checkInstanceWhere(T->Loc, G, D->TypeArgs))
      return Ctx.getError();
    return checkTypeValid(T->Loc, D->Ty) ? D->Ty : Ctx.getError();
  }
  auto It = Structs.find(nameAt(T->Name, T->Loc));
  if (!QualStruct && (It == Structs.end() || TypeScope.count(T->Name) ||
                      !It->second->isGeneric())) {
    if (TypeScope.count(T->Name) || lookupNamedType(T->Name))
      Diags.error(T->Loc, "'" + T->Name + "' is not a generic " +
                              (Enums.count(T->Name) && !TypeScope.count(T->Name)
                                   ? "enum"
                                   : "struct") +
                              ": it takes no type arguments");
    else
      Diags.error(T->Loc, "unknown type '" + T->Name + "'");
    return Ctx.getError();
  }
  StructDecl *G = QualStruct ? QualStruct : It->second;
  if (G->Unsupported)
    return Ctx.getError();
  if (Args.size() != G->Generics.size()) {
    Diags.error(T->Loc, "'" + Shown + "' takes " + Twine(G->Generics.size()) +
                            " type argument" +
                            (G->Generics.size() == 1 ? "" : "s") + ", " +
                            Twine(T->Args.size()) + " given");
    Diags.note(G->Loc, "declared here");
    return Ctx.getError();
  }
  if (!Ok)
    return Ctx.getError();
  for (size_t I = 0; I != Args.size(); ++I)
    if (!checkArgKind(T->Args[I]->Loc, G->Generics[I], Args[I], true))
      return Ctx.getError();
  StructDecl *D = Ctx.getStructInstance(G, std::move(Args));
  if (!checkInstanceWhere(T->Loc, G, D->TypeArgs))
    return Ctx.getError();
  return checkTypeValid(T->Loc, D->Ty) ? D->Ty : Ctx.getError();
}

/// An argument of a generic: a type, or a value. A lone name is one or
/// the other.
Type *Sema::resolveGenericArg(const TypeRepr *A) {
  Type *V = nullptr;
  // A value that is not an `isize`: of another integer type or a `bool`,
  // for a value parameter of that type.
  auto Value = [&](Expr *E) -> Type * {
    Type *T = mentionsValueParam(E) ? nullptr : valueArgType(E);
    if (!T || T == Ctx.getISize() || !(T->isInteger() || T->isBool()))
      return sizeValue(E);
    auto C = evalConst(E, T);
    return C ? Ctx.getConstInt(C->Int, T) : nullptr;
  };
  if (A->K == TypeRepr::Value) {
    V = Value(A->Size);
  } else if (A->K == TypeRepr::Named) {
    if (auto It = TypeScope.find(A->Name); It != TypeScope.end()) {
      if (Ctx.isQueried(A->Loc))
        noteTypeName(A->Name, A->Loc);
      return refined(It->second);
    }
    if (lookupNamedType(A->Name) || !Consts.count(A->Name))
      return resolveType(A);
    V = Value(Ctx.make<NameExpr>(A->Loc, A->Name));
  } else {
    return resolveType(A);
  }
  if (!V)
    return Ctx.getError();
  if (std::string Why = Ctx.findInvalidType(V); !Why.empty()) {
    Diags.error(A->Loc, Why);
    return Ctx.getError();
  }
  return V;
}

/// Whether \p Arg is of the kind the parameter \p P takes, a type or a
/// value.
bool Sema::checkArgKind(SourceLoc Loc, const GenericParam &P, Type *&Arg,
                        bool Diagnose) {
  if (Arg->isValue() && P.isValue() && P.Ty) {
    // The value is of the type of the parameter; an `isize` that is known
    // becomes a value of another integer type when it fits.
    Type *Want = P.Ty->getValueTy() ? P.Ty->getValueTy() : Ctx.getISize();
    Type *Has = Ctx.getISize();
    if (auto *C = dyn_cast<ConstIntType>(Arg)) {
      if (C->getValueTy())
        Has = C->getValueTy();
      if (Has != Want && !C->getValueTy() && Want->isInteger()) {
        unsigned Bits = cast<BuiltinType>(Want)->getBitWidth();
        int64_t V = C->getValue();
        bool Fits = Want->isSignedInteger()
                        ? llvm::isIntN(Bits, V)
                        : V >= 0 && (Bits >= 63 || llvm::isUIntN(Bits, V));
        if (!Fits) {
          if (Diagnose)
            Diags.error(Loc, "'" + P.Name + "' is a value of type " +
                                 quote(Want) + ": " + std::to_string(V) +
                                 " does not fit");
          return false;
        }
        Arg = Ctx.getConstInt(V, Want);
        return true;
      }
    } else if (auto *TP = dyn_cast<TypeParamType>(Arg)) {
      if (TP->getValueTy())
        Has = TP->getValueTy();
    }
    if (Has == Want)
      return true;
    if (Diagnose)
      Diags.error(Loc, "'" + P.Name + "' is a value of type " + quote(Want) +
                           ": '" + Arg->str() + "' is of type " + quote(Has));
    return false;
  }
  if (Arg->isValue() == P.isValue())
    return true;
  if (Diagnose)
    Diags.error(Loc, P.isValue() ? "'" + P.Name + "' is a value parameter: " +
                                       quote(Arg) + " is a type"
                                 : "'" + P.Name + "' is a type parameter: " +
                                       quote(Arg) + " is a value");
  return false;
}

/// The type of the value \p E given for a value parameter, told from how
/// it is written: null when nothing says it is not an `isize`.
Type *Sema::valueArgType(const Expr *E) {
  switch (E->getKind()) {
  case Expr::EK_BoolLit:
    return Ctx.getBool();
  case Expr::EK_IntLit: {
    llvm::StringRef Suffix = cast<IntLitExpr>(E)->Suffix;
    return Suffix.empty() ? nullptr : Ctx.lookupBuiltin(Suffix);
  }
  case Expr::EK_Name: {
    auto It = Consts.find(cast<NameExpr>(E)->Name);
    if (It == Consts.end() || lookupVar(cast<NameExpr>(E)->Name) ||
        !constValue(It->second, E->Loc))
      return nullptr;
    return It->second->Ty;
  }
  case Expr::EK_Paren:
    return valueArgType(cast<ParenExpr>(E)->Sub);
  case Expr::EK_Unary:
    return cast<UnaryExpr>(E)->Op == UnaryOp::Not &&
                   !valueArgType(cast<UnaryExpr>(E)->Sub)
               ? nullptr
               : valueArgType(cast<UnaryExpr>(E)->Sub);
  case Expr::EK_Binary: {
    const auto *B = cast<BinaryExpr>(E);
    switch (B->Op) {
    case BinaryOp::Lt:
    case BinaryOp::Le:
    case BinaryOp::Gt:
    case BinaryOp::Ge:
    case BinaryOp::Eq:
    case BinaryOp::Ne:
    case BinaryOp::LogAnd:
    case BinaryOp::LogOr:
      return Ctx.getBool();
    default:
      break;
    }
    Type *L = valueArgType(B->LHS);
    return L ? L : valueArgType(B->RHS);
  }
  case Expr::EK_Ternary:
    return valueArgType(cast<TernaryExpr>(E)->Then);
  case Expr::EK_Call: {
    // The result of the one function of that name.
    const auto *N = dyn_cast<NameExpr>(ignoreParens(cast<CallExpr>(E)->Callee));
    if (!N)
      return nullptr;
    auto It = Functions.find(N->Name);
    if (It == Functions.end() || It->second.size() != 1 ||
        It->second[0]->isGeneric() || !It->second[0]->Ty)
      return nullptr;
    return It->second[0]->Ty->getResult();
  }
  default:
    return nullptr;
  }
}

/// Whether the constant expression \p E mentions a value parameter of the
/// generic around: it then has a value in each instance only.
bool Sema::mentionsValueParam(const Expr *E) const {
  switch (E->getKind()) {
  case Expr::EK_Name: {
    llvm::StringRef Name = cast<NameExpr>(E)->Name;
    auto It = TypeScope.find(Name);
    return It != TypeScope.end() && It->second->isValueParam() &&
           !lookupVar(Name);
  }
  case Expr::EK_Paren:
    return mentionsValueParam(cast<ParenExpr>(E)->Sub);
  case Expr::EK_Unary:
    return mentionsValueParam(cast<UnaryExpr>(E)->Sub);
  case Expr::EK_Binary:
    return mentionsValueParam(cast<BinaryExpr>(E)->LHS) ||
           mentionsValueParam(cast<BinaryExpr>(E)->RHS);
  case Expr::EK_Cast:
    return mentionsValueParam(cast<CastExpr>(E)->Sub);
  case Expr::EK_Ternary:
    return mentionsValueParam(cast<TernaryExpr>(E)->Cond) ||
           mentionsValueParam(cast<TernaryExpr>(E)->Then) ||
           mentionsValueParam(cast<TernaryExpr>(E)->Else);
  case Expr::EK_Call: {
    for (const Expr *A : cast<CallExpr>(E)->Args)
      if (mentionsValueParam(A))
        return true;
    return false;
  }
  default:
    return false;
  }
}

/// The checked `isize` expression \p E as a value on the parameters; null
/// when it is more than literals, constants, parameters and arithmetic.
Type *Sema::symbolicValue(const Expr *E) {
  E = ignoreParens(E);
  if (const auto *I = dyn_cast<IntLitExpr>(E))
    return Ctx.getConstInt(static_cast<int64_t>(I->Value));
  if (const auto *N = dyn_cast<NameExpr>(E)) {
    if (N->ValueParam)
      return N->ValueParam;
    if (N->Const && N->Const->State == ConstDecl::Evaluated)
      return Ctx.getConstInt(static_cast<int64_t>(N->Const->Value.Int));
    return nullptr;
  }
  if (const auto *U = dyn_cast<UnaryExpr>(E)) {
    Type *Sub =
        U->Op == UnaryOp::Neg && !U->OpTarget ? symbolicValue(U->Sub) : nullptr;
    return Sub ? Ctx.getConstExpr(ConstExprType::Neg, Sub, nullptr) : nullptr;
  }
  if (const auto *B = dyn_cast<BinaryExpr>(E)) {
    ConstExprType::Op Op;
    switch (B->Op) {
    case BinaryOp::Add:
      Op = ConstExprType::Add;
      break;
    case BinaryOp::Sub:
      Op = ConstExprType::Sub;
      break;
    case BinaryOp::Mul:
      Op = ConstExprType::Mul;
      break;
    case BinaryOp::Div:
      Op = ConstExprType::Div;
      break;
    case BinaryOp::Rem:
      Op = ConstExprType::Rem;
      break;
    default:
      return nullptr;
    }
    Type *L = symbolicValue(B->LHS);
    Type *R = L ? symbolicValue(B->RHS) : nullptr;
    return R ? Ctx.getConstExpr(Op, L, R) : nullptr;
  }
  return nullptr;
}

/// The value of \p E, a constant expression of type `isize`: a number, or
/// in a generic an expression on its value parameters. Null if it has
/// none, an error being reported.
Type *Sema::sizeValue(Expr *E) {
  if (!Refined.empty()) {
    TypeMap Saved = std::move(Refined);
    Refined.clear();
    Type *V = sizeValue(E);
    Refined = std::move(Saved);
    return refined(V);
  }
  if (!mentionsValueParam(E)) {
    auto N = evalConstISize(E);
    return N ? Ctx.getConstInt(*N) : nullptr;
  }
  unsigned ErrorsBefore = Diags.getNumErrors();
  bool SavedErrorType = SawErrorType;
  SawErrorType = false;
  // A call is not looked at: it could not be computed, and in a signature
  // the functions are not all declared yet.
  bool Simple = isSimpleConstExpr(E);
  if (Simple) {
    ++ConstExprDepth;
    bool Ok = expectType(E, Ctx.getISize());
    --ConstExprDepth;
    Ok &= !SawErrorType && Diags.getNumErrors() == ErrorsBefore;
    SawErrorType = true;
    if (!Ok)
      return nullptr;
  }
  SawErrorType = true;
  Type *V = Simple ? symbolicValue(E) : nullptr;
  if (!V) {
    Diags.error(E->Loc, "in a value that depends on a generic parameter, "
                        "more than literals, constants, parameters and "
                        "'+ - * / %' is not supported yet");
    return nullptr;
  }
  if (std::string Why = Ctx.findInvalidType(V); !Why.empty()) {
    Diags.error(E->Loc, Why);
    return nullptr;
  }
  SawErrorType = SavedErrorType;
  return V;
}

/// `S { a: x, b: y }`. For a generic struct, the type arguments are those
/// written, `S::<i32> { ... }`, else those of the expected type, else
/// deduced from the fields.
Type *Sema::checkStructLit(StructLitExpr *L, Type *Hint) {
  auto CheckFieldsOnly = [&] {
    for (auto &F : L->Fields)
      if (!F.Value->Ty || literalClass(F.Value) != LitClass::None)
        check(F.Value, nullptr);
    return Ctx.getError();
  };
  StructDecl *S = nullptr;
  if (Ctx.isCompletion(L->Name) || Ctx.isCompletion(L->Qualifier)) {
    if (const ModuleInfo *M = importedModule(L->Qualifier))
      completeExport(M, /*Values=*/true);
    else
      completeName(Hint, /*IsStmt=*/false);
    return CheckFieldsOnly();
  }
  if (!L->Qualifier.empty()) {
    const ModuleInfo *M = importedModule(L->Qualifier);
    if (!M) {
      Diags.error(L->Loc, "'" + L->Qualifier +
                              "' is not a module imported "
                              "here");
      return CheckFieldsOnly();
    }
    auto Found = ModuleNames[M].Structs.find(L->Name);
    if (Found == ModuleNames[M].Structs.end() ||
        !exportedBy(M, Found->second)) {
      Diags.error(L->Loc, "the module '" + M->Name + "' exports no struct '" +
                              L->Name + "'");
      return CheckFieldsOnly();
    }
    S = Found->second;
  } else {
    auto It = Structs.find(nameAt(L->Name, L->Loc));
    if (It == Structs.end() || TypeScope.count(L->Name)) {
      Diags.error(L->Loc, "unknown struct '" + L->Name + "'");
      return CheckFieldsOnly();
    }
    S = It->second;
  }
  if (!Ctx.CompletionName.empty())
    completeField(S, L);
  if (!S->isGeneric() && !L->TypeArgs.empty()) {
    Diags.error(L->Loc, "'" + L->Name +
                            "' is not a generic struct: it takes no type "
                            "arguments");
    return CheckFieldsOnly();
  }
  if (S->isGeneric()) {
    if (S->Unsupported)
      return CheckFieldsOnly();
    auto *HintStruct = dyn_cast_or_null<StructType>(Hint);
    StructDecl *Inst = nullptr;
    bool FromHint = false;
    if (!L->TypeArgs.empty()) {
      std::vector<Type *> Args;
      bool Ok = true;
      for (const TypeRepr *R : L->TypeArgs) {
        Args.push_back(resolveGenericArg(R));
        Ok &= !Args.back()->isError();
      }
      if (Args.size() != S->Generics.size()) {
        Diags.error(L->Loc, "'" + L->Name + "' takes " +
                                Twine(S->Generics.size()) + " type argument" +
                                (S->Generics.size() == 1 ? "" : "s") + ", " +
                                Twine(Args.size()) + " given");
        Ok = false;
      }
      for (size_t I = 0; Ok && I != Args.size(); ++I)
        Ok = checkArgKind(L->TypeArgs[I]->Loc, S->Generics[I], Args[I], true);
      if (!Ok)
        return CheckFieldsOnly();
      Inst = Ctx.getStructInstance(S, std::move(Args));
    } else if (HintStruct && HintStruct->getDecl()->origin() == S) {
      // Validated where the type was written.
      Inst = HintStruct->getDecl();
      FromHint = true;
    } else {
      Deduction D;
      for (const GenericParam &P : S->Generics)
        D.Params.push_back(P.Ty);
      D.Bound.assign(D.Params.size(), nullptr);
      bool AnyError = false;
      for (auto &F : L->Fields) {
        FieldDecl *FD = S->findField(F.Name);
        if (!FD || FD->Ty->isError() || literalClass(F.Value) != LitClass::None)
          continue;
        Type *T = check(F.Value, FD->Ty->isDependent() ? nullptr : FD->Ty);
        AnyError |= T->isError();
        if (!T->isError())
          unify(FD->Ty, T, D);
      }
      if (AnyError)
        return CheckFieldsOnly();
      for (auto &F : L->Fields) {
        FieldDecl *FD = S->findField(F.Name);
        auto *TP = dyn_cast_or_null<TypeParamType>(FD ? FD->Ty : nullptr);
        LitClass C = literalClass(F.Value);
        if (TP && C != LitClass::None && !D.Bound[TP->getIndex()])
          D.Bound[TP->getIndex()] = literalDefault(C);
      }
      for (size_t I = 0; I != D.Params.size(); ++I)
        if (!D.Bound[I]) {
          Diags.error(L->Loc,
                      Twine("cannot deduce the ") +
                          (D.Params[I]->isValueParam() ? "value" : "type") +
                          " parameter '" + D.Params[I]->getName() +
                          "' of struct '" + L->Name + "'; write it, as in '" +
                          L->Name + "::<...> { ... }'");
          return CheckFieldsOnly();
        }
      Inst = Ctx.getStructInstance(S, D.Bound);
    }
    if (!FromHint && (!checkInstanceWhere(L->Loc, S, Inst->TypeArgs) ||
                      !checkTypeValid(L->Loc, Inst->Ty)))
      return CheckFieldsOnly();
    S = Inst;
  }
  L->Struct = S;
  std::set<llvm::StringRef> Seen;
  for (auto &F : L->Fields) {
    FieldDecl *FD = S->findField(F.Name);
    if (!FD) {
      Diags.error(F.Loc,
                  "no field '" + F.Name + "' in struct '" + L->Name + "'");
      check(F.Value, nullptr);
    } else if (!Seen.insert(F.Name).second) {
      Diags.error(F.Loc, "field '" + F.Name + "' is initialized twice");
      check(F.Value, nullptr);
    } else {
      if (fieldHidden(S, FD, F.Loc))
        Diags.error(F.Loc, "the field '" + F.Name + "' of struct '" + L->Name +
                               "' is private to " + privateTo(S));
      expectType(F.Value, FD->Ty);
    }
  }
  for (FieldDecl *FD : S->Fields)
    if (!Seen.count(FD->Name))
      Diags.error(L->Loc, "missing field '" + FD->Name +
                              "' in initializer of '" + L->Name + "'");
  return S->Ty;
}

/// The enum whose variant the path \p P names, \p G or, when it is
/// generic, its instance: the one the path spells (`Option::<f64>::None`),
/// else the one expected, else the one the values \p Call gives tell. Null
/// after an error.
EnumDecl *Sema::variantEnum(PathExpr *P, EnumDecl *G, unsigned Index,
                            Type *Hint, CallExpr *Call) {
  auto CheckRest = [&] {
    if (Call)
      for (Expr *A : Call->Args)
        if (!A->Ty || literalClass(A) != LitClass::None)
          check(A, nullptr);
    return nullptr;
  };
  if (P->QualRepr) {
    // Says what is wrong when the enum takes no arguments.
    Type *T = resolveType(P->QualRepr);
    if (auto *ET = dyn_cast<EnumType>(T))
      return ET->getDecl();
    return CheckRest();
  }
  if (!G->isGeneric())
    return G;
  if (G->Unsupported)
    return CheckRest();
  EnumDecl *D = nullptr;
  auto *HE = dyn_cast_or_null<EnumType>(Hint);
  if (HE && HE->getDecl()->origin() == G) {
    // Validated where the type was written.
    return HE->getDecl();
  }
  Deduction Dd;
  for (const GenericParam &GP : G->Generics)
    Dd.Params.push_back(GP.Ty);
  Dd.Bound.assign(Dd.Params.size(), nullptr);
  const EnumDecl::Variant &V = G->Variants[Index];
  if (Call && Call->Args.size() == V.Payload.size()) {
    bool AnyError = false;
    for (size_t I = 0; I != Call->Args.size(); ++I) {
      Expr *A = Call->Args[I];
      Type *PT = V.Payload[I];
      if (PT->isError() || literalClass(A) != LitClass::None)
        continue;
      Type *T = check(A, argumentHint(PT));
      AnyError |= T->isError();
      if (!T->isError())
        unify(PT, T, Dd);
    }
    if (AnyError)
      return CheckRest();
    for (size_t I = 0; I != Call->Args.size(); ++I) {
      auto *TP = dyn_cast<TypeParamType>(V.Payload[I]);
      LitClass C = literalClass(Call->Args[I]);
      if (TP && C != LitClass::None && TP->getIndex() < Dd.Bound.size() &&
          Dd.Params[TP->getIndex()] == TP && !Dd.Bound[TP->getIndex()])
        Dd.Bound[TP->getIndex()] = literalDefault(C);
    }
  }
  for (size_t I = 0; I != Dd.Params.size(); ++I)
    if (!Dd.Bound[I]) {
      Diags.error(P->Loc,
                  Twine("cannot deduce the ") +
                      (Dd.Params[I]->isValueParam() ? "value" : "type") +
                      " parameter '" + Dd.Params[I]->getName() + "' of enum '" +
                      G->Name + "'; write it, as in '" + G->Name +
                      "::<...>::" + P->Name + "', or give the value a type");
      return CheckRest();
    }
  D = Ctx.getEnumInstance(G, Dd.Bound);
  if (!checkInstanceWhere(P->Loc, G, D->TypeArgs) ||
      !checkTypeValid(P->Loc, D->Ty))
    return CheckRest();
  return D;
}

/// `Shape::Rect(w, h)`: the value of a variant, made of what it carries
/// (plan §3.12).
Type *Sema::checkVariant(CallExpr *E, PathExpr *Path, Type *Hint) {
  EnumDecl *G = Enums[Path->Qualifier];
  unsigned Index = G->findVariant(Path->Name);
  size_t N = G->Variants[Index].PayloadReprs.size();
  if (N == 0 || N != E->Args.size() || !Path->TypeArgs.empty()) {
    std::string Of =
        ("variant '" + Path->Name + "' of '" + G->Name + "'").str();
    if (!Path->TypeArgs.empty())
      Diags.error(Path->NameLoc, Of + " takes no type arguments");
    else if (N == 0)
      Diags.error(E->Loc, Of + " carries no value: write '" + G->Name +
                              "::" + Path->Name + "'");
    else
      Diags.error(E->Loc, Of + " carries " + Twine(N) +
                              (N == 1 ? " value, " : " values, ") +
                              Twine(E->Args.size()) + " given");
    Diags.note(G->Variants[Index].Loc, "declared here");
    for (Expr *A : E->Args)
      check(A, nullptr);
    return Ctx.getError();
  }
  EnumDecl *D = variantEnum(Path, G, Index, Hint, E);
  if (!D)
    return Ctx.getError();
  Path->Enum = D;
  Path->Variant = Index;
  for (size_t I = 0; I != N; ++I)
    expectType(E->Args[I], D->Variants[Index].Payload[I]);
  if (inConst()) {
    Diags.error(E->Loc,
                Twine("an enum with payloads is not supported yet in ") +
                    constContext());
    return Ctx.getError();
  }
  E->VariantOf = D;
  E->Variant = Index;
  return D->Ty;
}
