//===- ASTToHIR.h - Lowering of the typed AST to HIR ------------*- C++ -*-===//
#ifndef SVERD_LOWER_ASTTOHIR_H
#define SVERD_LOWER_ASTTOHIR_H

#include "sverd/AST/ASTContext.h"
#include "sverd/HIR/HIR.h"
#include <memory>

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
  /// One object per module (plan §3.14).
  bool Separate = false;
};

hir::Module lowerToHIR(const TranslationUnit &TU, ASTContext &Ctx,
                       const LowerOptions &Options = LowerOptions());

/// Lowers what the evaluation of constant expressions needs (plan §3.10),
/// while Sema is still at work: an expression, then the `const fn` it calls,
/// each once its body is checked.
class ConstLowering {
  struct Impl;
  std::unique_ptr<Impl> I;

public:
  explicit ConstLowering(ASTContext &Ctx);
  ~ConstLowering();

  /// A function without parameters that returns the value of \p E, an
  /// expression Sema checked without errors.
  hir::Function *expression(const Expr *E);
  /// A function that what was lowered calls and whose body is not lowered
  /// yet; null when there is none left. The caller answers with lowerBody
  /// if the body is checked and has no errors, with defer if it is being
  /// checked, and with nothing if it has errors.
  const FunctionDecl *nextPending();
  void lowerBody(const FunctionDecl *F);
  void defer(const FunctionDecl *F);
  /// Binds the calls of generic functions, in \p F and in the bodies
  /// lowered so far, to instances, made here. True if that asked for
  /// functions still to lower: those a type gives a concept.
  bool instantiate(hir::Function *F, DiagnosticEngine &Diags);
  /// The declaration a function lowered here, or the generic of an
  /// instance made here, comes from.
  const FunctionDecl *declOf(const hir::Function *F) const;
};

/// Linker name of a Sverd function (plan §6.6): `_Sv`, the module, the type
/// of the impl block if any (after `N`), the name (an operator is `O` and a
/// two-letter code), then the parameter types.
std::string mangle(llvm::StringRef Module, const FunctionDecl *F);
/// Appends to \p Out the code of \p T in a linker name. An instance of a
/// generic struct is its name, then `I`, its arguments and `E`.
/// With \p Qualify, a struct or an enum carries the name of its module, so
/// that the name is the same in every object. \p Unstable is set when the
/// type has no name that another object would give it too: a closure.
void mangleType(const Type *T, std::string &Out, bool Qualify = false,
                bool *Unstable = nullptr);

/// Whether \p Op on integers of type \p T has an undefined case that the
/// debug checks catch.
bool isCheckedOp(BinaryOp Op, const Type *T);

} // namespace sverd

#endif
