//===----------------------------------------------------------------------===//
// `import c "header.h";` (plan §3.15): the declarations of a C header, read
// by the Clang libraries and written as Sverd source.
//===----------------------------------------------------------------------===//

#ifndef SVERD_DRIVER_CIMPORT_H
#define SVERD_DRIVER_CIMPORT_H

#include "llvm/ADT/StringRef.h"
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace sverd {

struct CImport {
  /// Sverd declarations: constants, structs, an `extern "C"` block.
  std::string Text;
  /// The first error Clang reported; empty when the header was read.
  std::string Error;
  /// C source of the thunks (plan §6.7) of the functions that take or
  /// return a struct by value: `__sverd_thunk_f` takes and returns it by
  /// pointer, and Clang, which compiles it, knows the ABI of the platform.
  /// Empty when there is none.
  std::string Thunks;
};

/// Reads \p Header as C, looked up in \p Dirs and then as the C compiler
/// does. \p Known holds the names earlier imports declared, which are not
/// declared again, and receives the new ones; \p Skipped receives, for each
/// declaration the language cannot express yet, why.
CImport importCHeader(llvm::StringRef Header,
                      const std::vector<std::string> &Dirs,
                      std::set<std::string> &Known,
                      std::map<std::string, std::string> &Skipped);

} // namespace sverd

namespace llvm {
class LLVMContext;
class Module;
} // namespace llvm

namespace sverd {
/// Compiles the thunks of one header to LLVM IR in \p Context; null, with
/// \p Error, when Clang refuses them.
std::unique_ptr<llvm::Module>
compileCThunks(llvm::StringRef Source, const std::vector<std::string> &Dirs,
               llvm::LLVMContext &Context, std::string &Error);
} // namespace sverd

#endif
