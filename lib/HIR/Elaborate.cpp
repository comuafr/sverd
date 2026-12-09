//===- Elaborate.cpp - Moves and destructions -----------------------------===//
//
// Elaboration of the ownership rules (plan §3.5, §6.3). One walk over the
// structured HIR of each function:
//
//  - follows, for every local of a move-only type, whether it holds a value
//    (Init), has been moved from (Moved), or either depending on the path
//    taken (Maybe);
//  - reports the use of a local that may have been moved, and the moves
//    that v1 does not allow (out of a reference, a field or an element);
//  - inserts the `drop` of every local that still holds a value where its
//    scope ends: end of block, `return`, `break`, `continue`. A local in
//    the Maybe state gets a drop flag, tested at run time.
//
// Loops are walked until the state at their head is stable; the tree is
// only modified during the last walk.
//
//===----------------------------------------------------------------------===//
#include "sverd/HIR/HIR.h"
#include <set>

using llvm::cast;
using llvm::dyn_cast;
using llvm::isa;

namespace sverd {
namespace hir {
namespace {

enum class Init : uint8_t { Yes, Moved, Maybe };

struct VarState {
  Init I = Init::Yes;
  SourceLoc MovedAt;
};

struct State {
  /// Control does not reach this point.
  bool Dead = false;
  std::map<Local *, VarState> Vars;

  bool operator==(const State &O) const {
    if (Dead != O.Dead || Vars.size() != O.Vars.size())
      return false;
    for (const auto &[L, V] : Vars) {
      auto It = O.Vars.find(L);
      if (It == O.Vars.end() || It->second.I != V.I)
        return false;
    }
    return true;
  }
};

/// State where two paths meet.
State merge(const State &A, const State &B) {
  if (A.Dead)
    return B;
  if (B.Dead)
    return A;
  State R;
  for (const auto &[L, VA] : A.Vars) {
    auto It = B.Vars.find(L);
    if (It == B.Vars.end())
      continue; // out of scope on one side
    const VarState &VB = It->second;
    VarState V = VA.I != Init::Yes ? VA : VB;
    if (VA.I != VB.I)
      V.I = Init::Maybe;
    R.Vars[L] = V;
  }
  return R;
}

class Elaborator {
  ASTContext &Ctx;
  DiagnosticEngine &Diags;
  Function *F = nullptr;
  /// The current walk is the last one: report and modify.
  bool Final = true;
  State S;
  /// Move-only locals of each open scope, in declaration order.
  std::vector<std::vector<Local *>> Scopes;
  struct Loop {
    size_t Depth; // number of scopes open outside the loop body
    std::vector<State> Breaks, Continues;
  };
  std::vector<Loop> Loops;
  std::set<unsigned> Reported;

  void error(SourceLoc Loc, const llvm::Twine &Message) {
    if (Final && !S.Dead && Reported.insert(Loc.Offset).second)
      Diags.error(Loc, Message);
  }

  Local *makeLocal(llvm::StringRef Name, Type *Ty, bool Mutable) {
    auto *L = Ctx.make<Local>();
    L->Id = F->Locals.size();
    L->Name = Name;
    L->Ty = Ty;
    L->Mutable = Mutable;
    L->IsParam = false;
    L->MayAlias = false;
    F->Locals.push_back(L);
    return L;
  }

  void ensureFlag(Local *L) {
    if (!L->DropFlag)
      L->DropFlag = makeLocal(Ctx.intern((L->Name + ".live").str()),
                              Ctx.getBool(), /*Mutable=*/true);
  }

  //===--------------------------------------------------------------------===//
  // Expressions
  //===--------------------------------------------------------------------===//

  void use(Local *L, SourceLoc Loc) {
    auto It = S.Vars.find(L);
    if (It == S.Vars.end() || It->second.I == Init::Yes || S.Dead || !Final)
      return;
    if (!Reported.insert(Loc.Offset).second)
      return;
    Diags.error(Loc, "use of '" + L->Name + "' after it was moved");
    Diags.note(It->second.MovedAt, It->second.I == Init::Moved
                                       ? "moved here"
                                       : "moved here on some paths");
  }

