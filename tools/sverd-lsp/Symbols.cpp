//===- Symbols.cpp - The declarations of a file ---------------------------===//
#include "Symbols.h"
#include "sverd/Lex/Lexer.h"

using namespace sverd;
using llvm::StringRef;
using TK = TokenKind;
using SK = llvm::lsp::SymbolKind;

namespace {

class Reader {
  StringRef Text;
  std::vector<Token> Tokens;
  size_t At = 0;

  const Token &tok(size_t Ahead = 0) const {
    return Tokens[std::min(At + Ahead, Tokens.size() - 1)];
  }
  bool at(TK K, size_t Ahead = 0) const { return tok(Ahead).is(K); }
  size_t end() const { // of the token before
    return At == 0 ? 0 : Tokens[At - 1].Loc.Offset + Tokens[At - 1].Text.size();
  }

  /// The spaces before the first token of a line; none for another token.
  std::optional<size_t> indent(size_t Begin) const {
    size_t Line = Text.rfind('\n', Begin);
    Line = Line == StringRef::npos || Begin == 0 ? 0 : Line + 1;
    StringRef Before = Text.slice(Line, Begin);
    if (Before.find_first_not_of(" \t") != StringRef::npos)
      return std::nullopt;
    return Before.size();
  }

  /// What can only start a declaration, no further in than \p Outer: the
  /// declaration before it has lost its `}`.
  bool startsItem(size_t Outer) const {
    switch (tok().Kind) {
    case TK::KwFn:
      if (!at(TK::Identifier, 1))
        return false;
      break;
    case TK::KwStruct:
    case TK::KwEnum:
    case TK::KwImpl:
    case TK::KwConcept:
    case TK::KwPub:
    case TK::KwExtern:
    case TK::KwImport:
      break;
    default:
      return false;
    }
    std::optional<size_t> I = indent(tok().Loc.Offset);
    return I && *I <= Outer;
  }

  /// After the closer of the opener that is there.
  void skipGroup(size_t Outer) {
    unsigned Depth = 0;
    do {
      if (at(TK::LBrace) || at(TK::LParen) || at(TK::LBracket))
        ++Depth;
      else if (at(TK::RBrace) || at(TK::RParen) || at(TK::RBracket))
        --Depth;
      ++At;
    } while (Depth && !at(TK::Eof) && !startsItem(Outer));
  }

  /// To the `{` of a declaration or its `;`.
  void skipHead(size_t Outer) {
    while (!at(TK::LBrace) && !at(TK::Semi) && !at(TK::RBrace) &&
           !at(TK::Eof) && !startsItem(Outer)) {
      if (at(TK::LParen) || at(TK::LBracket))
        skipGroup(Outer);
      else
        ++At;
    }
  }

  /// The text between two bytes, on one line.
  std::string line(size_t Begin, size_t End) const {
    std::string Line;
    for (char C : Text.slice(Begin, End).trim()) {
      bool Space = C == ' ' || C == '\t' || C == '\n' || C == '\r';
      if (!Space)
        Line += C;
      else if (Line.back() != ' ')
        Line += ' ';
    }
    return Line;
  }

  Symbol named(SK Kind, size_t Begin) const {
    size_t B = tok().Loc.Offset, E = B + tok().Text.size();
    return {Kind, tok().Text.str(), "", Begin, E, B, E};
  }

  /// `name: T, ...` or `Name(T), ...`, up to `}`.
  void members(SK Kind, size_t Outer, std::vector<Symbol> &Out) {
    ++At; // `{`
    while (!at(TK::RBrace) && !at(TK::Eof) && !startsItem(Outer)) {
      size_t Begin = tok().Loc.Offset;
      if (at(TK::KwPub))
        ++At;
      if (!at(TK::Identifier)) {
        ++At;
        continue;
      }
      Symbol S = named(Kind, Begin);
      ++At;
      size_t Type = end();
      unsigned Angles = 0;
      while (!at(TK::Eof) && !at(TK::RBrace) && !startsItem(Outer) &&
             (Angles || !at(TK::Comma))) {
        Angles += at(TK::Less);
        if (Angles && at(TK::Greater))
          --Angles;
        else if (at(TK::Shr))
          Angles -= std::min(Angles, 2u);
        if (at(TK::LParen) || at(TK::LBracket))
          skipGroup(Outer);
        else
          ++At;
      }
      S.End = end();
      S.Detail = line(Type, S.End);
      if (StringRef(S.Detail).starts_with(":"))
        S.Detail = StringRef(S.Detail).drop_front().trim().str();
      Out.push_back(std::move(S));
      if (at(TK::Comma))
        ++At;
    }
    if (at(TK::RBrace))
      ++At;
  }

