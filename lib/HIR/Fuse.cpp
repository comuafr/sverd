//===----------------------------------------------------------------------===//
// Fusion of two loop nests (plan §3.6, §9 M7, D109; docs/MLIR.md).
//
// Two array assignments in a row are two nests of loops:
//
//   let t = a + b;      for j, i { t[i, j] = a[i, j] + b[i, j]; }
//   c = t * d;          for j, i { c[i, j] = t[i, j] * d[i, j]; }
//
// The second reads `t` again once the first has gone through all of it,
// out of the cache when the arrays are large. Fused, each element of `t`
// is read right after it is written:
//
//   for j, i { t[i, j] = a[i, j] + b[i, j]; c[i, j] = t[i, j] * d[i, j]; }
//
// Legal when the two nests run over the same iterations and every element
// that one of them writes and the other one touches is touched by both at
// the same iteration, and at no other: then the iterations of the second
// nest that came after those of the first one only moved before the
// iterations of the first one that touch other elements. That is what is
// checked, without a dependence analysis:
//
// - the nests are perfect, of the same depth, at constant steps; their
//   bodies compute on elements and on variables of their own, without a
//   call nor a debug check (those of Interchange.cpp);
// - for each element written in one nest, each element of the other nest
//   that may be the same memory is of the same array, taken through views
//   of all of it, at the same indices: the variables of the loops, each
//   once, at the same depth in both nests. Two arrays are known apart when
//   each one is a parameter or an array made in the function: the
//   parameters of a function do not overlap where it writes (D10). A
//   section from a constant is the array with its indices shifted; any
//   other view, or a section from a variable, may be anything;
// - what lies between the nests only declares variables from views and
//   extents, in the same block or the blocks the second nest is in: the
//   first nest moves down to the second one, past them.
//
// The bounds are compared when the nests are run: the fused nest runs if
// they are the same, the two nests as they were otherwise. Both share
// their bodies with the fused nest, whose body declares the variables of
// the loops of the second nest from those of the first one. Each element
// is computed as in the source: the result is the same to the bit.
//
// A stencil reads the neighbours of what the first nest wrote:
//
//   for i in 0..n { t[i] = a[i] * a[i]; }
//   for i in 1..n - 1 { e[i] = t[i - 1] + t[i] + t[i + 1]; }
//
// The iterations of the second nest cannot run with those of the first one
// at the same `i`: `t[i + 1]` is not written yet. They can run `s` turns
// after them, `s` being the most an index of the second nest is ahead of
// one of the first nest along the dimension of the outer loop (here 1):
// at each turn `k`, the first nest does `k + s`, then the second one `k`.
// The turns of either nest that have no partner in the other one run
// alone: before the fused ones, those of the second nest that need no turn
// of the first one, then the first turns of the first one; after them, the
// last turns of the first one, then those of the second one that needed
// them. Only the outer loops
// are fused: for an element touched by both nests, written by one, each
// index along some dimension is the variable of the outer loop plus a
// constant, and the inner loops run one after the other in each turn. A
// nest of one loop runs by blocks of turns instead, the first loop on a
// block then the second one, both vectorized: turn by turn, `t[k + s]`
// would be stored for a load `s` turns later, which leaves the vectorizer
// two elements at a time. A section with constant bounds (`t[2..n]`) is
// the array with its indices shifted.
//
// Their turns are not independent any more: the outer loop of a
// `parallel for` keeps its turns apart on threads (`-fthreads`) unless
// the indices are the same (`s` and the other distances 0).
//===----------------------------------------------------------------------===//

#include "sverd/AST/ASTContext.h"
#include "sverd/HIR/HIR.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/SmallPtrSet.h"
#include <optional>

using namespace sverd;
using llvm::cast;
using llvm::dyn_cast;
using llvm::isa;

namespace sverd {
namespace hir {
namespace {

class Fuser {
  ASTContext &Ctx;
  Function &F;
  /// `parallel for` runs on threads (`-fthreads`).
  bool Threads;
  /// The parameters of the function do not overlap where it writes: no
  /// `[[may_alias]]`, and the contract assumed (`-fno-noalias` is not).
  bool ParamsApart;
  /// The value each variable of the function is declared with.
  llvm::DenseMap<const Local *, const Expr *> Inits;
  /// The statements made here: the nests in them are not fused again.
  llvm::SmallPtrSet<const Stmt *, 8> Made;
  /// The blocks around the one being looked at, up to the body of a loop
  /// or a branch, with the place of the inner one in each.
  std::vector<std::pair<BlockStmt *, size_t>> Path;

  using VarSet = llvm::SmallPtrSet<const Local *, 8>;

  /// An index of an element: the variable of the loop at depth `Level`
  /// plus `Offset`, in the array the element is in; `Level` is -1 when the
  /// index is anything else.
  /// The offset is any of `Offset..=OffsetHi` when the index also adds
  /// the variable of a loop inside the body over constant bounds (the
  /// weights of a stencil: `j + dj - 1`).
  struct Index {
    int Level = -1;
    int64_t Offset = 0, OffsetHi = 0;
    bool operator==(const Index &O) const {
      return Level == O.Level && Offset == O.Offset && OffsetHi == O.OffsetHi;
    }
    bool exact() const { return Offset == OffsetHi; }
  };