  void place(Expr *E) {
    switch (E->getKind()) {
    case Expr::EK_Local:
      use(cast<LocalExpr>(E)->L, E->Loc);
      return;
    case Expr::EK_Field:
      place(cast<FieldExpr>(E)->Base);
      return;
    case Expr::EK_Index:
      place(cast<IndexExpr>(E)->Base);
      value(cast<IndexExpr>(E)->Index);
      return;
    case Expr::EK_Element:
      container(cast<ElementExpr>(E)->Base);
      values(cast<ElementExpr>(E)->Indices);
      return;
    case Expr::EK_Deref:
      value(cast<DerefExpr>(E)->Ref);
      return;
    case Expr::EK_Materialize:
      value(cast<MaterializeExpr>(E)->Value);
      if (E->Ty->isMoveOnly())
        error(E->Loc, "using a temporary of the move-only type '" +
                          E->Ty->str() +
                          "' in place is not supported yet; bind it to a "
                          "variable first");
      return;
    default:
      llvm_unreachable("not a place");
    }
  }

  /// The base of an element access: an array is used in place, a view is
  /// a value.
  void container(Expr *E) {
    if (isa<ViewType>(E->Ty))
      value(E);
    else
      place(E);
  }

  void move(CopyExpr *E) {
    auto *LE = dyn_cast<LocalExpr>(E->Place);
    if (!LE) {
      place(E->Place);
      const char *From = isa<DerefExpr>(E->Place)   ? "a reference"
                         : isa<FieldExpr>(E->Place) ? "a field"
                                                    : "an array element";
      error(E->Loc, llvm::Twine("cannot move a value of type '") +
                        E->Ty->str() + "' out of " + From);
      return;
    }
    use(LE->L, E->Loc);
    if (!S.Dead)
      S.Vars[LE->L] = {Init::Moved, E->Loc};
  }

  void values(const std::vector<Expr *> &List) {
    for (Expr *E : List)
      value(E);
  }

  void value(Expr *E) {
    switch (E->getKind()) {
    case Expr::EK_IntLit:
    case Expr::EK_FloatLit:
    case Expr::EK_BoolLit:
    case Expr::EK_StringLit:
    case Expr::EK_EnumLit:
      return;
    case Expr::EK_Copy:
      if (cast<CopyExpr>(E)->IsMove)
        move(cast<CopyExpr>(E));
      else
        place(cast<CopyExpr>(E)->Place);
      return;
    case Expr::EK_AddrOf:
      place(cast<AddrOfExpr>(E)->Place);
      return;
    case Expr::EK_Unary:
      value(cast<UnaryExpr>(E)->Sub);
      return;
    case Expr::EK_Binary: {
      auto *B = cast<BinaryExpr>(E);
      value(B->LHS);
      if (!isLogical(B->Op)) {
        value(B->RHS);
        return;
      }
      // The right operand may not run.
      State Skipped = S;
      value(B->RHS);
      S = merge(Skipped, S);
      return;
    }
    case Expr::EK_Cast:
      value(cast<CastExpr>(E)->Sub);
      return;
    case Expr::EK_Coerce:
      value(cast<CoerceExpr>(E)->Sub);
      return;
    case Expr::EK_Call:
      values(cast<CallExpr>(E)->Args);
      return;
    case Expr::EK_CallIndirect:
      value(cast<CallIndirectExpr>(E)->Callee);
      values(cast<CallIndirectExpr>(E)->Args);
      return;
    case Expr::EK_FnAddr:
      return;
    case Expr::EK_Select: {
      auto *Sel = cast<SelectExpr>(E);
      value(Sel->Cond);
      State Before = S;
      value(Sel->Then);
      State AfterThen = S;
      S = Before;
      value(Sel->Else);
      S = merge(AfterThen, S);
      return;
    }
    case Expr::EK_ArrayLit:
      values(cast<ArrayLitExpr>(E)->Elements);
      return;
    case Expr::EK_ArrayRepeat:
      value(cast<ArrayRepeatExpr>(E)->Value);
      if (E->Ty->isMoveOnly() && cast<ArrayType>(E->Ty)->getSize() != 1)
        error(E->Loc, "cannot repeat a value of the move-only type '" +
                          cast<ArrayType>(E->Ty)->getElement()->str() + "'");
      return;
    case Expr::EK_StructLit:
      values(cast<StructLitExpr>(E)->Fields);
      return;
    case Expr::EK_BoundsCheck:
      value(cast<BoundsCheckExpr>(E)->Index);
      return;
    case Expr::EK_Math:
      values(cast<MathExpr>(E)->Args);
      return;
    case Expr::EK_ArrayNew:
      values(cast<ArrayNewExpr>(E)->Extents);
      return;
    case Expr::EK_ViewOf:
      place(cast<ViewOfExpr>(E)->Array);
      return;
    case Expr::EK_Subview:
      container(cast<SubviewExpr>(E)->Base);
      for (const SubviewExpr::Dim &D : cast<SubviewExpr>(E)->Dims)
        for (Expr *X : {D.Lo, D.Hi})
          if (X)
            value(X);
      return;
    case Expr::EK_Extent:
      container(cast<ExtentExpr>(E)->Base);
      if (cast<ExtentExpr>(E)->Dim)
        value(cast<ExtentExpr>(E)->Dim);
      return;
    case Expr::EK_Panic:
      value(cast<PanicExpr>(E)->Message);
      return;
    default:
      llvm_unreachable("a place used as a value");
    }
  }

