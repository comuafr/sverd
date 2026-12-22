//===- Interleave.cpp - Arithmetic on interleaved pairs
//--------------------===//
//
// The loop vectorizer reads an array of pairs, the real and imaginary parts
// of `complex<T>`, as two vectors: the first number of each pair, and the
// second. On AVX2 that is two shuffles across the halves of the register
// for each vector read (`vperm2f128`, `vinsertf128`, `vunpcklpd`), and as
// many to put the results side by side again before the store:
//
//   %re = shufflevector <8 x double> %w, poison, <0, 2, 4, 6>
//   %im = shufflevector <8 x double> %w, poison, <1, 3, 5, 7>
//   ... arithmetic on the parts ...
//   %v = shufflevector <4 x double> %r, %i, <0, 4, 1, 5, 2, 6, 3, 7>
//
// From such an interleaving shuffle, this pass walks the two trees, `%r`
// and `%i`, together, and builds one tree on the pairs as they are: the
// same operation on both sides is that operation on the pairs; a
// subtraction on the real side and an addition on the imaginary side are
// both, and a blend (`vaddsubpd`, `vfmaddsub` with a product); a factor
// read on both sides (`a.re * b.re` and `a.re * b.im`) is the pairs with
// their first number twice (`vmovddup`); a pair whose sides are swapped
// is one in-lane shuffle (`vpermilpd`). Every shuffle it makes takes the
// two lanes of a pair from the two lanes of a pair: none crosses the
// halves of a register. The product of two complex numbers is then what
// gcc makes of it, two products and one `vfmaddsub`.
//
// Each lane computes what it did, with the same operands in the same
// order (an operation that commutes may see its operands swapped) and the
// fast-math flags common to both sides. Where a node does not fit, the
// pass leaves the root as it is (D111).
//
//===----------------------------------------------------------------------===//

#include "sverd/CodeGen/Interleave.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/Analysis/VectorUtils.h"
#include "llvm/IR/IRBuilder.h"
#include "llvm/IR/InstIterator.h"
#include "llvm/IR/Instructions.h"
#include "llvm/IR/IntrinsicInst.h"
#include "llvm/IR/PatternMatch.h"
#include "llvm/IR/ValueHandle.h"
#include "llvm/Transforms/Utils/Local.h"

#include <array>
#include <optional>

using namespace llvm;
using namespace llvm::PatternMatch;

