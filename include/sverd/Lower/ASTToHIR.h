//===- ASTToHIR.h - Lowering of the typed AST to HIR ------------*- C++ -*-===//
#ifndef SVERD_LOWER_ASTTOHIR_H
#define SVERD_LOWER_ASTTOHIR_H

#include "sverd/AST/ASTContext.h"
#include "sverd/HIR/HIR.h"

namespace sverd {

/// Lowers a translation unit that Sema accepted without errors.
struct LowerOptions {
  /// Insert the debug checks: array bounds, signed overflow, division by
  /// zero, shift amounts, zero loop step (plan §7).
  bool Checks = false;
  /// Keep `assert(cond)`; when false it disappears, condition included.
  bool Asserts = true;
};

hir::Module lowerToHIR(const TranslationUnit &TU, ASTContext &Ctx,
                       const LowerOptions &Options = LowerOptions());

/// Linker name of a Sverd function: `_Sv`, the module, the name, then the
/// parameter types (plan §6.6).
std::string mangle(llvm::StringRef Module, llvm::StringRef Name,
                   const FunctionType *Ty);

} // namespace sverd

#endif
