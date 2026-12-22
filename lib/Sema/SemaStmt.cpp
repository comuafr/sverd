//===- SemaStmt.cpp - Statements ------------------------------------------===//
//
// Statements: blocks, `match`, `for` and `reduce` (plan §3.12, §3.13).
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

void Sema::checkBlock(BlockStmt *B) {
  Scopes.emplace_back();
  for (Stmt *S : B->Stmts)
    checkStmt(S);
  Scopes.pop_back();
}

/// Collects the `try` of a statement, then checks that each can be tested
/// ahead of the statement without changing the order of evaluation.
struct Sema::TryScope {
  Sema &S;
  std::vector<TryExpr *> List;
  std::vector<TryExpr *> *Saved;
  std::vector<AddrOfExpr *> Temps;
  std::vector<AddrOfExpr *> *SavedTemps;
  std::vector<Expr *> Held;
  std::vector<Expr *> *SavedHeld;
  bool SavedSaw;
  explicit TryScope(Sema &S)
      : S(S), Saved(S.TryList), SavedTemps(S.TempList), SavedHeld(S.HeldList),
        SavedSaw(S.SawElementwise) {
    S.TryList = &List;
    S.TempList = &Temps;
    S.HeldList = &Held;
    S.SawElementwise = false;
  }
  void finish(Expr *Root) { finish(llvm::ArrayRef<Expr *>(Root)); }
  /// \p Roots are evaluated one after the other.
  void finish(llvm::ArrayRef<Expr *> Roots) {
    S.TryList = Saved;
    S.TempList = SavedTemps;
    S.HeldList = SavedHeld;
    bool Saw = S.SawElementwise;
    S.SawElementwise = SavedSaw || Saw;
    if (List.empty() && Temps.empty() && Held.empty())
      return;
    S.Spills.clear();
    S.SawElementwise = Saw;
    for (size_t I = 0; I != Roots.size(); ++I)
      if (Roots[I] && !S.tryOrder(Roots[I]) &&
          !S.spillBefore(Roots[I], Roots.drop_front(I + 1)))
        break;
    S.SawElementwise = SavedSaw || Saw;
    for (TryExpr *T : List)
      if (!T->Hoisted && T->Enum)
        S.Diags.error(T->Loc,
                      "a 'try' after an expression that is evaluated before "
                      "it is not supported yet: bind its value with 'let' "
                      "ahead of this statement");
    // A borrowed temporary (D88) that could not be put ahead in order.
    std::set<AddrOfExpr *> Said;
    for (AddrOfExpr *A : Temps)
      if (!A->Hoisted && Said.insert(A).second)
        S.Diags.error(A->Sub->Loc,
                      "borrowing a temporary value here is not supported "
                      "yet: bind it with 'let' ahead of this statement");
    std::set<Expr *> SaidHeld;
    for (Expr *E : Held)
      if (!E->Spill && SaidHeld.insert(E).second)
        S.Diags.error(E->Loc, "using a temporary array in place here is not "
                              "supported yet: bind it with 'let' ahead of this "
                              "statement");
  }
};