  /// An element read or written in the body of a nest.
  struct Access {
    /// The parameter, or the variable an array was made in, whose memory
    /// the element is in, through views of all of it or sections at
    /// constant offsets. Null when unknown.
    const Local *Origin;
    bool Write;
    std::vector<Index> Indices;
  };

  /// How the indices of a view are those of the array it is in: shifted by
  /// a constant (unknown: none), along each dimension. Not `Mapped` when a
  /// section fixes an index.
  struct Shift {
    bool Mapped = true;
    std::vector<std::optional<int64_t>> Offsets;
  };

  struct Nest {
    std::vector<ForStmt *> Loops;
    /// The variables of the loops.
    VarSet Vars;
    /// The variables declared in the body.
    VarSet Own;
    /// The variables of the loops inside the body over constant bounds:
    /// the values they take, `lo..=hi`.
    llvm::DenseMap<const Local *, std::pair<int64_t, int64_t>> Ranges;
    /// Every variable the nest reads, its bounds included.
    VarSet Reads;
    std::vector<Access> Accesses;
  };

  static const Expr *strip(const Expr *E) {
    for (;;) {
      if (const auto *C = dyn_cast<CopyExpr>(E))
        E = C->Place;
      else if (const auto *C = dyn_cast<CoerceExpr>(E))
        E = C->Sub;
      else
        return E;
    }
  }

  static void section(const SubviewExpr *Sub, Shift &Sh) {
    if (Sh.Offsets.empty())
      Sh.Offsets.assign(Sub->Dims.size(), 0);
    if (Sh.Offsets.size() != Sub->Dims.size()) {
      Sh.Mapped = false;
      return;
    }
    for (size_t D = 0; D != Sub->Dims.size(); ++D) {
      const SubviewExpr::Dim &Dim = Sub->Dims[D];
      if (!Dim.IsRange) {
        Sh.Mapped = false;
        return;
      }
      std::optional<int64_t> &O = Sh.Offsets[D];
      if (!O || !Dim.Lo)
        continue;
      if (const auto *Lit = dyn_cast<IntLitExpr>(strip(Dim.Lo)))
        *O += int64_t(Lit->Value);
      else
        O.reset();
    }
  }

  /// The memory a view or an array is in, through views of all of it and
  /// sections, which \p Sh notes.
  const Local *originOf(const Expr *E, Shift &Sh, unsigned Depth = 0) {
    if (Depth > 16)
      return nullptr;
    for (;;) {
      E = strip(E);
      if (const auto *V = dyn_cast<ViewOfExpr>(E))
        E = V->Array;
      else if (const auto *D = dyn_cast<DerefExpr>(E))
        E = D->Ref;
      else if (const auto *Sub = dyn_cast<SubviewExpr>(E)) {
        if (Sub->Checked)
          return nullptr;
        section(Sub, Sh);
        E = Sub->Base;
      } else
        break;
    }
    const auto *LE = dyn_cast<LocalExpr>(E);
    if (!LE)
      return nullptr;
    const Local *L = LE->L;
    if (L->IsParam) {
      const auto *Ref = dyn_cast<ReferenceType>(L->Ty);
      return ParamsApart &&
                     (isa<ViewType>(L->Ty) || isa<HeapArrayType>(L->Ty) ||
                      (Ref && !Ref->isMut()))
                 ? L
                 : nullptr;
    }
    auto It = Inits.find(L);
    if (It == Inits.end() || !It->second)
      return nullptr;
    // An array made here: its memory is its own, whatever is assigned to
    // the variable later (the views of the old array die with it, §3.4).
    if (isa<ArrayNewExpr>(It->second))
      return L;
    if (L->Mutable)
      return nullptr;
    return originOf(It->second, Sh, Depth + 1);
  }

  void collectInits(const Stmt *St) {
    if (!St)
      return;
    if (const auto *Blk = dyn_cast<BlockStmt>(St)) {
      for (const Stmt *X : Blk->Stmts)
        collectInits(X);
    } else if (const auto *Let = dyn_cast<LetStmt>(St)) {
      Inits[Let->L] = Let->Init;
    } else if (const auto *If = dyn_cast<IfStmt>(St)) {
      collectInits(If->Then);
      collectInits(If->Else);
    } else if (const auto *W = dyn_cast<WhileStmt>(St)) {
      collectInits(W->Body);
    } else if (const auto *Fo = dyn_cast<ForStmt>(St)) {
      collectInits(Fo->Body);
    }
  }

  /// A bound of a loop of the nest: plain arithmetic on variables from
  /// before the nest and on extents.
  static bool bound(const Expr *E, Nest &N) {
    switch (E->getKind()) {
    case Expr::EK_IntLit:
      return true;
    case Expr::EK_Local: {
      const Local *L = cast<LocalExpr>(E)->L;
      N.Reads.insert(L);
      return !N.Vars.count(L) && !N.Own.count(L);
    }
    case Expr::EK_Copy:
      return !cast<CopyExpr>(E)->IsMove && bound(cast<CopyExpr>(E)->Place, N);
    case Expr::EK_Coerce:
      return bound(cast<CoerceExpr>(E)->Sub, N);
    case Expr::EK_Extent: {
      const auto *X = cast<ExtentExpr>(E);
      return X->What == ExtentExpr::Extent && bound(X->Base, N) &&
             (!X->Dim || bound(X->Dim, N));
    }
    case Expr::EK_Binary: {
      const auto *Bin = cast<BinaryExpr>(E);
      return !Bin->Checked && bound(Bin->LHS, N) && bound(Bin->RHS, N);
    }
    default:
      return false;
    }
  }

