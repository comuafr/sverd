//===- CodeGen.h - HIR to LLVM IR -------------------------------*- C++ -*-===//
#ifndef SVERD_CODEGEN_CODEGEN_H
#define SVERD_CODEGEN_CODEGEN_H

#include "sverd/HIR/HIR.h"
#include "llvm/IR/Module.h"
#include "llvm/Target/TargetMachine.h"
#include <memory>
#include <string>

namespace sverd {

struct CodeGenOptions {
  /// Emitted as the `target-cpu` and `target-features` function attributes;
  /// without them LLVM does not use AVX or SVE (plan §6.2).
  std::string CPU;
  std::string Features;
  /// `-fno-noalias` clears it, to diagnose suspected aliasing bugs.
  bool NoAlias = true;
  /// `-ffp-contract=off` clears it (plan §3.11).
  bool FPContract = true;
  /// `-g`: line tables, so that a debugger or a profiler finds the source
  /// (plan §6.5). Types and variables come in M2.
  bool DebugInfo = false;
  /// `-fcore-dump`: a panic leaves a core dump, where the system writes
  /// them. Without it the runtime asks for none.
  bool CoreDump = false;
  /// `-fthreads` (plan §3.13, D49): the iterations of a `parallel for` are
  /// shared out between threads by the OpenMP runtime.
  bool Threads = false;
  /// `-fthreads-min=`: a loop of fewer iterations stays on one thread,
  /// when its body is the simplest; fewer are enough for a body that costs
  /// more, two when it has a loop whose length is not known.
  uint64_t ThreadsMin = 1000;
  /// At `-O3`, unless `-fno-unroll-and-jam`: two passes of the outer loop
  /// of a pair are fused in the inner one, where that saves a read and a
  /// write of an element (plan §7).
  bool UnrollAndJam = false;
};

/// Lowers a verified HIR module to LLVM IR, following plan §7.
std::unique_ptr<llvm::Module> generateLLVM(const hir::Module &M,
                                           llvm::LLVMContext &Context,
                                           const llvm::TargetMachine &TM,
                                           const CodeGenOptions &Options,
                                           const SourceManager &SM);

} // namespace sverd

#endif