void Sema::checkStmt(Stmt *S) {
  ConstTypeReported = false;
  switch (S->getKind()) {
  case Stmt::SK_Block: {
    bool IsUnsafe = cast<BlockStmt>(S)->IsUnsafe;
    if (IsUnsafe && inConst())
      Diags.error(S->Loc, "an 'unsafe' block is not allowed in a const fn");
    else if (IsUnsafe && CurFn && CurFn->IsPure)
      Diags.error(S->Loc, "an 'unsafe' block is not allowed in a pure "
                          "function");
    UnsafeDepth += IsUnsafe;
    checkBlock(cast<BlockStmt>(S));
    UnsafeDepth -= IsUnsafe;
    return;
  }
  case Stmt::SK_Let: {
    VarDecl *V = cast<LetStmt>(S)->Var;
    TryScope Tries(*this);
    Type *Declared = V->TyRepr ? resolveType(V->TyRepr) : nullptr;
    if (!V->Init) {
      Diags.error(V->Loc, "a variable without an initializer is not "
                          "supported yet");
      V->Ty = Declared ? Declared : Ctx.getError();
    } else if (Declared) {
      ArrayValueRoot = V->Init;
      expectType(V->Init, Declared);
      V->Ty = Declared;
    } else {
      ArrayValueRoot = V->Init;
      V->Ty = check(V->Init, nullptr);
      if (V->Ty->isVoid()) {
        Diags.error(V->Init->Loc, "initializer has no value");
        V->Ty = Ctx.getError();
      }
    }
    Tries.finish(V->Init);
    declareVar(V);
    // A local lives on the stack, whose size the language does not know
    // (plan §3.6): past 1 MiB, say so where it is declared.
    if (const uint64_t Limit = 1 << 20; roughSize(V->Ty, Limit + 1) > Limit)
      Diags.warning(V->Loc, "'" + V->Name +
                                "' takes more than 1 MiB of the "
                                "stack, which may overflow; an 'Array' is "
                                "allocated on the heap");
    return;
  }
  case Stmt::SK_Expr: {
    TryScope Tries(*this);
    auto *RA = dyn_cast<AssignExpr>(ignoreParens(cast<ExprStmt>(S)->E));
    bool Reduces = RA && !ReduceVars.empty() && checkReduceUpdate(RA);
    StmtExpr = ignoreParens(cast<ExprStmt>(S)->E);
    check(cast<ExprStmt>(S)->E, nullptr);
    StmtExpr = nullptr;
    if (Reduces)
      checkReduceCall(RA);
    Tries.finish(cast<ExprStmt>(S)->E);
    return;
  }
  case Stmt::SK_Return: {
    auto *R = cast<ReturnStmt>(S);
    Type *Ret = refined(CurFn->Ty->getResult());
    if (!ParallelFrames.empty())
      Diags.error(R->Loc, "'return' is not allowed in a 'parallel for'");
    if (CurFn->fuses() && CurFn->Body && CurFn->Body->Stmts.back() != R)
      Diags.error(R->Loc, "a function with a '[[fused]]' parameter returns at "
                          "its end: another 'return' is not supported yet");
    TryScope Tries(*this);
    if (!R->Value) {
      if (!Ret->isVoid() && !Ret->isError())
        Diags.error(R->Loc, "function '" + CurFn->Name + "' must return a " +
                                quote(Ret));
    } else if (Ret->isVoid()) {
      check(R->Value, nullptr);
      Diags.error(R->Value->Loc,
                  "function '" + CurFn->Name + "' does not return a value");
    } else {
      ArrayValueRoot = R->Value;
      expectType(R->Value, Ret);
    }
    Tries.finish(R->Value);
    return;
  }
  case Stmt::SK_Break:
  case Stmt::SK_Continue:
    if (LoopDepth == 0)
      Diags.error(S->Loc, Twine("'") +
                              (isa<BreakStmt>(S) ? "break" : "continue") +
                              "' outside of a loop");
    else if (!WholeLoops.empty() && WholeLoops.back().first == LoopDepth)
      Diags.error(S->Loc,
                  Twine("'") + (isa<BreakStmt>(S) ? "break" : "continue") +
                      "' is not allowed in a '" + WholeLoops.back().second +
                      "': the loop runs every iteration to its end");
    // The elements are visited by a nest of loops, which is left whole.
    else if (isa<BreakStmt>(S) && !ElementLoops.empty() &&
             ElementLoops.back().first == LoopDepth)
      ElementLoops.back().second->BreaksOut = true;
    return;
  case Stmt::SK_If: {
    auto *I = cast<IfStmt>(S);
    {
      TryScope Tries(*this);
      expectType(I->Cond, Ctx.getBool());
      Tries.finish(I->Cond);
    }
    checkBlock(I->Then);
    if (I->Else)
      checkStmt(I->Else);
    return;
  }
  case Stmt::SK_Where: {
    auto *W = cast<WhereStmt>(S);
    // The mask has a name: nothing is allocated behind the statement.
    auto *N = dyn_cast<NameExpr>(ignoreParens(W->Mask));
    Type *MT = N ? stripReferences(check(W->Mask, nullptr)) : nullptr;
    auto *MD = MT ? dyn_cast<DescriptorType>(MT) : nullptr;
    bool Good = MD && MD->getElement()->isBool();
    if (!N) {
      Diags.error(W->Mask->Loc, "the mask of a 'where' is an array or a view "
                                "of 'bool' that has a name: give it one "
                                "first ('let m = a > 0.0;')");
    } else if (!Good && !MT->isError()) {
      Diags.error(W->Mask->Loc, "the mask of a 'where' is an array or a view "
                                "of 'bool', found " +
                                    quote(MT));
    }
    for (BlockStmt *B : {W->Then, W->Else}) {
      if (!B)
        continue;
      for (Stmt *Sub : B->Stmts) {
        auto *ES = dyn_cast<ExprStmt>(Sub);
        auto *A = ES ? dyn_cast<AssignExpr>(ES->E) : nullptr;
        if (!A) {
          Diags.error(Sub->Loc,
                      "a 'where' holds array assignments and nothing else");
          continue;
        }
        llvm::SaveAndRestore<const AssignExpr *> SA(WhereAssign,
                                                    Good ? A : nullptr);
        llvm::SaveAndRestore<const Expr *> SM(WhereMask, W->Mask);
        llvm::SaveAndRestore<bool> SN(WhereNot, B == W->Else);
        unsigned Before = Diags.getNumErrors();
        checkStmt(Sub);
        if (Good && !A->Mask && Diags.getNumErrors() == Before)
          Diags.error(A->Loc, "an assignment in a 'where' is one to the "
                              "elements of an array");
      }
    }
    return;
  }
  case Stmt::SK_While: {
    auto *W = cast<WhileStmt>(S);
    {
      // Evaluated at each turn: the lowering puts its tests in the loop.
      TryScope Tries(*this);
      expectType(W->Cond, Ctx.getBool());
      Tries.finish(W->Cond);
    }
    ++LoopDepth;
    checkBlock(W->Body);
    --LoopDepth;
    return;
  }
  case Stmt::SK_For: {
    auto *F = cast<ForStmt>(S);
    // `for x in e` where `e` is no array: a value asked for the next one
    // until it has none (D84). The type of `e` says which loop it is; `e`
    // is then checked as the value of a variable.
    if (F->AsIterator && F->Iters[0].Lo) {
      Type *T;
      {
        std::vector<TryExpr *> Scratch;
        llvm::SaveAndRestore<std::vector<TryExpr *> *> Peek(TryList, &Scratch);
        std::vector<AddrOfExpr *> ScratchTemps;
        llvm::SaveAndRestore<std::vector<AddrOfExpr *> *> PeekTemps(
            TempList, &ScratchTemps);
        std::vector<Expr *> ScratchHeld;
        llvm::SaveAndRestore<std::vector<Expr *> *> PeekHeld(HeldList,
                                                             &ScratchHeld);
        llvm::SaveAndRestore<std::vector<const Expr *>> NoSpill(Spills);
        llvm::SaveAndRestore<bool> NoMark(SawElementwise);
        FusedRead = ignoreParens(F->Iters[0].Lo);
        T = check(F->Iters[0].Lo, nullptr);
      }
      if (T->isError())
        return;
      Type *U = stripReferences(T);
      if (isa<StructType>(U) || isa<EnumType>(U) || isa<TypeParamType>(U) ||
          isa<AssocType>(U)) {
        const char *Kind = F->IsParallel  ? "a 'parallel for'"
                           : F->HasReduce ? "a 'reduce(...) for'"
                                          : nullptr;
        if (Kind) {
          Diags.error(F->Loc, Twine(Kind) +
                                  " takes ranges or the elements of an "
                                  "array, not the values of an iterator");
          return;
        }
        if (inConst()) {
          Diags.error(F->Loc, Twine("a loop over an iterator is not "
                                    "supported in ") +
                                  constContext());
          return;
        }
        F->OverIterator = true;
        // A reference to the iterator is the `&mut` that `next` takes.
        if (isa<ReferenceType>(T))
          F->IterNext->Args[0] = cast<AddrOfExpr>(F->IterNext->Args[0])->Sub;
        // The `next` of the type, called on a variable of its type before
        // the loop is checked: what is wrong with it is said of the loop.
        SourceLoc At = F->Iters[0].Lo->Loc;
        std::string Asks = "'for " + F->Iters[0].Var->Name.str() +
                           " in' over a value of type " + quote(U) +
                           " calls 'next(&mut " + U->str() +
                           ") -> Option<T>' for each value";
        auto *Probe = Ctx.make<VarDecl>(At, "<iter>", nullptr, nullptr);
        Probe->Ty = T;
        Probe->Mutable = true;
        Expr *Arg = Ctx.make<NameExpr>(At, Probe->Name);
        if (!isa<ReferenceType>(T))
          Arg = Ctx.make<AddrOfExpr>(At, /*Mut=*/true, Arg);
        auto *Call = Ctx.make<CallExpr>(At, Ctx.make<NameExpr>(At, "next"),
                                        std::vector<Expr *>{Arg});
        Scopes.emplace_back();
        declareVar(Probe);
        unsigned Before = Diags.getNumErrors();
        Type *R = check(Call, nullptr);
        Scopes.pop_back();
        auto *Opt = dyn_cast<EnumType>(R);
        if (R->isError() || Diags.getNumErrors() != Before) {
          Diags.note(At, Asks);
          return;
        }
        if (!Opt || !Opt->getDecl()->GenericOf ||
            !Opt->getDecl()->GenericOf->IsOption) {
          Diags.error(At, "the 'next' of " + quote(U) + " returns " + quote(R) +
                              ", not an 'Option'");
          Diags.note(At, Asks);
          return;
        }
        checkStmt(F->AsIterator);
        return;
      }
    }
    llvm::SaveAndRestore<std::vector<TryExpr *> *> NoTry(TryList, nullptr);
    checkFor(F, 0);
    return;
  }
  case Stmt::SK_Match:
    checkMatch(cast<MatchStmt>(S));
    return;
  }
}

