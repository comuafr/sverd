#include "sverd/Parse/Parser.h"
#include "llvm/ADT/StringExtras.h"
#include <cmath>
#include <cstdlib>

using namespace sverd;
using TK = TokenKind;

Parser::Parser(Lexer &Lex, ASTContext &Ctx, DiagnosticEngine &Diags)
    : Ctx(Ctx), Diags(Diags) {
  for (;;) {
    Tokens.push_back(Lex.next());
    if (Tokens.back().is(TK::Eof))
      break;
  }
}

/// Whether \p K is a word of the language, which is no name.
static bool isKeyword(TK K) {
  switch (K) {
#define X(Name, Spelling) case TK::Kw##Name:
    SVERD_KEYWORDS(X)
#undef X
    return true;
  default:
    return false;
  }
}

bool Parser::expect(TK K, const char *Context) {
  if (tryConsume(K))
    return true;
  // Past the depth limit the parser is at the end of the file: what it
  // misses there says nothing.
  if (TooDeep)
    return false;
  // A name was expected and a word of the language is there: say so, the
  // word looks like a name to who wrote it.
  if (K == TK::Identifier && isKeyword(tok().Kind)) {
    Diags.error(tok().Loc, llvm::Twine("expected 'identifier' ") + Context +
                               ": '" + getTokenSpelling(tok().Kind) +
                               "' is a keyword of the language");
    return false;
  }
  Diags.error(tok().Loc,
              llvm::Twine("expected '") + getTokenSpelling(K) + "' " + Context);
  return false;
}

bool Parser::tooDeep(bool Is) {
  if (!Is)
    return false;
  if (!TooDeep)
    Diags.error(tok().Loc, "the program is nested too deeply here for the "
                           "compiler");
  TooDeep = true;
  Pos = Tokens.size() - 1;
  return true;
}

void Parser::unsupported(const llvm::Twine &What) {
  Diags.error(tok().Loc, What + " is not supported yet");
}

/// The column the line of \p Loc starts at, spaces aside; none when there
/// is something else before \p Loc on its line.
static std::optional<size_t> indentAt(const SourceManager &SM, SourceLoc Loc) {
  size_t Col = SM.getLineCol(Loc).Col - 1;
  if (SM.getLineText(Loc).take_front(Col).find_first_not_of(" \t") !=
      llvm::StringRef::npos)
    return std::nullopt;
  return Col;
}

