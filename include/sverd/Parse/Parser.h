//===- Parser.h - Recursive-descent parser ----------------------*- C++ -*-===//
#ifndef SVERD_PARSE_PARSER_H
#define SVERD_PARSE_PARSER_H

#include "sverd/AST/AST.h"
#include "sverd/AST/ASTContext.h"
#include "sverd/Basic/Diagnostics.h"
#include "sverd/Lex/Lexer.h"

namespace sverd {

/// Hand-written recursive descent, with precedence climbing for binary
/// operators (plan D15, grammar in plan §4).
class Parser {
  ASTContext &Ctx;
  DiagnosticEngine &Diags;
  std::vector<Token> Tokens;
  size_t Pos = 0;
  /// Set while parsing a `cond`: a struct literal is not allowed at its top
  /// level, since `if x { ... }` would read as the start of `x { ... }`.
  bool NoStructLit = false;
  /// How deep the construct being parsed is nested. Past MaxDepth the
  /// program is refused: the passes after the parser walk the tree as
  /// deep as it is.
  enum { MaxDepth = 400, MaxChain = 2000 };
  unsigned Depth = 0;
  bool TooDeep = false;
  struct Nesting {
    Parser &P;
    explicit Nesting(Parser &P) : P(P) { ++P.Depth; }
    ~Nesting() { --P.Depth; }
  };
  /// Reports the nesting once and skips to the end of the file.
  bool tooDeep(bool Is);
  /// Where the item being parsed starts.
  SourceLoc ItemBegin;
  /// Where the token before the current one ends.
  SourceLoc prevEnd() const {
    const Token &T = Tokens[Pos ? Pos - 1 : 0];
    return SourceLoc(T.Loc.Offset + T.Text.size());
  }

  struct Attributes {
    InlineKind Inline = InlineKind::Default;
    bool Cold = false;
    bool Pure = false;
    bool Elemental = false;
    bool MayAlias = false;
    bool Fused = false;
    bool Replaces = false;
    llvm::StringRef ExportName;
    llvm::StringRef Fx;
    SourceLoc Loc;
    bool Any = false;
  };

  const Token &tok() const { return Tokens[Pos]; }
  const Token &peek(unsigned Ahead = 1) const {
    return Tokens[std::min(Pos + Ahead, Tokens.size() - 1)];
  }
  bool at(TokenKind K) const { return tok().is(K); }
  Token consume() {
    Token T = tok();
    if (Pos + 1 < Tokens.size())
      ++Pos;
    return T;
  }
  bool tryConsume(TokenKind K) {
    if (!at(K))
      return false;
    consume();
    return true;
  }
  bool expect(TokenKind K, const char *Context);
  void unsupported(const llvm::Twine &What);
  void skipToStmtEnd();
  /// In a body, what can only start a declaration: the body has lost its
  /// `}`.
  bool atLostItem() const;
  unsigned Blocks = 0;
  /// Notes the errors since \p Errors that no Damage has yet.
  void noteDamage(TranslationUnit &TU, unsigned Errors, SourceLoc Begin,
                  FunctionDecl *F, bool IsFunction);
  std::vector<SourceLoc> StmtStack, FirstError;
  unsigned Before = 0, Noted = 0;
  size_t LostBrace = ~size_t(0);
  /// Of the function being parsed: where its line starts, and the errors
  /// before it.
  size_t FnIndent = 0;
  unsigned FnErrors = 0;
  void skipToItem();

  Attributes parseAttributes();
  void parseItem(TranslationUnit &TU);
  void parseItemHere(TranslationUnit &TU);
  void parseMathBlock(TranslationUnit &TU, bool IsLibm);
  void parseExtern(TranslationUnit &TU, const Attributes &Attrs, bool IsPub);
  FunctionDecl *parseFunction(TranslationUnit &TU, bool IsProto);
  FunctionDecl *parseFunctionDecl(bool IsProto);
  ConstDecl *parseConst();
  bool atLambda() const;
  Expr *parseLambda();
  StructDecl *parseStruct();
  EnumDecl *parseEnum();
  void parseImpl(TranslationUnit &TU);
  void parseConcept(TranslationUnit &TU, bool IsPub);
  void applyAttributes(FunctionDecl *F, const Attributes &Attrs, bool IsPub);
  TypeRepr *parseType();
  std::vector<Expr *> parseIndexList();
  TypeRepr *parseGenericArgs(llvm::StringRef Name, SourceLoc Loc);
  bool closeAngle(const char *Context);
  std::vector<GenericParam> parseGenerics();
  std::vector<WherePredicate> parseWhere();
  std::vector<TypeRepr *> parseTypeArgs();
  Expr *parseStructLit(const Token &Name, std::vector<TypeRepr *> TypeArgs);

  BlockStmt *parseBlock();
  Stmt *parseStmt();
  Stmt *parseStmtHere();
  /// \p E, which starts at \p Begin and that the last token ends.
  Expr *spanned(SourceLoc Begin, Expr *E) {
    if (Ctx.Indexing && E)
      Ctx.Spans.push_back({Begin, prevEnd(), E, nullptr});
    return E;
  }
  Stmt *parseLet();
  Stmt *parseIf(unsigned Chain = 0);
  Stmt *parseMatch();
  Stmt *parseFor();
  Stmt *parseReduce();
  bool parseReduceClause(std::vector<ForStmt::Reduction> &Reds);

  Expr *parseExpr();
  Expr *parseCond();
  Expr *parseTernary();
  Expr *parseBinary(unsigned MinPrec);
  Expr *parseCast();
  Expr *parseUnary();
  Expr *parsePostfix();
  Expr *parsePrimary();
  Expr *parseIntLiteral(const Token &T);
  Expr *parseFloatLiteral(const Token &T);
  Expr *parseStringLiteral(const Token &T);
  Expr *parseInterpString(const Token &T);
  std::string decodeString(llvm::StringRef Body, uint32_t Offset);
  std::vector<Expr *> parseExprList(TokenKind Close);

public:
  Parser(Lexer &Lex, ASTContext &Ctx, DiagnosticEngine &Diags);

  TranslationUnit parseTranslationUnit(llvm::StringRef DefaultModuleName);
  /// The same, after the items \p TU already has: those of the prelude.
  void parseInto(TranslationUnit &TU);
  /// Items only, to the end of the buffer.
  void parseItems(TranslationUnit &TU);
  /// The buffer is the interface of a module (plan §3.14): a function may
  /// come without its body.
  bool Interface = false;
};

} // namespace sverd

#endif
