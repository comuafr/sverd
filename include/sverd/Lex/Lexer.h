//===- Lexer.h - Tokenizer --------------------------------------*- C++ -*-===//
#ifndef SVERD_LEX_LEXER_H
#define SVERD_LEX_LEXER_H

#include "sverd/Basic/Diagnostics.h"
#include "sverd/Lex/Token.h"
#include "llvm/ADT/STLFunctionalExtras.h"

namespace sverd {

class Lexer {
  DiagnosticEngine &Diags;
  llvm::StringRef Buffer;
  /// What the offsets of the locations start at: 0 for the source file.
  uint32_t Base = 0;
  uint32_t Pos = 0;
  SourceLoc loc(uint32_t Offset) const { return SourceLoc(Base + Offset); }

  char peek(unsigned Ahead = 0) const {
    return Pos + Ahead < Buffer.size() ? Buffer[Pos + Ahead] : '\0';
  }
  void skipTrivia();
  Token make(TokenKind Kind, uint32_t Begin) const;
  Token lexNumber(uint32_t Begin);
  Token lexString(uint32_t Begin);
  Token lexInterp(uint32_t Begin);

public:
  Lexer(const SourceManager &SM, DiagnosticEngine &Diags)
      : Diags(Diags), Buffer(SM.getBuffer()) {}
  /// Over the prelude of \p SM.
  struct PreludeTag {};
  Lexer(const SourceManager &SM, DiagnosticEngine &Diags, PreludeTag)
      : Diags(Diags), Buffer(SM.getPrelude()), Base(SourceLoc::PreludeBase) {}

  /// Over the file of an imported module, added to \p SM at \p Base.
  Lexer(const SourceManager &SM, DiagnosticEngine &Diags, uint32_t Base)
      : Diags(Diags), Buffer(SM.getFileText(Base)), Base(Base) {}

  /// Over the text of a hole of an interpolated string, which starts at
  /// \p Base.
  Lexer(DiagnosticEngine &Diags, llvm::StringRef Text, uint32_t Base)
      : Diags(Diags), Buffer(Text), Base(Base) {}

  Token next();

  /// What an interpolated string is made of, \p Text being its token
  /// (`$"..."`): \p Piece for each run of characters between holes, with
  /// `{{` and `}}` still in it, and \p Hole for what is between the braces
  /// of each hole; both with the offset in \p Text. Returns the offset of
  /// the closing quote, or of the end of the line when there is none; \p Stray
  /// is set when a `}` stands alone in a piece.
  static size_t
  scanInterp(llvm::StringRef Text,
             llvm::function_ref<void(size_t, llvm::StringRef)> Piece,
             llvm::function_ref<void(size_t, llvm::StringRef)> Hole,
             bool *Stray = nullptr);
};

} // namespace sverd

#endif
