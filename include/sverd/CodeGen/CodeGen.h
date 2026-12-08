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
};

/// Lowers a verified HIR module to LLVM IR, following plan §7.
std::unique_ptr<llvm::Module> generateLLVM(const hir::Module &M,
                                           llvm::LLVMContext &Context,
                                           const llvm::TargetMachine &TM,
                                           const CodeGenOptions &Options,
                                           const SourceManager &SM);

} // namespace sverd

#endif