/// `match` (plan §3.12): the patterns are those of the type matched on,
/// each value has an arm, and each arm can be reached.
void Sema::checkMatch(MatchStmt *M) {
  using Arm = MatchStmt::Arm;
  TryScope Tries(*this);
  Type *T = check(M->Subject, nullptr);
  Tries.finish(M->Subject);
  Type *U = T;
  if (auto *R = dyn_cast<ReferenceType>(T)) {
    M->Mode = R->isMut() ? MatchStmt::ByMutRef : MatchStmt::ByRef;
    U = R->getPointee();
  }
  auto *ET = dyn_cast<EnumType>(U);
  if (!ET && !U->isInteger() && !U->isBool() && !U->isError()) {
    Diags.error(M->Subject->Loc, "cannot match on a value of type " + quote(T) +
                                     ": 'match' takes an enum, an integer or "
                                     "a bool");
    U = Ctx.getError();
  }
  M->MatchedTy = U;
  if (auto *N = dyn_cast<NameExpr>(ignoreParens(M->Subject)))
    M->OnParam = N->ValueParam;
  M->SubjectIsPlace = classifyPlace(M->Subject) != PlaceKind::NotPlace;
  EnumDecl *D = ET ? ET->getDecl() : nullptr;
  // An instance is spelled by the name of its generic: `Option::Some(x)`.
  llvm::StringRef EName = D ? D->origin()->Name : llvm::StringRef();

  const Arm *CatchAll = nullptr;
  std::map<uint64_t, const Arm *> Seen; // variant, integer or bool
  bool Wrong = false;                   // one of the patterns
  for (Arm &A : M->Arms) {
    std::vector<VarDecl *> Vars;
    bool Ok = !U->isError();
    if (CatchAll && Ok) {
      Diags.error(A.Loc, "this arm is never reached: the '_' arm takes every "
                         "value");
      Diags.note(CatchAll->Loc, "'_' is here");
      Ok = false;
    }
    std::optional<uint64_t> Key;
    std::string Spelling;
    if (Ctx.isQueried(A.Loc) && !A.Qualifier.empty())
      noteTypeName(A.Qualifier, A.Loc);
    if (Ctx.isQueried(A.NameLoc) && D)
      for (const EnumDecl::Variant &V : D->Variants)
        if (V.Name == A.Name)
          noteVariant(D, V);
    if (Ctx.isCompletion(A.Name) || Ctx.isCompletion(A.Qualifier)) {
      if (D)
        offerVariants(D, /*Qualified=*/!Ctx.isCompletion(A.Name));
      Ok = false;
    }
    switch (A.K) {
    case Arm::Wildcard:
      if (!CatchAll)
        CatchAll = &A;
      break;
    case Arm::Literal:
      if (!Ok) {
        check(A.Lit, nullptr);
      } else if (D) {
        check(A.Lit, nullptr);
        Diags.error(A.Loc, "expected a variant of '" + EName +
                               "' as the pattern: '" + EName +
                               "::" + D->Variants[0].Name + "'");
      } else if (expectType(A.Lit, U)) {
        if (auto *BL = dyn_cast<BoolLitExpr>(A.Lit)) {
          Key = BL->Value;
          Spelling = BL->Value ? "true" : "false";
        } else if (auto V = evalConstInt(A.Lit)) {
          Key = static_cast<uint64_t>(*V);
          Spelling = std::to_string(*V);
        } else if (auto *IL = dyn_cast<IntLitExpr>(ignoreParens(A.Lit))) {
          // Past the largest `i64`.
          Key = IL->Value;
          Spelling = std::to_string(IL->Value);
        } else if (auto *Neg = dyn_cast<UnaryExpr>(ignoreParens(A.Lit));
                   Neg && Neg->Op == UnaryOp::Neg &&
                   isa<IntLitExpr>(ignoreParens(Neg->Sub))) {
          // The smallest `i64`.
          uint64_t Abs = cast<IntLitExpr>(ignoreParens(Neg->Sub))->Value;
          Key = 0 - Abs;
          Spelling = "-" + std::to_string(Abs);
        }
      }
      break;
    case Arm::Variant: {
      if (!Ok)
        break;
      if (!D) {
        Diags.error(A.Loc, "a value of type " + quote(U) +
                               " is matched with literals and '_', not with "
                               "a variant");
        break;
      }
      if (A.Qualifier != EName) {
        Diags.error(A.Loc, "expected a variant of '" + EName + "', found '" +
                               A.Qualifier + "::" + A.Name + "'");
        break;
      }
      int Index = D->findVariant(A.Name);
      if (Index < 0) {
        Diags.error(A.NameLoc,
                    "no variant '" + A.Name + "' in enum '" + EName + "'");
        break;
      }
      A.Index = Index;
      Key = Index;
      Spelling = (EName + "::" + A.Name).str();
      const EnumDecl::Variant &V = D->Variants[Index];
      size_t N = V.Payload.size();
      if (A.Bindings.size() != N || (N == 0 && A.HasParens)) {
        if (N == 0)
          Diags.error(A.NameLoc, "variant '" + A.Name + "' of '" + EName +
                                     "' carries no value: write '" + EName +
                                     "::" + A.Name + "'");
        else
          Diags.error(A.NameLoc,
                      "variant '" + A.Name + "' of '" + EName + "' carries " +
                          Twine(N) + (N == 1 ? " value" : " values") +
                          ": the pattern names " +
                          (N == 1 ? "it" : "each of them") + ", or puts '_'");
        Diags.note(V.Loc, "declared here");
        Key.reset();
        break;
      }
      std::set<llvm::StringRef> Names;
      for (size_t I = 0; I != N; ++I) {
        MatchStmt::Binding &B = A.Bindings[I];
        if (B.Name == "_")
          continue;
        if (!Names.insert(B.Name).second) {
          Diags.error(B.Loc, "'" + B.Name +
                                 "' names two values of the "
                                 "pattern");
          continue;
        }
        Type *P = V.Payload[I];
        // A name is the value, or refers to it in the subject; a reference
        // the variant carries is taken as it is.
        Type *Ty =
            M->Mode == MatchStmt::ByValue || P->isReference() || P->isError()
                ? P
                : Ctx.getReference(P, M->Mode == MatchStmt::ByMutRef);
        M->Consumes |= M->Mode == MatchStmt::ByValue && P->isMoveOnly();
        B.Var = Ctx.make<VarDecl>(B.Loc, B.Name, nullptr, nullptr);
        B.Var->Ty = Ty;
        B.Var->Mutable = false;
        Vars.push_back(B.Var);
      }
      break;
    }
    }
    // The names of a wrong pattern: the body is not wrong for them.
    if (A.K == Arm::Variant && !Key) {
      Wrong = true;
      for (MatchStmt::Binding &B : A.Bindings)
        if (B.Name != "_" && !B.Var) {
          B.Var = Ctx.make<VarDecl>(B.Loc, B.Name, nullptr, nullptr);
          B.Var->Ty = Ctx.getError();
          Vars.push_back(B.Var);
        }
    }
    if (Key && Ok) {
      auto [It, Inserted] = Seen.emplace(*Key, &A);
      if (!Inserted) {
        Diags.error(A.Loc, "'" + Spelling + "' is matched twice");
        Diags.note(It->second->Loc, "the first arm is here");
      }
    }
    // In the arm of a literal, a value parameter is that number: a view
    // of that rank is indexed there.
    TypeMap Outer = Refined;
    if (M->OnParam && A.K == Arm::Literal && Key && Ok) {
      for (auto &[P, V] : Refined)
        V = Ctx.substitute(
            V,
            TypeMap{{M->OnParam, Ctx.getConstInt(static_cast<int64_t>(*Key))}});
      Refined[M->OnParam] = Ctx.getConstInt(static_cast<int64_t>(*Key));
      A.Refines = true;
      A.Number = static_cast<int64_t>(*Key);
    }
    Scopes.emplace_back();
    for (VarDecl *V : Vars)
      declareVar(V);
    checkBlock(A.Body);
    Scopes.pop_back();
    Refined = std::move(Outer);
  }
  if (U->isError() || CatchAll || Wrong)
    return;
  // Each value has an arm (plan §3.12).
  if (D) {
    std::string Missing;
    unsigned Count = 0;
    for (size_t I = 0; I != D->Variants.size(); ++I)
      if (!Seen.count(I)) {
        Missing += (Count++ ? ", '" : "'") + EName.str() +
                   "::" + D->Variants[I].Name.str() + "'";
      }
    if (Count)
      Diags.error(M->Loc, "this match has no arm for " + Missing + ": add " +
                              (Count == 1 ? "it" : "them") + ", or a '_' arm");
  } else if (U->isBool()) {
    if (!Seen.count(0) || !Seen.count(1))
      Diags.error(M->Loc, Twine("this match has no arm for '") +
                              (!Seen.count(1) ? "true" : "false") +
                              "': add it, or a '_' arm");
  } else {
    Diags.error(M->Loc, "a match on a value of type " + quote(U) +
                            " needs a '_' arm: the literals cannot cover "
                            "every value");
  }
}

