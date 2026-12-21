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
  if (!Changed)
    return PreservedAnalyses::all();
  PreservedAnalyses PA;
  PA.preserveSet<CFGAnalyses>();
  return PA;
}

} // namespace sverd