  /// The value of an integer expression made of literals, if it is one.
  static std::optional<int64_t> constant(const Expr *E) {
    E = strip(E);
    if (const auto *L = dyn_cast<IntLitExpr>(E))
      return int64_t(L->Value);
    const auto *Bin = dyn_cast<BinaryExpr>(E);
    if (!Bin || Bin->Checked)
      return std::nullopt;
    auto L = constant(Bin->LHS), R = constant(Bin->RHS);
    if (!L || !R || *L < -(1 << 20) || *L > (1 << 20) || *R < -(1 << 20) ||
        *R > (1 << 20))
      return std::nullopt;
    switch (Bin->Op) {
    case BinaryOp::Add:
      return *L + *R;
    case BinaryOp::Sub:
      return *L - *R;
    case BinaryOp::Mul:
      return *L * *R;
    default:
      return std::nullopt;
    }
  }

  /// Adds \p E, times \p Sign, to the index \p X: `Level` counts the
  /// variables of the loops of the nest (one is wanted), the variables of
  /// the loops in the body widen the offset.
  static bool linear(const Expr *E, int Sign, const Nest &N, Index &X,
                     int &Vars) {
    E = strip(E);
    if (const auto *Lit = dyn_cast<IntLitExpr>(E)) {
      X.Offset += Sign * int64_t(Lit->Value);
      X.OffsetHi += Sign * int64_t(Lit->Value);
      return true;
    }
    if (const auto *L = dyn_cast<LocalExpr>(E)) {
      for (size_t K = 0; K != N.Loops.size(); ++K)
        if (N.Loops[K]->Var == L->L) {
          if (Sign < 0)
            return false;
          X.Level = int(K);
          ++Vars;
          return true;
        }
      auto R = N.Ranges.find(L->L);
      if (R == N.Ranges.end())
        return false;
      auto [Lo, Hi] = R->second;
      X.Offset += Sign > 0 ? Lo : -Hi;
      X.OffsetHi += Sign > 0 ? Hi : -Lo;
      return true;
    }
    const auto *Bin = dyn_cast<BinaryExpr>(E);
    if (!Bin || Bin->Checked ||
        (Bin->Op != BinaryOp::Add && Bin->Op != BinaryOp::Sub))
      return false;
    return linear(Bin->LHS, Sign, N, X, Vars) &&
           linear(Bin->RHS, Bin->Op == BinaryOp::Add ? Sign : -Sign, N, X,
                  Vars);
  }

  /// The variable of a loop of the nest plus a constant: `i`, `i + 1`,
  /// `i - 1`, `1 + i`; or plus the variables of loops in the body, over a
  /// range of constants: `i + di - 1`.
  static Index indexOf(const Expr *E, const Nest &N) {
    Index X;
    int Vars = 0;
    // A neighbour, not an index far away: the distances stay small.
    if (!linear(E, 1, N, X, Vars) || Vars != 1 || X.Offset < -64 ||
        X.OffsetHi > 64)
      return {};
    return X;
  }

  bool element(const ElementExpr *El, bool Write, Nest &N) {
    if (El->Checked || El->NestIndices || !expr(El->Base, N))
      return false;
    Shift Sh;
    Access A{originOf(El->Base, Sh), Write, {}};
    if (!Sh.Offsets.empty() && Sh.Offsets.size() != El->Indices.size())
      Sh.Mapped = false;
    for (size_t D = 0; D != El->Indices.size(); ++D) {
      const Expr *I = El->Indices[D];
      if (!expr(I, N))
        return false;
      Index X = indexOf(I, N);
      if (!Sh.Mapped)
        X = {};
      else if (!Sh.Offsets.empty()) {
        if (Sh.Offsets[D]) {
          X.Offset += *Sh.Offsets[D];
          X.OffsetHi += *Sh.Offsets[D];
        } else {
          X = {};
        }
      }
      A.Indices.push_back(X);
    }
    N.Accesses.push_back(std::move(A));
    return true;
  }

