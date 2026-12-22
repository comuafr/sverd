//===- SemaExpr.cpp - Expressions -----------------------------------------===//
//
// Expressions: coercions, lambdas, the dispatch on each kind of
// expression, indexing, casts.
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
  // A lambda without captures is as good as a function (plan §3.8).
  if (auto *FS = dyn_cast<StructType>(From))
    if (const LambdaExpr *L = FS->getDecl()->ClosureOf)
      return L->Captures.empty() && L->Fn->Ty == To;
  if (auto *FV = dyn_cast<ViewType>(From))
    if (auto *TV = dyn_cast<ViewType>(To))
      // A view also loses the static knowledge of its layout.
      return FV->getElement() == TV->getElement() &&
             FV->getRank() == TV->getRank() &&
             FV->getRankParam() == TV->getRankParam() &&
             (FV->isMut() || !TV->isMut()) &&
             (FV->getLayout() == TV->getLayout() || TV->isStrided());
  return false;
}

/// Whether the elements of the array or view \p E can be written: through
/// references, every one on the way must be `&mut`.
bool Sema::isMutableContainer(const Expr *E) const {
  Type *T = E->Ty;
  if (!isa<ReferenceType>(T))
    return classifyPlace(E) == PlaceKind::Mutable;
  for (; auto *R = dyn_cast<ReferenceType>(T); T = R->getPointee())
    if (!R->isMut())
      return false;
  return true;
}

/// An `Array<T, R>` passed for a `View<T, R>` parameter is converted, as an
/// array passed to a dummy argument in Fortran (plan §3.6, D21). \p NeedsMut
/// tells that the conversion fails only because the array is not mutable.
bool Sema::canViewArg(const Expr *Arg, Type *Param, bool &NeedsMut) const {
  NeedsMut = false;
  auto *V = dyn_cast<ViewType>(Param);
  auto *A = dyn_cast_or_null<HeapArrayType>(Arg->Ty ? stripReferences(Arg->Ty)
                                                    : nullptr);
  if (!V || !A || V->getElement() != A->getElement() ||
      V->getRank() != A->getRank() || V->getRankParam() != A->getRankParam())
    return false;
  if (classifyPlace(Arg) == PlaceKind::NotPlace && !isa<ReferenceType>(Arg->Ty))
    return false; // a temporary array would die with the call
  NeedsMut = V->isMut() && !isMutableContainer(Arg);
  return !NeedsMut;
}

bool Sema::expectArg(Expr *E, Type *Param) {
  Type *Actual = check(E, Param);
  bool NeedsMut;
  if (isCoercible(Actual, Param) || canViewArg(E, Param, NeedsMut))
    return true;
  if (NeedsMut)
    Diags.error(E->Loc, "passing this " + quote(stripReferences(Actual)) +
                            " as a " + quote(Param) + " needs a mutable array");
  else
    mismatch(E, Param, Actual);
  return false;
}

/// Reports that \p E has type \p Actual where \p Expected is needed, with
/// what there is to know when a closure is involved.
void Sema::mismatch(Expr *E, Type *Expected, Type *Actual) {
  Diags.error(E->Loc,
              "expected " + quote(Expected) + ", found " + quote(Actual));
  auto *S = dyn_cast<StructType>(Actual);
  const LambdaExpr *L = S ? S->getDecl()->ClosureOf : nullptr;
  if (!L)
    return;
  if (auto *FT = dyn_cast<FunctionType>(Expected)) {
    if (!L->Captures.empty())
      Diags.note(L->Loc, "only a lambda without captures converts to a "
                         "function pointer");
    else if (L->Fn->Ty != FT)
      Diags.note(L->Loc, "the lambda is a " + quote(L->Fn->Ty));
  } else if (auto *ES = dyn_cast<StructType>(Expected);
             ES && ES->getDecl()->ClosureOf) {
    Diags.note(L->Loc, "each lambda has a type of its own, even with the "
                       "same signature");
  }
}

bool Sema::expectType(Expr *E, Type *Expected) {
  Type *Actual = check(E, Expected);
  if (isCoercible(Actual, Expected))
    return true;
  mismatch(E, Expected, Actual);
  return false;
}

