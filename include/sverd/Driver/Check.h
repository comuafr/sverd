//===- Check.h - Analysis of a file, without code ---------------*- C++ -*-===//
#ifndef SVERD_DRIVER_CHECK_H
#define SVERD_DRIVER_CHECK_H

#include "sverd/Basic/Diagnostics.h"
#include "sverd/Sema/Completion.h"
#include "llvm/ADT/STLFunctionalExtras.h"
#include <map>
#include <string>
#include <vector>

namespace sverd {

/// What the language server asks for: the errors of a file as `sverdc`
/// would give them, the text of the files open in the editor being that of
/// the editor.
struct CheckRequest {
  /// Absolute path of the file.
  std::string Path;
  /// Texts that replace those on disk, by absolute path without links.
  std::map<std::string, std::string> Open;
  /// `-I`.
  std::vector<std::string> ImportDirs;
};

/// An import of the file checked: where it is, and the module it names.
struct CheckedImport {
  SourceLoc Loc;
  std::string Name;
};

/// Checks \p R.Path, up to the analysis of moves and effects, and gives
/// the diagnostics to \p Done. False, with \p Error, when the file cannot
/// be read.
bool checkFile(const CheckRequest &R, const char *Argv0, std::string &Error,
               llvm::function_ref<void(const DiagnosticEngine &,
                                       const std::vector<CheckedImport> &)>
                   Done);

/// What can be written at the byte \p Offset of \p R.Path, where a name may
/// be begun: every name possible, those that do not start as it does
/// included. False, with \p Error, when the file cannot be read.
bool completeFile(const CheckRequest &R, size_t Offset, const char *Argv0,
                  std::string &Error, std::vector<Completion> &Found);

} // namespace sverd

#endif