  //===--------------------------------------------------------------------===//
  // Statements
  //===--------------------------------------------------------------------===//

  /// Appends the drops of the locals of scopes [\p From, end) that still
  /// hold a value, innermost scope first and in reverse declaration order.
  void dropScopes(size_t From, std::vector<Stmt *> &Out, SourceLoc Loc) {
    if (S.Dead)
      return;
    for (size_t D = Scopes.size(); D-- > From;)
      for (auto It = Scopes[D].rbegin(), E = Scopes[D].rend(); It != E; ++It) {
        Local *L = *It;
        Init I = S.Vars[L].I;
        if (I == Init::Moved || !Final)
          continue;
        if (I == Init::Maybe)
          ensureFlag(L);
        Out.push_back(Ctx.make<DropStmt>(L, I == Init::Maybe, Loc));
      }
  }

  /// The state as seen from outside the scopes [\p From, end).
  State leaving(size_t From) const {
    State R = S;
    for (size_t D = From; D < Scopes.size(); ++D)
      for (Local *L : Scopes[D])
        R.Vars.erase(L);
    return R;
  }

  void declare(Local *L) {
    if (!L->Ty->isMoveOnly())
      return;
    Scopes.back().push_back(L);
    S.Vars[L] = VarState();
  }

  void block(BlockStmt *B, const std::vector<Local *> &Params = {}) {
    Scopes.emplace_back();
    for (Local *P : Params)
      declare(P);
    std::vector<Stmt *> Out;
    for (Stmt *St : B->Stmts)
      stmt(St, Out);
    dropScopes(Scopes.size() - 1, Out, B->Loc);
    S = leaving(Scopes.size() - 1);
    Scopes.pop_back();
    if (Final)
      B->Stmts = std::move(Out);
  }

  /// Walks a loop body until the state at the head of the loop is stable.
  /// \p Cond is the condition of a `while`, evaluated before each
  /// iteration; a `for` has none and may run zero times.
  void loop(Expr *Cond, BlockStmt *Body) {
    const State Entry = S;
    const bool WasFinal = Final;
    State Head = Entry;
    for (bool Last = false;;) {
      Final = Last && WasFinal;
      S = Head;
      if (Cond)
        value(Cond);
      State Exit = S;
      Loops.push_back({Scopes.size(), {}, {}});
      block(Body);
      Loop L = std::move(Loops.back());
      Loops.pop_back();
      State Back = S;
      for (const State &C : L.Continues)
        Back = merge(Back, C);
      if (Last) {
        for (const State &Br : L.Breaks)
          Exit = merge(Exit, Br);
        S = Exit;
        break;
      }
      State NewHead = merge(Entry, Back);
      if (NewHead == Head)
        Last = true;
      else
        Head = NewHead;
    }
    Final = WasFinal;
  }