/// A lambda: its captures become the fields of a struct that only it has,
/// and its body is checked as a function that sees them and its
/// parameters.
Type *Sema::checkLambda(LambdaExpr *L) {
  // An expression can be checked twice.
  if (L->Closure)
    return L->Closure->Ty;
  if (inConst()) {
    Diags.error(L->Loc,
                Twine("a lambda is not supported yet in ") + constContext());
    return Ctx.getError();
  }
  FunctionDecl *F = L->Fn;
  auto *D = Ctx.make<StructDecl>(L->Loc, "closure");
  D->ClosureOf = L;
  // In a generic function, the closure type and the body of the lambda
  // are generic on its parameters: one closure type per instance.
  if (CurFn && CurFn->isGeneric()) {
    D->Generics = CurFn->Generics;
    F->Generics = CurFn->Generics;
    for (const GenericParam &P : D->Generics)
      D->TypeArgs.push_back(P.Ty);
    D->FieldsResolved = true;
  }
  std::map<llvm::StringRef, VarDecl *> Scope;
  for (LambdaExpr::Capture &C : L->Captures) {
    if (Ctx.isCompletion(C.Name))
      offerVariables();
    VarDecl *V = lookupVar(C.Name);
    Type *Ty = Ctx.getError();
    if (!V) {
      Diags.error(C.Loc, "use of undeclared identifier '" + C.Name + "'");
    } else if (ReduceVars.count(V)) {
      Diags.error(C.Loc, "cannot capture '" + C.Name +
                             "': it is the reduction variable of a loop "
                             "around");
    } else if (C.Kind == LambdaExpr::ByCopy) {
      Ty = V->Ty;
    } else if (V->Ty->isReference()) {
      Diags.error(C.Loc, "'" + C.Name +
                             "' is a reference already; capture it by copy");
    } else if (C.Kind == LambdaExpr::ByMutRef && !ParallelFrames.empty() &&
               !ParallelFrames.back().Locals.count(V)) {
      Diags.error(C.Loc, "cannot capture '" + C.Name +
                             "' by '&mut' in a 'parallel for': it is "
                             "declared outside the loop");
    } else if (C.Kind == LambdaExpr::ByMutRef && !V->Mutable) {
      Diags.error(C.Loc, "cannot capture '" + C.Name +
                             "' by '&mut': it is not declared 'mut'");
    } else if (!V->Ty->isError()) {
      Ty = Ctx.getReference(V->Ty, C.Kind == LambdaExpr::ByMutRef);
    }
    C.Outer = V;
    C.Inner = Ctx.make<VarDecl>(C.Loc, C.Name, nullptr, nullptr);
    C.Inner->Ty = Ty;
    if (!Scope.emplace(C.Name, C.Inner).second)
      Diags.error(C.Loc, "'" + C.Name + "' is captured twice");
    auto *Field =
        Ctx.make<FieldDecl>(C.Loc, C.Name, nullptr, unsigned(D->Fields.size()));
    Field->Ty = Ty;
    D->Fields.push_back(Field);
    D->IsMoveOnly |= Ty->isMoveOnly();
  }
  std::vector<Type *> Params;
  for (VarDecl *P : F->Params) {
    P->Ty = resolveType(P->TyRepr);
    Params.push_back(P->Ty);
    if (!Scope.emplace(P->Name, P).second)
      Diags.error(P->Loc, "'" + P->Name +
                              "' is already a capture or a parameter of the "
                              "lambda");
  }
  Type *Ret = F->RetRepr ? resolveType(F->RetRepr) : Ctx.getVoid();
  F->Ty = Ctx.getFunction(Params, Ret, /*Variadic=*/false);
  D->Name = Ctx.intern("closure " + F->Ty->str());
  D->Ty = Ctx.make<StructType>(D);
  L->Closure = D;

  // The body is a function of its own.
  FunctionDecl *SavedFn = CurFn;
  F->IsPure = SavedFn && SavedFn->IsPure;
  unsigned SavedLoops = LoopDepth, SavedUnsafe = UnsafeDepth;
  std::vector<ParallelFrame> SavedFrames = std::move(ParallelFrames);
  ParallelFrames.clear();
  Hidden.push_back(std::move(Scopes));
  Scopes.clear();
  Scopes.push_back(std::move(Scope));
  CurFn = F;
  LoopDepth = UnsafeDepth = 0;
  if (F->Body) {
    checkBlock(F->Body);
    if (!Ret->isVoid() && !Ret->isError() && !alwaysReturns(F->Body))
      Diags.error(L->Loc, "the lambda does not return a value on all paths");
  }
  Scopes = std::move(Hidden.back());
  Hidden.pop_back();
  CurFn = SavedFn;
  LoopDepth = SavedLoops;
  UnsafeDepth = SavedUnsafe;
  ParallelFrames = std::move(SavedFrames);
  D->ClosureId = Unit->Lambdas.size();
  Unit->Lambdas.push_back(F);
  return D->Ty;
}

