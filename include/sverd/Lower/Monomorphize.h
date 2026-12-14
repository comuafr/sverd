//===- Monomorphize.h - From generic HIR to concrete HIR --------*- C++ -*-===//
#ifndef SVERD_LOWER_MONOMORPHIZE_H
#define SVERD_LOWER_MONOMORPHIZE_H

#include "sverd/HIR/HIR.h"
#include <functional>
#include <memory>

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

/// The instances of the generic functions a constant expression calls
/// (plan §3.10): the interpreter only runs concrete functions. They are
/// made as they are met and kept from one expression to the next.
class ConstInstances {
  struct Impl;
  std::unique_ptr<Impl> I;

public:
  /// \p DeclFor gives the function of a declaration, for the witnesses of
  /// a concept, which no call names.
  ConstInstances(ASTContext &Ctx,
                 std::function<hir::Function *(const FunctionDecl *)> DeclFor);
  ~ConstInstances();
  /// Binds, once, the calls of generic functions in the concrete \p F to
  /// instances.
  void bind(hir::Function &F, DiagnosticEngine &Diags);
  /// Gives a body to each instance whose generic has one by now.
  void instantiate(DiagnosticEngine &Diags);
  /// The generic \p F is an instance of, or \p F itself.
  const hir::Function *genericOf(const hir::Function *F) const;
};

} // namespace sverd

#endif
