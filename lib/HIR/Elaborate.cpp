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

  bool operator<(const Root &O) const {
    unsigned A = L ? L->Id + 1 : 0, B = O.L ? O.L->Id + 1 : 0;
    return std::tie(A, K, Halves) < std::tie(B, O.K, O.Halves);
  }
  bool operator==(const Root &O) const {
    return L == O.L && K == O.K && Halves == O.Halves;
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

  bool operator==(const State &O) const {
    if (Dead != O.Dead || Vars.size() != O.Vars.size() || Roots != O.Roots)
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

/// Whether two different steps from the same place surely lead to
/// different memory: two fields, or two constant positions.
bool distinctSteps(const Step &A, const Step &B) {
  if (A.K != B.K)
    return false;
  int64_t X, Y;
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
    return constant(cast<IndexExpr>(A.E)->Index, X) &&
           constant(cast<IndexExpr>(B.E)->Index, Y) && X != Y;
  case Step::Elem: {
    auto &IA = cast<ElementExpr>(A.E)->Indices;
    auto &IB = cast<ElementExpr>(B.E)->Indices;
    for (size_t I = 0; I != IA.size(); ++I)
      if (constant(IA[I], X) && constant(IB[I], Y) && X != Y)
        return true;
    return false;
  }
  case Step::Load:
    return false;
  }
  return false;
}

/// Whether everything dimension \p A selects comes before what \p B
/// selects: constant bounds, or the end of one written as the start of the
/// other (`v[..k]` and `v[k..]`).
bool before(const SubviewExpr::Dim &A, const SubviewExpr::Dim &B, bool Stable) {
  int64_t Lo = 0, Hi;
  if (Stable && A.IsRange && A.Hi && B.Lo && sameExpr(A.Hi, B.Lo))
    return true;
  if (Stable && !A.IsRange && B.IsRange && B.Lo) {
    // `v[k]` and `v[k + 1..]`.
    if (auto *Bin = dyn_cast<BinaryExpr>(stripChecks(B.Lo)))
      if (int64_t One; Bin->Op == BinaryOp::Add && sameExpr(Bin->LHS, A.Lo) &&
                       constant(Bin->RHS, One) && One >= 1)
        return true;
  }
  if (B.Lo && !constant(B.Lo, Lo))
    return false;
  if (A.IsRange)
    return A.Hi && constant(A.Hi, Hi) && Hi <= Lo;
  return constant(A.Lo, Hi) && Hi < Lo;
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
  if (I == N || !distinctSteps(A.Steps[I], B.Steps[I]))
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
        valueRoots(Base, Out);
      else
        contentRoots(Base, Out);
      return;
    }
    case Expr::EK_Deref:
      return valueRoots(cast<DerefExpr>(P)->Ref, Out);
    case Expr::EK_Materialize:
      return valueRoots(cast<MaterializeExpr>(P)->Value, Out);
    default:
      return;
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
      return Callee && I < Callee->Params.size() && Callee->Params[I]->MayAlias;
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
        if (!Shared || provablyDisjoint(Args[I], Args[J], Stable))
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
      checkArgs(C->Args, C->Callee, C->InUnsafe);
      values(C->Args);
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
    if (A->Place->Ty->isMoveOnly()) {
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
    if (auto *LE = dyn_cast<LocalExpr>(A->Place)) {
      S.Roots[LE->L] = New;
      spreadRoots(LE->L, New);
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
        }
    return R;
  }

  /// \p Init is null for a parameter.
  void declare(Local *L, Expr *Init) {
    Declared.back().push_back(L);
    if (L->Ty->hasBorrow() && !S.Dead)
      S.Roots[L] = Init ? keptRoots(Init) : RootSet{{L, Root::Pointee}};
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
      value(L->Init);
      declare(L->L, L->Init);
      break;
    }
    case Stmt::SK_Assign: {
      auto *A = cast<AssignStmt>(St);
      value(A->Value);
      if (auto *LE = dyn_cast<LocalExpr>(A->Place))
        if (!S.Dead && S.Vars.count(LE->L) && S.Vars[LE->L].I != Init::Moved)
          checkDrop(S, LE->L, A->Loc);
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
      loop(nullptr, L->Body);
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