  /// Whether \p E only reads variables and elements and computes on them,
  /// without a call nor a debug check.
  bool expr(const Expr *E, Nest &N) {
    if (!E)
      return true;
    switch (E->getKind()) {
    case Expr::EK_Local:
      N.Reads.insert(cast<LocalExpr>(E)->L);
      return true;
    case Expr::EK_IntLit:
    case Expr::EK_FloatLit:
    case Expr::EK_BoolLit:
      return true;
    case Expr::EK_Element:
      return element(cast<ElementExpr>(E), false, N);
    case Expr::EK_Index: {
      // An element of an array of fixed size: read where the root of the
      // chain is, at any index.
      const Expr *Root = E;
      while (const auto *I = dyn_cast<IndexExpr>(Root)) {
        if (!expr(I->Index, N))
          return false;
        Root = I->Base;
      }
      if (!expr(Root, N))
        return false;
      Shift Sh;
      N.Accesses.push_back(Access{originOf(Root, Sh), false, {}});
      return true;
    }
    case Expr::EK_Field:
      return expr(cast<FieldExpr>(E)->Base, N);
    case Expr::EK_Deref:
      return expr(cast<DerefExpr>(E)->Ref, N);
    case Expr::EK_Copy:
      return !cast<CopyExpr>(E)->IsMove && expr(cast<CopyExpr>(E)->Place, N);
    case Expr::EK_Materialize:
      return expr(cast<MaterializeExpr>(E)->Value, N);
    case Expr::EK_Unary:
      return expr(cast<UnaryExpr>(E)->Sub, N);
    case Expr::EK_Binary:
      return !cast<BinaryExpr>(E)->Checked &&
             expr(cast<BinaryExpr>(E)->LHS, N) &&
             expr(cast<BinaryExpr>(E)->RHS, N);
    case Expr::EK_Cast:
      return !cast<CastExpr>(E)->Checked && expr(cast<CastExpr>(E)->Sub, N);
    case Expr::EK_Coerce:
      return expr(cast<CoerceExpr>(E)->Sub, N);
    case Expr::EK_Select: {
      const auto *Sel = cast<SelectExpr>(E);
      return expr(Sel->Cond, N) && expr(Sel->Then, N) && expr(Sel->Else, N);
    }
    case Expr::EK_Extent: {
      const auto *X = cast<ExtentExpr>(E);
      return X->What == ExtentExpr::Extent && expr(X->Base, N) &&
             expr(X->Dim, N);
    }
    case Expr::EK_Math:
      return llvm::all_of(cast<MathExpr>(E)->Args,
                          [&](const Expr *A) { return expr(A, N); });
    default:
      return false;
    }
  }

  /// Lets, `if`, and writes to elements and to variables of the body.
  bool stmt(const Stmt *St, Nest &N) {
    if (const auto *Blk = dyn_cast<BlockStmt>(St))
      return llvm::all_of(Blk->Stmts,
                          [&](const Stmt *X) { return stmt(X, N); });
    if (const auto *Let = dyn_cast<LetStmt>(St)) {
      N.Own.insert(Let->L);
      return (Let->L->Ty->isNumeric() || Let->L->Ty->isBool()) && Let->Init &&
             expr(Let->Init, N);
    }
    if (const auto *If = dyn_cast<IfStmt>(St))
      return !If->OnParam && expr(If->Cond, N) && stmt(If->Then, N) &&
             (!If->Else || stmt(If->Else, N));
    if (const auto *Fo = dyn_cast<ForStmt>(St)) {
      // Over constant bounds, as the weights of a stencil: its variable
      // takes their values.
      auto Lo = constant(Fo->Lo), Hi = constant(Fo->Hi);
      auto Step = constant(Fo->Step);
      if (!Lo || !Hi || Step != 1 || Fo->HasReduce || !Fo->Reductions.empty() ||
          Fo->NestRank || Fo->NestStop || Fo->CheckStep || Fo->CheckRange)
        return false;
      int64_t Last = Fo->Inclusive ? *Hi : *Hi - 1;
      if (Last < *Lo)
        Last = *Lo;
      N.Own.insert(Fo->Var);
      N.Ranges[Fo->Var] = {*Lo, Last};
      return stmt(Fo->Body, N);
    }
    const auto *As = dyn_cast<AssignStmt>(St);
    if (!As || As->DropOld != AssignStmt::DO_No || As->Checked || As->Raw ||
        As->Reduce || !expr(As->Value, N))
      return false;
    if (const auto *L = dyn_cast<LocalExpr>(As->Place))
      return N.Own.count(L->L) != 0;
    const auto *El = dyn_cast<ElementExpr>(As->Place);
    return El && element(El, true, N);
  }

  /// The nest that starts at \p Top, if it is one to fuse.
  bool nestAt(ForStmt *Top, Nest &N) {
    N.Loops.push_back(Top);
    while (N.Loops.back()->Body->Stmts.size() == 1)
      if (auto *Next = dyn_cast<ForStmt>(N.Loops.back()->Body->Stmts[0]))
        N.Loops.push_back(Next);
      else
        break;
    for (const ForStmt *L : N.Loops) {
      if (L->HasReduce || !L->Reductions.empty() || L->NestRank ||
          L->NestStop || L->CheckStep || L->CheckRange ||
          !isa<IntLitExpr>(L->Step))
        return false;
      N.Vars.insert(L->Var);
    }
    if (!stmt(N.Loops.back()->Body, N))
      return false;
    for (const ForStmt *L : N.Loops)
      if (!bound(L->Lo, N) || !bound(L->Hi, N))
        return false;
    return true;
  }

  /// What may lie between the nests: the declaration of a variable from
  /// views, extents and new arrays, which touches no element. Notes the
  /// variables it moves.
  static bool between(const Expr *E, VarSet &Moved) {
    if (!E)
      return false;
    switch (E->getKind()) {
    case Expr::EK_IntLit:
    case Expr::EK_Local:
      return true;
    case Expr::EK_Copy: {
      const auto *C = cast<CopyExpr>(E);
      if (C->IsMove)
        if (const auto *L = dyn_cast<LocalExpr>(C->Place))
          Moved.insert(L->L);
      return isa<LocalExpr>(C->Place);
    }
    case Expr::EK_Coerce:
      return between(cast<CoerceExpr>(E)->Sub, Moved);
    case Expr::EK_ViewOf:
      return isa<LocalExpr>(cast<ViewOfExpr>(E)->Array);
    case Expr::EK_Subview: {
      const auto *Sub = cast<SubviewExpr>(E);
      return !Sub->Checked && between(Sub->Base, Moved) &&
             llvm::all_of(Sub->Dims, [&](const SubviewExpr::Dim &D) {
               return D.IsRange && (!D.Lo || between(D.Lo, Moved)) &&
                      (!D.Hi || between(D.Hi, Moved));
             });
    }
    case Expr::EK_Extent: {
      const auto *X = cast<ExtentExpr>(E);
      return X->What == ExtentExpr::Extent && between(X->Base, Moved) &&
             (!X->Dim || between(X->Dim, Moved));
    }
    case Expr::EK_Binary: {
      const auto *Bin = cast<BinaryExpr>(E);
      return !Bin->Checked && between(Bin->LHS, Moved) &&
             between(Bin->RHS, Moved);
    }
    case Expr::EK_ArrayNew:
      return llvm::all_of(cast<ArrayNewExpr>(E)->Extents,
                          [&](const Expr *X) { return between(X, Moved); });
    default:
      return false;
    }
  }

