#include "sverd/Lex/Lexer.h"
#include "llvm/ADT/StringSwitch.h"
#include <cctype>

using namespace sverd;

const char *sverd::getTokenSpelling(TokenKind Kind) {
  switch (Kind) {
  case TokenKind::Eof:
    return "end of file";
  case TokenKind::Unknown:
    return "unknown token";
  case TokenKind::Identifier:
    return "identifier";
  case TokenKind::IntLiteral:
    return "integer literal";
  case TokenKind::FloatLiteral:
    return "floating-point literal";
  case TokenKind::StringLiteral:
    return "string literal";
#define X(Name, Spelling)                                                      \
  case TokenKind::Kw##Name:                                                    \
    return Spelling;
    SVERD_KEYWORDS(X)
#undef X
#define X(Name, Spelling)                                                      \
  case TokenKind::Name:                                                        \
    return Spelling;
    SVERD_PUNCTUATORS(X)
#undef X
  }
  return "";
}

static bool isIdentStart(char C) {
  return std::isalpha(static_cast<unsigned char>(C)) || C == '_';
}
static bool isIdentChar(char C) {
  return std::isalnum(static_cast<unsigned char>(C)) || C == '_';
}
static bool isDigit(char C) { return C >= '0' && C <= '9'; }

Token Lexer::make(TokenKind Kind, uint32_t Begin) const {
  Token T;
  T.Kind = Kind;
  T.Loc = loc(Begin);
  T.Text = Buffer.slice(Begin, Pos);
  return T;
}

void Lexer::skipTrivia() {
  for (;;) {
    char C = peek();
    if (C == ' ' || C == '\t' || C == '\n' || C == '\r' || C == '\f' ||
        C == '\v') {
      ++Pos;
    } else if (Pos == 0 && Buffer.starts_with("\xEF\xBB\xBF")) {
      Pos = 3; // a UTF-8 byte order mark
    } else if (C == '/' && peek(1) == '/') {
      while (Pos < Buffer.size() && Buffer[Pos] != '\n')
        ++Pos;
    } else if (C == '/' && peek(1) == '*') {
      // Block comments nest (plan §3.1).
      uint32_t Begin = Pos;
      unsigned Depth = 0;
      do {
        if (Pos >= Buffer.size()) {
          Diags.error(loc(Begin), "unterminated block comment");
          return;
        }
        if (peek() == '/' && peek(1) == '*') {
          ++Depth;
          Pos += 2;
        } else if (peek() == '*' && peek(1) == '/') {
          --Depth;
          Pos += 2;
        } else {
          ++Pos;
        }
      } while (Depth != 0);
    } else {
      return;
    }
  }
}

Token Lexer::lexNumber(uint32_t Begin) {
  bool IsFloat = false;
  if (peek() == '0' && (peek(1) == 'x' || peek(1) == 'X')) {
    Pos += 2;
    while (std::isxdigit(static_cast<unsigned char>(peek())) || peek() == '_')
      ++Pos;
  } else if (peek() == '0' && (peek(1) == 'b' || peek(1) == 'B')) {
    Pos += 2;
    while (peek() == '0' || peek() == '1' || peek() == '_')
      ++Pos;
  } else {
    while (isDigit(peek()) || peek() == '_')
      ++Pos;
    // "1.5" is a float, but "1..n" is a range and "1.f" is a field access.
    if (peek() == '.' && isDigit(peek(1))) {
      IsFloat = true;
      ++Pos;
      while (isDigit(peek()) || peek() == '_')
        ++Pos;
    }
    if ((peek() == 'e' || peek() == 'E') &&
        (isDigit(peek(1)) ||
         ((peek(1) == '+' || peek(1) == '-') && isDigit(peek(2))))) {
      IsFloat = true;
      Pos += 2;
      while (isDigit(peek()))
        ++Pos;
    }
  }
  // Optional type suffix: 42u8, 7isize, 2.5f32.
  uint32_t SuffixBegin = Pos;
  while (isIdentChar(peek()))
    ++Pos;
  if (Buffer.slice(SuffixBegin, Pos).starts_with("f"))
    IsFloat = true;
  return make(IsFloat ? TokenKind::FloatLiteral : TokenKind::IntLiteral, Begin);
}

Token Lexer::lexString(uint32_t Begin) {
  ++Pos; // opening quote
  for (;;) {
    char C = peek();
    if (Pos >= Buffer.size() || C == '\n') {
      Diags.error(loc(Begin), "unterminated string literal");
      return make(TokenKind::StringLiteral, Begin);
    }
    if (C == '\\' && Pos + 1 < Buffer.size()) {
      Pos += 2;
      continue;
    }
    ++Pos;
    if (C == '"')
      return make(TokenKind::StringLiteral, Begin);
  }
}

Token Lexer::next() {
  skipTrivia();
  uint32_t Begin = Pos;
  if (Pos >= Buffer.size())
    return make(TokenKind::Eof, Begin);

  char C = peek();
  if (isIdentStart(C)) {
    while (isIdentChar(peek()))
      ++Pos;
    Token T = make(TokenKind::Identifier, Begin);
    T.Kind = llvm::StringSwitch<TokenKind>(T.Text)
#define X(Name, Spelling) .Case(Spelling, TokenKind::Kw##Name)
                 SVERD_KEYWORDS(X)
#undef X
                     .Default(TokenKind::Identifier);
    return T;
  }
  if (isDigit(C))
    return lexNumber(Begin);
  if (C == '"')
    return lexString(Begin);

  llvm::StringRef Rest = Buffer.substr(Pos);
#define X(Name, Spelling)                                                      \
  if (Rest.starts_with(Spelling)) {                                            \
    Pos += sizeof(Spelling) - 1;                                               \
    return make(TokenKind::Name, Begin);                                       \
  }
  SVERD_PUNCTUATORS(X)
#undef X

  // Take a whole UTF-8 sequence, so the message shows the character.
  ++Pos;
  while ((static_cast<unsigned char>(peek()) & 0xC0) == 0x80)
    ++Pos;
  Diags.error(loc(Begin),
              "unexpected character '" + Buffer.slice(Begin, Pos) + "'");
  return make(TokenKind::Unknown, Begin);
}