namespace sverd {
namespace {

/// What a vector of N lanes takes from a vector `W` of N pairs: lane `K`
/// of each pair (`shufflevector W, poison, <K, K + 2, ...>`).
struct Half {
  Value *W;
  unsigned K;
};

std::optional<Half> halfOf(Value *V, unsigned N) {
  auto *S = dyn_cast<ShuffleVectorInst>(V);
  if (!S || !isa<UndefValue>(S->getOperand(1)))
    return std::nullopt;
  auto *Src = dyn_cast<FixedVectorType>(S->getOperand(0)->getType());
  ArrayRef<int> M = S->getShuffleMask();
  if (!Src || Src->getNumElements() != 2 * N || M.size() != N ||
      (M[0] != 0 && M[0] != 1))
    return std::nullopt;
  for (unsigned J = 0; J < N; ++J)
    if (M[J] != M[0] + 2 * static_cast<int>(J))
      return std::nullopt;
  return Half{S->getOperand(0), static_cast<unsigned>(M[0])};
}

/// About how many shuffles pairing `R` and `I` takes, looking `Depth`
/// operations down: which order to try first for the operands of an
/// operation that commutes. `a.im * b.re` may come as `b.re * a.im`, and
/// pairing it with `a.re * b.im` as written would take two blends of `a`
/// and `b` where one shuffle of each does.
unsigned cost(Value *R, Value *I, unsigned N, unsigned Depth) {
  std::optional<Half> HR = halfOf(R, N), HI = halfOf(I, N);
  if (HR && HI)
    return HR->W != HI->W ? 2 : HR->K == 0 && HI->K == 1 ? 0 : 1;
  auto *BR = dyn_cast<BinaryOperator>(R), *BI = dyn_cast<BinaryOperator>(I);
  if (!BR || !BI || Depth == 0)
    return 1;
  auto Sum = [&](bool Swap) {
    return cost(BR->getOperand(0), BI->getOperand(Swap ? 1 : 0), N, Depth - 1) +
           cost(BR->getOperand(1), BI->getOperand(Swap ? 0 : 1), N, Depth - 1);
  };
  return BI->isCommutative() ? std::min(Sum(false), Sum(true)) : Sum(false);
}

/// `<0, N, 1, N + 1, ...>`: the lanes of two vectors of N side by side.
SmallVector<int> interleaving(unsigned N) {
  SmallVector<int> M;
  for (unsigned J = 0; J < N; ++J) {
    M.push_back(J);
    M.push_back(N + J);
  }
  return M;
}

bool isInterleaving(ShuffleVectorInst *S, unsigned N) {
  return S->getShuffleMask() == ArrayRef<int>(interleaving(N));
}

/// The intrinsics that compute lane by lane, all their operands vectors of
/// the type of their result.
bool isLanewise(Intrinsic::ID ID) {
  switch (ID) {
  case Intrinsic::fma:
  case Intrinsic::fmuladd:
  case Intrinsic::sqrt:
  case Intrinsic::fabs:
  case Intrinsic::minnum:
  case Intrinsic::maxnum:
  case Intrinsic::copysign:
    return true;
  default:
    return false;
  }
}

/// Builds the pairs of a root, before it.
class Pairs {
  IRBuilder<> B;
  /// Lanes of each side.
  unsigned N;
  DenseMap<std::pair<Value *, Value *>, Value *> Done;
  /// What was made, to be removed when the root does not fit.
  SmallVector<Instruction *> Made;
  unsigned Depth = 0;

  Value *made(Value *V) {
    if (auto *I = dyn_cast<Instruction>(V))
      Made.push_back(I);
    return V;
  }

  /// Each pair from the first lane of a pair of `A` and the second of
  /// one of `C`, the lanes `KA` and `KC` of these.
  Value *select(Value *A, unsigned KA, Value *C, unsigned KC) {
    bool Same = A == C;
    SmallVector<int> M;
    for (unsigned J = 0; J < N; ++J) {
      M.push_back(2 * J + KA);
      M.push_back((Same ? 0 : 2 * N) + 2 * J + KC);
    }
    return made(
        B.CreateShuffleVector(A, Same ? PoisonValue::get(A->getType()) : C, M));
  }

  /// The fast-math flags of both sides.
  Value *flagged(Value *V, Instruction *R, Instruction *I) {
    if (auto *New = dyn_cast<Instruction>(V)) {
      New->copyIRFlags(R);
      New->andIRFlags(I);
    }
    return made(V);
  }

  Value *make(Value *R, Value *I);

public:
  Pairs(Instruction *At, unsigned N) : B(At), N(N) {}

  /// The vector of N pairs whose first lanes are `R` and second lanes
  /// `I`, or null.
  Value *pair(Value *R, Value *I) {
    if (R->getType() != I->getType() || Depth > 64)
      return nullptr;
    if (auto It = Done.find({R, I}); It != Done.end())
      return It->second;
    ++Depth;
    Value *V = make(R, I);
    --Depth;
    if (V)
      Done[{R, I}] = V;
    return V;
  }