/// Whether \p A updates a variable of a `reduce` around, in the one form
/// its operation allows (plan §3.13); notes then the uses of the name that
/// are part of the update. An error when the form is another one.
bool Sema::checkReduceUpdate(AssignExpr *A) {
  auto *N = dyn_cast<NameExpr>(ignoreParens(A->LHS));
  VarDecl *V = N ? lookupVar(N->Name) : nullptr;
  auto It = V ? ReduceVars.find(V) : ReduceVars.end();
  if (It == ReduceVars.end())
    return false;
  ReduceOp Op = It->second;
  auto IsV = [&](Expr *E) {
    auto *EN = dyn_cast<NameExpr>(ignoreParens(E));
    return EN && lookupVar(EN->Name) == V;
  };
  const Expr *Second = nullptr;
  bool Ok = false;
  switch (Op) {
  case ReduceOp::Add:
    Ok = A->HasOp && (A->Op == BinaryOp::Add || A->Op == BinaryOp::Sub);
    break;
  case ReduceOp::Mul:
    Ok = A->HasOp && A->Op == BinaryOp::Mul;
    break;
  case ReduceOp::And:
    Ok = A->HasOp && A->Op == BinaryOp::BitAnd;
    break;
  case ReduceOp::Or:
    Ok = A->HasOp && A->Op == BinaryOp::BitOr;
    break;
  case ReduceOp::Xor:
    Ok = A->HasOp && A->Op == BinaryOp::BitXor;
    break;
  case ReduceOp::Min:
  case ReduceOp::Max: {
    auto *C = dyn_cast<CallExpr>(ignoreParens(A->RHS));
    auto *Callee = C ? dyn_cast<NameExpr>(C->Callee) : nullptr;
    if (!A->HasOp && Callee && Callee->Name == getSpelling(Op) &&
        C->Args.size() == 2 && IsV(C->Args[0]) != IsV(C->Args[1])) {
      Ok = true;
      Second = ignoreParens(C->Args[IsV(C->Args[0]) ? 0 : 1]);
    }
    break;
  }
  case ReduceOp::LogAnd:
  case ReduceOp::LogOr: {
    auto *B = dyn_cast<BinaryExpr>(ignoreParens(A->RHS));
    if (!A->HasOp && B && IsV(B->LHS) &&
        B->Op ==
            (Op == ReduceOp::LogAnd ? BinaryOp::LogAnd : BinaryOp::LogOr)) {
      Ok = true;
      Second = ignoreParens(B->LHS);
    }
    break;
  }
  }
  if (!Ok) {
    Diags.error(A->Loc, "in a loop that reduces it with '" +
                            Twine(getSpelling(Op)) + "', '" + V->Name +
                            "' is only updated as '" + reduceForm(Op, V->Name) +
                            "'");
    // The uses are reported once.
    ReduceVars.erase(It);
    return false;
  }
  ReduceUses.insert(ignoreParens(A->LHS));
  if (Second)
    ReduceUses.insert(Second);
  A->Reduce = true;
  return true;
}

