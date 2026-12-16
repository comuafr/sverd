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
  /// A variable that can be changed.
  bool Mutable = false;
  /// For a module, its file.
  std::string File = {};
  /// A function whose name is known outside of the program: a C or Fortran
  /// symbol, `main`, a destructor.
  bool Fixed = false;
};

/// A function that the call at the cursor may be of.
struct Signature {
  struct Param {
    /// `by: T`, as in Label.
    std::string Text;
    std::string Type;
    /// Of an enum or a `bool`: what can be written.
    std::vector<std::string> Values;
    std::string Doc = {};
  };
  std::string Label;
  std::vector<Param> Params;
  /// The type parameters, which stand for any type in those of Params.
  std::vector<std::string> Generics;
  bool Variadic = false;
  SourceLoc Loc = {};
  unsigned Rank = 0;
  std::string Doc = {};
};

/// What a name of the language is, in Markdown: a function, a type, a
/// keyword, an attribute. Empty when there is nothing to say.
llvm::StringRef languageDoc(llvm::StringRef Name);

} // namespace sverd

#endif
