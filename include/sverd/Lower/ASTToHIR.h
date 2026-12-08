//===- ASTToHIR.h - Lowering of the typed AST to HIR ------------*- C++ -*-===//
#ifndef SVERD_LOWER_ASTTOHIR_H
#define SVERD_LOWER_ASTTOHIR_H

#include "sverd/AST/ASTContext.h"
#include "sverd/HIR/HIR.h"

namespace sverd {

/// Lowers a translation unit that Sema accepted without errors.
hir::Module lowerToHIR(const TranslationUnit &TU, ASTContext &Ctx);

/// Linker name of a Sverd function: `_Sv`, the module, the name, then the
/// parameter types (plan §6.6).
std::string mangle(llvm::StringRef Module, llvm::StringRef Name,
                   const FunctionType *Ty);

} // namespace sverd

#endif