  enum class Found { Loop, Stop, End };

  /// Looks for a loop in \p B from \p From on, past declarations and
  /// into the blocks.
  static Found scan(BlockStmt *B, size_t From, BlockStmt *&At, size_t &Index,
                    VarSet &Moved) {
    for (size_t K = From; K < B->Stmts.size(); ++K) {
      Stmt *St = B->Stmts[K];
      if (const auto *Let = dyn_cast<LetStmt>(St)) {
        if (!between(Let->Init, Moved))
          return Found::Stop;
      } else if (auto *Blk = dyn_cast<BlockStmt>(St)) {
        if (Blk->PerDim)
          return Found::Stop;
        Found R = scan(Blk, 0, At, Index, Moved);
        if (R != Found::End)
          return R;
      } else if (isa<ForStmt>(St)) {
        At = B;
        Index = K;
        return Found::Loop;
      } else {
        return Found::Stop;
      }
    }
    return Found::End;
  }

  /// The next statement after \p From in \p B, or in the blocks around
  /// that come next, if it is a loop and only declarations lie between.
  bool nextLoop(BlockStmt *B, size_t From, BlockStmt *&At, size_t &Index,
                VarSet &Moved) {
    Found R = scan(B, From, At, Index, Moved);
    for (size_t Up = Path.size(); R == Found::End && Up-- != 0;)
      R = scan(Path[Up].first, Path[Up].second + 1, At, Index, Moved);
    return R == Found::Loop;
  }

  static bool permutation(const std::vector<Index> &Indices, size_t Depth) {
    if (Indices.size() != Depth)
      return false;
    std::vector<bool> Seen(Depth);
    for (const Index &X : Indices) {
      if (X.Level < 0 || Seen[X.Level])
        return false;
      Seen[X.Level] = true;
    }
    return true;
  }

  /// Whether the two nests can be fused, and are worth it: they touch some
  /// of the same memory.
  bool fusible(const Nest &A, const Nest &B, const VarSet &Moved) {
    size_t Depth = A.Loops.size();
    if (B.Loops.size() != Depth)
      return false;
    for (size_t K = 0; K != Depth; ++K) {
      const ForStmt *X = A.Loops[K], *Y = B.Loops[K];
      if (X->Inclusive != Y->Inclusive || X->Var->Ty != Y->Var->Ty ||
          cast<IntLitExpr>(X->Step)->Value != cast<IntLitExpr>(Y->Step)->Value)
        return false;
    }
    // The first nest runs where the second one was: what it reads is still
    // there.
    for (const Local *L : A.Reads)
      if (Moved.count(L))
        return false;
    bool Shared = false;
    for (const Access &X : A.Accesses)
      for (const Access &Y : B.Accesses) {
        if (X.Origin && X.Origin == Y.Origin)
          Shared = true;
        if (!X.Write && !Y.Write)
          continue;
        if (X.Origin && Y.Origin && X.Origin != Y.Origin)
          continue;
        if (!X.Origin || X.Origin != Y.Origin || X.Indices != Y.Indices ||
            !permutation(X.Indices, Depth) ||
            !llvm::all_of(X.Indices, [](const Index &I) { return I.exact(); }))
          return false;
      }
    return Shared;
  }

  /// Whether the outer loops of the two nests can be fused with the first
  /// one \p S turns ahead (see the top of the file); \p Carried: an
  /// element is touched by both nests at different turns.
  bool shifted(const Nest &A, const Nest &B, const VarSet &Moved, int64_t &S,
               bool &Carried) {
    const ForStmt *X = A.Loops[0], *Y = B.Loops[0];
    for (const ForStmt *L : {X, Y})
      if (L->Inclusive || cast<IntLitExpr>(L->Step)->Value != 1)
        return false;
    if (X->Var->Ty != Y->Var->Ty)
      return false;
    for (const Local *L : A.Reads)
      if (Moved.count(L))
        return false;
    S = 0;
    Carried = false;
    bool Shared = false;
    for (const Access &P : A.Accesses)
      for (const Access &Q : B.Accesses) {
        if (P.Origin && P.Origin == Q.Origin)
          Shared = true;
        if (!P.Write && !Q.Write)
          continue;
        if (P.Origin && Q.Origin && P.Origin != Q.Origin)
          continue;
        if (!P.Origin || P.Origin != Q.Origin ||
            P.Indices.size() != Q.Indices.size())
          return false;
        // Along a dimension both index with the variable of the outer
        // loop: the same element is touched at turns `Q - P` apart.
        // With the loops of the bodies, the distance is a range.
        std::optional<std::pair<int64_t, int64_t>> Distance;
        for (size_t D = 0; D != P.Indices.size() && !Distance; ++D)
          if (P.Indices[D].Level == 0 && Q.Indices[D].Level == 0)
            Distance = {Q.Indices[D].Offset - P.Indices[D].OffsetHi,
                        Q.Indices[D].OffsetHi - P.Indices[D].Offset};
        if (!Distance)
          return false;
        S = std::max(S, Distance->second);
        Carried |= Distance->first != 0 || Distance->second != 0;
      }
    if (Carried && Threads && (X->Parallel || Y->Parallel))
      return false;
    return Shared;
  }