/// `m = min(m, x)` reduces only with the `min` of the language.
void Sema::checkReduceCall(AssignExpr *A) {
  auto *C = dyn_cast<CallExpr>(ignoreParens(A->RHS));
  if (!C || A->HasOp || A->RHS->Ty->isError())
    return;
  if (C->Builtin != BuiltinFn::Math ||
      (C->Math != MathFn::Min && C->Math != MathFn::Max)) {
    Diags.error(C->Loc, "the update of a reduction variable calls the "
                        "'min' or the 'max' of the language");
    A->Reduce = false;
  }
}

void Sema::checkFor(ForStmt *F, size_t IterIndex) {
  if (IterIndex == F->Iters.size()) {
    // The ranges are evaluated before the loop: they read the variables
    // of the reduction as any other.
    auto Saved = ReduceVars;
    if (F->HasReduce) {
      for (ForStmt::Reduction &R : F->Reductions) {
        VarDecl *V = lookupVar(R.Name);
        if (Ctx.isCompletion(R.Name))
          offerVariables();
        if (!V) {
          Diags.error(R.Loc, "use of undeclared identifier '" + R.Name + "'");
          continue;
        }
        R.Var = V;
        if (Ctx.isQueried(R.Loc))
          noteVariable(V);
        Type *T = V->Ty;
        if (T->isError())
          continue;
        bool Fits = true;
        switch (R.Op) {
        case ReduceOp::Add:
        case ReduceOp::Mul:
          // Any type that has the operator; reassociated when it is the
          // one of the language.
          Fits = !T->isReference() && !T->isBool();
          break;
        case ReduceOp::Min:
        case ReduceOp::Max:
          Fits = T->isNumeric() || isNumberParam(T);
          break;
        case ReduceOp::And:
        case ReduceOp::Or:
        case ReduceOp::Xor:
          Fits = T->isInteger();
          break;
        case ReduceOp::LogAnd:
        case ReduceOp::LogOr:
          Fits = T->isBool();
          break;
        }
        if (!Fits)
          Diags.error(R.Loc, "'" + R.Name + "' is a " + quote(T) +
                                 ": it cannot be reduced with '" +
                                 getSpelling(R.Op) + "'");
        else if (!V->Mutable)
          Diags.error(R.Loc, "the reduction variable '" + R.Name +
                                 "' is not declared 'mut'");
        else if (ReduceVars.count(V) && !Saved.count(V))
          Diags.error(R.Loc, "'" + R.Name +
                                 "' is named twice in the reductions of "
                                 "this loop");
        else if (ReduceVars.count(V))
          Diags.error(R.Loc, "'" + R.Name +
                                 "' is already the reduction variable of a "
                                 "loop around this one");
        else
          ReduceVars[V] = R.Op;
        // By an operator of the program: each thread can have a part of
        // its own when the type has a neutral value, its `zero()` for `+`
        // and its `one()` for `*`, as `sum` and `product` start from.
        bool Arith = R.Op == ReduceOp::Add || R.Op == ReduceOp::Mul;
        if (Fits && F->IsParallel && Arith && !T->isNumeric() &&
            !T->isMoveOnly() && !isa<DescriptorType>(T)) {
          llvm::StringRef Name = R.Op == ReduceOp::Add ? "zero" : "one";
          auto *AT = dyn_cast<AssocType>(T);
          std::vector<FunctionDecl *> Neutrals =
              isa<TypeParamType>(T) || AT
                  ? slotsNamed(Name,
                               AT ? AT->getRoot() : cast<TypeParamType>(T),
                               true, T)
                  : associatedFor(T, Name, R.Loc);
          llvm::erase_if(Neutrals, [&](const FunctionDecl *Z) {
            return !Z->Params.empty() || Z->Ty->getResult() != T;
          });
          auto *Whole = Ctx.make<NameExpr>(R.Loc, "whole");
          auto *Part = Ctx.make<NameExpr>(R.Loc, "part");
          Whole->Ty = Part->Ty = T;
          FunctionDecl *Op = nullptr;
          std::vector<Type *> OpArgs;
          if (Neutrals.size() == 1 &&
              checkOperator(R.Loc, R.Op == ReduceOp::Add ? "+" : "*",
                            {Whole, Part}, Op, OpArgs,
                            /*Diagnose=*/false) == T &&
              Op) {
            R.Neutral = Neutrals[0];
            R.Combine = Op;
            R.CombineTypeArgs = std::move(OpArgs);
          }
        }
      }
    }
    ++LoopDepth;
    if (F->IsParallel) {
      ParallelFrame Frame;
      Frame.Depth = LoopDepth;
      for (const ForStmt::Reduction &R : F->Reductions)
        if (R.Var)
          Frame.Reductions.insert(R.Var);
      ParallelFrames.push_back(std::move(Frame));
    }
    if (F->IsParallel || F->HasReduce)
      WholeLoops.push_back(
          {LoopDepth, F->IsParallel ? "parallel for" : "reduce(...) for"});
    bool OverElements = !F->Iters.empty() && F->Iters[0].Elements;
    if (OverElements)
      ElementLoops.push_back({LoopDepth, F});
    checkBlock(F->Body);
    if (OverElements)
      ElementLoops.pop_back();
    if (F->IsParallel || F->HasReduce)
      WholeLoops.pop_back();
    if (F->IsParallel)
      ParallelFrames.pop_back();
    --LoopDepth;
    ReduceVars = std::move(Saved);
    return;
  }
  ForStmt::Iter &It = F->Iters[IterIndex];
  // The first range is evaluated once, ahead of the loop: so are its
  // `try`. An inner one is evaluated at each turn of the loops around.
  std::optional<TryScope> Tries;
  if (IterIndex == 0)
    Tries.emplace(*this);
  if (It.Elements) {
    // The variable is a copy of each element: nothing is written through
    // it.
    FusedRead = ignoreParens(It.Lo);
    Type *T = check(It.Lo, nullptr);
    auto *D = dyn_cast<DescriptorType>(stripReferences(T));
    Type *Elem = D ? D->getElement() : Ctx.getError();
    if (!D && !T->isError())
      Diags.error(It.Lo->Loc, "'for " + It.Var->Name +
                                  " in' is followed by a range, 'a..b', or "
                                  "by an 'Array' or a 'View' whose elements "
                                  "it visits; found " +
                                  quote(T));
    else if (D && inConst())
      Diags.error(F->Loc, Twine("a loop over the elements of an array is "
                                "not supported in ") +
                              constContext());
    else if (D && isa<HeapArrayType>(T) &&
             classifyPlace(It.Lo) == PlaceKind::NotPlace) {
      Diags.error(It.Lo->Loc, "cannot visit the elements of a temporary "
                              "array: give it a name first");
      Elem = Ctx.getError();
    }
    // Each element is copied into the variable.
    if (!Elem->isError() && Elem->isMoveOnly()) {
      Diags.error(It.Lo->Loc, "'for " + It.Var->Name +
                                  " in' copies each element, and a value of "
                                  "type " +
                                  quote(Elem) +
                                  " is moved: the type needs 'Copy'");
      Elem = Ctx.getError();
    }
    It.Var->Ty = Elem;
    It.Var->Mutable = false;
    if (Tries)
      Tries->finish(It.Lo);
    Scopes.emplace_back();
    declareVar(It.Var);
    checkFor(F, IterIndex + 1);
    Scopes.pop_back();
    return;
  }
  expectType(It.Lo, Ctx.getISize());
  expectType(It.Hi, Ctx.getISize());
  if (It.Step) {
    expectType(It.Step, Ctx.getISize());
    if (evalConstInt(It.Step) == std::optional<int64_t>(0))
      Diags.error(It.Step->Loc, "loop step cannot be zero");
  }
  if (Tries)
    Tries->finish({It.Lo, It.Hi, It.Step});
  It.Var->Ty = Ctx.getISize();
  It.Var->Mutable = false;
  It.Var->IsLoopVar = true;
  for (size_t J = 0; J != IterIndex; ++J)
    if (F->Iters[J].Var->Name == It.Var->Name) {
      Diags.error(It.Var->Loc, "two indices of the same loop are named '" +
                                   It.Var->Name + "'");
      break;
    }
  Scopes.emplace_back();
  declareVar(It.Var);
  checkFor(F, IterIndex + 1);
  Scopes.pop_back();
}
