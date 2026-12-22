//===- Analysis.h - What the analyses of an editor share --------*- C++ -*-===//
#ifndef SVERD_LIB_DRIVER_ANALYSIS_H
#define SVERD_LIB_DRIVER_ANALYSIS_H

#include "sverd/AST/ASTContext.h"
#include "sverd/CodeGen/CodeGen.h"
#include "sverd/Driver/Check.h"
#include "sverd/Lower/ASTToHIR.h"
#include "sverd/Sema/Sema.h"
#include "llvm/Analysis/TargetLibraryInfo.h"
#include "llvm/Support/ErrorOr.h"
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace sverd {

enum class Action { EmitAST, EmitHIR, EmitLLVM, EmitAsm, EmitObject, Link };

struct Options {
  std::string Input;
  std::string Output;
  Action Act = Action::Link;
  unsigned OptLevel = 2;
  std::string March;
  bool Verify = false;
  bool Prelude = true;
  bool WarnTemporary = false;
  bool WarnArrayCopy = false;
  /// `-I dir`: where an imported module is looked for, after the
  /// directory of the file that imports it.
  std::vector<std::string> ImportDirs;
  /// The modules of the library, next to the compiler: looked in last.
  std::string StdDir;
  /// `--build-dir dir`: one object and one interface per module, kept
  /// there and made again only when what they depend on changed.
  std::string BuildDir;
  /// `--interfaces dir`: an imported module is its interface `dir/foo.sverdi`
  /// and its code is in another object.
  std::string Interfaces;
  /// `--emit-interface file`: write what the modules that import this one
  /// need to know of it.
  std::string EmitInterface;
  bool Verbose = false;
  /// `-fveclib=`: where the vector variants of `exp`, `log`, `sin`... are
  /// (plan §6.2).
  llvm::VectorLibrary VecLib = llvm::VectorLibrary::NoLibrary;
  /// -1: follow the optimisation level (on at -O0).
  int Checks = -1;
  /// `-f[no-]check-alias`: -1 follows the debug checks (cadrage, B1).
  int CheckAlias = -1;
  /// `-f[no-]unroll-and-jam`: -1 follows the optimisation level.
  int UnrollAndJam = -1;
  /// `-ftile`: cache blocking of loop nests (lib/HIR/Tile.cpp).
  bool Tile = false;
  /// `-ftile-size=<iterations>x<bytes>`.
  hir::TileSizes TileSize;
  /// `-f[no-]interchange`: the loops of a `parallel for` reordered for the
  /// layout of its arrays (lib/HIR/Interchange.cpp); -1 follows the
  /// optimisation level (on at -O3).
  int Interchange = -1;
  /// `-f[no-]fuse`: a nest of loops run in the one before it
  /// (lib/HIR/Fuse.cpp); -1 follows the optimisation level (on at -O3).
  int Fuse = -1;
  /// `-l`, `-L` and the objects and archives named on the command line:
  /// given to the linker after the objects of the program, in this order.
  std::vector<std::string> LinkArgs;
  /// The texts of the files open in an editor (checkFile), by real path.
  const std::map<std::string, std::string> *Open = nullptr;
  LowerOptions Lower;
  CodeGenOptions CG;
};

/// \p Path without links; as it is when there is no such file.
std::string realPath(llvm::StringRef Path);
bool isNameChar(char C);
/// The text of a source file: that of the editor when it is open there.
llvm::ErrorOr<std::string> readSource(llvm::StringRef Path, const Options &O);

/// The analysis of \p Text in place of the file of \p O: \p Ask says what
/// for, \p Done gets the result.
void analyse(const Options &O, std::string Text, SourceLoc Cursor,
             llvm::function_ref<void(ASTContext &)> Ask,
             llvm::function_ref<void(SourceManager &, Sema &, ASTContext &,
                                     ModuleInfo *)>
                 Done);

/// The options and the text of the file \p R names.
std::optional<std::string> readFor(const CheckRequest &R, const char *Argv0,
                                   Options &O, std::string &Error);

} // namespace sverd

#endif
