//===- Symbols.h - The declarations of a file -------------------*- C++ -*-===//
#ifndef SVERD_TOOLS_LSP_SYMBOLS_H
#define SVERD_TOOLS_LSP_SYMBOLS_H

#include "llvm/ADT/StringRef.h"
#include "llvm/Support/LSP/Protocol.h"
#include <string>
#include <vector>

namespace sverd {

/// What a file declares, an `impl` holding its functions, a struct its
/// fields: bytes of the text.
struct Symbol {
  llvm::lsp::SymbolKind Kind;
  std::string Name;
  std::string Detail;
  size_t Begin, End;
  size_t NameBegin, NameEnd;
  std::vector<Symbol> Children = {};
};

/// Read from the tokens alone: there in a file that has errors too.
std::vector<Symbol> symbolsOf(llvm::StringRef Text);

} // namespace sverd

#endif