  void discard() {
    for (Instruction *I : reverse(Made))
      if (I->use_empty())
        I->eraseFromParent();
  }
};

Value *Pairs::make(Value *R, Value *I) {
  // Lanes of vectors of pairs: the vector itself, or one shuffle within
  // the pairs.
  std::optional<Half> HR = halfOf(R, N), HI = halfOf(I, N);
  if (HR && HI) {
    if (HR->W == HI->W && HR->K == 0 && HI->K == 1)
      return HR->W;
    if (HR->W->getType() != HI->W->getType())
      return nullptr;
    return select(HR->W, HR->K, HI->W, HI->K);
  }

  // The same pair in every lane: hoisted out of the loop later.
  auto Uniform = [](Value *V) { return isa<Constant>(V) || getSplatValue(V); };
  if (Uniform(R) && Uniform(I))
    return made(B.CreateShuffleVector(R, I, interleaving(N)));

  Value *A, *C;
  if (match(R, m_FNeg(m_Value(A))) && match(I, m_FNeg(m_Value(C)))) {
    Value *X = pair(A, C);
    return X ? flagged(B.CreateFNeg(X), cast<Instruction>(R),
                       cast<Instruction>(I))
             : nullptr;
  }

  auto *BR = dyn_cast<BinaryOperator>(R), *BI = dyn_cast<BinaryOperator>(I);
  if (BR && BI) {
    auto OR = BR->getOpcode(), OI = BI->getOpcode();
    // Pairs the operands, those of `I` swapped if `Swap`.
    auto Operands = [&](bool Swap) -> std::pair<Value *, Value *> {
      Value *X = pair(BR->getOperand(0), BI->getOperand(Swap ? 1 : 0));
      Value *Y =
          X ? pair(BR->getOperand(1), BI->getOperand(Swap ? 0 : 1)) : nullptr;
      return {X, Y};
    };
    // The cheaper order first.
    auto Both = [&](bool Commutes) -> std::pair<Value *, Value *> {
      auto Cost = [&](bool Swap) {
        return cost(BR->getOperand(0), BI->getOperand(Swap ? 1 : 0), N, 2) +
               cost(BR->getOperand(1), BI->getOperand(Swap ? 0 : 1), N, 2);
      };
      bool First = Commutes && Cost(true) < Cost(false);
      auto [X, Y] = Operands(First);
      if ((!X || !Y) && Commutes)
        std::tie(X, Y) = Operands(!First);
      return {X, Y};
    };
    if (OR == OI && (OR == Instruction::FAdd || OR == Instruction::FSub ||
                     OR == Instruction::FMul || OR == Instruction::FDiv)) {
      auto [X, Y] = Both(BR->isCommutative());
      if (!X || !Y)
        return nullptr;
      return flagged(B.CreateBinOp(OR, X, Y), BR, BI);
    }
    // A subtraction on one side and an addition on the other: both, and
    // a blend.
    if ((OR == Instruction::FSub && OI == Instruction::FAdd) ||
        (OR == Instruction::FAdd && OI == Instruction::FSub)) {
      auto [X, Y] = Both(/*Commutes=*/OI == Instruction::FAdd);
      if (!X || !Y)
        return nullptr;
      Value *Sub = flagged(B.CreateFSub(X, Y), BR, BI);
      Value *Add = flagged(B.CreateFAdd(X, Y), BR, BI);
      return OR == Instruction::FSub ? select(Sub, 0, Add, 1)
                                     : select(Add, 0, Sub, 1);
    }
  }

  // One side negated, as in a conjugate.
  if (match(I, m_FNeg(m_Value(C)))) {
    Value *X = pair(R, C);
    if (!X)
      return nullptr;
    return select(X, 0, made(B.CreateFNegFMF(X, cast<Instruction>(I))), 1);
  }
  if (match(R, m_FNeg(m_Value(A)))) {
    Value *X = pair(A, I);
    if (!X)
      return nullptr;
    return select(made(B.CreateFNegFMF(X, cast<Instruction>(R))), 0, X, 1);
  }

  auto *CR = dyn_cast<IntrinsicInst>(R), *CI = dyn_cast<IntrinsicInst>(I);
  if (CR && CI && CR->getIntrinsicID() == CI->getIntrinsicID() &&
      isLanewise(CR->getIntrinsicID())) {
    SmallVector<Value *> Args;
    for (unsigned K = 0; K < CR->arg_size(); ++K) {
      Value *X = pair(CR->getArgOperand(K), CI->getArgOperand(K));
      if (!X)
        return nullptr;
      Args.push_back(X);
    }
    return flagged(
        B.CreateIntrinsic(Args[0]->getType(), CR->getIntrinsicID(), Args), CR,
        CI);
  }
  return nullptr;
}

/// A recurrence of a vector loop, `P = phi [Init, ...], [U, ...]` with
/// `U = P op X` (the partial sums of a reduction), `P` read by `U` alone.
struct Recurrence {
  PHINode *P;
  BinaryOperator *U;
  Value *X;
  Value *Init;
  BasicBlock *From;
};

std::optional<Recurrence> recurrenceOf(PHINode *P) {
  auto *Ty = dyn_cast<FixedVectorType>(P->getType());
  if (!Ty || !Ty->getElementType()->isFloatingPointTy() ||
      P->getNumIncomingValues() != 2 || !P->hasOneUse())
    return std::nullopt;
  auto *U = dyn_cast<BinaryOperator>(P->user_back());
  if (!U || (U->getOpcode() != Instruction::FAdd &&
             U->getOpcode() != Instruction::FMul))
    return std::nullopt;
  Value *X = U->getOperand(0) == P ? U->getOperand(1) : U->getOperand(0);
  if (X == P)
    return std::nullopt;
  for (unsigned K = 0; K < 2; ++K)
    if (P->getIncomingValue(K) == U && P->getIncomingValue(1 - K) != U)
      return Recurrence{P, U, X, P->getIncomingValue(1 - K),
                        P->getIncomingBlock(1 - K)};
  return std::nullopt;
}

/// Two recurrences `A` and `B` of the loop whose header is `BB`, one on
/// the pairs: a recurrence on vectors of pairs, the first lanes those of
/// `A`, the second those of `B`, split after the loop.
bool pairRecurrences(Recurrence &A, Recurrence &B, unsigned N) {
  Instruction *At = A.U->comesBefore(B.U) ? B.U : A.U;
  Pairs P(At, N);
  Value *X = P.pair(A.X, B.X);
  if (!X) {
    P.discard();
    return false;
  }
  auto *Wide = cast<FixedVectorType>(X->getType());
  BasicBlock *Header = A.P->getParent();
  IRBuilder<> Pre(A.From->getTerminator());
  Value *Init = Pre.CreateShuffleVector(A.Init, B.Init, interleaving(N));
  PHINode *W = PHINode::Create(Wide, 2, "pairs", Header->begin());
  IRBuilder<> In(At);
  auto *U = cast<BinaryOperator>(In.CreateBinOp(A.U->getOpcode(), X, W));
  U->copyIRFlags(A.U);
  U->andIRFlags(B.U);
  W->addIncoming(Init, A.From);
  W->addIncoming(
      U, A.P->getIncomingBlock(A.P->getIncomingValue(0) == A.U ? 0 : 1));
  // What read the sums reads their lanes of the pairs.
  SmallVector<int> Half[2];
  for (unsigned J = 0; J < N; ++J) {
    Half[0].push_back(2 * J);
    Half[1].push_back(2 * J + 1);
  }
  // The pairs as they leave the loop, by block of a phi that takes the
  // sums out of it (LCSSA).
  DenseMap<BasicBlock *, PHINode *> Leaving;
  for (auto [K, R] : enumerate(std::array<Recurrence *, 2>{&A, &B})) {
    for (Use &Us : make_early_inc_range(R->U->uses())) {
      auto *User = cast<Instruction>(Us.getUser());
      if (User == R->P)
        continue;
      auto *UP = dyn_cast<PHINode>(User);
      if (UP && UP->getParent() != Header &&
          all_of(UP->incoming_values(), [&](Value *V) { return V == R->U; })) {
        // The pairs leave the loop, split after it.
        BasicBlock *Exit = UP->getParent();
        PHINode *&L = Leaving[Exit];
        if (!L) {
          L = PHINode::Create(Wide, UP->getNumIncomingValues(), "pairs.out",
                              Exit->begin());
          for (BasicBlock *From : UP->blocks())
            L->addIncoming(U, From);
        }
        IRBuilder<> Out(&*Exit->getFirstInsertionPt());
        UP->replaceAllUsesWith(
            Out.CreateShuffleVector(L, PoisonValue::get(Wide), Half[K]));
        UP->eraseFromParent();
        continue;
      }
      Instruction *Where = User;
      if (UP)
        Where = UP->getIncomingBlock(Us)->getTerminator();
      IRBuilder<> Out(Where);
      Us.set(Out.CreateShuffleVector(U, PoisonValue::get(Wide), Half[K]));
    }
    R->U->replaceAllUsesWith(PoisonValue::get(R->U->getType()));
    R->P->replaceAllUsesWith(PoisonValue::get(R->P->getType()));
    R->U->eraseFromParent();
    R->P->eraseFromParent();
    RecursivelyDeleteTriviallyDeadInstructions(R->X);
    RecursivelyDeleteTriviallyDeadInstructions(R->Init);
  }
  return true;
}

} // namespace

PreservedAnalyses InterleavePairsPass::run(Function &F,
                                           FunctionAnalysisManager &) {
  // Rewriting a root can remove another, read by it alone.
  SmallVector<WeakTrackingVH> Roots;
  for (Instruction &I : instructions(F))
    if (auto *S = dyn_cast<ShuffleVectorInst>(&I)) {
      auto *Ty = dyn_cast<FixedVectorType>(S->getOperand(0)->getType());
      if (Ty && Ty->getElementType()->isFloatingPointTy() &&
          Ty->getNumElements() >= 2 && !isa<UndefValue>(S->getOperand(1)) &&
          isInterleaving(S, Ty->getNumElements()))
        Roots.push_back(S);
    }

  bool Changed = false;
  for (WeakTrackingVH &H : Roots) {
    auto *S = dyn_cast_or_null<ShuffleVectorInst>(H);
    if (!S)
      continue;
    unsigned N =
        cast<FixedVectorType>(S->getOperand(0)->getType())->getNumElements();
    Pairs P(S, N);
    Value *V = P.pair(S->getOperand(0), S->getOperand(1));
    if (!V || V == S) {
      P.discard();
      continue;
    }
    S->replaceAllUsesWith(V);
    RecursivelyDeleteTriviallyDeadInstructions(S);
    Changed = true;
  }

  // Reductions: the partial sums of the real parts and those of the
  // imaginary parts are two recurrences of the loop, with no interleaving
  // to start from. Two whose values pair are one on the pairs.
  for (BasicBlock &BB : F) {
    SmallVector<std::optional<Recurrence>> Rs;
    for (PHINode &P : BB.phis())
      if (auto R = recurrenceOf(&P))
        Rs.push_back(R);
    // Every two that may go together, in either order, the cheapest
    // first: the real and imaginary sums of one part of the unrolled loop
    // rather than two real sums.
    struct Candidate {
      unsigned Cost, I, J;
    };
    SmallVector<Candidate> Cs;
    for (unsigned I = 0; I < Rs.size(); ++I)
      for (unsigned J = 0; J < Rs.size(); ++J)
        if (I != J && Rs[I]->P->getType() == Rs[J]->P->getType() &&
            Rs[I]->U->getOpcode() == Rs[J]->U->getOpcode() &&
            Rs[I]->U->getParent() == Rs[J]->U->getParent()) {
          unsigned N =
              cast<FixedVectorType>(Rs[I]->P->getType())->getNumElements();
          Cs.push_back({cost(Rs[I]->X, Rs[J]->X, N, 3), I, J});
        }
    llvm::stable_sort(Cs, [](const Candidate &L, const Candidate &R) {
      return L.Cost < R.Cost;
    });
    for (const Candidate &C : Cs) {
      if (!Rs[C.I] || !Rs[C.J])
        continue;
      unsigned N =
          cast<FixedVectorType>(Rs[C.I]->P->getType())->getNumElements();
      if (pairRecurrences(*Rs[C.I], *Rs[C.J], N)) {
        Rs[C.I].reset();
        Rs[C.J].reset();
        Changed = true;
      }
    }
  }
  if (!Changed)
    return PreservedAnalyses::all();
  PreservedAnalyses PA;
  PA.preserveSet<CFGAnalyses>();
  return PA;
}

} // namespace sverd