Type *Sema::check(Expr *E, Type *Hint) {
  if (E == ArrayValueRoot) {
    ArrayValueRoot = nullptr;
    if (!Elementwise.active() && mayMakeArray(E))
      return checkArrayValue(E, Hint);
  }
  // `c ? x : y` is a choice for each element when its condition has an
  // array; else it is made once, between two values or two arrays.
  auto *Choice = Elementwise.active() ? dyn_cast<TernaryExpr>(E) : nullptr;
  if (Choice && CondDone != Choice) {
    size_t Before = Elementwise.Leaves.size();
    {
      llvm::SaveAndRestore<unsigned> Free(Elementwise.Free,
                                          Elementwise.Free + 1);
      expectType(Choice->Cond, Ctx.getBool());
    }
    Choice->PerElement = Elementwise.Leaves.size() != Before;
    CondDone = Choice;
  }
  if (Elementwise.active() &&
      (!isElementwiseOp(E) || (Choice && !Choice->PerElement))) {
    // An operand: checked as anywhere else, then an array of the right
    // shape stands for its elements.
    auto Saved = std::move(Elementwise);
    Elementwise = {};
    FusedRead = ignoreParens(E);
    Type *T = check(E, Hint);
    Elementwise = std::move(Saved);
    auto *D = dyn_cast<DescriptorType>(stripReferences(T));
    if (!D)
      return T;
    // In a value, the first array gives the rank, and each its elements.
    if (Elementwise.Infer) {
      if (!Elementwise.Rank)
        Elementwise.Rank = Ctx.rankValue(D);
      if (Ctx.rankValue(D) != Elementwise.Rank) {
        Diags.error(E->Loc, "expected an array or a view of rank " +
                                Elementwise.Rank->str() +
                                ", like the operands before it, found " +
                                quote(T));
        return Ctx.getError();
      }
      if (isa<HeapArrayType>(T) && classifyPlace(E) == PlaceKind::NotPlace) {
        Diags.error(E->Loc, "an operand of an expression on arrays cannot "
                            "be a temporary array: give it a name first");
        return Ctx.getError();
      }
      E->Elementwise = true;
      Elementwise.Any = true;
      Elementwise.Leaves.push_back({E, E->Ty});
      return E->Ty = D->getElement();
    }
    // What is compared, or the condition of a choice, is of any type.
    if ((D->getElement() != Elementwise.Elem && !Elementwise.Free) ||
        Ctx.rankValue(D) != Elementwise.Rank) {
      Diags.error(E->Loc, "expected an array or a view of rank " +
                              Elementwise.Rank->str() + " of " +
                              quote(Elementwise.Elem) +
                              ", like the left-hand side, found " + quote(T));
      return Ctx.getError();
    }
    E->Elementwise = true;
    Elementwise.Any = true;
    // Until the right-hand side is checked, the operand has the type of
    // an element: an operator of the program is chosen on it.
    Elementwise.Leaves.push_back({E, E->Ty});
    return E->Ty = D->getElement();
  }
  // The call of a function of the program in an expression on arrays:
  // for each element when an argument has an array.
  auto *PerElem = Elementwise.active() ? dyn_cast<CallExpr>(E) : nullptr;
  if (PerElem && isa<NameExpr>(PerElem->Callee) &&
      lookupVar(cast<NameExpr>(PerElem->Callee)->Name))
    PerElem = nullptr;
  size_t LeavesBefore = Elementwise.Leaves.size();
  // `x.f(y)` becomes `f(x, y)`: where the name is, before that.
  SourceLoc CalleeLoc;
  if (auto *Call = dyn_cast<CallExpr>(E); Call && Ctx.Querying) {
    Expr *Callee = ignoreParens(Call->Callee);
    if (auto *F = dyn_cast<FieldExpr>(Callee))
      CalleeLoc = F->NameLoc;
    else if (auto *P = dyn_cast<PathExpr>(Callee)) {
      CalleeLoc = P->NameLoc;
      if (Ctx.isQueried(P->Loc))
        noteTypeName(P->Qualifier, P->Loc);
    } else
      CalleeLoc = Callee->Loc;
  }
  E->Ty = refined(checkImpl(E, Hint));
  if (Ctx.Querying) {
    auto *Call = dyn_cast<CallExpr>(E);
    if (Call && Ctx.isQueried(CalleeLoc) && Call->VariantOf)
      noteVariant(Call->VariantOf, Call->VariantOf->Variants[Call->Variant]);
    else if (Call && Ctx.isQueried(CalleeLoc) && Call->Target)
      noteFunction(Call->Target);
    else
      noteUse(E);
  }
  if (PerElem && PerElem->Builtin == BuiltinFn::None &&
      Elementwise.Leaves.size() != LeavesBefore && !E->Ty->isError()) {
    PerElem->PerElement = true;
    if (!PerElem->Target || !PerElem->Target->IsElemental) {
      Diags.error(E->Loc, "a function applied to the elements of an array "
                          "is declared '[[elemental]]'");
      E->Ty = Ctx.getError();
    }
  }
  ensureAssocSlots(stripReferences(E->Ty));
  SawErrorType |= E->Ty->isError();
  if (inConst() && !ConstTypeReported && !E->Ty->isError() &&
      !E->Ty->isVoid() && !isConstType(E->Ty)) {
    // Once per statement: what contains this expression fails as well.
    ConstTypeReported = true;
    Diags.error(E->Loc, "a value of type " + quote(E->Ty) +
                            " is not supported in " + constContext());
  }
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

Type *Sema::checkImpl(Expr *E, Type *Hint) {
  switch (E->getKind()) {
  case Expr::EK_IntLit:
    return checkIntLit(cast<IntLitExpr>(E), Hint, /*Negated=*/false);
  case Expr::EK_FloatLit: {
    auto *F = cast<FloatLitExpr>(E);
    Type *T = Hint && Hint->isFloat() ? Hint : Ctx.getF64();
    if (!F->Suffix.empty()) {
      T = Ctx.lookupBuiltin(F->Suffix);
      if (!T || !T->isFloat()) {
        Diags.error(E->Loc, "invalid floating-point literal suffix '" +
                                F->Suffix + "'");
        return Ctx.getError();
      }
    }
    if (T == Ctx.getF32() && !F->Digits.empty() &&
        std::isinf(std::strtof(F->Digits.str().c_str(), nullptr)))
      Diags.error(E->Loc, "float literal is too large for 'f32'");
    return T;
  }
  case Expr::EK_BoolLit:
    return Ctx.getBool();
  case Expr::EK_StringLit:
    // A `str`; a `*u8` that ends with a zero where C expects one (D82).
    if (!StrTy || (Hint && Hint == Ctx.getPointer(Ctx.getU8(), false)))
      return Ctx.getPointer(Ctx.getU8(), /*Mut=*/false);
    return StrTy;
  case Expr::EK_Name: {
    auto *N = cast<NameExpr>(E);
    if (Ctx.isCompletion(N->Name)) {
      completeName(Hint, StmtExpr == E);
      return Ctx.getError();
    }
    if (!N->TypeArgs.empty() && (lookupVar(N->Name) || Consts.count(N->Name))) {
      Diags.error(E->Loc, "'" + N->Name + "' takes no type arguments");
      return Ctx.getError();
    }
    if (VarDecl *V = lookupVar(N->Name)) {
      if (ConstExprDepth) {
        Diags.error(E->Loc, "'" + N->Name +
                                "' is a variable: its value is not known at "
                                "compile time");
        return Ctx.getError();
      }
      N->Var = V;
      if (V->Fused && FusedRead != N) {
        Diags.error(E->Loc, "'" + N->Name +
                                "' is a '[[fused]]' parameter, which has no "
                                "memory of its own: it is read element by "
                                "element, by 'for x in " +
                                N->Name + "', '" + N->Name +
                                "[i]' or in an expression on arrays, and "
                                "has its 'len()' and its 'extent(d)'");
        return Ctx.getError();
      }
      // In a `parallel for`, a value from outside that holds a `&mut`
      // reference would let any call write outside the loop (a closure
      // that captured by `&mut`, a struct with a `&mut` field). A `&mut`
      // to an array is how the loop writes its elements.
      if (!ParallelFrames.empty() && !ParallelFrames.back().Locals.count(V) &&
          lendsWrites(V->Ty)) {
        Diags.error(E->Loc,
                    "cannot use '" + N->Name +
                        "' in a 'parallel for': it is declared outside "
                        "the loop and holds a '&mut' reference, through "
                        "which two iterations could write to the same "
                        "variable");
      }
      if (auto It = ReduceVars.find(V);
          It != ReduceVars.end() && !ReduceUses.count(E)) {
        Diags.error(E->Loc, "in a loop that reduces it with '" +
                                Twine(getSpelling(It->second)) + "', '" +
                                N->Name + "' is only updated as '" +
                                reduceForm(It->second, N->Name) +
                                "': its value is not known before the end "
                                "of the loop");
        ReduceVars.erase(It);
      }
      return V->Ty;
    }
    // `N` of `fn f<N: isize>`: a value known in each instance.
    if (auto It = TypeScope.find(N->Name);
        It != TypeScope.end() && It->second->isValueParam()) {
      if (!N->TypeArgs.empty()) {
        Diags.error(E->Loc, "'" + N->Name + "' takes no type arguments");
        return Ctx.getError();
      }
      N->ValueParam = It->second;
      return It->second->getValueTy() ? It->second->getValueTy()
                                      : Ctx.getISize();
    }
    if (auto It = Consts.find(N->Name); It != Consts.end()) {
      if (!constValue(It->second, E->Loc))
        return Ctx.getError();
      N->Const = It->second;
      return It->second->Ty;
    }
    if (auto It = Functions.find(N->Name); It != Functions.end())
      return checkFunctionValue(E->Loc, N->Name, It->second, Hint, N->Fn,
                                N->TypeArgs, N->FnTypeArgs);
    for (const auto &Outer : Hidden)
      for (const auto &Scope : Outer)
        if (Scope.count(N->Name)) {
          Diags.error(E->Loc, "'" + N->Name +
                                  "' is not captured; add it to the capture "
                                  "list of the lambda");
          return Ctx.getError();
        }
    if (TypeScope.count(N->Name))
      Diags.error(E->Loc, "'" + N->Name + "' is a type parameter, not a value");
    else {
      Diags.error(E->Loc, "use of undeclared identifier '" + N->Name + "'");
      noteCSkipped(E->Loc, N->Name);
    }
    return Ctx.getError();
  }
  case Expr::EK_Lambda:
    return checkLambda(cast<LambdaExpr>(E));
  case Expr::EK_Path: {
    auto *P = cast<PathExpr>(E);
    if (Ctx.isCompletion(P->Name) || Ctx.isCompletion(P->Qualifier)) {
      completePath(P);
      return Ctx.getError();
    }
    auto It = Enums.find(P->Qualifier);
    if (const ModuleInfo *M =
            P->QualRepr ? nullptr : importedModule(P->Qualifier)) {
      // `geom::N`, `geom::f`: a constant or a function the module exports.
      auto &Names = ModuleNames[M];
      if (auto C = Names.Consts.find(P->Name);
          C != Names.Consts.end() && exportedBy(M, C->second)) {
        if (!constValue(C->second, E->Loc))
          return Ctx.getError();
        P->Const = C->second;
        return C->second->Ty;
      }
      std::vector<FunctionDecl *> Fns = exportedFunctions(M, P->Name);
      if (!Fns.empty())
        return checkFunctionValue(
            E->Loc, Ctx.intern((P->Qualifier + "::" + P->Name).str()), Fns,
            Hint, P->Fn, P->TypeArgs, P->FnTypeArgs);
      Diags.error(P->NameLoc, "the module '" + M->Name +
                                  "' exports no constant nor function '" +
                                  P->Name + "'");
      return Ctx.getError();
    }
    if (It == Enums.end()) {
      // `S::f`, and `Pair::<i32>::get` or `Pair::get` for a function of a
      // generic impl.
      // So are those of a type of a module, `geom::Pair::<i32>::get`.
      bool OfType = P->QualRepr &&
                    (P->QualRepr->K == TypeRepr::Instance ||
                     (P->QualRepr->K == TypeRepr::Assoc &&
                      !P->QualRepr->Inner && importedModule(P->Qualifier)));
      Type *T = OfType        ? resolveType(P->QualRepr)
                : P->QualRepr ? nullptr
                              : lookupNamedType(P->Qualifier);
      if (T && T->isError())
        return T;
      if (T) {
        std::vector<FunctionDecl *> Fns;
        if (auto It = ImplFunctions.find({T, P->Name});
            It != ImplFunctions.end())
          Fns = It->second;
        if (const void *G = genericOf(T))
          if (auto It = GenericImplFunctions.find({G, P->Name});
              It != GenericImplFunctions.end())
            Fns.insert(Fns.end(), It->second.begin(), It->second.end());
        dropHidden(Fns);
        if (!Fns.empty())
          return checkFunctionValue(
              E->Loc, Ctx.intern((P->Qualifier + "::" + P->Name).str()), Fns,
              Hint, P->Fn, P->TypeArgs, P->FnTypeArgs,
              P->QualRepr ? T : nullptr);
      }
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
    if (size_t N = It->second->Variants[Index].PayloadReprs.size()) {
      Diags.error(P->NameLoc, "variant '" + P->Name + "' of '" + P->Qualifier +
                                  "' carries " + Twine(N) +
                                  (N == 1 ? " value" : " values") + ": '" +
                                  P->Qualifier + "::" + P->Name + "(...)'");
      return Ctx.getError();
    }
    if (It->second->Ty->isSum() && inConst()) {
      Diags.error(E->Loc, Twine("an enum with payloads is not supported yet "
                                "in ") +
                              constContext());
      return Ctx.getError();
    }
    EnumDecl *D = variantEnum(P, It->second, Index, Hint, nullptr);
    if (!D)
      return Ctx.getError();
    P->Enum = D;
    P->Variant = Index;
    return D->Ty;
  }
  case Expr::EK_TypeQuery: {
    auto *Q = cast<TypeQueryExpr>(E);
    bool IsCopy = Q->Q == TypeQueryExpr::IsCopy;
    Q->Of = resolveType(Q->Repr);
    if (Q->Of->isError())
      return Ctx.getError();
    // In a declaration, the types it needs are laid out now.
    if (!DeclsDone && !Q->Of->isDependent() && !layoutKnown(Q->Of, E->Loc))
      return Ctx.getError();
    if (EarlyConst && Q->Of->isDependent()) {
      Diags.error(E->Loc, Twine(IsCopy ? "'is_copy'" : "'sizeof'") + " of " +
                              quote(Q->Of) +
                              ", which depends on a parameter, in the type of "
                              "a field or of a parameter is not supported yet");
      return Ctx.getError();
    }
    return IsCopy ? Ctx.getBool() : Ctx.getISize();
  }
  case Expr::EK_Paren:
    return check(cast<ParenExpr>(E)->Sub, Hint);
  case Expr::EK_Try:
    return checkTry(cast<TryExpr>(E));
  case Expr::EK_Unary: {
    auto *U = cast<UnaryExpr>(E);
    Type *T;
    if (U->Op == UnaryOp::Neg && isa<IntLitExpr>(U->Sub))
      T = U->Sub->Ty = checkIntLit(cast<IntLitExpr>(U->Sub), Hint, true);
    else
      T = check(U->Sub, U->Op == UnaryOp::Not ? Ctx.getBool() : Hint);
    if (T->isError())
      return T;
    if (U->Op != UnaryOp::Not && misplacedArrayExpr(E, getSpelling(U->Op), T))
      return Ctx.getError();
    if (isUserOperand(T))
      return checkOperator(E->Loc, getSpelling(U->Op), {U->Sub}, U->OpTarget,
                           U->OpTypeArgs);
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
  case Expr::EK_Assign:
    return checkAssign(cast<AssignExpr>(E));
  case Expr::EK_Ternary: {
    auto *T = cast<TernaryExpr>(E);
    if (CondDone == T)
      CondDone = nullptr;
    else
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
    return checkCall(cast<CallExpr>(E), Hint);
  case Expr::EK_Index:
    return checkIndex(cast<IndexExpr>(E));
  case Expr::EK_Range:
    Diags.error(E->Loc, "a range is only allowed as an index");
    return Ctx.getError();
  case Expr::EK_Field: {
    auto *F = cast<FieldExpr>(E);
    Type *BaseTy = check(F->Base, nullptr);
    if (BaseTy->isError())
      return BaseTy;
    if (Ctx.isCompletion(F->Name)) {
      completeMember(F->Base);
      return Ctx.getError();
    }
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
    if (fieldHidden(S->getDecl(), F->Field, E->Loc))
      Diags.error(E->Loc, "the field '" + F->Name + "' of struct '" +
                              S->getDecl()->Name + "' is private to " +
                              privateTo(S->getDecl()));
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
    if (A->Mut) {
      if (requireMutablePlace(A->Sub, /*IsAssignment=*/false))
        checkParallelWrite(A->Sub, /*IsAssignment=*/false);
    } else if (classifyPlace(A->Sub) == PlaceKind::NotPlace) {
      auto *N = dyn_cast<NameExpr>(ignoreParens(A->Sub));
      if (N && N->Const)
        Diags.error(E->Loc, "cannot take the address of the constant '" +
                                N->Name +
                                "', which is a value and has none: copy it "
                                "to a variable first");
      else if (TryList && TempList && CurFn && !inConst() && !T->isVoid()) {
        // D88: the temporary lives in a variable ahead of the statement.
        A->Temp = true;
        TempList->push_back(A);
      } else
        Diags.error(E->Loc, "cannot take the address of a temporary value");
    }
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
        return Ctx.getArray(Elem, uint64_t(0));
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
    Type *N = sizeValue(A->Count);
    if (!N)
      return Ctx.getError();
    if (auto *C = dyn_cast<ConstIntType>(N); C && C->getValue() < 0) {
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
    return Ctx.getArrayOfSize(Elem, N);
  }
  case Expr::EK_StructLit:
    return checkStructLit(cast<StructLitExpr>(E), Hint);
  }
  return Ctx.getError();
}

/// `a[i, j]` is an element; with a range for one index at least, a view
/// of the elements selected (plan §3.6).
Type *Sema::checkElementOrSubview(IndexExpr *I, DescriptorType *D) {
  unsigned Ranges = 0;
  for (Expr *Idx : I->Indices) {
    auto *R = dyn_cast<RangeExpr>(Idx);
    if (!R) {
      expectType(Idx, Ctx.getISize());
      if (auto C = evalConstInt(Idx); C && *C < 0)
        Diags.error(Idx->Loc, "index " + Twine(*C) + " is negative");
      continue;
    }
    ++Ranges;
    R->Ty = Ctx.getVoid();
    for (Expr *Bound : {R->Lo, R->Hi})
      if (Bound) {
        expectType(Bound, Ctx.getISize());
        if (auto C = evalConstInt(Bound); C && *C < 0)
          Diags.error(Bound->Loc, "bound " + Twine(*C) + " is negative");
      }
    if (R->Lo && R->Hi)
      if (auto Lo = evalConstInt(R->Lo), Hi = evalConstInt(R->Hi);
          Lo && Hi && *Lo > *Hi)
        Diags.error(R->Loc, "range " + Twine(*Lo) + ".." + Twine(*Hi) +
                                " ends before it starts");
  }
  // The number of indices is that of each instance: not written once.
  if (D->getRankParam()) {
    Diags.error(I->Loc,
                "a " + quote(D) + " is not indexed: its rank is " +
                    (isa<TypeParamType>(D->getRankParam())
                         ? "the parameter '"
                         : "computed from parameters, '") +
                    D->getRankParam()->str() +
                    "'; its elements are reached by an array assignment "
                    "or by 'for x in v'");
    return Ctx.getError();
  }
  if (I->Indices.size() != D->getRank()) {
    Diags.error(I->Loc, quote(D) + " takes " + Twine(D->getRank()) +
                            (D->getRank() == 1 ? " index, " : " indices, ") +
                            Twine(I->Indices.size()) + " given");
    return Ctx.getError();
  }
  // A temporary array is read from a variable made for it (D88).
  bool Held = false;
  bool Temporary = temporaryArray(I->Base, Held);
  if (Ranges == 0)
    return D->getElement();

  // A sub-view. Its elements are writable when those of the base are.
  auto *V = dyn_cast<ViewType>(D);
  if (Temporary && !Held) {
    Diags.error(I->Loc, "cannot take a view of a temporary array");
    return Ctx.getError();
  }
  bool Mut = V ? V->isMut() : isMutableContainer(I->Base);
  // `ColMajor` survives when the first dimension is kept as a range: its
  // stride is still 1. A row `a[i, ..]` is `Strided`.
  bool Strided = (V && V->isStrided()) || !isa<RangeExpr>(I->Indices[0]);
  return Ctx.getView(D->getElement(), Mut, Ranges,
                     Strided ? ViewLayout::Strided : ViewLayout::ColMajor);
}

Type *Sema::checkIndex(IndexExpr *I) {
  if (!I->isSubview())
    FusedRead = ignoreParens(I->Base);
  Type *BaseTy = check(I->Base, nullptr);
  if (auto *D = dyn_cast<DescriptorType>(stripReferences(BaseTy)))
    return checkElementOrSubview(I, D);
  if (I->isSubview()) {
    for (Expr *Idx : I->Indices)
      if (auto *R = dyn_cast<RangeExpr>(Idx)) {
        if (R->Lo)
          check(R->Lo, nullptr);
        if (R->Hi)
          check(R->Hi, nullptr);
      } else {
        check(Idx, nullptr);
      }
    if (!BaseTy->isError())
      Diags.error(I->Loc, "a sub-view of a " + quote(BaseTy) +
                              " is not supported yet; only arrays and views "
                              "have sub-views");
    return Ctx.getError();
  }
  auto *A = dyn_cast<ArrayType>(stripReferences(BaseTy));
  if (!A && isUserOperand(BaseTy)) {
    std::vector<Expr *> Args = {I->Base};
    Args.insert(Args.end(), I->Indices.begin(), I->Indices.end());
    Type *Result =
        checkOperator(I->Loc, "[]", Args, I->OpTarget, I->OpTypeArgs);
    // A reference result designates the element itself.
    if (auto *R = dyn_cast<ReferenceType>(Result))
      return R->getPointee();
    return Result;
  }
  for (Expr *Idx : I->Indices)
    expectType(Idx, Ctx.getISize());
  if (BaseTy->isError())
    return BaseTy;
  if (!A) {
    Diags.error(I->Loc, "type " + quote(BaseTy) + " cannot be indexed");
    return Ctx.getError();
  }
  if (I->Indices.size() != 1) {
    Diags.error(I->Loc, "a stack array takes exactly one index");
    return Ctx.getError();
  }
  // With a size that depends on a parameter, each instance tells.
  if (auto C = evalConstInt(I->Indices[0]))
    if (*C < 0 ||
        (A->hasKnownSize() && static_cast<uint64_t>(*C) >= A->getSize()))
      Diags.error(I->Indices[0]->Loc,
                  "index " + Twine(*C) + " is out of bounds for " + quote(A));
  return A->getElement();
}

bool Sema::requireUnsafe(SourceLoc Loc, const Twine &What) {
  if (UnsafeDepth != 0)
    return true;
  Diags.error(Loc, What + " requires an 'unsafe' block");
  return false;
}

Type *Sema::checkCast(CastExpr *E) {
  Type *To = resolveType(E->To);
  // A string literal cast to a pointer is the `char *` of C (D82).
  Type *From =
      check(E->Sub, To->isPointer() && isa<StringLitExpr>(ignoreParens(E->Sub))
                        ? Ctx.getPointer(Ctx.getU8(), false)
                        : nullptr);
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
