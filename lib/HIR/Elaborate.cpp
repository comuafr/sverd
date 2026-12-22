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
// The same walk applies the guardrails of plan §3.4 on references and
// views. Every local whose type holds a reference or a view has a set of
// roots: the variables whose memory it may point into, or, for what a
// parameter was given, the memory of the caller. The walk reports
//
//  1. two arguments of a call that share a root, one of them being
//     mutable, unless they are provably disjoint or the call is `unsafe`;
//  2. the return of a reference or view into a local variable, and its
//     storage in memory that outlives the function;
//  3. the use of a reference or view after what it points into was moved,
//     assigned or went out of scope.
//
// Loops are walked until the state at their head is stable; the tree is
// only modified during the last walk.
//
//===----------------------------------------------------------------------===//
#include "sverd/HIR/HIR.h"
#include <set>
#include <tuple>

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

/// Memory a reference or a view may point into.
struct Root {
  enum Kind : uint8_t {
    Storage, // the variable L itself, or what it owns
    Pointee, // what the parameter L was given: memory of the caller
    Temp,    // a temporary
    Dead,    // L, which is no longer there
  };
  Local *L;
  Kind K;
  /// The halves of `split_at` results the memory was reached through:
  /// for each, the variable that holds the `Split` and which of its two
  /// fields. Two roots that went through different halves of the same
  /// `Split` have nothing in common.
  std::vector<std::pair<unsigned, unsigned>> Halves = {};
  /// For a Pointee: reached by reading a reference or a view held in what
  /// the parameter was given, not that memory itself. Nothing but the rule
  /// against values that hold views of themselves tells them apart.
  bool Held = false;

  bool operator<(const Root &O) const {
    unsigned A = L ? L->Id + 1 : 0, B = O.L ? O.L->Id + 1 : 0;
    return std::tie(A, K, Halves, Held) < std::tie(B, O.K, O.Halves, O.Held);
  }
  bool operator==(const Root &O) const {
    return L == O.L && K == O.K && Halves == O.Halves && Held == O.Held;
  }
  /// The same memory as far as the variable goes.
  bool sameBase(const Root &O) const { return L == O.L && K == O.K; }
  bool mayOverlap(const Root &O) const {
    if (!sameBase(O))
      return false;
    for (const auto &[Holder, Side] : Halves)
      for (const auto &[OtherHolder, OtherSide] : O.Halves)
        if (Holder == OtherHolder && Side != OtherSide)
          return false;
    return true;
  }
};
using RootSet = std::set<Root>;

struct State {
  /// Control does not reach this point.
  bool Dead = false;
  std::map<Local *, VarState> Vars;
  /// For each local whose type holds a reference or a view.
  std::map<Local *, RootSet> Roots;
  /// Pairs of variables whose views are known to have nothing in common
  /// although their roots say otherwise: two views that were apart, then
  /// exchanged by `swap` (the two buffers of an iteration). Lower
  /// identifier first.
  std::set<std::pair<Local *, Local *>> Apart;

  static std::pair<Local *, Local *> pairOf(Local *A, Local *B) {
    return A->Id < B->Id ? std::pair(A, B) : std::pair(B, A);
  }
  /// Whether what \p A and \p B hold has nothing in common.
  bool apart(Local *A, Local *B) const {
    if (Apart.count(pairOf(A, B)))
      return true;
    auto IA = Roots.find(A), IB = Roots.find(B);
    if (IA == Roots.end() || IB == Roots.end())
      return false;
    for (const Root &X : IA->second)
      for (const Root &Y : IB->second)
        if (X.K == Root::Dead || Y.K == Root::Dead || X.K == Root::Temp ||
            Y.K == Root::Temp || X.mayOverlap(Y))
          return false;
    return true;
  }
  void forget(Local *L) {
    for (auto It = Apart.begin(); It != Apart.end();)
      It = It->first == L || It->second == L ? Apart.erase(It) : std::next(It);
  }