  /// Whether two bounds are written alike: they have the same value, the
  /// variables they read being the same and changed by nothing between.
  static bool same(const Expr *A, const Expr *B) {
    if (A == B)
      return true;
    if (A->getKind() != B->getKind())
      return false;
    switch (A->getKind()) {
    case Expr::EK_IntLit:
      return cast<IntLitExpr>(A)->Value == cast<IntLitExpr>(B)->Value;
    case Expr::EK_Local:
      return cast<LocalExpr>(A)->L == cast<LocalExpr>(B)->L;
    case Expr::EK_Copy:
      return same(cast<CopyExpr>(A)->Place, cast<CopyExpr>(B)->Place);
    case Expr::EK_Coerce:
      return same(cast<CoerceExpr>(A)->Sub, cast<CoerceExpr>(B)->Sub);
    case Expr::EK_Extent: {
      const auto *X = cast<ExtentExpr>(A), *Y = cast<ExtentExpr>(B);
      return X->What == Y->What && same(X->Base, Y->Base) &&
             (X->Dim && Y->Dim ? same(X->Dim, Y->Dim) : X->Dim == Y->Dim);
    }
    case Expr::EK_Binary: {
      const auto *X = cast<BinaryExpr>(A), *Y = cast<BinaryExpr>(B);
      return X->Op == Y->Op && same(X->LHS, Y->LHS) && same(X->RHS, Y->RHS);
    }
    default:
      return false;
    }
  }

  Expr *equal(Expr *A, Expr *B, SourceLoc Loc) {
    if (same(A, B))
      return nullptr;
    return Ctx.make<BinaryExpr>(BinaryOp::Eq, A, B, Ctx.getBool(), Loc);
  }

  Local *makeLocal(llvm::StringRef Name, Type *Ty) {
    auto *L = Ctx.make<Local>();
    L->Id = F.Locals.size();
    L->Name = Name;
    L->Ty = Ty;
    L->Mutable = false;
    L->IsParam = false;
    L->MayAlias = false;
    F.Locals.push_back(L);
    return L;
  }

  /// Puts the statements \p Run where the second nest was, under the test
  /// \p Cond, and removes the first nest.
  void place(BlockStmt *B, size_t I, BlockStmt *At, size_t Index, Expr *Cond,
             std::vector<Stmt *> Run, ForStmt *Top1, ForStmt *Top2,
             SourceLoc Loc, std::vector<Stmt *> Pre = {}) {
    Stmt *Out =
        Run.size() == 1 ? Run[0] : Ctx.make<BlockStmt>(std::move(Run), Loc);
    if (Cond)
      Out = Ctx.make<IfStmt>(
          Cond,
          isa<BlockStmt>(Out)
              ? cast<BlockStmt>(Out)
              : Ctx.make<BlockStmt>(std::vector<Stmt *>{Out}, Loc),
          Ctx.make<BlockStmt>(std::vector<Stmt *>{Top1, Top2}, Loc), Loc);
    if (!Pre.empty()) {
      Pre.push_back(Out);
      Out = Ctx.make<BlockStmt>(std::move(Pre), Loc);
    }
    Made.insert(Out);
    At->Stmts[Index] = Out;
    B->Stmts.erase(B->Stmts.begin() + I);
  }

  /// The turns of a nest of one loop in a block, the first loop `S` turns
  /// ahead of the second one.
  static constexpr int64_t BlockTurns = 512;

