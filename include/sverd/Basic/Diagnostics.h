//===- Diagnostics.h - Error reporting --------------------------*- C++ -*-===//
#ifndef SVERD_BASIC_DIAGNOSTICS_H
#define SVERD_BASIC_DIAGNOSTICS_H

#include "sverd/Basic/SourceManager.h"
#include "llvm/ADT/STLFunctionalExtras.h"
#include "llvm/ADT/Twine.h"
#include "llvm/Support/raw_ostream.h"
#include <string>
#include <vector>

namespace sverd {

enum class DiagLevel { Error, Warning, Note };

struct Diagnostic {
  DiagLevel Level;
  SourceLoc Loc;
  std::string Message;
};

/// Prints diagnostics as `file:line:col: error: message` followed by the
/// source line and a caret. Every diagnostic is also recorded, for --verify.
class DiagnosticEngine {
  const SourceManager &SM;
  llvm::raw_ostream &OS;
  std::vector<Diagnostic> Diags;
  unsigned NumErrors = 0;
  bool Quiet = false;
  bool MainFileWarnings = false;
  bool Dropped = false;
  bool Hidden = false;

public:
  DiagnosticEngine(const SourceManager &SM, llvm::raw_ostream &OS)
      : SM(SM), OS(OS) {}

  void report(DiagLevel Level, SourceLoc Loc, const llvm::Twine &Message);
  void error(SourceLoc Loc, const llvm::Twine &Message) {
    report(DiagLevel::Error, Loc, Message);
  }
  void warning(SourceLoc Loc, const llvm::Twine &Message) {
    report(DiagLevel::Warning, Loc, Message);
  }
  void note(SourceLoc Loc, const llvm::Twine &Message) {
    report(DiagLevel::Note, Loc, Message);
  }

  /// Takes out those for which \p Is is true, each with its notes: what
  /// was reported from \p First on.
  void drop(size_t First, llvm::function_ref<bool(const Diagnostic &)> Is);
  /// When quiet, diagnostics are recorded but not printed.
  void setQuiet(bool Q) { Quiet = Q; }
  /// Keep only the warnings of the file being compiled: those of the
  /// modules it imports were given when they were compiled.
  void setMainFileWarningsOnly(bool On) { MainFileWarnings = On; }
  unsigned getNumErrors() const { return NumErrors; }
  bool hasErrors() const { return NumErrors != 0; }
  const std::vector<Diagnostic> &getDiagnostics() const { return Diags; }
  const SourceManager &getSourceManager() const { return SM; }
};

} // namespace sverd

#endif