  void function(std::vector<Symbol> &Out, SK Kind, size_t Begin,
                size_t Indent) {
    ++At; // `fn`
    if (!at(TK::Identifier))
      return;
    Symbol S = named(Kind, Begin);
    ++At;
    if (S.Name == "operator") {
      S.Kind = SK::Operator;
      while (!at(TK::LParen) && !at(TK::Less) && !at(TK::LBrace) &&
             !at(TK::Eof))
        ++At;
      // `operator<(a: T, b: T)`, and not `operator+<T>(...)`.
      if (at(TK::Less) && (at(TK::LParen, 1) || at(TK::Less, 1)))
        ++At;
      S.NameEnd = end();
      S.Name = line(S.NameBegin, S.NameEnd);
    }
    skipHead(Indent);
    S.Detail = "fn " + line(S.NameBegin, end());
    if (at(TK::LBrace))
      skipGroup(Indent);
    else if (at(TK::Semi))
      ++At;
    S.End = end();
    Out.push_back(std::move(S));
  }

  /// Whatever is declared, up to the `}` of what holds it or to the end.
  void items(std::vector<Symbol> &Out, bool Inside, size_t Outer) {
    size_t Begin = tok().Loc.Offset;
    for (; !at(TK::Eof) && !(Inside && (at(TK::RBrace) || startsItem(Outer)));
         Begin = tok().Loc.Offset) {
      // `[[pure]] pub const fn`.
      while (at(TK::LBracket))
        skipGroup(0);
      while (at(TK::KwPub) || (at(TK::KwConst) && at(TK::KwFn, 1)))
        ++At;
      std::optional<size_t> Own = indent(Begin);
      size_t Indent = Own ? *Own : Outer;
      switch (tok().Kind) {
      case TK::KwFn:
        function(Out, Inside ? SK::Method : SK::Function, Begin, Indent);
        continue;
      case TK::KwStruct:
      case TK::KwEnum: {
        bool Struct = at(TK::KwStruct);
        ++At;
        if (!at(TK::Identifier))
          continue;
        Symbol S = named(Struct ? SK::Struct : SK::Enum, Begin);
        skipHead(Indent);
        if (at(TK::LBrace))
          members(Struct ? SK::Field : SK::EnumMember, Indent, S.Children);
        S.End = end();
        Out.push_back(std::move(S));
        continue;
      }
      case TK::KwConcept:
      case TK::KwImpl: {
        bool Concept = at(TK::KwConcept);
        size_t Head = tok().Loc.Offset;
        ++At;
        Symbol S = named(Concept ? SK::Interface : SK::Class, Begin);
        if (Concept && !at(TK::Identifier))
          continue;
        skipHead(Indent);
        if (!Concept) {
          S.Name = line(Head, end());
          S.NameBegin = Head;
          S.NameEnd = end();
        }
        if (at(TK::LBrace)) {
          ++At;
          items(S.Children, /*Inside=*/true, Indent);
          if (at(TK::RBrace))
            ++At;
        }
        S.End = end();
        Out.push_back(std::move(S));
        continue;
      }
      case TK::KwExtern:
        // Its functions are declarations like others.
        ++At;
        if (at(TK::StringLiteral))
          ++At;
        if (at(TK::LBrace)) {
          ++At;
          items(Out, /*Inside=*/true, Indent);
          if (at(TK::RBrace))
            ++At;
        } else if (at(TK::KwFn)) {
          function(Out, SK::Function, Begin, Indent);
        }
        continue;
      case TK::KwConst: {
        ++At;
        if (!at(TK::Identifier))
          continue;
        Symbol S = named(SK::Constant, Begin);
        ++At;
        size_t Type = tok().is(TK::Colon) ? tok().Loc.Offset + 1 : end();
        while (!at(TK::Eq) && !at(TK::Semi) && !at(TK::Eof) &&
               !startsItem(Indent))
          ++At;
        S.Detail = line(Type, end());
        while (!at(TK::Semi) && !at(TK::Eof) && !startsItem(Indent)) {
          if (at(TK::LBrace) || at(TK::LParen) || at(TK::LBracket))
            skipGroup(Indent);
          else
            ++At;
        }
        if (at(TK::Semi))
          ++At;
        S.End = end();
        Out.push_back(std::move(S));
        continue;
      }
      default:
        if (at(TK::LBrace))
          skipGroup(Indent);
        else
          ++At;
      }
    }
  }

public:
  explicit Reader(StringRef Source) : Text(Source) {
    SourceManager SM("", Source.str());
    DiagnosticEngine Quiet(SM, llvm::nulls());
    Quiet.setQuiet(true);
    Lexer Lex(Quiet, Text, 0);
    do
      Tokens.push_back(Lex.next());
    while (Tokens.back().isNot(TK::Eof));
  }
  std::vector<Symbol> read() {
    std::vector<Symbol> All;
    items(All, /*Inside=*/false, 0);
    return All;
  }
};

} // namespace

std::vector<Symbol> sverd::symbolsOf(StringRef Text) {
  return Reader(Text).read();
}
