//===- Completion.h - What can be written at a place ------------*- C++ -*-===//
#ifndef SVERD_SEMA_COMPLETION_H
#define SVERD_SEMA_COMPLETION_H

#include "sverd/Basic/SourceManager.h"
#include <string>

namespace sverd {

/// The name that stands at the cursor while a file is analysed for its
/// completion (ASTContext::CompletionName).
inline constexpr const char CompletionMarker[] = "__sverd_completion__";

/// A name that can be written at the cursor.
struct Completion {
  enum Kind {
    Keyword,
    Variable,
    Constant,
    Function,
    Method,
    Field,
    Struct,
    Enum,
    Variant,
    Concept,
    Type,
    TypeParameter,
    Module,
  };
  Kind K;
  std::string Name;
  /// The type of a value, the signature of a function.
  std::string Detail;
  /// Where it is declared, for its comment; not valid for what is of the
  /// language.
  SourceLoc Loc = {};
  /// The closest first: 0 for what is local.
  unsigned Rank = 0;
  /// The other functions of this name.
  unsigned Overloads = 0;
  /// The comment before the declaration.
  std::string Doc = {};
};

} // namespace sverd

#endif
