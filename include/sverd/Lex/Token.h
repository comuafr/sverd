//===- Token.h - Lexical tokens ---------------------------------*- C++ -*-===//
#ifndef SVERD_LEX_TOKEN_H
#define SVERD_LEX_TOKEN_H

#include "sverd/Basic/SourceManager.h"
#include "llvm/ADT/StringRef.h"

namespace sverd {

// Keywords of plan §3.1, in the spelling the lexer recognises.
#define SVERD_KEYWORDS(X)                                                      \
  X(Fn, "fn")                                                                  \
  X(Let, "let")                                                                \
  X(Mut, "mut")                                                                \
  X(Const, "const")                                                            \
  X(Struct, "struct")                                                          \
  X(Enum, "enum")                                                              \
  X(Impl, "impl")                                                              \
  X(Concept, "concept")                                                        \
  X(Requires, "requires")                                                      \
  X(Where, "where")                                                            \
  X(Import, "import")                                                          \
  X(Module, "module")                                                          \
  X(Pub, "pub")                                                                \
  X(Extern, "extern")                                                          \
  X(Unsafe, "unsafe")                                                          \
  X(Return, "return") X(If, "if") X(Else, "else") X(While, "while")            \
      X(For, "for") X(In, "in") X(Parallel, "parallel") X(Reduce, "reduce")    \
          X(Step, "step") X(Break, "break") X(Continue, "continue")            \
              X(Match, "match") X(Try, "try") X(As, "as") X(True, "true")      \
                  X(False, "false") X(Type, "type") X(Kernel, "kernel")

// Punctuators, longest spellings first where one is a prefix of another.
#define SVERD_PUNCTUATORS(X)                                                   \
  X(ShlEq, "<<=")                                                              \
  X(ShrEq, ">>=")                                                              \
  X(DotDotEq, "..=")                                                           \
  X(Ellipsis, "...")                                                           \
  X(PlusEq, "+=")                                                              \
  X(MinusEq, "-=")                                                             \
  X(StarEq, "*=")                                                              \
  X(SlashEq, "/=")                                                             \
  X(PercentEq, "%=")                                                           \
  X(AmpEq, "&=")                                                               \
  X(PipeEq, "|=")                                                              \
  X(CaretEq, "^=")                                                             \
  X(Shl, "<<")                                                                 \
  X(Shr, ">>")                                                                 \
  X(AmpAmp, "&&")                                                              \
  X(PipePipe, "||") X(EqEq, "==") X(NotEq, "!=") X(LessEq, "<=")               \
      X(GreaterEq, ">=") X(DotDot, "..") X(Arrow, "->") X(FatArrow, "=>")      \
          X(ColonColon, "::") X(Plus, "+") X(Minus, "-") X(Star, "*")          \
              X(Slash, "/") X(Percent, "%") X(Amp, "&") X(Pipe, "|")           \
                  X(Caret, "^") X(Tilde, "~") X(Bang, "!") X(Less, "<")        \
                      X(Greater, ">") X(Eq, "=") X(Dot, ".") X(Comma, ",")     \
                          X(Semi, ";") X(Colon, ":") X(Question, "?")          \
                              X(At, "@") X(LParen, "(") X(RParen, ")")         \
                                  X(LBrace, "{") X(RBrace, "}")                \
                                      X(LBracket, "[") X(RBracket, "]")

enum class TokenKind {
  Eof,
  Unknown,
  Identifier,
  IntLiteral,
  FloatLiteral,
  StringLiteral,
  /// `$"x = {x:F3}"`, whole: the parser reads its holes.
  InterpString,
#define X(Name, Spelling) Kw##Name,
  SVERD_KEYWORDS(X)
#undef X
#define X(Name, Spelling) Name,
      SVERD_PUNCTUATORS(X)
#undef X
};

/// Spelling of a keyword or punctuator, or a description of the token class.
const char *getTokenSpelling(TokenKind Kind);

struct Token {
  TokenKind Kind = TokenKind::Eof;
  SourceLoc Loc;
  /// The characters of the token in the source buffer.
  llvm::StringRef Text;

  bool is(TokenKind K) const { return Kind == K; }
  bool isNot(TokenKind K) const { return Kind != K; }
};

} // namespace sverd

#endif