  /// Fuses the outer loops of the nest at \p B[I] and of the one at
  /// \p At[Index], the first one \p S turns ahead (see the top of the
  /// file).
  bool fuseShifted(BlockStmt *B, size_t I, BlockStmt *At, size_t Index,
                   const Nest &A, const Nest &N2, int64_t S, bool Carried) {
    ForStmt *X = A.Loops[0], *Y = N2.Loops[0];
    SourceLoc Loc = Y->Loc;
    Type *Ty = X->Var->Ty;
    auto Lit = [&](int64_t V) {
      return Ctx.make<IntLitExpr>(uint64_t(V), Ty, Loc);
    };
    auto Bin = [&](BinaryOp Op, Expr *L, Expr *R) {
      return Ctx.make<BinaryExpr>(Op, L, R, Ty, Loc);
    };
    // `e + v`, the constants summed: `(n - 1) + 1` is `n`.
    auto Plus = [&](Expr *E, int64_t V) -> Expr * {
      if (V == 0)
        return E;
      if (auto *L = dyn_cast<IntLitExpr>(E))
        return Lit(int64_t(L->Value) + V);
      if (auto *Sum = dyn_cast<BinaryExpr>(E))
        if (auto *R = dyn_cast<IntLitExpr>(Sum->RHS);
            R && !Sum->Checked &&
            (Sum->Op == BinaryOp::Add || Sum->Op == BinaryOp::Sub)) {
          V +=
              Sum->Op == BinaryOp::Add ? int64_t(R->Value) : -int64_t(R->Value);
          E = Sum->LHS;
          if (V == 0)
            return E;
        }
      return V > 0 ? Bin(BinaryOp::Add, E, Lit(V))
                   : Bin(BinaryOp::Sub, E, Lit(-V));
    };
    auto Read = [&](Local *L) {
      return Ctx.make<CopyExpr>(Ctx.make<LocalExpr>(L, Loc), Loc);
    };
    // The greater (or the smaller) of two bounds.
    auto Pick = [&](Expr *L, Expr *R, bool Max) -> Expr * {
      if (same(L, R))
        return L;
      const auto *P = dyn_cast<IntLitExpr>(L);
      const auto *Q = dyn_cast<IntLitExpr>(R);
      if (P && Q)
        return (int64_t(P->Value) > int64_t(Q->Value)) == Max ? L : R;
      Expr *Gt = Ctx.make<BinaryExpr>(BinaryOp::Gt, L, R, Ctx.getBool(), Loc);
      return Max ? Ctx.make<SelectExpr>(Gt, L, R, Loc)
                 : Ctx.make<SelectExpr>(Gt, R, L, Loc);
    };

    // The first nest runs over `lo1..hi1`, the second one over `lo2..hi2`.
    // They are fused over the turns `k` of the second one whose turn
    // `k + s` of the first one exists: `max(lo2, lo1 - s)..min(hi2, hi1 -
    // s)`. Before them, the turns of the second one that need none of the
    // first one, then those of the first one before `k + s`; after them,
    // the rest of the first one, then the rest of the second one, which
    // needs it. Each nest runs over its turns once, in order, when the
    // fused turns are not reversed: otherwise, the nests as they were.
    std::vector<Stmt *> Pre;
    auto Value = [&](Expr *E, llvm::StringRef Name) -> Expr * {
      if (isa<IntLitExpr>(E))
        return E;
      Local *L = makeLocal(Name, Ty);
      Pre.push_back(Ctx.make<LetStmt>(L, E, Loc));
      return Read(L);
    };
    Expr *LoE = Pick(Y->Lo, Plus(X->Lo, -S), true);
    Expr *HiE = Pick(Y->Hi, Plus(X->Hi, -S), false);
    Expr *Cond = nullptr;
    if (!same(LoE, HiE)) {
      const auto *P = dyn_cast<IntLitExpr>(LoE);
      const auto *Q = dyn_cast<IntLitExpr>(HiE);
      if (P && Q && int64_t(P->Value) > int64_t(Q->Value))
        return false;
      if (!P || !Q)
        Cond = Ctx.make<BinaryExpr>(BinaryOp::Le, LoE, HiE, Ctx.getBool(), Loc);
    }
    Expr *FLo = Value(LoE, "fuse.lo");
    Expr *FHi = Value(HiE, "fuse.hi");
    if (Cond)
      cast<BinaryExpr>(Cond)->LHS = FLo, cast<BinaryExpr>(Cond)->RHS = FHi;

    std::vector<Stmt *> Run;
    auto Alone = [&](ForStmt *O, Expr *Lo, Expr *End) {
      if (same(Lo, End))
        return;
      auto *L =
          Ctx.make<ForStmt>(O->Var, Lo, End, O->Step, false, O->Body, O->Loc);
      L->Parallel = O->Parallel;
      Run.push_back(L);
    };
    if (!same(LoE, Y->Lo))
      Alone(Y, Y->Lo, FLo);
    if (!same(Plus(LoE, S), X->Lo))
      Alone(X, X->Lo, Plus(FLo, S));
    if (A.Loops.size() == 1 && N2.Loops.size() == 1 && Carried) {
      // By blocks: `for k0 in lo..hi step b { end = min(k0 + b, hi);
      // for i in k0 + s..end + s { first } for k in k0..end { second } }`.
      Local *K0 = makeLocal("fuse.block", Ty);
      Local *End = makeLocal("fuse.end", Ty);
      Expr *More =
          Ctx.make<BinaryExpr>(BinaryOp::Gt, Bin(BinaryOp::Sub, FHi, Read(K0)),
                               Lit(BlockTurns), Ctx.getBool(), Loc);
      auto *First =
          Ctx.make<ForStmt>(X->Var, Plus(Read(K0), S), Plus(Read(End), S),
                            X->Step, false, X->Body, X->Loc);
      First->Parallel = X->Parallel;
      auto *Second = Ctx.make<ForStmt>(Y->Var, Read(K0), Read(End), Y->Step,
                                       false, Y->Body, Y->Loc);
      Second->Parallel = Y->Parallel;
      auto *Body = Ctx.make<BlockStmt>(
          std::vector<Stmt *>{
              Ctx.make<LetStmt>(
                  End,
                  Ctx.make<SelectExpr>(
                      More, Bin(BinaryOp::Add, Read(K0), Lit(BlockTurns)), FHi,
                      Loc),
                  Loc),
              First, Second},
          Loc);
      Run.push_back(
          Ctx.make<ForStmt>(K0, FLo, FHi, Lit(BlockTurns), false, Body, Loc));
    } else {
      // Turn by turn: `for k in lo..hi { let i = k + s; first; second }`.
      auto *Body = Ctx.make<BlockStmt>(
          std::vector<Stmt *>{
              Ctx.make<LetStmt>(X->Var, Plus(Read(Y->Var), S), Loc), X->Body,
              Y->Body},
          Loc);
      auto *L = Ctx.make<ForStmt>(Y->Var, FLo, FHi, Y->Step, false, Body, Loc);
      L->Parallel = !Carried && X->Parallel && Y->Parallel;
      Run.push_back(L);
    }
    if (!same(Plus(HiE, S), X->Hi))
      Alone(X, Plus(FHi, S), X->Hi);
    if (!same(HiE, Y->Hi))
      Alone(Y, FHi, Y->Hi);
    place(B, I, At, Index, Cond, std::move(Run), X, Y, Loc, std::move(Pre));
    return true;
  }

