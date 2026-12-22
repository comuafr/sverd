//===- Interleave.h - Arithmetic on interleaved pairs -----------*- C++ -*-===//
#ifndef SVERD_CODEGEN_INTERLEAVE_H
#define SVERD_CODEGEN_INTERLEAVE_H

#include "llvm/IR/PassManager.h"

namespace sverd {

/// After the loop vectorizer: where it splits pairs of numbers stored side
/// by side (the real and imaginary parts of `complex<T>`) into a vector of
/// the first and one of the second, computes on each, and puts them side by
/// side again, does the same arithmetic on the pairs as they are, with
/// shuffles that stay within each pair (D111).
class InterleavePairsPass : public llvm::PassInfoMixin<InterleavePairsPass> {
public:
  llvm::PreservedAnalyses run(llvm::Function &F,
                              llvm::FunctionAnalysisManager &AM);
};

} // namespace sverd

#endif
