//===----------------------------------------------------------------------===//
// `import c "header.h";` (plan §3.15): the declarations of a C header, read
// by the Clang libraries and written as Sverd source.
//===----------------------------------------------------------------------===//

#ifndef SVERD_DRIVER_CIMPORT_H
#define SVERD_DRIVER_CIMPORT_H

#include "llvm/ADT/StringRef.h"
#include <map>
#include <set>
#include <string>
#include <vector>

namespace sverd {

struct CImport {
  /// Sverd declarations: constants, structs, an `extern "C"` block.
  std::string Text;
  /// The first error Clang reported; empty when the header was read.
  std::string Error;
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

#endif
