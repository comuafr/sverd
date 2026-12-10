//===- Monomorphize.h - From generic HIR to concrete HIR --------*- C++ -*-===//
#ifndef SVERD_LOWER_MONOMORPHIZE_H
#define SVERD_LOWER_MONOMORPHIZE_H

#include "sverd/HIR/HIR.h"

namespace sverd {

/// Takes the module from the generic state of the HIR to the concrete one
/// (plan §3.9, §6.3).
///
/// First the generic functions are checked as they are defined: moves and
/// the guardrails of plan §3.4, a type parameter being a type that is
/// moved and that may hold references. Then each call of a generic
/// function is bound to an instance, a copy of the function where the type
/// arguments replace the parameters; instances are made once per list of
/// arguments, as they are met. The generic functions leave the module.
///
/// Returns false if errors were reported.
bool monomorphize(hir::Module &M, ASTContext &Ctx, DiagnosticEngine &Diags);

} // namespace sverd

#endif
