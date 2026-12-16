//===- Completion.h - What can be written at a place ------------*- C++ -*-===//
#ifndef SVERD_SEMA_COMPLETION_H
#define SVERD_SEMA_COMPLETION_H

#include "sverd/Basic/SourceManager.h"
#include "llvm/ADT/StringRef.h"
#include <string>
#include <vector>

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
  std::vector<SourceLoc> Overloads = {};
  /// The comment before the declaration, in Markdown.
  std::string Doc = {};
};

/// What a name of the language is, in Markdown: a function, a type, a
/// keyword, an attribute. Empty when there is nothing to say.
llvm::StringRef languageDoc(llvm::StringRef Name);

} // namespace sverd

#endif