  void stmt(Stmt *St, std::vector<Stmt *> &Out) {
    switch (St->getKind()) {
    case Stmt::SK_Block:
      block(cast<BlockStmt>(St));
      break;
    case Stmt::SK_Let: {
      auto *L = cast<LetStmt>(St);
      value(L->Init);
      declare(L->L);
      break;
    }
    case Stmt::SK_Assign: {
      auto *A = cast<AssignStmt>(St);
      value(A->Value);
      if (!A->Place->Ty->isMoveOnly()) {
        place(A->Place);
        break;
      }
      // The value the place held is destroyed first, if it is still there.
      if (auto *LE = dyn_cast<LocalExpr>(A->Place)) {
        Init Old = S.Vars[LE->L].I;
        if (Final) {
          if (Old == Init::Maybe)
            ensureFlag(LE->L);
          A->DropOld = Old == Init::Yes     ? AssignStmt::DO_Yes
                       : Old == Init::Moved ? AssignStmt::DO_No
                                            : AssignStmt::DO_IfLive;
        }
        if (!S.Dead)
          S.Vars[LE->L] = VarState();
      } else {
        place(A->Place);
        if (Final)
          A->DropOld = AssignStmt::DO_Yes;
      }
      break;
    }
    case Stmt::SK_Expr: {
      auto *ES = cast<ExprStmt>(St);
      value(ES->E);
      if (isa<PanicExpr>(ES->E)) {
        Out.push_back(St);
        S.Dead = true;
        return;
      }
      // A move-only result that nobody takes is destroyed at once.
      if (ES->E->Ty->isMoveOnly() && Final) {
        Local *Tmp = makeLocal("unused", ES->E->Ty, /*Mutable=*/false);
        Out.push_back(Ctx.make<LetStmt>(Tmp, ES->E, St->Loc));
        Out.push_back(Ctx.make<DropStmt>(Tmp, false, St->Loc));
        return;
      }
      break;
    }
    case Stmt::SK_If: {
      auto *I = cast<IfStmt>(St);
      value(I->Cond);
      State Before = S;
      block(I->Then);
      State AfterThen = S;
      S = Before;
      if (I->Else)
        block(I->Else);
      S = merge(AfterThen, S);
      break;
    }
    case Stmt::SK_While:
      loop(cast<WhileStmt>(St)->Cond, cast<WhileStmt>(St)->Body);
      break;
    case Stmt::SK_For: {
      auto *L = cast<ForStmt>(St);
      value(L->Lo);
      value(L->Hi);
      value(L->Step);
      loop(nullptr, L->Body);
      break;
    }
    case Stmt::SK_Break:
    case Stmt::SK_Continue: {
      Loop &L = Loops.back();
      dropScopes(L.Depth, Out, St->Loc);
      if (!S.Dead)
        (isa<BreakStmt>(St) ? L.Breaks : L.Continues)
            .push_back(leaving(L.Depth));
      Out.push_back(St);
      S.Dead = true;
      return;
    }
    case Stmt::SK_Return: {
      auto *R = cast<ReturnStmt>(St);
      if (R->Value)
        value(R->Value);
      std::vector<Stmt *> Drops;
      dropScopes(0, Drops, St->Loc);
      // The result is computed before the locals are destroyed, since it
      // may read them: keep it in a temporary meanwhile.
      bool Simple = !R->Value || isa<IntLitExpr>(R->Value) ||
                    isa<FloatLitExpr>(R->Value) || isa<BoolLitExpr>(R->Value) ||
                    (isa<CopyExpr>(R->Value) &&
                     isa<LocalExpr>(cast<CopyExpr>(R->Value)->Place));
      if (!Drops.empty() && !Simple) {
        Local *Tmp = makeLocal("result", R->Value->Ty, /*Mutable=*/false);
        Out.push_back(Ctx.make<LetStmt>(Tmp, R->Value, St->Loc));
        R->Value =
            Ctx.make<CopyExpr>(Ctx.make<LocalExpr>(Tmp, St->Loc), St->Loc);
      }
      Out.insert(Out.end(), Drops.begin(), Drops.end());
      Out.push_back(St);
      S.Dead = true;
      return;
    }
    case Stmt::SK_Drop:
    case Stmt::SK_AliasCheck:
      break;
    }
    Out.push_back(St);
  }

public:
  Elaborator(ASTContext &Ctx, DiagnosticEngine &Diags)
      : Ctx(Ctx), Diags(Diags) {}

  void run(Function *Fn) {
    F = Fn;
    S = State();
    Scopes.clear();
    Loops.clear();
    // A parameter passed by value belongs to the function.
    block(F->Body, F->Params);
  }
};

} // namespace

bool elaborate(Module &M, ASTContext &Ctx, DiagnosticEngine &Diags) {
  unsigned Before = Diags.getNumErrors();
  Elaborator E(Ctx, Diags);
  for (Function *F : M.Functions)
    if (F->Body)
      E.run(F);
  return Diags.getNumErrors() == Before;
}

} // namespace hir
} // namespace sverd