  /// Fuses the nest at \p B[I] with the next one, if they are to be fused.
  bool tryFuse(BlockStmt *B, size_t I) {
    auto *Top1 = cast<ForStmt>(B->Stmts[I]);
    Nest A;
    if (!nestAt(Top1, A))
      return false;
    BlockStmt *At = nullptr;
    size_t Index = 0;
    VarSet Moved;
    if (!nextLoop(B, I + 1, At, Index, Moved))
      return false;
    auto *Top2 = cast<ForStmt>(At->Stmts[Index]);
    Nest N2;
    if (!nestAt(Top2, N2))
      return false;
    if (!fusible(A, N2, Moved)) {
      int64_t S;
      bool Carried;
      if (!shifted(A, N2, Moved, S, Carried))
        return false;
      return fuseShifted(B, I, At, Index, A, N2, S, Carried);
    }

    SourceLoc Loc = Top2->Loc;
    Expr *Cond = nullptr;
    for (size_t K = 0; K != A.Loops.size(); ++K)
      for (auto [X, Y] : {std::pair{A.Loops[K]->Lo, N2.Loops[K]->Lo},
                          std::pair{A.Loops[K]->Hi, N2.Loops[K]->Hi}})
        if (Expr *Eq = equal(X, Y, Loc))
          Cond = Cond ? Ctx.make<BinaryExpr>(BinaryOp::LogAnd, Cond, Eq,
                                             Ctx.getBool(), Loc)
                      : Eq;

    // The fused nest: the loops of the first one, the bodies of both.
    std::vector<Stmt *> Inner{A.Loops.back()->Body};
    for (size_t K = 0; K != A.Loops.size(); ++K) {
      ForStmt *L1 = A.Loops[K];
      Inner.push_back(Ctx.make<LetStmt>(
          N2.Loops[K]->Var,
          Ctx.make<CopyExpr>(Ctx.make<LocalExpr>(L1->Var, Loc), Loc), Loc));
    }
    Inner.push_back(N2.Loops.back()->Body);
    Stmt *Fused = nullptr;
    for (size_t K = A.Loops.size(); K-- != 0;) {
      ForStmt *L1 = A.Loops[K];
      auto *Body = Fused ? Ctx.make<BlockStmt>(std::vector<Stmt *>{Fused}, Loc)
                         : Ctx.make<BlockStmt>(std::move(Inner), Loc);
      auto *L = Ctx.make<ForStmt>(L1->Var, L1->Lo, L1->Hi, L1->Step,
                                  L1->Inclusive, Body, L1->Loc);
      L->Parallel = L1->Parallel && N2.Loops[K]->Parallel;
      Fused = L;
    }
    place(B, I, At, Index, Cond, {Fused}, Top1, Top2, Loc);
    return true;
  }

public:
  Fuser(ASTContext &Ctx, Function &F, bool NoAlias, bool Threads)
      : Ctx(Ctx), F(F), Threads(Threads) {
    ParamsApart = NoAlias && llvm::none_of(F.Params, [](const Local *P) {
                    return P->MayAlias;
                  });
    collectInits(F.Body);
  }

  void block(BlockStmt *B) {
    if (!B)
      return;
    for (size_t I = 0; I < B->Stmts.size(); ++I) {
      Stmt *St = B->Stmts[I];
      if (Made.count(St))
        continue;
      if (isa<ForStmt>(St) && !B->PerDim && tryFuse(B, I)) {
        // The fused nest is where the second one was; what came after the
        // first one is now at I.
        --I;
        continue;
      }
      if (auto *Blk = dyn_cast<BlockStmt>(St)) {
        Path.push_back({B, I});
        block(Blk);
        Path.pop_back();
        continue;
      }
      // A nest does not leave the body of a loop or a branch.
      std::vector<std::pair<BlockStmt *, size_t>> Around;
      std::swap(Around, Path);
      if (auto *Fo = dyn_cast<ForStmt>(St))
        block(Fo->Body);
      else if (auto *If = dyn_cast<IfStmt>(St)) {
        block(If->Then);
        block(If->Else);
      } else if (auto *W = dyn_cast<WhileStmt>(St))
        block(W->Body);
      std::swap(Around, Path);
    }
  }
};

} // namespace

void fuseLoops(Module &M, ASTContext &Ctx, bool NoAlias, bool Threads) {
  for (Function *F : M.Functions)
    if (F->Body)
      Fuser(Ctx, *F, NoAlias, Threads).block(F->Body);
}

} // namespace hir
} // namespace sverd