  bool operator==(const State &O) const {
    if (Dead != O.Dead || Vars.size() != O.Vars.size() || Roots != O.Roots ||
        Apart != O.Apart)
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
  for (const auto &[L, RA] : A.Roots) {
    auto It = B.Roots.find(L);
    if (It == B.Roots.end())
      continue;
    RootSet &Set = R.Roots[L] = RA;
    Set.insert(It->second.begin(), It->second.end());
  }
  // Apart where the paths meet if apart on both, by the pair or by the
  // roots.
  for (const State *Side : {&A, &B})
    for (const auto &P : Side->Apart)
      if (A.apart(P.first, P.second) && B.apart(P.first, P.second))
        R.Apart.insert(P);
  return R;
}

/// One step of the path from a variable to the memory an argument
/// designates.
struct Step {
  enum Kind { Field, Payload, Index, Elem, Load } K;
  Expr *E;
};

/// The memory an argument designates, as a path from a variable, when it
/// has that shape.
struct Access {
  bool Known = false;
  Local *Base = nullptr;
  std::vector<Step> Steps; // from the variable outwards
  SubviewExpr *Section = nullptr;
};

Expr *stripChecks(Expr *E) {
  while (true) {
    if (auto *B = dyn_cast<BoundsCheckExpr>(E))
      E = B->Index;
    else if (auto *C = dyn_cast<CoerceExpr>(E))
      E = C->Sub;
    else
      return E;
  }
}

bool samePlace(Expr *A, Expr *B);

/// Whether two expressions are written the same way and have no effect, so
/// that they have the same value when evaluated for the same call.
bool sameExpr(Expr *A, Expr *B) {
  A = stripChecks(A);
  B = stripChecks(B);
  if (A->getKind() != B->getKind() || A->Ty != B->Ty)
    return false;
  switch (A->getKind()) {
  case Expr::EK_IntLit:
    return cast<IntLitExpr>(A)->Value == cast<IntLitExpr>(B)->Value;
  case Expr::EK_Copy:
    return !cast<CopyExpr>(A)->IsMove &&
           samePlace(cast<CopyExpr>(A)->Place, cast<CopyExpr>(B)->Place);
  case Expr::EK_Unary:
    return cast<UnaryExpr>(A)->Op == cast<UnaryExpr>(B)->Op &&
           sameExpr(cast<UnaryExpr>(A)->Sub, cast<UnaryExpr>(B)->Sub);
  case Expr::EK_Binary: {
    auto *X = cast<BinaryExpr>(A), *Y = cast<BinaryExpr>(B);
    return X->Op == Y->Op && sameExpr(X->LHS, Y->LHS) &&
           sameExpr(X->RHS, Y->RHS);
  }
  case Expr::EK_Cast:
    return sameExpr(cast<CastExpr>(A)->Sub, cast<CastExpr>(B)->Sub);
  default:
    return false;
  }
}

bool samePlace(Expr *A, Expr *B) {
  if (A->getKind() != B->getKind())
    return false;
  if (auto *L = dyn_cast<LocalExpr>(A))
    return L->L == cast<LocalExpr>(B)->L;
  if (auto *F = dyn_cast<FieldExpr>(A))
    return F->Field == cast<FieldExpr>(B)->Field &&
           samePlace(F->Base, cast<FieldExpr>(B)->Base);
  if (auto *P = dyn_cast<EnumPayloadExpr>(A))
    return P->Variant == cast<EnumPayloadExpr>(B)->Variant &&
           P->Index == cast<EnumPayloadExpr>(B)->Index &&
           samePlace(P->Base, cast<EnumPayloadExpr>(B)->Base);
  if (auto *D = dyn_cast<DerefExpr>(A))
    return sameExpr(D->Ref, cast<DerefExpr>(B)->Ref);
  return false;
}

bool constant(Expr *E, int64_t &V) {
  if (auto *I = dyn_cast<IntLitExpr>(stripChecks(E))) {
    V = int64_t(I->Value);
    return true;
  }
  return false;
}

/// Walks the place \p P down to its variable, recording the steps.
bool walkPlace(Expr *P, Access &A) {
  while (true) {
    switch (P->getKind()) {
    case Expr::EK_Local:
      A.Base = cast<LocalExpr>(P)->L;
      return true;
    case Expr::EK_Field:
      A.Steps.push_back({Step::Field, P});
      P = cast<FieldExpr>(P)->Base;
      continue;
    case Expr::EK_EnumPayload:
      A.Steps.push_back({Step::Payload, P});
      P = cast<EnumPayloadExpr>(P)->Base;
      continue;
    case Expr::EK_Index:
      A.Steps.push_back({Step::Index, P});
      P = cast<IndexExpr>(P)->Base;
      continue;
    case Expr::EK_Element: {
      A.Steps.push_back({Step::Elem, P});
      Expr *Base = cast<ElementExpr>(P)->Base;
      if (isa<ViewType>(Base->Ty)) {
        auto *C = dyn_cast<CopyExpr>(Base);
        if (!C)
          return false;
        A.Steps.push_back({Step::Load, Base});
        Base = C->Place;
      }
      P = Base;
      continue;
    }
    case Expr::EK_Deref: {
      auto *C = dyn_cast<CopyExpr>(cast<DerefExpr>(P)->Ref);
      if (!C)
        return false;
      A.Steps.push_back({Step::Load, P});
      P = C->Place;
      continue;
    }
    default:
      return false;
    }
  }
}

Access accessOf(Expr *E) {
  Access A;
  E = stripChecks(E);
  Expr *P = nullptr;
  bool Loaded = false;
  if (auto *AO = dyn_cast<AddrOfExpr>(E)) {
    P = AO->Place;
  } else if (auto *V = dyn_cast<ViewOfExpr>(E)) {
    P = V->Array;
  } else if (auto *SV = dyn_cast<SubviewExpr>(E)) {
    A.Section = SV;
    P = SV->Base;
    if (isa<ViewType>(P->Ty)) {
      auto *C = dyn_cast<CopyExpr>(P);
      if (!C)
        return A;
      P = C->Place;
      Loaded = true;
    }
  } else if (auto *C = dyn_cast<CopyExpr>(E)) {
    // A reference or a view held in a variable or a field.
    P = C->Place;
    Loaded = true;
  } else {
    return A;
  }
  if (Loaded)
    A.Steps.push_back({Step::Load, E});
  if (!walkPlace(P, A))
    return A;
  std::reverse(A.Steps.begin(), A.Steps.end());
  A.Known = true;
  return A;
}

bool sameStep(const Step &A, const Step &B) {
  if (A.K != B.K)
    return false;
  switch (A.K) {
  case Step::Field:
    return cast<FieldExpr>(A.E)->Field == cast<FieldExpr>(B.E)->Field;
  case Step::Payload:
    return cast<EnumPayloadExpr>(A.E)->Variant ==
               cast<EnumPayloadExpr>(B.E)->Variant &&
           cast<EnumPayloadExpr>(A.E)->Index ==
               cast<EnumPayloadExpr>(B.E)->Index;
  case Step::Index:
    return sameExpr(cast<IndexExpr>(A.E)->Index, cast<IndexExpr>(B.E)->Index);
  case Step::Elem: {
    auto &X = cast<ElementExpr>(A.E)->Indices;
    auto &Y = cast<ElementExpr>(B.E)->Indices;
    for (size_t I = 0; I != X.size(); ++I)
      if (!sameExpr(X[I], Y[I]))
        return false;
    return true;
  }
  case Step::Load:
    return true;
  }
  return false;
}

/// \p E as a variable part plus a constant: `k + 2` is (`k`, 2), `7` is
/// (null, 7).
struct Offset {
  Expr *Base = nullptr;
  int64_t C = 0;
};

Offset offsetOf(Expr *E) {
  E = stripChecks(E);
  Offset O;
  if (constant(E, O.C))
    return O;
  if (auto *Bin = dyn_cast<BinaryExpr>(E))
    if (int64_t C; (Bin->Op == BinaryOp::Add || Bin->Op == BinaryOp::Sub) &&
                   constant(Bin->RHS, C)) {
      O.Base = Bin->LHS;
      O.C = Bin->Op == BinaryOp::Add ? C : -C;
      return O;
    }
  O.Base = E;
  return O;
}

/// Whether \p A and \p B surely differ: two constants, or the same
/// expression plus two constants when the call is \p Stable.
bool distinctValues(Expr *A, Expr *B, bool Stable) {
  Offset X = offsetOf(A), Y = offsetOf(B);
  if (!X.Base && !Y.Base)
    return X.C != Y.C;
  return Stable && X.Base && Y.Base && sameExpr(X.Base, Y.Base) && X.C != Y.C;
}

/// Whether two different steps from the same place surely lead to
/// different memory: two fields, or two positions known to differ.
bool distinctSteps(const Step &A, const Step &B, bool Stable) {
  if (A.K != B.K)
    return false;
  switch (A.K) {
  case Step::Field:
    return cast<FieldExpr>(A.E)->Field != cast<FieldExpr>(B.E)->Field;
  case Step::Payload:
    // The variants share their memory: only two values of one are apart.
    return cast<EnumPayloadExpr>(A.E)->Variant ==
               cast<EnumPayloadExpr>(B.E)->Variant &&
           cast<EnumPayloadExpr>(A.E)->Index !=
               cast<EnumPayloadExpr>(B.E)->Index;
  case Step::Index:
    return distinctValues(cast<IndexExpr>(A.E)->Index,
                          cast<IndexExpr>(B.E)->Index, Stable);
  case Step::Elem: {
    auto &IA = cast<ElementExpr>(A.E)->Indices;
    auto &IB = cast<ElementExpr>(B.E)->Indices;
    for (size_t I = 0; I != IA.size(); ++I)
      if (distinctValues(IA[I], IB[I], Stable))
        return true;
    return false;
  }
  case Step::Load:
    return false;
  }
  return false;
}

/// Whether everything dimension \p A selects comes before what \p B
/// selects: the end of one is at most the start of the other, both
/// constants or both the same expression plus constants (`v[..k]` and
/// `v[k..]`, `v[k]` and `v[k + 1..]`, columns `j` and `j + 1`). An
/// expression has the same value twice only when the call is \p Stable.
bool before(const SubviewExpr::Dim &A, const SubviewExpr::Dim &B, bool Stable) {
  // One past the last index of A.
  Offset End;
  if (A.IsRange) {
    if (!A.Hi)
      return false;
    End = offsetOf(A.Hi);
  } else {
    End = offsetOf(A.Lo);
    ++End.C;
  }
  Offset Start;
  if (B.Lo)
    Start = offsetOf(B.Lo);
  if (!End.Base && !Start.Base)
    return End.C <= Start.C;
  return Stable && End.Base && Start.Base && sameExpr(End.Base, Start.Base) &&
         End.C <= Start.C;
}

bool disjointSections(const SubviewExpr *A, const SubviewExpr *B, bool Stable) {
  if (A->Dims.size() != B->Dims.size())
    return false;
  for (size_t I = 0; I != A->Dims.size(); ++I)
    if (before(A->Dims[I], B->Dims[I], Stable) ||
        before(B->Dims[I], A->Dims[I], Stable))
      return true;
  return false;
}

/// Whether evaluating \p E calls nothing and moves nothing: it cannot
/// change a variable another argument of the same call reads.
bool quiet(Expr *E) {
  if (!E)
    return true;
  switch (E->getKind()) {
  case Expr::EK_Local:
  case Expr::EK_IntLit:
  case Expr::EK_FloatLit:
  case Expr::EK_BoolLit:
  case Expr::EK_StringLit:
  case Expr::EK_FnAddr:
  case Expr::EK_EnumLit:
    return true;
  case Expr::EK_Field:
    return quiet(cast<FieldExpr>(E)->Base);
  case Expr::EK_Index:
    return quiet(cast<IndexExpr>(E)->Base) && quiet(cast<IndexExpr>(E)->Index);
  case Expr::EK_Element:
    return quiet(cast<ElementExpr>(E)->Base) &&
           llvm::all_of(cast<ElementExpr>(E)->Indices, quiet);
  case Expr::EK_Deref:
    return quiet(cast<DerefExpr>(E)->Ref);
  case Expr::EK_EnumPayload:
    return quiet(cast<EnumPayloadExpr>(E)->Base);
  case Expr::EK_Copy:
    return !cast<CopyExpr>(E)->IsMove && quiet(cast<CopyExpr>(E)->Place);
  case Expr::EK_AddrOf:
    return quiet(cast<AddrOfExpr>(E)->Place);
  case Expr::EK_Unary:
    return quiet(cast<UnaryExpr>(E)->Sub);
  case Expr::EK_Binary:
    return quiet(cast<BinaryExpr>(E)->LHS) && quiet(cast<BinaryExpr>(E)->RHS);
  case Expr::EK_Cast:
    return quiet(cast<CastExpr>(E)->Sub);
  case Expr::EK_Coerce:
    return quiet(cast<CoerceExpr>(E)->Sub);
  case Expr::EK_BoundsCheck:
    return quiet(cast<BoundsCheckExpr>(E)->Index);
  case Expr::EK_ViewOf:
    return quiet(cast<ViewOfExpr>(E)->Array);
  case Expr::EK_Extent:
    return quiet(cast<ExtentExpr>(E)->Base) && quiet(cast<ExtentExpr>(E)->Dim);
  case Expr::EK_EnumTag:
    return quiet(cast<EnumTagExpr>(E)->Place);
  case Expr::EK_Subview: {
    auto *V = cast<SubviewExpr>(E);
    for (const SubviewExpr::Dim &D : V->Dims)
      if (!quiet(D.Lo) || !quiet(D.Hi))
        return false;
    return quiet(V->Base);
  }
  default:
    return false;
  }
}

/// Whether the arguments \p X and \p Y of one call surely designate
/// memory with nothing in common (plan §3.4, exception to rule 1). With
/// \p Stable unset, another argument may change a variable between the
/// evaluation of the two: `v[..k]` and `v[k..]` prove nothing.
bool provablyDisjoint(Expr *X, Expr *Y, bool Stable) {
  Access A = accessOf(X), B = accessOf(Y);
  if (!A.Known || !B.Known || A.Base != B.Base)
    return false;
  size_t I = 0, N = std::min(A.Steps.size(), B.Steps.size());
  while (I != N && sameStep(A.Steps[I], B.Steps[I]))
    ++I;
  if (I == A.Steps.size() && I == B.Steps.size())
    return A.Section && B.Section &&
           disjointSections(A.Section, B.Section, Stable);
  // An element against a section of the same array: `&mut a[k]` and
  // `a[k + 1..]`.
  for (auto [P, Q] : {std::pair(&A, &B), std::pair(&B, &A)})
    if (Q->Section && I == Q->Steps.size() && P->Steps.size() == I + 1 &&
        P->Steps[I].K == Step::Elem && !P->Section) {
      auto &Idx = cast<ElementExpr>(P->Steps[I].E)->Indices;
      if (Idx.size() != Q->Section->Dims.size())
        return false;
      for (size_t D = 0; D != Idx.size(); ++D) {
        SubviewExpr::Dim One{false, Idx[D], nullptr, SourceLoc()};
        if (before(One, Q->Section->Dims[D], Stable) ||
            before(Q->Section->Dims[D], One, Stable))
          return true;
      }
      return false;
    }
  if (I == N || !distinctSteps(A.Steps[I], B.Steps[I], Stable))
    return false;
  // Past the point where they part, the paths must stay in memory the
  // variable owns: what a reference or a view found there points to could
  // be anything.
  for (const Access *P : {&A, &B})
    for (size_t J = I + 1; J < P->Steps.size(); ++J)
      if (P->Steps[J].K == Step::Load)
        return false;
  return true;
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
  /// Every local of each open scope.
  std::vector<std::vector<Local *>> Declared;
  /// Why the roots marked Dead are: for the diagnostics.
  enum class Death { Scope, Moved, Assigned };
  struct DeathInfo {
    Death Why;
    SourceLoc Loc;
  };
  mutable std::map<Local *, DeathInfo> Deaths;
  struct Loop {
    size_t Depth; // number of scopes open outside the loop body
    std::vector<State> Breaks, Continues;
  };
  std::vector<Loop> Loops;
  /// A variable of the `reduce` clause of a loop being walked, and the
  /// variables that refer to it when the loop starts. Its value is not
  /// known before the end of the loop: Sema refuses its name in the body
  /// outside of its update, and `use` refuses these variables there. What
  /// the body itself takes from them is reported where they are used.
  struct Reduced {
    Local *Var;
    ReduceOp Op;
    std::set<Local *> Holders;
  };
  std::vector<Reduced> Reducing;
  std::set<unsigned> Reported;
  std::set<Local *> DropReported;
  const Module &Mod;
  std::map<const Type *, bool> Destroys;

  /// Destroying a value of type \p T runs a destructor written by the
  /// user, which may read what the value refers to.
  bool runsDestructor(const Type *T) {
    auto [It, New] = Destroys.emplace(T, false);
    if (!New)
      return It->second;
    bool R = false;
    if (const auto *S = dyn_cast<StructType>(T)) {
      R = Mod.Destructors.count(S->getDecl());
      for (const FieldDecl *F : S->getDecl()->Fields)
        R = R || runsDestructor(F->Ty);
    } else if (const auto *E = dyn_cast<EnumType>(T)) {
      for (const auto &V : E->getDecl()->Variants)
        for (const Type *P : V.Payload)
          R = R || runsDestructor(P);
    } else if (const auto *A = dyn_cast<ArrayType>(T)) {
      R = runsDestructor(A->getElement());
    } else if (const auto *D = dyn_cast<DescriptorType>(T)) {
      R = isa<HeapArrayType>(T) && runsDestructor(D->getElement());
    } else if (T->isDependent()) {
      R = true;
    }
    return Destroys[T] = R;
  }
  /// What the values already computed in the expression being walked
  /// refer to: a later operand may not move it away.
  std::vector<Root> Pending;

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

  //===--------------------------------------------------------------------===//
  // Roots of references and views (plan §3.4)
  //===--------------------------------------------------------------------===//

  /// The memory of \p R is no longer valid: what points into it dangles.
  /// The locals in \p Keep are not affected.
  void kill(State &St, Root R, Death Why, SourceLoc Loc,
            const std::set<Local *> &Keep = {}) const {
    for (auto &[L, Set] : St.Roots) {
      if (Keep.count(L))
        continue;
      bool Hit = false;
      for (auto It = Set.begin(); It != Set.end();)
        if (It->sameBase(R)) {
          It = Set.erase(It);
          Hit = true;
        } else {
          ++It;
        }
      if (Hit)
        Set.insert({R.L, Root::Dead});
    }
    Deaths[R.L] = {Why, Loc};
  }

  /// The variables the place \p P is reached through.
  static void pathLocals(Expr *P, std::set<Local *> &Out) {
    while (true) {
      if (auto *L = dyn_cast<LocalExpr>(P)) {
        Out.insert(L->L);
        return;
      }
      if (auto *F = dyn_cast<FieldExpr>(P))
        P = F->Base;
      else if (auto *EP = dyn_cast<EnumPayloadExpr>(P))
        P = EP->Base;
      else if (auto *I = dyn_cast<IndexExpr>(P))
        P = I->Base;
      else if (auto *El = dyn_cast<ElementExpr>(P))
        P = El->Base;
      else if (auto *D = dyn_cast<DerefExpr>(P))
        P = D->Ref;
      else if (auto *C = dyn_cast<CopyExpr>(P))
        P = C->Place;
      else
        return;
    }
  }

  /// Where the memory of the place \p P is.
  void placeRoots(Expr *P, RootSet &Out) {
    switch (P->getKind()) {
    case Expr::EK_Local:
      Out.insert({cast<LocalExpr>(P)->L, Root::Storage});
      return;
    case Expr::EK_Field:
      return placeRoots(cast<FieldExpr>(P)->Base, Out);
    case Expr::EK_EnumPayload:
      return placeRoots(cast<EnumPayloadExpr>(P)->Base, Out);
    case Expr::EK_Index:
      return placeRoots(cast<IndexExpr>(P)->Base, Out);
    case Expr::EK_Element:
      return containerRoots(cast<ElementExpr>(P)->Base, Out);
    case Expr::EK_Deref:
      return valueRoots(cast<DerefExpr>(P)->Ref, Out);
    default:
      Out.insert({nullptr, Root::Temp});
      return;
    }
  }

  /// Where the elements of an array (a place) or of a view (a value) are.
  void containerRoots(Expr *Base, RootSet &Out) {
    if (isa<ViewType>(Base->Ty))
      valueRoots(Base, Out);
    else
      placeRoots(Base, Out);
  }

  /// What the references and views held in the place \p P point into.
  void contentRoots(Expr *P, RootSet &Out) {
    switch (P->getKind()) {
    case Expr::EK_Local: {
      auto It = S.Roots.find(cast<LocalExpr>(P)->L);
      if (It != S.Roots.end())
        Out.insert(It->second.begin(), It->second.end());
      return;
    }
    case Expr::EK_Field: {
      auto *F = cast<FieldExpr>(P);
      // One half of a `Split` held in a variable that is never assigned
      // again: remember which.
      auto *ST = dyn_cast<StructType>(F->Base->Ty);
      auto *Holder = dyn_cast<LocalExpr>(F->Base);
      if (!ST || !ST->getDecl()->SplitOf || !Holder || Holder->L->Mutable)
        return contentRoots(F->Base, Out);
      RootSet Whole;
      contentRoots(F->Base, Whole);
      for (Root X : Whole) {
        // Once per half: in a loop (`v => v.split_at(k).right`) the same
        // one comes back at each pass.
        std::pair<unsigned, unsigned> Half(Holder->L->Id, F->Field->Index);
        if ((X.K == Root::Storage || X.K == Root::Pointee) &&
            !llvm::is_contained(X.Halves, Half))
          X.Halves.push_back(Half);
        Out.insert(X);
      }
      return;
    }
    case Expr::EK_EnumPayload:
      return contentRoots(cast<EnumPayloadExpr>(P)->Base, Out);
    case Expr::EK_Index:
      return contentRoots(cast<IndexExpr>(P)->Base, Out);
    case Expr::EK_Element: {
      Expr *Base = cast<ElementExpr>(P)->Base;
      if (isa<ViewType>(Base->Ty))
        heldRoots(Base, Out);
      else
        contentRoots(Base, Out);
      return;
    }
    case Expr::EK_Deref:
      return heldRoots(cast<DerefExpr>(P)->Ref, Out);
    case Expr::EK_Materialize:
      return valueRoots(cast<MaterializeExpr>(P)->Value, Out);
    default:
      return;
    }
  }

  /// What the references and views held where \p Ref points may point
  /// into: memory of the caller seen through a parameter is marked Held.
  void heldRoots(Expr *Ref, RootSet &Out) {
    RootSet R;
    valueRoots(Ref, R);
    for (Root X : R) {
      if (X.K == Root::Pointee)
        X.Held = true;
      Out.insert(X);
    }
  }

  /// What the value \p E, if it holds references or views, points into.
  void valueRoots(Expr *E, RootSet &Out) {
    if (!E->Ty->hasBorrow())
      return;
    switch (E->getKind()) {
    case Expr::EK_Copy:
      return contentRoots(cast<CopyExpr>(E)->Place, Out);
    case Expr::EK_AddrOf: {
      Expr *P = cast<AddrOfExpr>(E)->Place;
      placeRoots(P, Out);
      if (P->Ty->hasBorrow())
        contentRoots(P, Out);
      return;
    }
    case Expr::EK_ViewOf:
      placeRoots(cast<ViewOfExpr>(E)->Array, Out);
      if (cast<ViewOfExpr>(E)->Array->Ty->hasBorrow())
        contentRoots(cast<ViewOfExpr>(E)->Array, Out);
      return;
    case Expr::EK_Subview:
      return containerRoots(cast<SubviewExpr>(E)->Base, Out);
    case Expr::EK_Split:
      return containerRoots(cast<SplitExpr>(E)->Base, Out);
    case Expr::EK_Coerce:
      return valueRoots(cast<CoerceExpr>(E)->Sub, Out);
    case Expr::EK_Cast:
      return valueRoots(cast<CastExpr>(E)->Sub, Out);
    case Expr::EK_Call:
      // The result may point wherever an argument does.
      for (Expr *A : cast<CallExpr>(E)->Args) {
        // But not into a closure that only holds references: into what
        // they designate.
        auto *Env = dyn_cast<AddrOfExpr>(A);
        if (Env && cast<CallExpr>(E)->Callee->EnvOnlyBorrows &&
            A == cast<CallExpr>(E)->Args[0])
          contentRoots(Env->Place, Out);
        else
          valueRoots(A, Out);
      }
      return;
    case Expr::EK_CallIndirect:
      for (Expr *A : cast<CallIndirectExpr>(E)->Args)
        valueRoots(A, Out);
      return;
    case Expr::EK_CallValue:
      // The callee may be a closure: the result may also point wherever
      // its captures do.
      contentRoots(cast<CallValueExpr>(E)->Callee, Out);
      for (Expr *A : cast<CallValueExpr>(E)->Args)
        valueRoots(A, Out);
      return;
    case Expr::EK_Select:
      valueRoots(cast<SelectExpr>(E)->Then, Out);
      valueRoots(cast<SelectExpr>(E)->Else, Out);
      return;
    case Expr::EK_ArrayLit:
      for (Expr *X : cast<ArrayLitExpr>(E)->Elements)
        valueRoots(X, Out);
      return;
    case Expr::EK_ArrayRepeat:
      return valueRoots(cast<ArrayRepeatExpr>(E)->Value, Out);
    case Expr::EK_StructLit:
      for (Expr *X : cast<StructLitExpr>(E)->Fields)
        valueRoots(X, Out);
      return;
    case Expr::EK_EnumMake:
      for (Expr *X : cast<EnumMakeExpr>(E)->Args)
        valueRoots(X, Out);
      return;
    default:
      return;
    }
  }

  static const char *refers(Type *Ty) {
    return isa<ReferenceType>(Ty) ? "a reference to "
           : isa<ViewType>(Ty)    ? "a view of "
                                  : "a value that refers to ";
  }

  /// The roots of a value that is kept: a temporary it points into is
  /// gone at the end of the statement.
  /// Like valueRoots, without what was reached by reading a reference or a
  /// view held in memory of the caller: such a view never points back into
  /// what holds it, since storing it there is refused (assignRoots).
  void ownedRoots(Expr *E, RootSet &Out) {
    RootSet R;
    valueRoots(E, R);
    for (const Root &X : R)
      if (!X.Held)
        Out.insert(X);
  }

  RootSet keptRoots(Expr *E) {
    RootSet R;
    valueRoots(E, R);
    if (R.erase({nullptr, Root::Temp}))
      R.insert({nullptr, Root::Dead});
    return R;
  }

  /// Rule 2: \p V leaves the function, by `return` or through memory of
  /// the caller. It may only point into what the caller gave.
  void checkEscape(Expr *V, bool IsReturn) {
    if (!V->Ty->hasBorrow())
      return;
    RootSet R;
    valueRoots(V, R);
    for (const Root &X : R) {
      if (X.K == Root::Pointee || X.K == Root::Dead)
        continue;
      std::string What =
          X.K == Root::Temp
              ? "a temporary"
              : ((X.L->IsParam ? "the parameter '" : "the local variable '") +
                 X.L->Name + "'")
                    .str();
      if (IsReturn)
        error(V->Loc, llvm::Twine("cannot return ") + refers(V->Ty) + What);
      else
        error(V->Loc, llvm::Twine("cannot store ") + refers(V->Ty) + What +
                          " in memory that outlives it");
      return;
    }
  }

  /// Whether a value of type \p T lets its holder store a reference or a
  /// view: it holds, at any depth (in an `Option`, a struct, the captures of
  /// a closure), a mutable reference to something that holds them.
  static bool storesBorrows(const Type *T) {
    if (const auto *R = dyn_cast<ReferenceType>(T))
      return (R->isMut() && R->getPointee()->hasBorrow()) ||
             storesBorrows(R->getPointee());
    if (const auto *V = dyn_cast<ViewType>(T))
      return (V->isMut() && V->getElement()->hasBorrow()) ||
             storesBorrows(V->getElement());
    if (const auto *A = dyn_cast<ArrayType>(T))
      return storesBorrows(A->getElement());
    if (const auto *H = dyn_cast<HeapArrayType>(T))
      return storesBorrows(H->getElement());
    if (const auto *St = dyn_cast<StructType>(T)) {
      for (const FieldDecl *F : St->getDecl()->Fields)
        if (F->Ty && storesBorrows(F->Ty))
          return true;
    }
    if (const auto *E = dyn_cast<EnumType>(T))
      for (const EnumDecl::Variant &V : E->getDecl()->Variants)
        for (const Type *P : V.Payload)
          if (P && storesBorrows(P))
            return true;
    return false;
  }

  /// Whether the call may store, in what argument \p I designates, a
  /// reference or a view into that same variable or parameter, given by
  /// another argument; reports it. What the variable owns would then be
  /// replaced or freed under the view.
  bool selfHolder(const std::vector<Expr *> &Args, size_t I) {
    RootSet Holder;
    if (auto *A = dyn_cast<AddrOfExpr>(Args[I]))
      placeRoots(A->Place, Holder);
    else
      valueRoots(Args[I], Holder);
    for (size_t J = 0; J != Args.size(); ++J) {
      if (J == I)
        continue;
      RootSet Owned;
      ownedRoots(Args[J], Owned);
      for (const Root &X : Holder)
        if ((X.K == Root::Storage || X.K == Root::Pointee) &&
            Owned.count({X.L, X.K})) {
          std::string Name =
              ((X.K == Root::Pointee ? "*" : "") + X.L->Name).str();
          error(Args[J]->Loc, llvm::Twine("the call may store in '") + Name +
                                  "' " + refers(Args[J]->Ty) + "'" + Name +
                                  "' itself, through argument " +
                                  llvm::Twine(I + 1));
          return true;
        }
    }
    return false;
  }

  /// Rule 1: two arguments that may designate the same memory, one of
  /// them allowing writes. \p Callee is null for an indirect call.
  void checkArgs(const std::vector<Expr *> &Args, Function *Callee,
                 bool InUnsafe) {
    std::vector<RootSet> Roots(Args.size());
    bool Any = false;
    for (size_t I = 0; I != Args.size(); ++I) {
      valueRoots(Args[I], Roots[I]);
      Any |= !Roots[I].empty();
    }
    if (!Any || S.Dead)
      return;
    // A value made to hold a view of itself through a call, as in
    // `link(&mut o.inner, &o.arr)`: the same hole as in assignRoots. Before
    // the call changes the roots below.
    std::vector<bool> SelfHeld(Args.size());
    for (size_t I = 0; I != Args.size(); ++I)
      SelfHeld[I] =
          !InUnsafe && storesBorrows(Args[I]->Ty) && selfHolder(Args, I);
    // The callee may store what one argument points into in what a mutable
    // reference to references or views designates.
    for (size_t I = 0; I != Args.size(); ++I) {
      if (!storesBorrows(Args[I]->Ty))
        continue;
      // What the argument designates, and what that designates in turn: a
      // reference to a closure reaches the variables it captured.
      std::vector<Local *> Targets;
      // Memory of the caller of this function: nothing follows what is
      // stored there.
      bool Outside = false;
      for (const Root &X : Roots[I]) {
        if (X.K == Root::Storage)
          Targets.push_back(X.L);
        Outside |= X.K == Root::Pointee;
      }
      for (size_t T = 0; T != Targets.size(); ++T) {
        auto It = S.Roots.find(Targets[T]);
        if (It == S.Roots.end())
          continue;
        for (const Root &X : It->second) {
          if (X.K == Root::Storage && !llvm::is_contained(Targets, X.L))
            Targets.push_back(X.L);
          Outside |= X.K == Root::Pointee;
        }
      }
      if (SelfHeld[I])
        continue;
      // Rule 2 through a call: `put(h, a.view())` with `h` a parameter and
      // `a` a local.
      if (Outside && !InUnsafe)
        for (size_t J = 0; J != Args.size(); ++J)
          if (J != I)
            for (const Root &Y : Roots[J])
              if (Y.K == Root::Storage || Y.K == Root::Temp) {
                error(Args[J]->Loc,
                      llvm::Twine("the call may store ") + refers(Args[J]->Ty) +
                          (Y.K == Root::Temp
                               ? "a temporary"
                               : ((Y.L->IsParam ? "the parameter '"
                                                : "the local variable '") +
                                  Y.L->Name + "'")
                                     .str()) +
                          " in memory that outlives it, through argument " +
                          llvm::Twine(I + 1));
                break;
              }
      for (Local *L : Targets) {
        S.forget(L);
        auto It = S.Roots.find(L);
        if (It == S.Roots.end())
          continue;
        RootSet Added;
        for (size_t J = 0; J != Args.size(); ++J)
          if (J != I)
            for (Root Y : Roots[J])
              if (!(Y.K == Root::Storage && Y.L == L)) {
                if (Y.K == Root::Temp)
                  Y.K = Root::Dead;
                It->second.insert(Y);
                Added.insert(Y);
              }
        spreadRoots(L, Added);
      }
    }
    if (InUnsafe || !Final)
      return;
    bool Stable = llvm::all_of(Args, quiet);
    auto MayAlias = [&](size_t I) {
      return Callee && I < Callee->ParamMayAlias.size() &&
             Callee->ParamMayAlias[I];
    };
    for (size_t J = 1; J < Args.size(); ++J)
      for (size_t I = 0; I != J; ++I) {
        if (!Args[I]->Ty->hasMutBorrow() && !Args[J]->Ty->hasMutBorrow())
          continue;
        if (MayAlias(I) || MayAlias(J))
          continue;
        const Root *Shared = nullptr;
        for (const Root &X : Roots[I])
          if (X.K == Root::Storage || X.K == Root::Pointee)
            for (const Root &Y : Roots[J])
              if (X.mayOverlap(Y))
                Shared = &X;
        if (!Shared || provablyDisjoint(Args[I], Args[J], Stable) ||
            heldApart(Args[I], Args[J]))
          continue;
        if (!Reported.insert(Args[J]->Loc.Offset).second)
          continue;
        // A type parameter stands for any type, one that holds a mutable
        // reference included.
        bool Known =
            (Args[I]->Ty->hasMutBorrow() && !Args[I]->Ty->isDependent()) ||
            (Args[J]->Ty->hasMutBorrow() && !Args[J]->Ty->isDependent());
        Diags.error(Args[J]->Loc,
                    "arguments " + llvm::Twine(I + 1) + " and " +
                        llvm::Twine(J + 1) + " may overlap: both refer to '" +
                        Shared->L->Name +
                        (Known ? "' and one of them is mutable"
                               : "' and one of them has a generic type, "
                                 "which may hold a mutable reference"));
        Diags.note(Args[I]->Loc, "if they cannot overlap, make the call in an "
                                 "'unsafe' block");
      }
  }

  /// Whether the arguments \p X and \p Y read the views held in two
  /// variables known to be apart.
  bool heldApart(Expr *X, Expr *Y) {
    Access A = accessOf(X), B = accessOf(Y);
    auto Reads = [](const Access &P) {
      return P.Known && !P.Steps.empty() && P.Steps[0].K == Step::Load &&
             llvm::none_of(llvm::drop_begin(P.Steps),
                           [](const Step &St) { return St.K == Step::Load; });
    };
    return Reads(A) && Reads(B) && A.Base != B.Base &&
           S.Apart.count(State::pairOf(A.Base, B.Base));
  }

  /// `swap(&mut u, &mut v)` of the prelude on two variables: they exchange
  /// what they hold, roots included.
  static bool isSwap(const CallExpr *C, Local *&A, Local *&B) {
    if (!C->Callee || !C->Callee->Loc.isPrelude() ||
        !C->Callee->Name.starts_with("swap<") || C->Args.size() != 2)
      return false;
    Local *Ls[2];
    for (unsigned I = 0; I != 2; ++I) {
      auto *AO = dyn_cast<AddrOfExpr>(C->Args[I]);
      auto *LE = AO ? dyn_cast<LocalExpr>(AO->Place) : nullptr;
      if (!LE)
        return false;
      Ls[I] = LE->L;
    }
    A = Ls[0];
    B = Ls[1];
    return A != B;
  }

  /// After the arguments of a call were evaluated.
  void replaceArgs(const std::vector<Expr *> &Args, Function *Callee) {
    // A `[[replaces]]` parameter: the callee may replace what the argument
    // designates, as an assignment here would.
    if (Callee && !S.Dead)
      for (size_t I = 0; I != Args.size() && I < Callee->ParamReplaces.size();
           ++I) {
        if (!Callee->ParamReplaces[I])
          continue;
        // Nothing refers into a value that is copied.
        if (auto *RT = dyn_cast<ReferenceType>(Args[I]->Ty);
            RT && !RT->getPointee()->isMoveOnly())
          continue;
        RootSet Roots;
        valueRoots(Args[I], Roots);
        std::set<Local *> Path;
        Expr *A = stripChecks(Args[I]);
        if (auto *AO = dyn_cast<AddrOfExpr>(A))
          pathLocals(AO->Place, Path);
        else if (auto *C = dyn_cast<CopyExpr>(A))
          pathLocals(C->Place, Path);
        for (const Root &X : Roots) {
          if (X.K != Root::Storage && X.K != Root::Pointee)
            continue;
          if (X.K == Root::Pointee && !X.L->Replaces && !isDestructor())
            error(Args[I]->Loc,
                  "the call may replace what the parameter '" + X.L->Name +
                      "' refers to: declare the parameter '[[replaces]]'");
          kill(S, X, Death::Assigned, Args[I]->Loc, Path);
        }
      }
  }

  /// Rule 3: a reference or view whose root is gone.
  void checkLive(Local *L, SourceLoc Loc) {
    auto It = S.Roots.find(L);
    if (It == S.Roots.end() || S.Dead || !Final)
      return;
    for (const Root &X : It->second) {
      if (X.K != Root::Dead)
        continue;
      if (!Reported.insert(Loc.Offset).second)
        return;
      if (!X.L) {
        Diags.error(Loc, "use of '" + L->Name +
                             "', which refers to a temporary that no longer "
                             "exists");
        return;
      }
      const DeathInfo &D = Deaths[X.L];
      const char *Why = D.Why == Death::Scope   ? "went out of scope"
                        : D.Why == Death::Moved ? "was moved"
                                                : "was assigned";
      Diags.error(Loc, "use of '" + L->Name + "' after '" + X.L->Name +
                           "', which it refers to, " + Why);
      if (D.Why != Death::Scope)
        Diags.note(D.Loc,
                   D.Why == Death::Moved ? "moved here" : "assigned here");
      return;
    }
  }

  /// The destructor of a value may read what it refers to: \p L is
  /// destroyed at \p Loc, and what it points into must still be there.
  void checkDrop(const State &St, Local *L, SourceLoc Loc) {
    auto It = St.Roots.find(L);
    if (It == St.Roots.end() || !Final || !runsDestructor(L->Ty))
      return;
    for (const Root &X : It->second) {
      if (X.K != Root::Dead || !X.L)
        continue;
      if (!DropReported.insert(L).second)
        return;
      const DeathInfo &D = Deaths[X.L];
      const char *Why = D.Why == Death::Scope   ? "is destroyed"
                        : D.Why == Death::Moved ? "was moved"
                                                : "was assigned";
      Diags.error(Loc, "'" + L->Name + "' is destroyed here, after '" +
                           X.L->Name + "', which it refers to, " + Why);
      if (D.Why != Death::Scope)
        Diags.note(D.Loc,
                   D.Why == Death::Moved ? "moved here" : "assigned here");
      return;
    }
  }

  void use(Local *L, SourceLoc Loc) {
    checkLive(L, Loc);
    checkReduced(L, Loc);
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

  /// In a loop that reduces `s`, \p L may not refer to `s`: through it the
  /// body would read the variable, or write it, outside of its update
  /// (plan §3.13; docs/JOURNAL.md, point 25).
  void checkReduced(Local *L, SourceLoc Loc) {
    auto It = S.Roots.find(L);
    if (It == S.Roots.end())
      return;
    for (const Reduced &Red : Reducing) {
      if (!Red.Holders.count(L))
        continue;
      Local *V = Red.Var;
      for (const Root &R : It->second)
        if (R.L == V && R.K == Root::Storage) {
          error(Loc, "cannot use '" + L->Name + "' in a loop that reduces '" +
                         V->Name + "' with '" + getSpelling(Red.Op) +
                         "': it refers to '" + V->Name +
                         "', whose value is not known before the end of "
                         "the loop");
          return;
        }
    }
  }

  void place(Expr *E) {
    switch (E->getKind()) {
    case Expr::EK_Local:
      use(cast<LocalExpr>(E)->L, E->Loc);
      return;
    case Expr::EK_Field:
      place(cast<FieldExpr>(E)->Base);
      return;
    case Expr::EK_EnumPayload:
      place(cast<EnumPayloadExpr>(E)->Base);
      return;
    // The element is read or written once the indices are computed: an
    // index that moves the array away (`a[take(a)]`) leaves nothing to
    // index.
    case Expr::EK_Index:
      value(cast<IndexExpr>(E)->Index);
      place(cast<IndexExpr>(E)->Base);
      return;
    case Expr::EK_Element:
      values(cast<ElementExpr>(E)->Indices);
      container(cast<ElementExpr>(E)->Base);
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
    // `p.read()`: out of a raw pointer, in `unsafe`.
    if (!LE && E->Raw) {
      place(E->Place);
      return;
    }
    if (!LE) {
      place(E->Place);
      const char *From = isa<DerefExpr>(E->Place)         ? "a reference"
                         : isa<FieldExpr>(E->Place)       ? "a field"
                         : isa<EnumPayloadExpr>(E->Place) ? "a variant"
                                                          : "an array element";
      error(E->Loc, llvm::Twine("cannot move a value of type '") +
                        E->Ty->str() + "' out of " + From);
      return;
    }
    use(LE->L, E->Loc);
    if (Final && !S.Dead)
      for (const Root &X : Pending)
        if (X.L == LE->L && (X.K == Root::Storage || X.K == Root::Pointee) &&
            Reported.insert(E->Loc.Offset).second)
          Diags.error(E->Loc, "cannot move '" + LE->L->Name +
                                  "' here: a reference or a view made "
                                  "earlier in the same expression refers to "
                                  "it");
    if (!S.Dead) {
      S.Vars[LE->L] = {Init::Moved, E->Loc};
      kill(S, {LE->L, Root::Storage}, Death::Moved, E->Loc);
    }
  }

  void values(const std::vector<Expr *> &List) {
    size_t Mark = Pending.size();
    for (Expr *E : List) {
      value(E);
      if (!E->Ty->hasBorrow() || List.size() == 1)
        continue;
      RootSet R;
      valueRoots(E, R);
      Pending.insert(Pending.end(), R.begin(), R.end());
    }
    Pending.resize(Mark);
  }

  void value(Expr *E) {
    switch (E->getKind()) {
    case Expr::EK_IntLit:
    case Expr::EK_FloatLit:
    case Expr::EK_BoolLit:
    case Expr::EK_StringLit:
    case Expr::EK_EnumLit:
    case Expr::EK_ParamValue:
    case Expr::EK_TypeQuery:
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
    case Expr::EK_EnumTag:
      place(cast<EnumTagExpr>(E)->Place);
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
    case Expr::EK_Call: {
      auto *C = cast<CallExpr>(E);
      // Checked before the arguments are walked: a move among them is not
      // what makes the others overlap.
      Local *A, *B;
      bool Swap = isSwap(C, A, B) && S.Roots.count(A) && S.Roots.count(B);
      bool WereApart = Swap && S.apart(A, B);
      RootSet RA, RB;
      // What each of the two is apart from goes with what it holds: after
      // the swap, the other one is apart from it. This is what keeps three
      // buffers that two swaps rotate apart, pair by pair.
      std::vector<Local *> FromA, FromB;
      if (Swap) {
        RA = S.Roots[A];
        RB = S.Roots[B];
        for (const auto &[X, Unused] : S.Roots) {
          if (X == A || X == B)
            continue;
          if (S.apart(A, X))
            FromA.push_back(X);
          if (S.apart(B, X))
            FromB.push_back(X);
        }
      }
      // Two variables are two places, whatever their views look at.
      checkArgs(C->Args, C->Callee, C->InUnsafe || Swap);
      values(C->Args);
      replaceArgs(C->Args, C->Callee);
      if (Swap && !S.Dead) {
        S.Roots[A] = RB;
        S.Roots[B] = RA;
        S.forget(A);
        S.forget(B);
        if (WereApart)
          S.Apart.insert(State::pairOf(A, B));
        for (Local *X : FromA)
          S.Apart.insert(State::pairOf(B, X));
        for (Local *X : FromB)
          S.Apart.insert(State::pairOf(A, X));
      }
      return;
    }
    case Expr::EK_CallIndirect: {
      auto *C = cast<CallIndirectExpr>(E);
      value(C->Callee);
      checkArgs(C->Args, nullptr, C->InUnsafe);
      values(C->Args);
      return;
    }
    case Expr::EK_CallValue: {
      // The callee is used in place, as a closure is: calling does not
      // consume it.
      auto *C = cast<CallValueExpr>(E);
      place(C->Callee);
      checkArgs(C->Args, nullptr, C->InUnsafe);
      values(C->Args);
      return;
    }
    case Expr::EK_FnAddr:
      // A function type says nothing of its parameters: the caller of the
      // value could not know.
      for (bool Replaces : cast<FnAddrExpr>(E)->Fn->ParamReplaces)
        if (Replaces) {
          error(E->Loc, "a function with a '[[replaces]]' parameter used as "
                        "a value is not supported yet");
          break;
        }
      return;
    case Expr::EK_BlockValue:
      block(cast<BlockValueExpr>(E)->Body);
      value(cast<BlockValueExpr>(E)->Value);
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
      if (auto *AT = cast<ArrayType>(E->Ty);
          E->Ty->isMoveOnly() && !(AT->hasKnownSize() && AT->getSize() == 1))
        error(E->Loc, "cannot repeat a value of the move-only type '" +
                          cast<ArrayType>(E->Ty)->getElement()->str() + "'");
      return;
    case Expr::EK_StructLit:
      values(cast<StructLitExpr>(E)->inOrder());
      return;
    case Expr::EK_EnumMake:
      values(cast<EnumMakeExpr>(E)->Args);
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
    case Expr::EK_ArrayClone:
      // Reads the array; the new one owns its elements.
      place(cast<ArrayCloneExpr>(E)->Array);
      return;
    case Expr::EK_ViewOf:
      place(cast<ViewOfExpr>(E)->Array);
      return;
    case Expr::EK_ViewFromRaw:
      value(cast<ViewFromRawExpr>(E)->Ptr);
      values(cast<ViewFromRawExpr>(E)->Extents);
      values(cast<ViewFromRawExpr>(E)->Strides);
      return;
    case Expr::EK_Subview:
      container(cast<SubviewExpr>(E)->Base);
      for (const SubviewExpr::Dim &D : cast<SubviewExpr>(E)->Dims)
        for (Expr *X : {D.Lo, D.Hi})
          if (X)
            value(X);
      return;
    case Expr::EK_Split:
      container(cast<SplitExpr>(E)->Base);
      value(cast<SplitExpr>(E)->At);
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

  /// \p X now holds references or views with the roots \p New: what
  /// refers to `X` (a reference to it, a closure that captured it) reaches
  /// them too, and what refers to that in turn.
  void spreadRoots(Local *X, const RootSet &New) {
    std::vector<Local *> Reached = {X};
    for (size_t I = 0; I != Reached.size(); ++I)
      for (auto &[L, Set] : S.Roots)
        if (Set.count({Reached[I], Root::Storage}) &&
            !llvm::is_contained(Reached, L)) {
          Reached.push_back(L);
          for (const Root &R : New)
            if (!(R.K == Root::Storage && R.L == L))
              Set.insert(R);
        }
  }

  bool isDestructor() const {
    for (const auto &[Decl, Fn] : Mod.Destructors)
      if (Fn == F)
        return true;
    return false;
  }

  /// The effect of an assignment on the roots: what pointed into a
  /// move-only value that is replaced dangles, and the place takes the
  /// roots of the references and views it receives.
  void assignRoots(AssignStmt *A) {
    if (S.Dead)
      return;
    RootSet New;
    if (A->Value->Ty->hasBorrow())
      New = keptRoots(A->Value);
    RootSet Where;
    placeRoots(A->Place, Where);
    // An enum with payloads too, move-only or not: a reference to the
    // payload of one variant must not see the bytes of another.
    // Through a parameter: the caller only knows of it if the parameter
    // says so (plan §3.4, `[[replaces]]`). A destructor is called on a
    // value nothing refers to any more.
    if (A->Place->Ty->isMoveOnly() && !isDestructor())
      for (const Root &X : Where)
        if (X.K == Root::Pointee && !X.L->Replaces) {
          if (llvm::StringRef(F->Symbol).contains(".L"))
            error(A->Loc, "a lambda cannot replace a value of type '" +
                              A->Place->Ty->str() +
                              "' through a reference: what refers to the old "
                              "value would not know");
          else
            error(A->Loc, "cannot replace a value of type '" +
                              A->Place->Ty->str() +
                              "' through the parameter '" + X.L->Name +
                              "': declare the parameter '[[replaces]]'");
          break;
        }
    if (A->Place->Ty->isMoveOnly() || A->Place->Ty->isSum()) {
      // A reference the place is reached through stays valid.
      std::set<Local *> Path;
      pathLocals(A->Place, Path);
      for (const Root &X : Where)
        if (X.K == Root::Storage || X.K == Root::Pointee)
          kill(S, X, Death::Assigned, A->Loc, Path);
    }
    if (!A->Value->Ty->hasBorrow())
      return;
    // A value that holds a view of itself: nothing would tell that view
    // when the part it looks at is assigned, or the whole moved.
    for (const Root &X : Where)
      if (X.K == Root::Storage && New.count({X.L, Root::Storage})) {
        error(A->Value->Loc, llvm::Twine("cannot store in '") + X.L->Name +
                                 "' " + refers(A->Value->Ty) + "'" + X.L->Name +
                                 "' itself");
        return;
      }
    // The same through a parameter: what it refers to would hold a view of
    // itself in the caller, where replacing the part it looks at frees
    // what the view reads (journal, point 23; issue #25).
    RootSet Owned;
    ownedRoots(A->Value, Owned);
    for (const Root &X : Where)
      if (X.K == Root::Pointee && Owned.count({X.L, Root::Pointee})) {
        error(A->Value->Loc, llvm::Twine("cannot store in '*") + X.L->Name +
                                 "' " + refers(A->Value->Ty) + "'*" +
                                 X.L->Name + "' itself");
        return;
      }
    for (const Root &X : Where)
      if (X.K == Root::Storage)
        S.forget(X.L);
    if (auto *LE = dyn_cast<LocalExpr>(A->Place)) {
      std::vector<Local *> From = apartFrom(A->Value, LE->L);
      S.forget(LE->L);
      S.Roots[LE->L] = New;
      spreadRoots(LE->L, New);
      for (Local *X : From)
        S.Apart.insert(State::pairOf(LE->L, X));
      return;
    }
    bool Escapes = false;
    for (const Root &X : Where) {
      if (X.K == Root::Storage && S.Roots.count(X.L)) {
        S.Roots[X.L].insert(New.begin(), New.end());
        spreadRoots(X.L, New);
      } else if (X.K != Root::Dead)
        Escapes = true;
    }
    if (Escapes)
      checkEscape(A->Value, /*IsReturn=*/false);
  }

  /// Appends the drops of the locals of scopes [\p From, end) that still
  /// hold a value, innermost scope first and in reverse declaration order.
  void dropScopes(size_t From, std::vector<Stmt *> &Out, SourceLoc Loc) {
    if (S.Dead)
      return;
    // What a local destroyed before another one leaves dangling in it.
    State T = S;
    for (size_t D = Scopes.size(); D-- > From;)
      for (auto It = Scopes[D].rbegin(), E = Scopes[D].rend(); It != E; ++It) {
        Local *L = *It;
        Init I = S.Vars[L].I;
        if (I == Init::Moved || !Final)
          continue;
        checkDrop(T, L, Loc);
        kill(T, {L, Root::Storage}, Death::Scope, Loc);
        if (I == Init::Maybe)
          ensureFlag(L);
        Out.push_back(Ctx.make<DropStmt>(L, I == Init::Maybe, Loc));
      }
  }

  /// The `Split` held in \p Holder is gone: a view that went through one of
  /// its halves is no longer known to be apart from the other half, which
  /// the next `Split` in the same variable (the next pass of a loop) cuts
  /// elsewhere.
  static void forgetHalves(State &T, Local *Holder) {
    auto *ST = dyn_cast<StructType>(Holder->Ty);
    if (!ST || !ST->getDecl()->SplitOf)
      return;
    for (auto &[L, Set] : T.Roots) {
      RootSet New;
      for (Root X : Set) {
        llvm::erase_if(X.Halves,
                       [&](const auto &H) { return H.first == Holder->Id; });
        New.insert(X);
      }
      Set = std::move(New);
    }
  }

  /// The state as seen from outside the scopes [\p From, end).
  State leaving(size_t From, SourceLoc Loc) const {
    State R = S;
    for (size_t D = From; D < Scopes.size(); ++D) {
      for (Local *L : Scopes[D])
        R.Vars.erase(L);
      for (Local *L : Declared[D])
        R.Roots.erase(L);
    }
    if (!R.Roots.empty())
      for (size_t D = From; D < Scopes.size(); ++D)
        for (Local *L : Declared[D]) {
          kill(R, {L, Root::Storage}, Death::Scope, Loc);
          forgetHalves(R, L);
          R.forget(L);
        }
    return R;
  }

  /// When \p Value is what another variable holds (`let t = p;`,
  /// `p => q;`), the variables that one is apart from: \p To, which
  /// receives the value, is then apart from them too. This is what keeps
  /// apart the buffers that a chain of such assignments rotates.
  std::vector<Local *> apartFrom(Expr *Value, Local *To) {
    std::vector<Local *> From;
    while (true) {
      if (auto *C = dyn_cast<CopyExpr>(Value))
        Value = C->Place;
      else if (auto *C = dyn_cast<CoerceExpr>(Value))
        Value = C->Sub;
      else
        break;
    }
    auto *LE = dyn_cast<LocalExpr>(Value);
    if (!LE || LE->L == To || !S.Roots.count(LE->L))
      return From;
    for (const auto &[X, Unused] : S.Roots)
      if (X != To && X != LE->L && S.apart(LE->L, X))
        From.push_back(X);
    return From;
  }

  /// \p Init is null for a parameter.
  void declare(Local *L, Expr *Init) {
    Declared.back().push_back(L);
    std::vector<Local *> From;
    if (Init && L->Ty->hasBorrow() && !S.Dead)
      From = apartFrom(Init, L);
    S.forget(L);
    if (L->Ty->hasBorrow() && !S.Dead)
      S.Roots[L] = Init ? keptRoots(Init) : RootSet{{L, Root::Pointee}};
    // An immutable reference or view that reaches memory only through
    // read-only parameters: what it reads is in their alias scopes (D108).
    if (Final && Init && !L->Mutable && !L->IsParam && readsOnly(L->Ty) &&
        !S.Dead) {
      L->ReadsThrough.clear();
      const RootSet &Rs = S.Roots[L];
      bool Only = !Rs.empty();
      for (const Root &X : Rs) {
        Only &= X.K == Root::Pointee && X.L->IsParam && readsOnly(X.L->Ty);
        if (Only && !llvm::is_contained(L->ReadsThrough, X.L))
          L->ReadsThrough.push_back(X.L);
      }
      if (!Only)
        L->ReadsThrough.clear();
    }
    for (Local *X : From)
      S.Apart.insert(State::pairOf(L, X));
    if (!L->Ty->isMoveOnly())
      return;
    Scopes.back().push_back(L);
    S.Vars[L] = VarState();
  }

  void block(BlockStmt *B, const std::vector<Local *> &Params = {}) {
    Scopes.emplace_back();
    Declared.emplace_back();
    for (Local *P : Params)
      declare(P, nullptr);
    std::vector<Stmt *> Out;
    for (Stmt *St : B->Stmts)
      stmt(St, Out);
    dropScopes(Scopes.size() - 1, Out, B->Loc);
    S = leaving(Scopes.size() - 1, B->Loc);
    Scopes.pop_back();
    Declared.pop_back();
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
      if (L->Init)
        value(L->Init);
      declare(L->L, L->Init);
      // Without a value yet: nothing to destroy until it is assigned.
      if (!L->Init && S.Vars.count(L->L))
        S.Vars[L->L].I = Init::Moved;
      break;
    }
    case Stmt::SK_Assign: {
      auto *A = cast<AssignStmt>(St);
      value(A->Value);
      if (auto *LE = dyn_cast<LocalExpr>(A->Place))
        if (!S.Dead && S.Vars.count(LE->L) && S.Vars[LE->L].I != Init::Moved)
          checkDrop(S, LE->L, A->Loc);
      // `p.write(v)`: the memory holds nothing to destroy.
      if (A->Raw) {
        place(A->Place);
        break;
      }
      assignRoots(A);
      if (!A->Place->Ty->isMoveOnly()) {
        // Giving a new value to a reference or a view is not a use of the
        // old one.
        if (!(isa<LocalExpr>(A->Place) && A->Place->Ty->hasBorrow()))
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
      for (const auto &R : L->Reductions) {
        Reduced Red{R.Var, R.Op, {}};
        for (const auto &[H, Set] : S.Roots)
          for (const Root &Rt : Set)
            if (Rt.L == R.Var && Rt.K == Root::Storage)
              Red.Holders.insert(H);
        Reducing.push_back(std::move(Red));
      }
      loop(nullptr, L->Body);
      Reducing.resize(Reducing.size() - L->Reductions.size());
      break;
    }
    case Stmt::SK_Break:
    case Stmt::SK_Continue: {
      Loop &L = Loops.back();
      dropScopes(L.Depth, Out, St->Loc);
      if (!S.Dead)
        (isa<BreakStmt>(St) ? L.Breaks : L.Continues)
            .push_back(leaving(L.Depth, St->Loc));
      Out.push_back(St);
      S.Dead = true;
      return;
    }
    case Stmt::SK_Return: {
      auto *R = cast<ReturnStmt>(St);
      if (R->Value) {
        value(R->Value);
        checkEscape(R->Value, /*IsReturn=*/true);
      }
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
    case Stmt::SK_EnumUnpack: {
      // A move of the whole value, into the locals of the pattern: what
      // they refer to is what the value referred to.
      auto *U = cast<EnumUnpackStmt>(St);
      use(U->Src, St->Loc);
      RootSet Held;
      if (auto It = S.Roots.find(U->Src); It != S.Roots.end())
        Held = It->second;
      if (!S.Dead) {
        S.Vars[U->Src] = {Init::Moved, St->Loc};
        kill(S, {U->Src, Root::Storage}, Death::Moved, St->Loc);
      }
      for (Local *L : U->Binds) {
        if (!L)
          continue;
        Declared.back().push_back(L);
        if (L->Ty->hasBorrow() && !S.Dead)
          S.Roots[L] = Held;
        if (L->Ty->isMoveOnly()) {
          Scopes.back().push_back(L);
          S.Vars[L] = VarState();
        }
      }
      break;
    }
    case Stmt::SK_Drop:
    case Stmt::SK_AliasCheck:
      break;
    }
    Out.push_back(St);
  }

public:
  Elaborator(ASTContext &Ctx, DiagnosticEngine &Diags, const Module &M)
      : Ctx(Ctx), Diags(Diags), Mod(M) {}

  void run(Function *Fn) {
    F = Fn;
    S = State();
    Scopes.clear();
    Declared.clear();
    Loops.clear();
    Deaths.clear();
    // A parameter passed by value belongs to the function.
    block(F->Body, F->Params);
  }
};

} // namespace

bool elaborate(Module &M, ASTContext &Ctx, DiagnosticEngine &Diags) {
  unsigned Before = Diags.getNumErrors();
  Elaborator E(Ctx, Diags, M);
  for (Function *F : M.Functions)
    if (F->Body)
      E.run(F);
  return Diags.getNumErrors() == Before;
}

} // namespace hir
} // namespace sverd