bool Parser::atLostItem() const {
  switch (tok().Kind) {
  case TK::KwFn: // not the type `fn(i32) -> i32`
    if (!peek().is(TK::Identifier))
      return false;
    break;
  case TK::KwConst:
    // One may be declared in a body too: only once something is wrong.
    if (!peek().is(TK::KwFn) && Diags.getNumErrors() == FnErrors)
      return false;
    break;
  case TK::LBracket: { // `[[pure]] fn`
    if (!peek().is(TK::LBracket))
      return false;
    size_t I = Pos + 2;
    while (I + 2 < Tokens.size() && !Tokens[I].is(TK::RBracket) &&
           !Tokens[I].is(TK::Semi) && !Tokens[I].is(TK::RBrace))
      ++I;
    if (I + 2 >= Tokens.size() || !Tokens[I].is(TK::RBracket) ||
        !Tokens[I + 1].is(TK::RBracket))
      return false;
    const Token &Next = Tokens[I + 2];
    if (!Next.is(TK::KwFn) && !Next.is(TK::KwPub) && !Next.is(TK::KwConst) &&
        !Next.is(TK::KwExtern) && !Next.is(TK::LBracket))
      return false;
    break;
  }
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
  // Further in than the function, it was written in its body.
  std::optional<size_t> Indent = indentAt(Diags.getSourceManager(), tok().Loc);
  return Indent && *Indent <= FnIndent;
}

void Parser::noteDamage(TranslationUnit &TU, unsigned Errors, SourceLoc Begin,
                        FunctionDecl *F, bool IsFunction) {
  // Those of the functions of an `impl` are noted already.
  if (Diags.getNumErrors() - Errors == Noted)
    return;
  Noted = Diags.getNumErrors() - Errors;
  TranslationUnit::Damage D;
  D.Begin = Begin;
  D.End = prevEnd();
  if (IsFunction) {
    D.Fn = F;
    D.Stmts = FirstError;
  }
  D.Lost = !F || (F->Body && F->BodyBegin.Offset == F->Loc.Offset);
  TU.Damages.push_back(std::move(D));
}

/// Skips to just after the next ';' or to the next '}' of the current block.
void Parser::skipToStmtEnd() {
  unsigned Depth = 0;
  while (!at(TK::Eof)) {
    if (Blocks && atLostItem())
      return;
    if (at(TK::LBrace)) {
      ++Depth;
    } else if (at(TK::RBrace)) {
      if (Depth == 0)
        return;
      --Depth;
      if (Depth == 0) {
        consume();
        return;
      }
    } else if (at(TK::Semi) && Depth == 0) {
      consume();
      return;
    }
    consume();
  }
}

/// Skips to the next token that can start an item.
void Parser::skipToItem() {
  unsigned Depth = 0;
  while (!at(TK::Eof)) {
    if (at(TK::LBrace))
      ++Depth;
    else if (at(TK::RBrace) && Depth != 0)
      --Depth;
    else if (Depth == 0 &&
             (at(TK::KwFn) || at(TK::KwStruct) || at(TK::KwPub) ||
              at(TK::KwExtern) || at(TK::KwEnum) || at(TK::KwImpl) ||
              at(TK::KwConst) || at(TK::KwConcept)))
      return;
    consume();
  }
}

//===----------------------------------------------------------------------===//
// Items
//===----------------------------------------------------------------------===//

TranslationUnit
Parser::parseTranslationUnit(llvm::StringRef DefaultModuleName) {
  TranslationUnit TU;
  TU.ModuleName = DefaultModuleName;
  parseInto(TU);
  return TU;
}

void Parser::parseItems(TranslationUnit &TU) {
  while (!at(TK::Eof))
    parseItem(TU);
}

void Parser::parseInto(TranslationUnit &TU) {
  if (tryConsume(TK::KwModule)) {
    if (at(TK::Identifier))
      TU.ModuleName = consume().Text;
    else
      Diags.error(tok().Loc, "expected module name");
    // `module io::raw;` (D87): the module is `raw`; what is before says
    // the directory of its file.
    while (at(TK::ColonColon)) {
      consume();
      if (at(TK::Identifier))
        TU.ModuleName = consume().Text;
      else
        Diags.error(tok().Loc, "expected module name");
    }
    expect(TK::Semi, "after module declaration");
  }
  parseItems(TU);
}

Parser::Attributes Parser::parseAttributes() {
  Attributes A;
  while (at(TK::LBracket) && peek().is(TK::LBracket)) {
    A.Any = true;
    A.Loc = tok().Loc;
    consume();
    consume();
    Token Name = tok();
    // `kernel` is both a keyword and a reserved attribute name.
    if (!at(TK::Identifier) && !at(TK::KwKernel)) {
      Diags.error(tok().Loc, "expected attribute name");
    } else {
      consume();
      llvm::StringRef Arg;
      bool HasArg = false;
      if (tryConsume(TK::LParen)) {
        HasArg = true;
        if (at(TK::StringLiteral)) {
          Token S = consume();
          Arg = llvm::cast<StringLitExpr>(parseStringLiteral(S))->Value;
        } else {
          while (!at(TK::RParen) && !at(TK::Eof))
            consume();
        }
        expect(TK::RParen, "after attribute argument");
      }
      bool IsInline = Name.Text == "inline" && !HasArg;
      bool IsNoInline = Name.Text == "noinline" && !HasArg;
      if ((IsInline && A.Inline == InlineKind::Never) ||
          (IsNoInline && A.Inline == InlineKind::Always))
        Diags.error(Name.Loc, "'inline' and 'noinline' contradict each other");
      if (IsInline)
        A.Inline = InlineKind::Always;
      else if (IsNoInline)
        A.Inline = InlineKind::Never;
      else if (Name.Text == "cold" && !HasArg)
        A.Cold = true;
      else if (Name.Text == "pure" && !HasArg)
        A.Pure = true;
      else if (Name.Text == "elemental" && !HasArg)
        A.Elemental = true;
      else if (Name.Text == "may_alias" && !HasArg)
        A.MayAlias = true;
      else if (Name.Text == "replaces" && !HasArg)
        A.Replaces = true;
      else if (Name.Text == "fused" && !HasArg)
        A.Fused = true;
      else if (Name.Text == "export_name" && HasArg && !Arg.empty())
        A.ExportName = Arg;
      else if (Name.Text == "fx" && HasArg && Interface)
        A.Fx = Arg;
      else if (Name.Text == "align" || Name.Text == "fastmath" ||
               Name.Text == "kernel")
        Diags.error(Name.Loc,
                    "attribute '" + Name.Text + "' is not supported yet");
      else
        Diags.error(Name.Loc,
                    "unknown or malformed attribute '" + Name.Text + "'");
    }
    expect(TK::RBracket, "to close the attribute");
    expect(TK::RBracket, "to close the attribute");
  }
  return A;
}

void Parser::parseItem(TranslationUnit &TU) {
  SourceLoc Begin = tok().Loc;
  Before = Diags.getNumErrors();
  Noted = 0;
  parseItemHere(TU);
  noteDamage(TU, Before, Begin, nullptr, /*IsFunction=*/false);
  TU.SyntaxErrors += Diags.getNumErrors() - Before;
}

void Parser::parseMathBlock(TranslationUnit &TU, bool IsLibm) {
  expect(TK::LBrace, "to open the extern block");
  while (!at(TK::RBrace) && !at(TK::Eof)) {
    bool IsConst = tryConsume(TK::KwConst);
    if (!at(TK::KwFn)) {
      Diags.error(tok().Loc, "expected 'fn' in extern block");
      skipToStmtEnd();
      continue;
    }
    FunctionDecl *F = parseFunction(TU, /*IsProto=*/true);
    if (!F)
      continue;
    F->IsConst = IsConst;
    F->IsLibm = IsLibm;
    Ctx.addMathFn(F);
  }
  expect(TK::RBrace, "to close the extern block");
}

void Parser::parseItemHere(TranslationUnit &TU) {
  if (Ctx.CompletionAt == ASTContext::CP_None)
    Ctx.CompletionParams.clear();
  ItemBegin = tok().Loc;
  Attributes Attrs = parseAttributes();
  bool IsPub = tryConsume(TK::KwPub);

  auto Finish = [&](FunctionDecl *F) {
    if (!F)
      return;
    applyAttributes(F, Attrs, IsPub);
    TU.Functions.push_back(F);
  };

  switch (tok().Kind) {
  case TK::KwFn:
    Finish(parseFunction(TU, /*IsProto=*/false));
    return;
  case TK::KwStruct:
    if (Attrs.Any)
      Diags.error(Attrs.Loc, "attributes on a struct are not supported yet");
    if (StructDecl *S = parseStruct()) {
      S->IsPub = IsPub;
      TU.Structs.push_back(S);
    }
    return;
  case TK::KwExtern: {
    consume();
    Token Abi = tok();
    if (!expect(TK::StringLiteral, "after 'extern'")) {
      skipToItem();
      return;
    }
    bool IsFortran = Abi.Text == "\"fortran\"";
    // The functions on numbers, which only the library declares.
    if (Abi.Loc.isPrelude() &&
        (Abi.Text == "\"llvm\"" || Abi.Text == "\"libm\"")) {
      parseMathBlock(TU, Abi.Text == "\"libm\"");
      return;
    }
    if (Abi.Text != "\"C\"" && !IsFortran) {
      Diags.error(Abi.Loc, "extern " + Abi.Text + " is not supported yet");
      skipToItem();
      return;
    }
    // A procedure of Fortran is declared, not defined here yet.
    if (IsFortran && !at(TK::LBrace)) {
      Diags.error(Abi.Loc,
                  "defining an extern \"fortran\" function is not "
                  "supported yet; a block declares those of Fortran, "
                  "as in 'extern \"fortran\" { fn ddot(...) -> f64; }'");
      skipToItem();
      return;
    }
    if (at(TK::KwConst) && peek().is(TK::KwFn)) {
      Diags.error(tok().Loc, "an extern \"C\" function cannot be 'const'");
      consume();
    }
    if (at(TK::KwFn)) {
      FunctionDecl *F = parseFunction(TU, /*IsProto=*/false);
      if (F)
        F->IsExternC = true;
      Finish(F);
      return;
    }
    if (Attrs.Any || IsPub)
      Diags.error(Abi.Loc,
                  "'pub' and attributes do not apply to an extern block");
    if (!expect(TK::LBrace, "to open the extern block")) {
      skipToItem();
      return;
    }
    while (!at(TK::RBrace) && !at(TK::Eof)) {
      if (!at(TK::KwFn)) {
        Diags.error(tok().Loc, "expected 'fn' in extern block");
        skipToStmtEnd();
        continue;
      }
      if (FunctionDecl *F = parseFunction(TU, /*IsProto=*/true)) {
        F->IsExternC = true;
        F->IsFortran = IsFortran;
        TU.Functions.push_back(F);
      }
    }
    expect(TK::RBrace, "to close the extern block");
    return;
  }
  case TK::KwEnum:
    if (Attrs.Any)
      Diags.error(Attrs.Loc, "attributes on an enum are not supported yet");
    if (EnumDecl *E = parseEnum()) {
      E->IsPub = IsPub;
      TU.Enums.push_back(E);
    }
    return;
  case TK::KwImpl:
    if (Attrs.Any || IsPub)
      Diags.error(tok().Loc,
                  "'pub' and attributes do not apply to an impl block");
    parseImpl(TU);
    return;
  case TK::KwConst: {
    if (peek().is(TK::KwFn)) {
      consume();
      FunctionDecl *F = parseFunction(TU, /*IsProto=*/false);
      if (F)
        F->IsConst = true;
      Finish(F);
      return;
    }
    if (Attrs.Any)
      Diags.error(Attrs.Loc, "attributes on a constant are not supported yet");
    if (ConstDecl *C = parseConst()) {
      C->IsPub = IsPub;
      TU.Consts.push_back(C);
    }
    return;
  }
  case TK::KwConcept:
    if (Attrs.Any)
      Diags.error(Attrs.Loc, "attributes do not apply to a concept");
    parseConcept(TU, IsPub);
    return;
  case TK::KwImport: {
    SourceLoc Loc = consume().Loc;
    if (IsPub || Attrs.Any)
      Diags.error(Loc, "'pub' and attributes do not apply to an import");
    // `import c "header.h";` (plan §3.15): the driver reads the header.
    if (at(TK::Identifier) && peek().is(TK::StringLiteral)) {
      Token Lang = consume();
      Token HeaderTok = consume();
      SourceLoc HeaderLoc = HeaderTok.Loc;
      llvm::StringRef Header =
          llvm::cast<StringLitExpr>(parseStringLiteral(HeaderTok))->Value;
      if (Lang.Text != "c")
        Diags.error(Lang.Loc, "importing a header of '" + Lang.Text +
                                  "' is not supported yet; only 'c' is");
      else if (Header.empty())
        Diags.error(HeaderLoc, "the name of the header is empty");
      else
        TU.Imports.push_back({Loc, Header, nullptr, /*IsC=*/true});
      expect(TK::Semi, "after the import");
      return;
    }
    Token Name = tok();
    if (!expect(TK::Identifier, "as the name of the module to import")) {
      skipToItem();
      return;
    }
    // `import io::raw;` (D87): the module `raw`, of the file `io/raw.sverd`.
    std::string Dir;
    while (tryConsume(TK::ColonColon)) {
      Token Next = tok();
      if (!expect(TK::Identifier, "after '::' in the path of a module")) {
        skipToItem();
        return;
      }
      Dir += (Dir.empty() ? "" : "/") + Name.Text.str();
      Name = Next;
    }
    expect(TK::Semi, "after the import");
    TU.Imports.push_back(
        {Loc, Name.Text, nullptr, /*IsC=*/false, Ctx.intern(Dir)});
    return;
  }
  default:
    if (Ctx.isCompletion(tok().Text))
      Ctx.CompletionAt = ASTContext::CP_Item;
    Diags.error(tok().Loc, "expected a function or a struct");
    // After a `}` too many, the function before it has lost its end.
    if (!TU.Functions.empty() &&
        TU.Functions.back()->End.Offset == prevEnd().Offset &&
        TU.Functions.back()->Body) {
      TranslationUnit::Damage D;
      D.Fn = TU.Functions.back();
      D.Begin = D.Fn->Begin;
      D.End = D.Fn->End;
      TU.Damages.push_back(std::move(D));
    }
    consume();
    skipToItem();
    return;
  }
}

void Parser::applyAttributes(FunctionDecl *F, const Attributes &Attrs,
                             bool IsPub) {
  F->IsPub = IsPub;
  F->Inline = Attrs.Inline;
  F->IsCold = Attrs.Cold;
  // An elemental function is pure, as in Fortran.
  F->IsPure = Attrs.Pure || Attrs.Elemental;
  F->IsElemental = Attrs.Elemental;
  F->ExportName = Attrs.ExportName;
  F->FxText = Attrs.Fx;
  if (Attrs.MayAlias)
    Diags.error(Attrs.Loc, "'may_alias' applies to a parameter");
  if (Attrs.Replaces)
    Diags.error(Attrs.Loc, "'replaces' applies to a parameter");
  if (Attrs.Fused)
    Diags.error(Attrs.Loc, "'fused' applies to a parameter");
}

/// `concept Name<T> requires Other<T> { fn f(x: T) -> T; }` (plan §3.9).
void Parser::parseConcept(TranslationUnit &TU, bool IsPub) {
  consume(); // concept
  Token Name = tok();
  if (!expect(TK::Identifier, "as the name of the concept")) {
    skipToItem();
    return;
  }
  auto *C = Ctx.make<ConceptDecl>(Name.Loc, Name.Text);
  C->IsPub = IsPub;
  if (at(TK::Less))
    C->Generics = parseGenerics();
  else
    Diags.error(tok().Loc, "expected the type parameter of the concept, as "
                           "in 'concept " +
                               Name.Text + "<T>'");
  if (tryConsume(TK::KwRequires)) {
    do {
      ConceptDecl::Required R;
      R.Loc = tok().Loc;
      if (!expect(TK::Identifier, "as the name of a required concept"))
        break;
      R.Name = Tokens[Pos - 1].Text;
      if (Ctx.isCompletion(R.Name))
        Ctx.CompletionAt = ASTContext::CP_Concept;
      if (at(TK::Less))
        R.Args = parseTypeArgs();
      else
        Diags.error(tok().Loc, "expected the argument of the concept, as in '" +
                                   R.Name + "<T>'");
      C->Requires.push_back(R);
    } while (tryConsume(TK::Comma));
  }
  if (!expect(TK::LBrace, "to open the concept")) {
    skipToItem();
    return;
  }
  while (!at(TK::RBrace) && !at(TK::Eof)) {
    if (at(TK::KwType)) {
      // `type Real;`: an associated type.
      consume();
      Token AName = tok();
      if (!expect(TK::Identifier, "as the name of the associated type")) {
        skipToStmtEnd();
        continue;
      }
      // `type Real: Copy, Numeric;`: what the type must satisfy.
      ConceptDecl::Associated A;
      A.Loc = AName.Loc;
      A.Name = AName.Text;
      bool Ok = true;
      if (tryConsume(TK::Colon)) {
        do {
          Token Bound = tok();
          if (!expect(TK::Identifier, "as the concept the associated type "
                                      "satisfies")) {
            Ok = false;
            break;
          }
          if (Ctx.isCompletion(Bound.Text))
            Ctx.CompletionAt = ASTContext::CP_Concept;
          // `type S: Scaled<f64>;`: the other arguments of the concept.
          std::vector<TypeRepr *> BoundArgs;
          if (at(TK::Less))
            BoundArgs = parseTypeArgs();
          if (Bound.Text == "Copy")
            A.IsCopy = true;
          else
            A.Bounds.push_back(
                {Bound.Loc, Bound.Text, nullptr, std::move(BoundArgs)});
        } while (tryConsume(TK::Comma));
      }
      if (Ok && at(TK::Eq)) {
        Diags.error(tok().Loc, "a concept declares an associated type, 'type " +
                                   AName.Text + ";'; an impl says which it is");
        Ok = false;
      }
      if (!Ok) {
        skipToStmtEnd();
        continue;
      }
      if (!expect(TK::Semi, "after the associated type"))
        skipToStmtEnd();
      C->AssocTypes.push_back(A);
      continue;
    }
    // `[[elemental]] fn act(x: T) -> T;`: required as an elemental
    // function (D74), which the body then calls on arrays.
    Attributes Attrs = parseAttributes();
    if (Attrs.Any &&
        (Attrs.Inline != InlineKind::Default || Attrs.Cold || Attrs.Pure ||
         Attrs.MayAlias || Attrs.Replaces || Attrs.Fused ||
         !Attrs.ExportName.empty() || !Attrs.Fx.empty()))
      Diags.error(Attrs.Loc, "of the attributes, only '[[elemental]]' "
                             "applies to a requirement of a concept");
    // `const fn add(a: T, b: T) -> T;`: required as a `const fn` (D65).
    bool IsConst = at(TK::KwConst) && peek().is(TK::KwFn);
    if (IsConst)
      consume();
    if (!at(TK::KwFn)) {
      Diags.error(tok().Loc, "expected 'fn' or 'type' in a concept");
      skipToStmtEnd();
      continue;
    }
    if (FunctionDecl *F = parseFunction(TU, /*IsProto=*/true)) {
      if (F->IsVariadic)
        Diags.error(F->Loc, "only extern declarations can be variadic");
      F->IsElemental = F->IsPure = Attrs.Elemental;
      F->IsConst = IsConst;
      C->Requirements.push_back(F);
    }
  }
  expect(TK::RBrace, "to close the concept");
  TU.Concepts.push_back(C);
}

/// `impl Type { fn ... }`: a namespace attached to the type (plan §3.7).
void Parser::parseImpl(TranslationUnit &TU) {
  consume(); // impl
  std::vector<GenericParam> Generics;
  if (at(TK::Less))
    Generics = parseGenerics();
  TypeRepr *Ty = parseType();
  if (Ctx.isCompletion(Ty->Name))
    Ctx.CompletionAt = ASTContext::CP_Impl;
  ConceptImplDecl *OfConcept = nullptr;
  if (at(TK::KwFor)) {
    // `impl Concept<X> for X { ... }` (plan §3.9).
    consume();
    TypeRepr *For = parseType();
    OfConcept = Ctx.make<ConceptImplDecl>(Ty->Loc, Ty, For);
    OfConcept->Generics = Generics;
    Ty = For;
  }
  // `impl<T> ... where T: C`: the clause of each function of the block.
  std::vector<WherePredicate> Where;
  // With a condition on a value, each function reads the clause again:
  // the expression is checked with the parameters of each.
  size_t WherePos = 0;
  bool Reread = false;
  if (at(TK::KwWhere)) {
    SourceLoc WhereLoc = tok().Loc;
    unsigned Before = Diags.getNumErrors();
    WherePos = Pos;
    Where = parseWhere();
    if (Generics.empty()) {
      Diags.error(WhereLoc, "a 'where' clause needs generic parameters");
      Where.clear();
    }
    Reread =
        Diags.getNumErrors() == Before &&
        llvm::any_of(Where, [](const WherePredicate &W) { return W.Cond; });
    if (OfConcept)
      OfConcept->Where = Where;
  }
  if (!expect(TK::LBrace, "to open the impl block")) {
    skipToItem();
    return;
  }
  while (!at(TK::RBrace) && !at(TK::Eof)) {
    if (at(TK::KwType)) {
      // `type Real = f64;`: an associated type of the concept.
      SourceLoc TypeLoc = consume().Loc;
      Token AName = tok();
      if (!OfConcept) {
        Diags.error(TypeLoc, "an associated type belongs to the impl of a "
                             "concept, 'impl Concept<X> for X'");
        skipToStmtEnd();
        continue;
      }
      if (!expect(TK::Identifier, "as the name of the associated type")) {
        skipToStmtEnd();
        continue;
      }
      if (!tryConsume(TK::Eq)) {
        Diags.error(tok().Loc, "an impl says which type it is: 'type " +
                                   AName.Text + " = ...;'");
        skipToStmtEnd();
        continue;
      }
      TypeRepr *Given = parseType();
      if (!expect(TK::Semi, "after the associated type"))
        skipToStmtEnd();
      OfConcept->AssocTypes.push_back({AName.Loc, AName.Text, Given});
      continue;
    }
    ItemBegin = tok().Loc;
    Attributes Attrs = parseAttributes();
    bool IsPub = tryConsume(TK::KwPub);
    bool IsConst = at(TK::KwConst) && peek().is(TK::KwFn);
    if (IsConst)
      consume();
    if (!at(TK::KwFn)) {
      if (at(TK::KwConst))
        unsupported("a constant in an impl block");
      else
        Diags.error(tok().Loc, "expected 'fn' in impl block");
      skipToStmtEnd();
      continue;
    }
    if (FunctionDecl *F = parseFunction(TU, /*IsProto=*/false)) {
      applyAttributes(F, Attrs, IsPub);
      F->ImplOf = Ty;
      F->IsConst = IsConst;
      // The parameters of the block are those of each of its functions.
      F->NumImplGenerics = Generics.size();
      F->Generics.insert(F->Generics.begin(), Generics.begin(), Generics.end());
      std::vector<WherePredicate> Own = Where;
      if (Reread) {
        size_t Back = Pos;
        Pos = WherePos;
        Own = parseWhere();
        Pos = Back;
      }
      F->Where.insert(F->Where.begin(), Own.begin(), Own.end());
      F->ConceptImpl = OfConcept;
      if (OfConcept)
        OfConcept->Functions.push_back(F);
      TU.Functions.push_back(F);
    }
  }
  expect(TK::RBrace, "to close the impl block");
  if (OfConcept)
    TU.ConceptImpls.push_back(OfConcept);
}

/// Operators a program can define (plan §3.7).
static bool isOverloadableOperator(TK K) {
  switch (K) {
  case TK::Plus:
  case TK::Minus:
  case TK::Star:
  case TK::Slash:
  case TK::Percent:
  case TK::Amp:
  case TK::Pipe:
  case TK::Caret:
  case TK::Shl:
  case TK::Shr:
  case TK::EqEq:
  case TK::NotEq:
  case TK::Less:
  case TK::LessEq:
  case TK::Greater:
  case TK::GreaterEq:
  case TK::Bang:
  case TK::Tilde:
  case TK::PlusEq:
  case TK::MinusEq:
  case TK::StarEq:
  case TK::SlashEq:
  case TK::PercentEq:
  case TK::AmpEq:
  case TK::PipeEq:
  case TK::CaretEq:
  case TK::ShlEq:
  case TK::ShrEq:
    return true;
  default:
    return false;
  }
}

/// A lambda starts with a capture list, `[`, names with an optional `&` or
/// `&mut`, `]`, followed by `(`. An array literal is never followed by `(`.
bool Parser::atLambda() const {
  for (unsigned N = 1;; ++N) {
    const Token &T = peek(N);
    if (T.is(TK::RBracket))
      return peek(N + 1).is(TK::LParen);
    if (!T.is(TK::Identifier) && !T.is(TK::Amp) && !T.is(TK::KwMut) &&
        !T.is(TK::Comma))
      return false;
  }
}

Expr *Parser::parseLambda() {
  Token Open = consume(); // [
  std::vector<LambdaExpr::Capture> Captures;
  while (!at(TK::RBracket) && !at(TK::Eof)) {
    LambdaExpr::CaptureKind Kind = LambdaExpr::ByCopy;
    if (tryConsume(TK::Amp))
      Kind = tryConsume(TK::KwMut) ? LambdaExpr::ByMutRef : LambdaExpr::ByRef;
    Token Name = tok();
    if (!expect(TK::Identifier, "as captured variable"))
      break;
    Captures.push_back({Name.Loc, Name.Text, Kind});
    if (!tryConsume(TK::Comma))
      break;
  }
  expect(TK::RBracket, "to close the capture list");
  auto *F = Ctx.make<FunctionDecl>(Open.Loc, "lambda");
  expect(TK::LParen, "after the capture list");
  while (!at(TK::RParen) && !at(TK::Eof)) {
    Token PName = tok();
    if (!expect(TK::Identifier, "as parameter name"))
      break;
    expect(TK::Colon, "after parameter name");
    auto *P = Ctx.make<VarDecl>(PName.Loc, PName.Text, parseType(), nullptr);
    P->IsParam = true;
    F->Params.push_back(P);
    if (!tryConsume(TK::Comma))
      break;
  }
  expect(TK::RParen, "after parameters");
  F->RetRepr = tryConsume(TK::Arrow) ? parseType() : nullptr;
  bool Saved = NoStructLit;
  NoStructLit = false;
  StmtStack.push_back(Open.Loc);
  if (at(TK::LBrace))
    F->Body = parseBlock();
  else
    Diags.error(tok().Loc, "expected the body of the lambda");
  StmtStack.pop_back();
  NoStructLit = Saved;
  auto *L = Ctx.make<LambdaExpr>(Open.Loc, std::move(Captures), F);
  F->Lambda = L;
  return L;
}

FunctionDecl *Parser::parseFunction(TranslationUnit &TU, bool IsProto) {
  SourceLoc Begin = tok().Loc;
  unsigned Errors = Diags.getNumErrors();
  FirstError.clear();
  FnErrors = Errors;
  llvm::StringRef Line = Diags.getSourceManager().getLineText(Begin);
  FnIndent = std::min(Line.find_first_not_of(" \t"), Line.size());
  FunctionDecl *F = parseFunctionDecl(IsProto);
  if (Diags.getNumErrors() != Errors) {
    unsigned Others = Noted;
    Noted = 0;
    noteDamage(TU, Errors, Begin, F, /*IsFunction=*/true);
    Noted += Others;
  }
  return F;
}

FunctionDecl *Parser::parseFunctionDecl(bool IsProto) {
  consume(); // fn
  Token Name = tok();
  if (!expect(TK::Identifier, "as function name")) {
    skipToItem();
    return nullptr;
  }
  FunctionDecl *F;
  if (Name.Text == "operator" && !at(TK::LParen)) {
    std::string Spelling = "operator";
    if (at(TK::LBracket) && peek().is(TK::RBracket)) {
      consume();
      consume();
      Spelling += "[]";
    } else if (isOverloadableOperator(tok().Kind)) {
      Spelling += getTokenSpelling(consume().Kind);
    } else {
      Diags.error(tok().Loc, "expected an operator that can be overloaded");
      skipToItem();
      return nullptr;
    }
    F = Ctx.make<FunctionDecl>(Name.Loc, Ctx.intern(Spelling));
    F->IsOperator = true;
  } else {
    F = Ctx.make<FunctionDecl>(Name.Loc, Name.Text);
  }
  F->Begin = ItemBegin;
  // Being written, in an editor: its signature alone says what can be in it.
  auto HalfWritten = [&]() -> FunctionDecl * {
    skipToItem();
    if (!Ctx.keepsHalfWritten())
      return nullptr;
    F->Body = Ctx.make<BlockStmt>(F->Loc, std::vector<Stmt *>());
    // Its calls have a value, of a type that is not known.
    if (Ctx.Recover) {
      F->RetRepr = Ctx.make<TypeRepr>(TypeRepr::Named, F->Loc);
      F->RetRepr->Name = "<error>";
    }
    F->End = F->BodyBegin = F->Loc;
    return F;
  };
  if (at(TK::Less))
    F->Generics = parseGenerics();
  if (!expect(TK::LParen, "after function name")) {
    skipToItem();
    return nullptr;
  }
  while (!at(TK::RParen) && !at(TK::Eof)) {
    if (at(TK::Ellipsis)) {
      Token Dots = consume();
      if (!IsProto)
        Diags.error(Dots.Loc, "only extern declarations can be variadic");
      F->IsVariadic = true;
      break;
    }
    Attributes PA = parseAttributes();
    if (PA.Any &&
        (PA.Inline != InlineKind::Default || PA.Cold || !PA.ExportName.empty()))
      Diags.error(PA.Loc, "this attribute does not apply to a parameter");
    Token PName = tok();
    if (!expect(TK::Identifier, "as parameter name"))
      break;
    expect(TK::Colon, "after parameter name");
    TypeRepr *Ty = parseType();
    auto *P = Ctx.make<VarDecl>(PName.Loc, PName.Text, Ty, nullptr);
    P->IsParam = true;
    P->MayAlias = PA.MayAlias;
    P->Replaces = PA.Replaces;
    P->Fused = PA.Fused;
    F->Params.push_back(P);
    if (!tryConsume(TK::Comma))
      break;
  }
  if (!expect(TK::RParen, "after parameters"))
    return HalfWritten();
  F->RetRepr = tryConsume(TK::Arrow) ? parseType() : nullptr;
  if (at(TK::KwWhere))
    F->Where = parseWhere();
  if (IsProto) {
    expect(TK::Semi, "after a declaration without a body");
    F->Body = nullptr;
  } else if (at(TK::LBrace)) {
    F->BodyBegin = tok().Loc;
    F->Body = parseBlock();
    F->End = prevEnd();
  } else if (Interface && tryConsume(TK::Semi)) {
    F->Body = nullptr;
    F->IsImported = true;
  } else {
    Diags.error(tok().Loc, "expected function body");
    return HalfWritten();
  }
  return F;
}

/// `const NAME: type = expr;`
ConstDecl *Parser::parseConst() {
  consume(); // const
  Token Name = tok();
  if (!expect(TK::Identifier, "as constant name")) {
    consume();
    skipToItem();
    return nullptr;
  }
  if (!at(TK::Colon)) {
    Diags.error(tok().Loc, "a constant needs a type: 'const " + Name.Text +
                               ": type = value;'");
    skipToStmtEnd();
    return nullptr;
  }
  consume();
  TypeRepr *Ty = parseType();
  if (!expect(TK::Eq, "after the type of the constant")) {
    skipToStmtEnd();
    return nullptr;
  }
  Expr *Init = parseExpr();
  if (!expect(TK::Semi, "after constant declaration"))
    skipToStmtEnd();
  return Ctx.make<ConstDecl>(Name.Loc, Name.Text, Ty, Init);
}

StructDecl *Parser::parseStruct() {
  consume(); // struct
  Token Name = tok();
  if (!expect(TK::Identifier, "as struct name")) {
    skipToItem();
    return nullptr;
  }
  auto *S = Ctx.make<StructDecl>(Name.Loc, Name.Text);
  if (at(TK::Less))
    S->Generics = parseGenerics();
  if (at(TK::KwWhere))
    S->Where = parseWhere();
  if (!expect(TK::LBrace, "after struct name")) {
    skipToItem();
    return nullptr;
  }
  while (!at(TK::RBrace) && !at(TK::Eof)) {
    bool FieldPub = tryConsume(TK::KwPub);
    Token FName = tok();
    if (!expect(TK::Identifier, "as field name")) {
      skipToStmtEnd();
      continue;
    }
    expect(TK::Colon, "after field name");
    TypeRepr *Ty = parseType();
    S->Fields.push_back(
        Ctx.make<FieldDecl>(FName.Loc, FName.Text, Ty, S->Fields.size()));
    S->Fields.back()->IsPub = FieldPub;
    if (!tryConsume(TK::Comma) && !tryConsume(TK::Semi))
      break;
  }
  expect(TK::RBrace, "to close the struct");
  return S;
}

EnumDecl *Parser::parseEnum() {
  consume(); // enum
  Token Name = tok();
  if (!expect(TK::Identifier, "as enum name")) {
    skipToItem();
    return nullptr;
  }
  auto *E = Ctx.make<EnumDecl>(Name.Loc, Name.Text);
  if (at(TK::Less))
    E->Generics = parseGenerics();
  if (at(TK::KwWhere))
    E->Where = parseWhere();
  if (!expect(TK::LBrace, "after enum name")) {
    skipToItem();
    return nullptr;
  }
  while (!at(TK::RBrace) && !at(TK::Eof)) {
    Token VName = tok();
    if (!expect(TK::Identifier, "as variant name")) {
      skipToStmtEnd();
      continue;
    }
    EnumDecl::Variant V{VName.Loc, VName.Text, {}, {}};
    if (at(TK::LBrace)) {
      Diags.error(tok().Loc, "a variant carries values without names: '" +
                                 VName.Text + "(f64, i32)'");
      skipToItem();
      return nullptr;
    }
    if (at(TK::LParen)) {
      SourceLoc Open = tok().Loc;
      consume();
      while (!at(TK::RParen) && !at(TK::Eof)) {
        V.PayloadReprs.push_back(parseType());
        if (!tryConsume(TK::Comma))
          break;
      }
      if (!expect(TK::RParen, "to close the payload of the variant")) {
        skipToItem();
        return nullptr;
      }
      if (V.PayloadReprs.empty())
        Diags.error(Open, "a variant without payload is written without "
                          "parentheses: '" +
                              VName.Text + "'");
    }
    // `Red = 4`: the value of the variant, as in C.
    V.Value = E->Variants.empty() ? 0 : E->Variants.back().Value + 1;
    if (at(TK::Eq)) {
      SourceLoc EqLoc = consume().Loc;
      bool Negative = tryConsume(TK::Minus);
      Token Lit = tok();
      auto *IL = at(TK::IntLiteral) ? llvm::dyn_cast<IntLitExpr>(parsePrimary())
                                    : nullptr;
      if (!IL || !IL->Suffix.empty()) {
        Diags.error(Lit.Loc, "the value of a variant is an integer literal");
        skipToItem();
        return nullptr;
      }
      if (IL->Value > (Negative ? 2147483648ull : 2147483647ull))
        Diags.error(Lit.Loc, "the value of a variant must fit in 'i32'");
      else
        V.Value = Negative ? -int64_t(IL->Value) : int64_t(IL->Value);
      V.HasValue = true;
      if (!V.PayloadReprs.empty())
        Diags.error(EqLoc, "a value for a variant with a payload is not "
                           "supported yet");
    } else if (V.Value > 2147483647) {
      Diags.error(VName.Loc, "the value of the variant '" + VName.Text +
                                 "' does not fit in 'i32'");
      V.Value = 0;
    }
    for (const EnumDecl::Variant &Other : E->Variants) {
      if (Other.Value != V.Value || !(V.HasValue || Other.HasValue))
        continue;
      Diags.error(VName.Loc, "the variants '" + Other.Name + "' and '" +
                                 VName.Text + "' have the same value " +
                                 llvm::Twine(V.Value));
      break;
    }
    E->Variants.push_back(std::move(V));
    if (!tryConsume(TK::Comma))
      break;
  }
  expect(TK::RBrace, "to close the enum");
  // The tag of an enum with payloads is the rank of the variant.
  bool Sum = false, Valued = false;
  for (const EnumDecl::Variant &V : E->Variants) {
    Sum |= !V.PayloadReprs.empty();
    Valued |= V.HasValue;
  }
  if (Sum && Valued) {
    for (const EnumDecl::Variant &V : E->Variants)
      if (V.HasValue && V.PayloadReprs.empty()) {
        Diags.error(V.Loc, "a value for a variant of an enum with payloads "
                           "is not supported yet");
        break;
      }
  }
  return E;
}

/// `<T, R>` after `Array`, `<[mut] T, R[, Layout]>` after `View`: the two
/// type constructors the compiler knows before generics exist (plan §3.6).
TypeRepr *Parser::parseGenericArgs(llvm::StringRef Name, SourceLoc Loc) {
  auto *T = Ctx.make<TypeRepr>(TypeRepr::Generic, Loc);
  T->Name = Name;
  expect(TK::Less, "after the type constructor");
  T->Mut = tryConsume(TK::KwMut);
  T->Inner = parseType();
  T->NumArgs = 1;
  if (tryConsume(TK::Comma)) {
    // Not a full expression: `>` would read as a comparison.
    T->Size = parsePrimary();
    T->NumArgs = 2;
    if (tryConsume(TK::Comma)) {
      T->LayoutLoc = tok().Loc;
      if (at(TK::Identifier))
        T->Layout = consume().Text;
      else
        Diags.error(tok().Loc, "expected a layout");
      T->NumArgs = 3;
    }
  }
  closeAngle("after type arguments");
  return T;
}

/// Consumes the `>` that ends a list of generic arguments. In
/// `Pair<Pair<i32>>` the lexer made one `>>` of the last two: it is split
/// here (plan §4).
bool Parser::closeAngle(const char *Context) {
  TK Rest;
  switch (tok().Kind) {
  case TK::Greater:
    consume();
    return true;
  case TK::Shr:
    Rest = TK::Greater;
    break;
  case TK::GreaterEq:
    Rest = TK::Eq;
    break;
  case TK::ShrEq:
    Rest = TK::GreaterEq;
    break;
  default:
    return expect(TK::Greater, Context);
  }
  Token &T = Tokens[Pos];
  T.Kind = Rest;
  T.Loc = SourceLoc(T.Loc.Offset + 1);
  T.Text = T.Text.drop_front();
  return true;
}

/// `<T, U, N: isize>` after the name of a function or a struct, or after
/// `impl`.
std::vector<GenericParam> Parser::parseGenerics() {
  std::vector<GenericParam> Params;
  consume(); // <
  while (!at(TK::Greater) && !at(TK::Eof)) {
    Token Name = tok();
    if (!expect(TK::Identifier, "as the name of a generic parameter"))
      break;
    GenericParam P;
    P.Loc = Name.Loc;
    P.Name = Name.Text;
    if (tryConsume(TK::Colon))
      P.ValueTy = parseType();
    Params.push_back(P);
    if (!tryConsume(TK::Comma))
      break;
  }
  closeAngle("after generic parameters");
  if (!Ctx.CompletionName.empty() && Ctx.CompletionAt == ASTContext::CP_None)
    for (const GenericParam &P : Params)
      Ctx.CompletionParams.push_back(P.Name);
  if (Params.empty())
    Diags.error(tok().Loc, "expected a generic parameter");
  return Params;
}

/// `where F: fn(f64) -> f64, T: Numeric, N > 0`.
std::vector<WherePredicate> Parser::parseWhere() {
  std::vector<WherePredicate> Preds;
  consume(); // where
  do {
    WherePredicate P;
    P.Loc = tok().Loc;
    if (at(TK::Identifier) && peek().is(TK::ColonColon) &&
        peek(2).is(TK::Identifier) && peek(3).is(TK::Colon)) {
      Diags.error(tok().Loc, "an associated type is constrained where its "
                             "concept declares it: 'type " +
                                 peek(2).Text + ": ...;'");
      Pos += 4;
      parseType();
      continue;
    }
    if (at(TK::Identifier) && Ctx.isCompletion(tok().Text))
      Ctx.CompletionAt = ASTContext::CP_Param;
    if (at(TK::Identifier) && peek().is(TK::Colon)) {
      P.Param = consume().Text;
      consume(); // :
      P.Bound = parseType();
      if (Ctx.isCompletion(P.Bound->Name))
        Ctx.CompletionAt = ASTContext::CP_Concept;
      if (at(TK::Plus)) {
        Diags.error(tok().Loc, "each constraint is written apart: '" + P.Param +
                                   ": A, " + P.Param + ": B'");
        consume();
        parseType();
      }
    } else {
      P.Cond = parseCond();
    }
    Preds.push_back(P);
  } while (tryConsume(TK::Comma));
  return Preds;
}

static unsigned getBinaryOp(TK Kind, BinaryOp &Op);
/// Precedence of `+` and `-`.
static const unsigned AdditivePrec = 9;

/// `<i32, View<f64, 1>, 2 * N>`: the arguments of a generic struct or
/// function, types and values. A value is written with literals, names,
/// `+ - * / %` and parentheses: a comparison or a shift would end the list.
std::vector<TypeRepr *> Parser::parseTypeArgs() {
  std::vector<TypeRepr *> Args;
  consume(); // <
  while (!at(TK::Greater) && !at(TK::Eof)) {
    bool IsValue = false;
    switch (tok().Kind) {
    case TK::IntLiteral:
    case TK::Minus:
    case TK::LParen:
    case TK::KwTrue:
    case TK::KwFalse:
    case TK::Bang:
      IsValue = true;
      break;
    case TK::Identifier: {
      // A lone name is a type or a value: Sema tells.
      BinaryOp Op;
      unsigned Prec = getBinaryOp(peek().Kind, Op);
      IsValue = Prec >= AdditivePrec || peek().is(TK::LParen);
      break;
    }
    case TK::FloatLiteral:
      Diags.error(tok().Loc,
                  "a generic argument is a type, an integer or a 'bool'");
      parseUnary();
      if (!tryConsume(TK::Comma))
        goto Done;
      continue;
    default:
      break;
    }
    if (IsValue) {
      auto *T = Ctx.make<TypeRepr>(TypeRepr::Value, tok().Loc);
      bool Saved = NoStructLit;
      NoStructLit = true;
      T->Size = parseBinary(AdditivePrec);
      NoStructLit = Saved;
      Args.push_back(T);
    } else {
      Args.push_back(parseType());
    }
    if (!tryConsume(TK::Comma))
      break;
  }
Done:
  closeAngle("after type arguments");
  return Args;
}

TypeRepr *Parser::parseType() {
  SourceLoc Loc = tok().Loc;
  Nesting N(*this);
  if (tooDeep(Depth > MaxDepth)) {
    auto *T = Ctx.make<TypeRepr>(TypeRepr::Named, Loc);
    T->Name = "<error>";
    return T;
  }
  switch (tok().Kind) {
  case TK::Identifier: {
    auto *T = Ctx.make<TypeRepr>(TypeRepr::Named, Loc);
    T->Name = consume().Text;
    if (Ctx.isCompletion(T->Name))
      Ctx.CompletionAt = ASTContext::CP_Type;
    if (at(TK::Less) &&
        (T->Name == "Array" || T->Name == "View" || T->Name == "Split"))
      return parseGenericArgs(T->Name, Loc);
    if (at(TK::Less)) {
      T->K = TypeRepr::Instance;
      T->Args = parseTypeArgs();
    }
    if (at(TK::ColonColon) && T->K == TypeRepr::Named &&
        peek().is(TK::Identifier)) {
      // `T::Real`: an associated type (plan §3.9).
      consume();
      T->K = TypeRepr::Assoc;
      T->MemberLoc = tok().Loc;
      T->Member = consume().Text;
      // `geom::Pair<i32>`: a generic type of a module (plan §3.14).
      if (at(TK::Less))
        T->Args = parseTypeArgs();
      // `T::Real::Real`: the associated type of an associated type.
      while (T->Args.empty() && at(TK::ColonColon) &&
             peek().is(TK::Identifier)) {
        consume();
        auto *Outer = Ctx.make<TypeRepr>(TypeRepr::Assoc, Loc);
        Outer->Name = T->Name;
        Outer->Inner = T;
        Outer->MemberLoc = tok().Loc;
        Outer->Member = consume().Text;
        T = Outer;
      }
    }
    if (at(TK::ColonColon))
      unsupported("a qualified type");
    return T;
  }
  case TK::LBracket: {
    consume();
    auto *T = Ctx.make<TypeRepr>(TypeRepr::Array, Loc);
    bool Saved = NoStructLit;
    NoStructLit = false;
    T->Size = parseExpr();
    NoStructLit = Saved;
    expect(TK::RBracket, "after array size");
    T->Inner = parseType();
    return T;
  }
  case TK::AmpAmp:
  case TK::Amp:
  case TK::Star: {
    bool IsRef = !at(TK::Star);
    bool Double = at(TK::AmpAmp);
    consume();
    auto *T = Ctx.make<TypeRepr>(
        IsRef ? TypeRepr::Reference : TypeRepr::Pointer, Loc);
    T->Mut = tryConsume(TK::KwMut);
    T->Inner = parseType();
    if (!Double)
      return T;
    auto *Outer = Ctx.make<TypeRepr>(TypeRepr::Reference, Loc);
    Outer->Inner = T;
    return Outer;
  }
  case TK::LParen: {
    consume();
    TypeRepr *T = parseType();
    expect(TK::RParen, "after type");
    return T;
  }
  case TK::KwFn: {
    if (atLostItem()) { // `fn f() ->`, then the next function
      Diags.error(Loc, "expected a type");
      break;
    }
    // `fn(A, B) -> C`: a pointer to a function (plan §3.8).
    consume();
    auto *T = Ctx.make<TypeRepr>(TypeRepr::Function, Loc);
    expect(TK::LParen, "after 'fn'");
    while (!at(TK::RParen) && !at(TK::Eof)) {
      T->Params.push_back(parseType());
      if (!tryConsume(TK::Comma))
        break;
    }
    expect(TK::RParen, "after parameter types");
    if (tryConsume(TK::Arrow))
      T->Inner = parseType();
    return T;
  }
  case TK::KwMut:
    Diags.error(Loc,
                "'mut' only qualifies the target of a reference, a pointer "
                "or a view");
    consume();
    return parseType();
  default:
    Diags.error(Loc, "expected a type");
    break;
  }
  auto *T = Ctx.make<TypeRepr>(TypeRepr::Named, Loc);
  T->Name = "<error>";
  return T;
}

//===----------------------------------------------------------------------===//
// Statements
//===----------------------------------------------------------------------===//

BlockStmt *Parser::parseBlock() {
  SourceLoc Loc = tok().Loc;
  std::vector<Stmt *> Stmts;
  Nesting N(*this);
  if (tooDeep(Depth > MaxDepth))
    return Ctx.make<BlockStmt>(Loc, Stmts);
  if (!expect(TK::LBrace, "to open a block"))
    return Ctx.make<BlockStmt>(Loc, Stmts);
  bool Saved = NoStructLit;
  NoStructLit = false;
  ++Blocks;
  while (!at(TK::RBrace) && !at(TK::Eof) && !atLostItem()) {
    size_t Start = Pos;
    if (Stmt *S = parseStmt())
      Stmts.push_back(S);
    if (Pos == Start && !atLostItem())
      consume(); // guarantee progress after an error
  }
  --Blocks;
  NoStructLit = Saved;
  // Said once for the blocks that end there.
  if (!tryConsume(TK::RBrace) && LostBrace != Pos) {
    LostBrace = Pos;
    expect(TK::RBrace, "to close the block");
  }
  return Ctx.make<BlockStmt>(Loc, std::move(Stmts));
}

Stmt *Parser::parseStmt() {
  unsigned Errors = Diags.getNumErrors();
  SourceLoc Begin = tok().Loc;
  StmtStack.push_back(Begin);
  Stmt *S = parseStmtHere();
  if (Ctx.Indexing && S)
    Ctx.Spans.push_back({Begin, prevEnd(), nullptr, S});
  if (FirstError.empty() && Diags.getNumErrors() != Errors)
    FirstError = StmtStack;
  StmtStack.pop_back();
  return S;
}

Stmt *Parser::parseStmtHere() {
  SourceLoc Loc = tok().Loc;
  switch (tok().Kind) {
  case TK::LBrace:
    return parseBlock();
  case TK::KwLet:
    return parseLet();
  case TK::KwConst:
    unsupported("a constant declared in a function");
    skipToStmtEnd();
    return nullptr;
  case TK::KwIf:
    return parseIf();
  case TK::KwFor:
    return parseFor();
  case TK::KwWhere: {
    // where_stmt = "where" cond block [ "else" block ] ;
    consume();
    Expr *Mask = parseCond();
    BlockStmt *Then = parseBlock();
    BlockStmt *Else = tryConsume(TK::KwElse) ? parseBlock() : nullptr;
    return Ctx.make<WhereStmt>(Loc, Mask, Then, Else);
  }
  case TK::KwWhile: {
    consume();
    Expr *Cond = parseCond();
    BlockStmt *Body = parseBlock();
    return Ctx.make<WhileStmt>(Loc, Cond, Body);
  }
  case TK::KwReturn: {
    consume();
    Expr *Value = at(TK::Semi) ? nullptr : parseExpr();
    if (!expect(TK::Semi, "after return"))
      skipToStmtEnd();
    return Ctx.make<ReturnStmt>(Loc, Value);
  }
  case TK::KwBreak:
    consume();
    expect(TK::Semi, "after 'break'");
    return Ctx.make<BreakStmt>(Loc);
  case TK::KwContinue:
    consume();
    expect(TK::Semi, "after 'continue'");
    return Ctx.make<ContinueStmt>(Loc);
  case TK::KwUnsafe: {
    consume();
    BlockStmt *Block = parseBlock();
    Block->IsUnsafe = true;
    Block->Loc = Loc;
    return Block;
  }
  case TK::KwMatch:
    return parseMatch();
  case TK::KwParallel: {
    consume();
    if (!at(TK::KwFor) && !at(TK::KwReduce)) {
      Diags.error(tok().Loc, "expected 'for' or 'reduce' after 'parallel'");
      skipToStmtEnd();
      return nullptr;
    }
    Stmt *S = at(TK::KwFor) ? parseFor() : parseReduce();
    if (auto *F = llvm::dyn_cast_or_null<ForStmt>(S))
      F->IsParallel = true;
    return S;
  }
  case TK::KwReduce:
    return parseReduce();
  case TK::Semi:
    Diags.error(Loc, "empty statement");
    consume();
    return nullptr;
  default: {
    Expr *E = parseExpr();
    if (!expect(TK::Semi, "after expression"))
      skipToStmtEnd();
    return E ? Ctx.make<ExprStmt>(Loc, E) : nullptr;
  }
  }
}

Stmt *Parser::parseLet() {
  SourceLoc Loc = consume().Loc; // let
  bool Mut = tryConsume(TK::KwMut);
  Token Name = tok();
  if (!expect(TK::Identifier, "as variable name")) {
    skipToStmtEnd();
    return nullptr;
  }
  TypeRepr *Ty = tryConsume(TK::Colon) ? parseType() : nullptr;
  Expr *Init = tryConsume(TK::Eq) ? parseExpr() : nullptr;
  if (!expect(TK::Semi, "after variable declaration"))
    skipToStmtEnd();
  auto *Var = Ctx.make<VarDecl>(Name.Loc, Name.Text, Ty, Init);
  Var->Mutable = Mut;
  return Ctx.make<LetStmt>(Loc, Var);
}

Stmt *Parser::parseIf(unsigned Chain) {
  SourceLoc Loc = consume().Loc; // if
  Expr *Cond = parseCond();
  BlockStmt *Then = parseBlock();
  Stmt *Else = nullptr;
  if (tryConsume(TK::KwElse)) {
    // An `else if` chain is a nest for the phases that follow.
    if (at(TK::KwIf) && !tooDeep(Chain > MaxChain))
      Else = parseIf(Chain + 1);
    else
      Else = parseBlock();
  }
  return Ctx.make<IfStmt>(Loc, Cond, Then, Else);
}

/// match_stmt = "match" cond "{" { pattern "=>" block } "}" ;
/// pattern    = "_" | literal | IDENT "::" IDENT [ "(" binding { "," binding }
/// ")" ] ;
Stmt *Parser::parseMatch() {
  SourceLoc Loc = consume().Loc; // match
  auto *M = Ctx.make<MatchStmt>(Loc, parseCond());
  if (!expect(TK::LBrace, "to open the arms of the match")) {
    skipToStmtEnd();
    return Ctx.keepsHalfWritten() ? M : nullptr;
  }
  while (!at(TK::RBrace) && !at(TK::Eof)) {
    MatchStmt::Arm A;
    A.Loc = tok().Loc;
    bool Ok = true;
    if (at(TK::Identifier) && tok().Text == "_") {
      consume();
    } else if (at(TK::IntLiteral) || at(TK::Minus) || at(TK::KwTrue) ||
               at(TK::KwFalse)) {
      A.K = MatchStmt::Arm::Literal;
      bool Neg = tryConsume(TK::Minus);
      Token T = tok();
      if (at(TK::IntLiteral)) {
        consume();
        A.Lit = parseIntLiteral(T);
        if (Neg)
          A.Lit = Ctx.make<UnaryExpr>(A.Loc, UnaryOp::Neg, A.Lit);
      } else if (!Neg && (at(TK::KwTrue) || at(TK::KwFalse))) {
        consume();
        A.Lit = Ctx.make<BoolLitExpr>(T.Loc, T.is(TK::KwTrue));
      } else {
        Diags.error(T.Loc, "expected an integer after '-' in a pattern");
        Ok = false;
      }
    } else if (at(TK::Identifier) && peek().is(TK::ColonColon) &&
               peek(2).is(TK::Identifier)) {
      A.K = MatchStmt::Arm::Variant;
      A.Qualifier = consume().Text;
      consume();
      A.NameLoc = tok().Loc;
      A.Name = consume().Text;
      if (tryConsume(TK::LParen)) {
        A.HasParens = true;
        while (!at(TK::RParen) && !at(TK::Eof)) {
          Token Name = tok();
          if (!expect(TK::Identifier, "as the name of a value of the variant, "
                                      "or '_'")) {
            Ok = false;
            break;
          }
          A.Bindings.push_back({Name.Loc, Name.Text});
          if (!tryConsume(TK::Comma))
            break;
        }
        if (Ok && !expect(TK::RParen, "to close the pattern"))
          Ok = false;
      }
    } else {
      Diags.error(A.Loc,
                  at(TK::Identifier)
                      ? "a pattern names the enum of its variant: "
                        "'Shape::Circle(r)'"
                      : "expected a pattern: a variant, a literal or '_'");
      Ok = false;
    }
    if (Ok && !expect(TK::FatArrow, "after the pattern"))
      Ok = false;
    if (Ok && !at(TK::LBrace)) {
      Diags.error(tok().Loc, "the arm of a match is a block: '=> { ... }'");
      Ok = false;
    }
    if (!Ok && (Ctx.isCompletion(A.Name) || Ctx.isCompletion(A.Qualifier) ||
                Ctx.isCompletion(tok().Text))) {
      // The pattern being written: the type of the subject says the rest.
      A.K = MatchStmt::Arm::Variant;
      if (A.Name.empty())
        A.Qualifier = Ctx.CompletionName;
      A.Body = Ctx.make<BlockStmt>(A.Loc, std::vector<Stmt *>());
      M->Arms.push_back(std::move(A));
      skipToStmtEnd();
      return M;
    }
    if (!Ok) {
      // Leave the match: what follows cannot be told from its arms.
      unsigned Depth = 1;
      while (!at(TK::Eof) && Depth != 0) {
        if (at(TK::LBrace))
          ++Depth;
        else if (at(TK::RBrace))
          --Depth;
        consume();
      }
      return Ctx.keepsHalfWritten() ? M : nullptr;
    }
    A.Body = parseBlock();
    tryConsume(TK::Comma);
    M->Arms.push_back(std::move(A));
    // The arms become a chain of `if`, a nest for the phases that follow.
    if (tooDeep(M->Arms.size() > MaxChain))
      break;
  }
  expect(TK::RBrace, "to close the match");
  return M;
}

/// `reduce(+: s, t) reduce(min: lo) for ...` (plan §3.13).
Stmt *Parser::parseReduce() {
  auto Fail = [&]() -> Stmt * {
    skipToStmtEnd();
    return nullptr;
  };
  std::vector<ForStmt::Reduction> Reds;
  while (tryConsume(TK::KwReduce)) {
    if (!parseReduceClause(Reds))
      return Fail();
  }
  if (!at(TK::KwFor)) {
    Diags.error(tok().Loc, "expected 'for' after 'reduce(...)'");
    return Fail();
  }
  Stmt *S = parseFor();
  if (auto *F = llvm::dyn_cast_or_null<ForStmt>(S)) {
    F->HasReduce = true;
    F->Reductions = std::move(Reds);
  }
  return S;
}

/// `(op: v1, v2)`, after `reduce`.
bool Parser::parseReduceClause(std::vector<ForStmt::Reduction> &Reds) {
  auto Fail = [] { return false; };
  if (!expect(TK::LParen, "after 'reduce'"))
    return Fail();
  ReduceOp Op;
  llvm::StringRef Word = at(TK::Identifier) ? tok().Text : llvm::StringRef();
  switch (tok().Kind) {
  case TK::Plus:
    Op = ReduceOp::Add;
    break;
  case TK::Star:
    Op = ReduceOp::Mul;
    break;
  case TK::Amp:
    Op = ReduceOp::And;
    break;
  case TK::Pipe:
    Op = ReduceOp::Or;
    break;
  case TK::Caret:
    Op = ReduceOp::Xor;
    break;
  case TK::AmpAmp:
    Op = ReduceOp::LogAnd;
    break;
  case TK::PipePipe:
    Op = ReduceOp::LogOr;
    break;
  default:
    if (Word == "min") {
      Op = ReduceOp::Min;
      break;
    }
    if (Word == "max") {
      Op = ReduceOp::Max;
      break;
    }
    Diags.error(tok().Loc,
                "expected the operation of the reduction: '+', '*', 'min', "
                "'max', '&', '|', '^', '&&' or '||'");
    return Fail();
  }
  consume();
  if (!expect(TK::Colon, "after the operation of the reduction"))
    return Fail();
  do {
    Token Name = tok();
    if (!expect(TK::Identifier, "as reduction variable"))
      return Fail();
    Reds.push_back({Name.Loc, Name.Text, nullptr, Op, nullptr, nullptr, {}});
  } while (tryConsume(TK::Comma));
  return expect(TK::RParen, "after the reduction variables");
}

Stmt *Parser::parseFor() {
  SourceLoc Loc = consume().Loc; // for
  std::vector<ForStmt::Iter> Iters;
  do {
    Token Name = tok();
    if (!expect(TK::Identifier, "as loop variable") ||
        !expect(TK::KwIn, "after loop variable")) {
      skipToStmtEnd();
      return nullptr;
    }
    ForStmt::Iter It;
    It.Var = Ctx.make<VarDecl>(Name.Loc, Name.Text, nullptr, nullptr);
    It.Lo = parseCond();
    It.Inclusive = at(TK::DotDotEq);
    // `for x in v { ... }`: the elements of an array or a view.
    if (at(TK::LBrace) && Iters.empty()) {
      It.Hi = It.Step = nullptr;
      It.Elements = true;
      Iters.push_back(It);
      break;
    }
    if (!tryConsume(TK::DotDot) && !tryConsume(TK::DotDotEq)) {
      Diags.error(tok().Loc, "expected '..' or '..=' in loop range");
      skipToStmtEnd();
      // Half written, for the completion: what it has is checked.
      return Ctx.keepsHalfWritten() ? Ctx.make<ExprStmt>(Loc, It.Lo) : nullptr;
    }
    It.Hi = parseCond();
    It.Step = tryConsume(TK::KwStep) ? parseCond() : nullptr;
    Iters.push_back(It);
  } while (tryConsume(TK::Comma));
  BlockStmt *Body = parseBlock();
  auto *F = Ctx.make<ForStmt>(Loc, std::move(Iters), Body);
  if (F->Iters.size() == 1 && F->Iters[0].Elements && Body) {
    // What the loop is over an iterator (D84); Sema chooses.
    const ForStmt::Iter &It = F->Iters[0];
    SourceLoc At = It.Lo ? It.Lo->Loc : Loc;
    llvm::StringRef Hidden = "<iter>";
    auto *Var = Ctx.make<VarDecl>(At, Hidden, nullptr, It.Lo);
    Var->Mutable = true;
    F->IterNext = Ctx.make<CallExpr>(
        At, Ctx.make<NameExpr>(At, "next"),
        std::vector<Expr *>{Ctx.make<AddrOfExpr>(
            At, /*Mut=*/true, Ctx.make<NameExpr>(At, Hidden))});
    auto *Match = Ctx.make<MatchStmt>(Loc, F->IterNext);
    MatchStmt::Arm Some, None;
    Some.K = None.K = MatchStmt::Arm::Variant;
    Some.Loc = Some.NameLoc = None.Loc = None.NameLoc = It.Var->Loc;
    Some.Qualifier = None.Qualifier = "Option";
    Some.Name = "Some";
    Some.HasParens = true;
    Some.Bindings.push_back({It.Var->Loc, It.Var->Name});
    Some.Body = Body;
    None.Name = "None";
    None.Body =
        Ctx.make<BlockStmt>(Loc, std::vector<Stmt *>{Ctx.make<BreakStmt>(Loc)});
    Match->Arms = {Some, None};
    auto *While = Ctx.make<WhileStmt>(
        Loc, Ctx.make<BoolLitExpr>(Loc, true),
        Ctx.make<BlockStmt>(Loc, std::vector<Stmt *>{Match}));
    F->AsIterator = Ctx.make<BlockStmt>(
        Loc, std::vector<Stmt *>{Ctx.make<LetStmt>(At, Var), While});
  }
  return F;
}

//===----------------------------------------------------------------------===//
// Expressions
//===----------------------------------------------------------------------===//

static bool getAssignOp(TK K, bool &HasOp, BinaryOp &Op) {
  HasOp = true;
  switch (K) {
  case TK::Eq:
    HasOp = false;
    return true;
  case TK::PlusEq:
    Op = BinaryOp::Add;
    return true;
  case TK::MinusEq:
    Op = BinaryOp::Sub;
    return true;
  case TK::StarEq:
    Op = BinaryOp::Mul;
    return true;
  case TK::SlashEq:
    Op = BinaryOp::Div;
    return true;
  case TK::PercentEq:
    Op = BinaryOp::Rem;
    return true;
  case TK::AmpEq:
    Op = BinaryOp::BitAnd;
    return true;
  case TK::PipeEq:
    Op = BinaryOp::BitOr;
    return true;
  case TK::CaretEq:
    Op = BinaryOp::BitXor;
    return true;
  case TK::ShlEq:
    Op = BinaryOp::Shl;
    return true;
  case TK::ShrEq:
    Op = BinaryOp::Shr;
    return true;
  default:
    return false;
  }
}

Expr *Parser::parseExpr() {
  Expr *LHS = parseTernary();
  bool HasOp;
  BinaryOp Op = BinaryOp::Add;
  // `v => w`: a view takes another target (plan §3.6).
  if (at(TK::FatArrow)) {
    SourceLoc Loc = consume().Loc;
    auto *A = Ctx.make<AssignExpr>(Loc, LHS, parseExpr());
    A->Rebind = true;
    return A;
  }
  if (!getAssignOp(tok().Kind, HasOp, Op))
    return LHS;
  SourceLoc Loc = consume().Loc;
  // `a = b = c` nests to the right.
  Nesting N(*this);
  if (tooDeep(Depth > MaxDepth))
    return LHS;
  Expr *RHS = parseExpr();
  if (HasOp)
    return Ctx.make<AssignExpr>(Loc, Op, LHS, RHS);
  return Ctx.make<AssignExpr>(Loc, LHS, RHS);
}

Expr *Parser::parseCond() {
  bool Saved = NoStructLit;
  NoStructLit = true;
  Expr *E = parseTernary();
  NoStructLit = Saved;
  return E;
}

Expr *Parser::parseTernary() {
  SourceLoc Begin = tok().Loc;
  Expr *Cond = parseBinary(1);
  if (!at(TK::Question))
    return Cond;
  SourceLoc Loc = consume().Loc;
  Expr *Then = parseExpr();
  expect(TK::Colon, "in conditional expression");
  Expr *Else = parseTernary();
  return spanned(Begin, Ctx.make<TernaryExpr>(Loc, Cond, Then, Else));
}

/// Precedence of plan §4: unlike C, bitwise operators bind tighter than
/// comparisons.
static unsigned getBinaryOp(TK K, BinaryOp &Op) {
  switch (K) {
  case TK::PipePipe:
    Op = BinaryOp::LogOr;
    return 1;
  case TK::AmpAmp:
    Op = BinaryOp::LogAnd;
    return 2;
  case TK::EqEq:
    Op = BinaryOp::Eq;
    return 3;
  case TK::NotEq:
    Op = BinaryOp::Ne;
    return 3;
  case TK::Less:
    Op = BinaryOp::Lt;
    return 4;
  case TK::LessEq:
    Op = BinaryOp::Le;
    return 4;
  case TK::Greater:
    Op = BinaryOp::Gt;
    return 4;
  case TK::GreaterEq:
    Op = BinaryOp::Ge;
    return 4;
  case TK::Pipe:
    Op = BinaryOp::BitOr;
    return 5;
  case TK::Caret:
    Op = BinaryOp::BitXor;
    return 6;
  case TK::Amp:
    Op = BinaryOp::BitAnd;
    return 7;
  case TK::Shl:
    Op = BinaryOp::Shl;
    return 8;
  case TK::Shr:
    Op = BinaryOp::Shr;
    return 8;
  case TK::Plus:
    Op = BinaryOp::Add;
    return 9;
  case TK::Minus:
    Op = BinaryOp::Sub;
    return 9;
  case TK::Star:
    Op = BinaryOp::Mul;
    return 10;
  case TK::Slash:
    Op = BinaryOp::Div;
    return 10;
  case TK::Percent:
    Op = BinaryOp::Rem;
    return 10;
  default:
    return 0;
  }
}

Expr *Parser::parseBinary(unsigned MinPrec) {
  SourceLoc Begin = tok().Loc;
  Expr *LHS = parseCast();
  for (unsigned Chain = 0;; ++Chain) {
    BinaryOp Op;
    unsigned Prec = getBinaryOp(tok().Kind, Op);
    if (Prec == 0 || Prec < MinPrec || tooDeep(Chain > MaxChain))
      return LHS;
    SourceLoc Loc = consume().Loc;
    Expr *RHS = parseBinary(Prec + 1);
    LHS = spanned(Begin, Ctx.make<BinaryExpr>(Loc, Op, LHS, RHS));
  }
}

Expr *Parser::parseCast() {
  SourceLoc Begin = tok().Loc;
  Expr *E = spanned(Begin, parseUnary());
  for (unsigned Chain = 0; at(TK::KwAs); ++Chain) {
    if (tooDeep(Chain > MaxChain))
      break;
    SourceLoc Loc = consume().Loc;
    E = Ctx.make<CastExpr>(Loc, E, parseType());
    spanned(Begin, E);
  }
  return E;
}

Expr *Parser::parseUnary() {
  SourceLoc Loc = tok().Loc;
  Nesting N(*this);
  if (tooDeep(Depth > MaxDepth))
    return Ctx.make<IntLitExpr>(Loc, 0, "");
  auto operand = [&] {
    SourceLoc Begin = tok().Loc;
    return spanned(Begin, parseUnary());
  };
  switch (tok().Kind) {
  case TK::Minus:
    consume();
    return Ctx.make<UnaryExpr>(Loc, UnaryOp::Neg, operand());
  case TK::Bang:
    consume();
    return Ctx.make<UnaryExpr>(Loc, UnaryOp::Not, operand());
  case TK::Tilde:
    consume();
    return Ctx.make<UnaryExpr>(Loc, UnaryOp::BitNot, operand());
  case TK::Star:
    consume();
    return Ctx.make<DerefExpr>(Loc, operand());
  case TK::Amp: {
    consume();
    bool Mut = tryConsume(TK::KwMut);
    return Ctx.make<AddrOfExpr>(Loc, Mut, operand());
  }
  case TK::AmpAmp: {
    consume();
    bool Mut = tryConsume(TK::KwMut);
    Expr *Inner = Ctx.make<AddrOfExpr>(Loc, Mut, parseUnary());
    return Ctx.make<AddrOfExpr>(Loc, false, Inner);
  }
  case TK::KwTry:
    consume();
    return Ctx.make<TryExpr>(Loc, operand());
  default:
    return parsePostfix();
  }
}

std::vector<Expr *> Parser::parseExprList(TK Close) {
  std::vector<Expr *> List;
  bool Saved = NoStructLit;
  NoStructLit = false;
  while (!at(Close) && !at(TK::Eof)) {
    List.push_back(parseExpr());
    if (!tryConsume(TK::Comma))
      break;
  }
  NoStructLit = Saved;
  return List;
}

/// index { "," index }, where an index is an expression or a range with
/// optional bounds: `i`, `a..b`, `a..`, `..b`, `..`.
std::vector<Expr *> Parser::parseIndexList() {
  std::vector<Expr *> List;
  bool Saved = NoStructLit;
  NoStructLit = false;
  while (!at(TK::RBracket) && !at(TK::Eof)) {
    SourceLoc Loc = tok().Loc;
    Expr *Lo = at(TK::DotDot) ? nullptr : parseExpr();
    if (at(TK::DotDot)) {
      SourceLoc RangeLoc = Lo ? Lo->Loc : Loc;
      consume();
      Expr *Hi = at(TK::Comma) || at(TK::RBracket) ? nullptr : parseExpr();
      List.push_back(Ctx.make<RangeExpr>(RangeLoc, Lo, Hi));
    } else {
      List.push_back(Lo);
    }
    if (!tryConsume(TK::Comma))
      break;
  }
  NoStructLit = Saved;
  return List;
}

Expr *Parser::parsePostfix() {
  SourceLoc Begin = tok().Loc;
  Expr *E = parsePrimary();
  for (unsigned Chain = 0;; ++Chain) {
    SourceLoc Loc = tok().Loc;
    spanned(Begin, E);
    if (tooDeep(Chain > MaxChain))
      return E;
    if (tryConsume(TK::LParen)) {
      std::vector<Expr *> Args = parseExprList(TK::RParen);
      expect(TK::RParen, "after arguments");
      E = Ctx.make<CallExpr>(Loc, E, std::move(Args));
    } else if (!atLostItem() && tryConsume(TK::LBracket)) {
      std::vector<Expr *> Indices = parseIndexList();
      expect(TK::RBracket, "after index");
      E = Ctx.make<IndexExpr>(Loc, E, std::move(Indices));
    } else if (tryConsume(TK::Dot)) {
      Token Name = tok();
      if (!expect(TK::Identifier, "after '.'"))
        return E;
      auto *F = Ctx.make<FieldExpr>(Loc, E, Name.Text);
      F->NameLoc = Name.Loc;
      E = F;
    } else {
      return E;
    }
  }
}

Expr *Parser::parsePrimary() {
  Token T = tok();
  switch (T.Kind) {
  case TK::IntLiteral:
    consume();
    return parseIntLiteral(T);
  case TK::FloatLiteral:
    consume();
    return parseFloatLiteral(T);
  case TK::StringLiteral:
    consume();
    return parseStringLiteral(T);
  case TK::InterpString:
    consume();
    return parseInterpString(T);
  case TK::KwTrue:
  case TK::KwFalse:
    consume();
    return Ctx.make<BoolLitExpr>(T.Loc, T.is(TK::KwTrue));
  case TK::Identifier: {
    consume();
    // `sizeof(T)` and `is_copy<T>` take a type (plan §3.9).
    if (T.Text == "sizeof" && at(TK::LParen)) {
      consume();
      TypeRepr *Of = parseType();
      expect(TK::RParen, "after the type of 'sizeof'");
      return Ctx.make<TypeQueryExpr>(T.Loc, TypeQueryExpr::SizeOf, Of);
    }
    if (T.Text == "is_copy" && at(TK::Less)) {
      consume();
      TypeRepr *Of = parseType();
      closeAngle("after the type of 'is_copy'");
      return Ctx.make<TypeQueryExpr>(T.Loc, TypeQueryExpr::IsCopy, Of);
    }
    if (at(TK::ColonColon)) {
      consume();
      Token Member = tok();
      if (at(TK::Less) && (T.Text == "Array" || T.Text == "View")) {
        TypeRepr *Repr = parseGenericArgs(T.Text, T.Loc);
        expect(TK::ColonColon, "after type arguments");
        Token Fn = tok();
        if (!expect(TK::Identifier, "after '::'"))
          return Ctx.make<NameExpr>(T.Loc, T.Text);
        auto *P = Ctx.make<PathExpr>(T.Loc, T.Text, Fn.Text, Fn.Loc);
        P->QualRepr = Repr;
        return P;
      }
      // `f::<i32>`, `Pair::<i32, f64> { ... }` or `Pair::<i32, f64>::new`
      // (the turbofish, plan §4).
      TypeRepr *Qual = nullptr;
      if (at(TK::Less)) {
        std::vector<TypeRepr *> Args = parseTypeArgs();
        if (at(TK::LBrace) && !NoStructLit)
          return parseStructLit(T, std::move(Args));
        if (!at(TK::ColonColon)) {
          auto *N = Ctx.make<NameExpr>(T.Loc, T.Text);
          N->TypeArgs = std::move(Args);
          if (N->TypeArgs.empty())
            Diags.error(T.Loc, "expected a type argument");
          return N;
        }
        consume();
        Qual = Ctx.make<TypeRepr>(TypeRepr::Instance, T.Loc);
        Qual->Name = T.Text;
        Qual->Args = std::move(Args);
        Member = tok();
      }
      if (!expect(TK::Identifier, "after '::'"))
        return Ctx.make<NameExpr>(T.Loc, T.Text);
      // `geom::Point { x: 1.0 }`, a struct of another module.
      if (!Qual && at(TK::LBrace) && !NoStructLit &&
          (peek().is(TK::RBrace) || Ctx.isCompletion(peek().Text) ||
           (peek().is(TK::Identifier) && peek(2).is(TK::Colon)))) {
        Expr *Lit = parseStructLit(Member, {});
        llvm::cast<StructLitExpr>(Lit)->Qualifier = T.Text;
        return Lit;
      }
      auto *P = Ctx.make<PathExpr>(T.Loc, T.Text, Member.Text, Member.Loc);
      P->QualRepr = Qual;
      if (at(TK::ColonColon) && peek().is(TK::Less)) {
        consume();
        P->TypeArgs = parseTypeArgs();
        if (P->TypeArgs.empty())
          Diags.error(Member.Loc, "expected a type argument");
        // `geom::Pair::<i32>::new`: the arguments are those of a generic type
        // of a module (plan §3.14).
        else if (!Qual && at(TK::ColonColon) && peek().is(TK::Identifier)) {
          consume();
          Qual = Ctx.make<TypeRepr>(TypeRepr::Assoc, T.Loc);
          Qual->Name = T.Text;
          Qual->Member = Member.Text;
          Qual->MemberLoc = Member.Loc;
          Qual->Args = std::move(P->TypeArgs);
          Token Fn = consume();
          P = Ctx.make<PathExpr>(T.Loc, T.Text, Fn.Text, Fn.Loc);
          P->QualRepr = Qual;
          if (at(TK::ColonColon) && peek().is(TK::Less)) {
            consume();
            P->TypeArgs = parseTypeArgs();
            if (P->TypeArgs.empty())
              Diags.error(Fn.Loc, "expected a type argument");
          }
        }
      }
      // `T::Real::zero()`: a function of an associated type (plan §3.9).
      if (!Qual && P->TypeArgs.empty() && at(TK::ColonColon) &&
          peek().is(TK::Identifier)) {
        consume();
        Qual = Ctx.make<TypeRepr>(TypeRepr::Assoc, T.Loc);
        Qual->Name = T.Text;
        Qual->Member = Member.Text;
        Qual->MemberLoc = Member.Loc;
        Token Fn = consume();
        // `T::Real::Real::zero()`: every name but the last is the type.
        while (at(TK::ColonColon) && peek().is(TK::Identifier)) {
          consume();
          auto *Outer = Ctx.make<TypeRepr>(TypeRepr::Assoc, T.Loc);
          Outer->Name = T.Text;
          Outer->Inner = Qual;
          Outer->Member = Fn.Text;
          Outer->MemberLoc = Fn.Loc;
          Qual = Outer;
          Fn = consume();
        }
        P = Ctx.make<PathExpr>(T.Loc, T.Text, Fn.Text, Fn.Loc);
        P->QualRepr = Qual;
        if (at(TK::ColonColon) && peek().is(TK::Less)) {
          consume();
          P->TypeArgs = parseTypeArgs();
          if (P->TypeArgs.empty())
            Diags.error(Fn.Loc, "expected a type argument");
        }
      }
      if (at(TK::ColonColon)) {
        unsupported("a nested path");
        while (tryConsume(TK::ColonColon))
          tryConsume(TK::Identifier);
      }
      return P;
    }
    if (at(TK::LBrace) && !NoStructLit)
      return parseStructLit(T, {});
    return Ctx.make<NameExpr>(T.Loc, T.Text);
  }
  case TK::LParen: {
    consume();
    bool Saved = NoStructLit;
    NoStructLit = false;
    Expr *Sub = parseExpr();
    NoStructLit = Saved;
    expect(TK::RParen, "to close the parenthesis");
    return Ctx.make<ParenExpr>(T.Loc, Sub);
  }
  case TK::LBracket: {
    if (atLambda())
      return parseLambda();
    consume();
    bool Saved = NoStructLit;
    NoStructLit = false;
    std::vector<Expr *> Elements;
    Expr *Result = nullptr;
    if (!at(TK::RBracket)) {
      Expr *First = parseExpr();
      if (tryConsume(TK::Semi)) {
        Result = Ctx.make<ArrayRepeatExpr>(T.Loc, First, parseExpr());
      } else {
        Elements.push_back(First);
        while (tryConsume(TK::Comma) && !at(TK::RBracket))
          Elements.push_back(parseExpr());
      }
    }
    NoStructLit = Saved;
    expect(TK::RBracket, "to close the array literal");
    return Result ? Result : Ctx.make<ArrayLitExpr>(T.Loc, std::move(Elements));
  }
  default:
    Diags.error(T.Loc, llvm::Twine("expected an expression, found '") +
                           (T.is(TK::Eof) ? "end of file" : T.Text) + "'");
    return Ctx.make<IntLitExpr>(T.Loc, 0, "");
  }
}

/// The fields of a struct literal, from its `{`.
Expr *Parser::parseStructLit(const Token &Name,
                             std::vector<TypeRepr *> TypeArgs) {
  consume(); // {
  std::vector<StructLitExpr::FieldInit> Fields;
  while (!at(TK::RBrace) && !at(TK::Eof)) {
    Token FName = tok();
    if (Ctx.isCompletion(FName.Text) && !peek().is(TK::Colon)) {
      consume();
      Fields.push_back(
          {FName.Loc, FName.Text, Ctx.make<IntLitExpr>(FName.Loc, 0, "")});
      if (tryConsume(TK::Comma))
        continue;
      break;
    }
    if (!expect(TK::Identifier, "as field name") ||
        !expect(TK::Colon, "after field name")) {
      skipToStmtEnd();
      break;
    }
    Fields.push_back({FName.Loc, FName.Text, parseExpr()});
    if (!tryConsume(TK::Comma))
      break;
  }
  expect(TK::RBrace, "to close the struct literal");
  auto *L = Ctx.make<StructLitExpr>(Name.Loc, Name.Text, std::move(Fields));
  L->TypeArgs = std::move(TypeArgs);
  return L;
}

Expr *Parser::parseIntLiteral(const Token &T) {
  llvm::StringRef Text = T.Text;
  unsigned Radix = 10;
  if (Text.starts_with_insensitive("0x")) {
    Radix = 16;
    Text = Text.drop_front(2);
  } else if (Text.starts_with_insensitive("0b")) {
    Radix = 2;
    Text = Text.drop_front(2);
  }
  uint64_t Value = 0;
  bool Overflow = false, AnyDigit = false;
  size_t I = 0;
  for (; I != Text.size(); ++I) {
    char C = Text[I];
    if (C == '_')
      continue;
    unsigned Digit = llvm::hexDigitValue(C);
    if (Digit >= Radix)
      break;
    AnyDigit = true;
    Overflow |= __builtin_mul_overflow(Value, uint64_t(Radix), &Value);
    Overflow |= __builtin_add_overflow(Value, uint64_t(Digit), &Value);
  }
  if (Overflow)
    Diags.error(T.Loc, "integer literal is too large");
  if (!AnyDigit)
    Diags.error(T.Loc, "expected digits after '" + T.Text.substr(0, 2) + "'");
  return Ctx.make<IntLitExpr>(T.Loc, Value, Text.substr(I));
}

Expr *Parser::parseFloatLiteral(const Token &T) {
  std::string Digits;
  size_t I = 0;
  for (; I != T.Text.size(); ++I) {
    char C = T.Text[I];
    if (C == '_')
      continue;
    bool IsExp = (C == 'e' || C == 'E') && I + 1 < T.Text.size() &&
                 (llvm::isDigit(T.Text[I + 1]) || T.Text[I + 1] == '+' ||
                  T.Text[I + 1] == '-');
    if (IsExp) {
      Digits += C;
      Digits += T.Text[++I];
      continue;
    }
    if (!llvm::isDigit(C) && C != '.')
      break;
    Digits += C;
  }
  double Value = std::strtod(Digits.c_str(), nullptr);
  if (std::isinf(Value))
    Diags.error(T.Loc, "float literal is too large");
  auto *F = Ctx.make<FloatLitExpr>(T.Loc, Value, T.Text.substr(I));
  F->Digits = Ctx.intern(Digits);
  return F;
}

/// The bytes that \p Body writes, which is at \p Offset in the source.
std::string Parser::decodeString(llvm::StringRef Body, uint32_t Offset) {
  std::string Value;
  for (size_t I = 0; I < Body.size(); ++I) {
    char C = Body[I];
    if (C != '\\' || I + 1 == Body.size()) {
      Value += C;
      continue;
    }
    char E = Body[++I];
    switch (E) {
    case 'n':
      Value += '\n';
      break;
    case 't':
      Value += '\t';
      break;
    case 'r':
      Value += '\r';
      break;
    case '0':
      Value += '\0';
      break;
    case '\\':
    case '"':
    case '\'':
      Value += E;
      break;
    case 'x':
      if (I + 2 < Body.size() && llvm::isHexDigit(Body[I + 1]) &&
          llvm::isHexDigit(Body[I + 2])) {
        Value += static_cast<char>(llvm::hexDigitValue(Body[I + 1]) * 16 +
                                   llvm::hexDigitValue(Body[I + 2]));
        I += 2;
        break;
      }
      [[fallthrough]];
    default:
      Diags.error(SourceLoc(Offset + I - 1),
                  "unknown escape sequence in string literal");
      break;
    }
  }
  return Value;
}

Expr *Parser::parseStringLiteral(const Token &T) {
  llvm::StringRef Body = T.Text.drop_front(1);
  if (Body.ends_with("\""))
    Body = Body.drop_back(1);
  std::string Value = decodeString(Body, T.Loc.Offset + 1);
  return Ctx.make<StringLitExpr>(T.Loc, Ctx.intern(Value));
}

/// `$"x = {x,8:F3}"` (plan §3.3, D83): a `String`, written piece by piece.
/// The value is a chain of calls of the prelude, each taking the string
/// made so far and returning it: `__fmt_lit(acc, "x = ")` for the
/// characters, `__fmt_arg(acc, x, 8, "F3")` for a hole.
Expr *Parser::parseInterpString(const Token &T) {
  auto Call = [&](SourceLoc Loc, llvm::StringRef Fn, std::vector<Expr *> Args) {
    return Ctx.make<CallExpr>(Loc, Ctx.make<NameExpr>(Loc, Fn),
                              std::move(Args));
  };
  Expr *Acc = Call(T.Loc, "__fmt_new", {});
  auto At = [&](size_t Offset) { return SourceLoc(T.Loc.Offset + Offset); };
  auto Piece = [&](size_t Offset, llvm::StringRef Text) {
    // `{{` and `}}` are one brace each.
    std::string Raw;
    for (size_t I = 0; I != Text.size(); ++I) {
      Raw += Text[I];
      if (Text[I] == '\\' && I + 1 != Text.size())
        Raw += Text[++I];
      else if ((Text[I] == '{' || Text[I] == '}') && I + 1 != Text.size() &&
               Text[I + 1] == Text[I])
        ++I;
    }
    std::string Value = decodeString(Raw, T.Loc.Offset + Offset);
    Acc = Call(At(Offset), "__fmt_lit",
               {Acc, Ctx.make<StringLitExpr>(At(Offset), Ctx.intern(Value))});
  };
  auto Hole = [&](size_t Offset, llvm::StringRef Text) {
    // The tokens of the hole: the expression, then `,width` and `:format`
    // from the first comma or colon outside brackets.
    Lexer Lex(Diags, Text, T.Loc.Offset + Offset);
    std::vector<Token> Inner;
    size_t FormatAt = Text.size();
    // The `:` of a `?:` is not that of a format.
    unsigned Choices = 0;
    for (unsigned Depth = 0;;) {
      Token Tok = Lex.next();
      if (Depth == 0 && Tok.is(TK::Question))
        ++Choices;
      if (Depth == 0 && Tok.is(TK::Colon) && Choices) {
        --Choices;
        Inner.push_back(Tok);
        continue;
      }
      if (Tok.is(TK::Eof)) {
        Inner.push_back(Tok);
        break;
      }
      if (Tok.is(TK::LParen) || Tok.is(TK::LBracket) || Tok.is(TK::LBrace))
        ++Depth;
      else if (Tok.is(TK::RParen) || Tok.is(TK::RBracket) || Tok.is(TK::RBrace))
        Depth -= Depth != 0;
      else if (Depth == 0 && (Tok.is(TK::Comma) || Tok.is(TK::Colon))) {
        FormatAt = Tok.Loc.Offset - (T.Loc.Offset + Offset);
        Tok.Kind = TK::Eof;
        Inner.push_back(Tok);
        break;
      }
      Inner.push_back(Tok);
    }
    if (Inner.size() == 1) {
      Diags.error(At(Offset), "a hole of an interpolated string needs an "
                              "expression; write '{{' for a brace");
      return;
    }
    std::swap(Tokens, Inner);
    size_t Saved = Pos;
    Pos = 0;
    Expr *Value = parseExpr();
    if (!at(TK::Eof) && !TooDeep)
      Diags.error(tok().Loc, "unexpected token in a hole of an interpolated "
                             "string; an expression with ',' outside "
                             "brackets goes in parentheses");
    std::swap(Tokens, Inner);
    Pos = Saved;
    // `,-8` then `:F3`, either or none.
    llvm::StringRef Format = Text.substr(FormatAt);
    int64_t Width = 0;
    if (Format.consume_front(",")) {
      size_t Colon = Format.find(':');
      llvm::StringRef Digits = Format.substr(0, Colon).trim();
      if (Digits.getAsInteger(10, Width) || Width > 4096 || Width < -4096) {
        Diags.error(At(Offset + FormatAt + 1),
                    "the width of a hole is an integer, as in '{x,8}'");
        Width = 0;
      }
      Format = Colon == llvm::StringRef::npos ? "" : Format.substr(Colon);
    }
    Format.consume_front(":");
    SourceLoc Loc = Value ? Value->Loc : At(Offset);
    Expr *W = Ctx.make<IntLitExpr>(
        Loc, static_cast<uint64_t>(Width < 0 ? -Width : Width), "i32");
    if (Width < 0)
      W = Ctx.make<UnaryExpr>(Loc, UnaryOp::Neg, W);
    auto *C =
        Call(Loc, "__fmt_arg",
             {Acc, Value, W, Ctx.make<StringLitExpr>(Loc, Ctx.intern(Format))});
    C->FmtHole = true;
    Acc = C;
  };
  bool Stray = false;
  size_t End = Lexer::scanInterp(T.Text, Piece, Hole, &Stray);
  if (Stray)
    Diags.error(T.Loc, "a '}' alone in an interpolated string: write '}}'");
  else if (End < T.Text.size() && T.Text[End] != '"')
    Diags.error(At(End), "a hole of an interpolated string is not closed");
  return Acc;
}
