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
  /// At the entry of each function, check that no mutable reference
  /// parameter overlaps another parameter (`-fcheck-alias`, plan §3.4).
  bool CheckAlias = false;
  /// Keep `assert(cond)`; when false it disappears, condition included.
  bool Asserts = true;
};

hir::Module lowerToHIR(const TranslationUnit &TU, ASTContext &Ctx,
                       const LowerOptions &Options = LowerOptions());

/// Linker name of a Sverd function (plan §6.6): `_Sv`, the module, the type
/// of the impl block if any (after `N`), the name (an operator is `O` and a
/// two-letter code), then the parameter types.
std::string mangle(llvm::StringRef Module, const FunctionDecl *F);

} // namespace sverd

#endif
