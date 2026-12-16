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

/// The call that holds the byte \p Offset of \p R.Path, between its
/// parentheses: the functions it may be of, the most likely one, and the
/// argument the byte is in. No signature when there is no such call.
struct CallHelp {
  std::vector<Signature> Signatures;
  unsigned Active = 0, Param = 0;
};
bool helpWithCall(const CheckRequest &R, size_t Offset, const char *Argv0,
                  std::string &Error, CallHelp &Help);

/// What can be given as the argument that starts at the byte \p Offset: the
/// variables and constants of the type it takes, as they are passed
/// (`&p`), the values of an enum. \p InCall is false when no call is
/// there.
bool completeArgument(const CheckRequest &R, size_t Offset, const char *Argv0,
                      std::string &Error, std::vector<Completion> &Found,
                      bool &InCall);

/// What the name at the byte \p Offset of \p R.Path is: given to \p Done,
/// several when the call that names a function is not complete enough to
/// choose; none when it is not known.
bool lookupFile(const CheckRequest &R, size_t Offset, const char *Argv0,
                std::string &Error,
                llvm::function_ref<void(const SourceManager &,
                                        const std::vector<Completion> &)>
                    Done);

/// A name in a file.
struct PlaceInFile {
  std::string Path; ///< absolute, without links
  size_t Offset = 0;
  bool operator==(const PlaceInFile &O) const {
    return Path == O.Path && Offset == O.Offset;
  }
  bool operator<(const PlaceInFile &O) const {
    return Path != O.Path ? Path < O.Path : Offset < O.Offset;
  }
};

/// Where the name at a place is used.
struct Occurrences {
  std::string Name;
  /// Empty when it is not known what the name is.
  std::vector<PlaceInFile> Uses;
  std::vector<PlaceInFile> Declarations;
  /// Why it cannot be renamed, when it cannot.
  std::string Fixed;
};
/// Looks for the uses of the name at the byte \p Offset of \p R.Path, in
/// that file and in those that can see its declaration: near it, near the
/// declaration, and under the directories \p Roots; or with \p Here only
/// in that file.
bool findOccurrences(const CheckRequest &R, size_t Offset,
                     const std::vector<std::string> &Roots, bool Here,
                     const char *Argv0, std::string &Error, Occurrences &Found);

/// A change of the text of a file.
struct TextChange {
  PlaceInFile At;
  size_t Length;
  std::string Text;
};
/// Gives the name \p Name to what is at the byte \p Offset. The program is
/// analysed again once changed: \p Refused says why nothing is to be
/// changed, when it would not be what it was.
bool renameAt(const CheckRequest &R, size_t Offset, llvm::StringRef Name,
              const std::vector<std::string> &Roots, const char *Argv0,
              std::string &Error, std::vector<TextChange> &Changes,
              std::string &Refused);

/// A function made of a part of another.
struct Extraction {
  std::vector<TextChange> Changes;
  /// Where the call names it, in the text once changed.
  size_t Name = 0;
  /// Why there is none.
  std::string Refused;
};
/// Makes a function of what is between the bytes \p Begin and \p End of
/// \p R.Path: whole statements, or an expression. As for renameAt(), the
/// program is analysed once changed.
bool extractFunction(const CheckRequest &R, size_t Begin, size_t End,
                     const char *Argv0, std::string &Error, Extraction &Out);

/// The text of the prelude as a file an editor can open, next to the
/// compiler; empty when there is none.
std::string preludeFile(const char *Argv0);

} // namespace sverd

#endif
