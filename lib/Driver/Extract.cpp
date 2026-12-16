//===- Extract.cpp - A function made of a part of another -----------------===//
//
// What the part uses of its function becomes parameters, what it gives to
// the rest is returned. There are several ways to pass a variable: they are
// tried, from the plainest one, and the first that gives a program without
// errors is kept. The moves are checked with the rest, so that a part that
// cannot be taken out is refused with what prevents it.
//
//===----------------------------------------------------------------------===//
#include "Analysis.h"
#include "sverd/AST/AST.h"
#include "sverd/Lex/Lexer.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/StringExtras.h"
#include <set>

using namespace sverd;
using llvm::cast;
using llvm::dyn_cast;
using llvm::isa;
using llvm::StringRef;
using TK = TokenKind;

namespace {

/// How a variable of the function is given to what is taken out of it.
enum class Pass {
  Value,
  Own,     ///< by value, and changed: what cannot be copied
  InOut,   ///< by value, and returned: `s = extracted(s)`
  Ref,     ///< `&T`
  MutRef,  ///< `&mut T`
  View,    ///< of an array: `View<T, R>`
  MutView, ///< `View<mut T, R>`
};

struct Param {
  std::string Name, Type;
  /// Of an array: that of its view, `f64, 2>`.
  std::string Elements;
  std::vector<size_t> Uses; ///< in the part
  std::vector<Pass> Ways;
  size_t Way = 0;        ///< the one tried
  bool Replaced = false; ///< `[[replaces]]`
  bool MayAlias = false; ///< `[[may_alias]]`
};

/// What is known of the part, in words: the analysis it comes from is over.
struct Plan {
  size_t Begin = 0, End = 0; ///< of the part
  bool IsExpr = false;
  std::string Type; ///< of the expression; empty for `void`
  std::vector<Param> Params;
  /// The variable declared in the part that the rest uses: `let mut x`.
  std::string Declared, DeclaredName, DeclaredType;
  /// The part ends the function, with a value.
  bool Returns = false;
  std::string ResultType; ///< of the function the part is in
  /// `try` in the part: `Option` or `Result`, and the type of the error.
  std::string Try, ErrorType;
  bool InUnsafe = false, Pure = false, Const = false;
  std::string Generics, Where; ///< `<T, N: isize>`, `where T: Copy`
  std::vector<std::string> TypeParams;
  size_t After = 0; ///< the end of the declaration the function is in
  std::string Name;
};

bool isWord(StringRef Text, size_t At, StringRef Word) {
  return Text.substr(At).starts_with(Word) &&
         (At == 0 || !isNameChar(Text[At - 1])) &&
         (At + Word.size() >= Text.size() ||
          !isNameChar(Text[At + Word.size()]));
}
bool mentions(StringRef Text, StringRef Word) {
  for (size_t At = 0; (At = Text.find(Word, At)) != StringRef::npos; ++At)
    if (isWord(Text, At, Word))
      return true;
  return false;
}

/// \p T as the module \p Here writes it; empty when it has no name there.
std::string spelled(const Type *T, const ModuleInfo *Here) {
  std::string Text = T->str();
  bool Named = true;
  std::set<const Type *> Seen;
  std::map<std::string, std::string> Modules;
  auto Visit = [&](auto &&Self, const Type *T) -> void {
    if (!T || !Seen.insert(T).second)
      return;
    if (T->isError())
      Named = false;
    if (const auto *P = dyn_cast<PointerType>(T))
      return Self(Self, P->getPointee());
    if (const auto *R = dyn_cast<ReferenceType>(T))
      return Self(Self, R->getPointee());
    if (const auto *A = dyn_cast<ArrayType>(T))
      return Self(Self, A->getElement());
    if (const auto *D = dyn_cast<DescriptorType>(T))
      return Self(Self, D->getElement());
    if (const auto *F = dyn_cast<FunctionType>(T)) {
      for (const Type *P : F->getParams())
        Self(Self, P);
      return Self(Self, F->getResult());
    }
    const TypeDecl *D = nullptr;
    const std::vector<Type *> *Args = nullptr;
    if (const auto *S = dyn_cast<StructType>(T)) {
      Named &= !S->getDecl()->ClosureOf;
      D = S->getDecl();
    } else if (const auto *E = dyn_cast<EnumType>(T)) {
      D = E->getDecl();
    }
    if (!D)
      return;
    if (D->Module && D->Module != Here) {
      StringRef Name = D->Name.take_while(isNameChar);
      Modules[Name.str()] = D->Module->Name.str();
    }
    if (ASTContext::instanceOf(T, Args) && Args)
      for (const Type *A : *Args)
        Self(Self, A);
  };
  Visit(Visit, T);
  if (!Named)
    return "";
  for (const auto &[Name, Module] : Modules)
    for (size_t At = 0; (At = Text.find(Name, At)) != std::string::npos;
         At += Name.size())
      if (isWord(Text, At, Name) && Module != "c") {
        Text.insert(At, Module + "::");
        At += Module.size() + 2;
      }
  return Text;
}

std::vector<Token> tokensOf(StringRef Text) {
  SourceManager SM("", Text.str());
  DiagnosticEngine Quiet(SM, llvm::nulls());
  Quiet.setQuiet(true);
  Lexer Lex(Quiet, Text, 0);
  std::vector<Token> Tokens;
  for (Token T = Lex.next(); T.isNot(TK::Eof); T = Lex.next())
    Tokens.push_back(T);
  return Tokens;
}

/// Fills \p P; what prevents it otherwise.
std::string plan(StringRef Text, Sema &S, ASTContext &Ctx,
                 const SourceManager &SM, Plan &P) {
  const std::vector<Token> Tokens = tokensOf(Text);
  // Whole tokens, the spaces around aside.
  size_t Begin = Text.size(), End = 0;
  for (const Token &T : Tokens) {
    size_t B = T.Loc.Offset, E = B + T.Text.size();
    if (E <= P.Begin || B >= P.End)
      continue;
    // A part of a string that has holes may be one of their expressions.
    bool Within = T.is(TK::InterpString) && B < P.Begin && P.End < E;
    Begin = std::min(Begin, Within ? P.Begin : B);
    End = std::max(End, Within ? P.End : E);
  }
  if (Begin >= End)
    return "nothing is selected";
  Begin += Text.slice(Begin, End).take_while(llvm::isSpace).size();
  End = Begin + Text.slice(Begin, End).rtrim().size();

  const FunctionDecl *F = nullptr;
  for (const FunctionDecl *D : S.getUnit().Functions)
    if (D->Body && SM.isInMainFile(D->Loc) && D->BodyBegin.Offset < Begin &&
        End < D->End.Offset)
      F = D;
  if (!F)
    return "the selection is not in the body of a function";
  for (const Diagnostic &D : S.getDiags().getDiagnostics())
    if (D.Level == DiagLevel::Error && D.Loc.Offset >= F->Begin.Offset &&
        D.Loc.Offset < F->End.Offset)
      return "the function has errors: " + D.Message;

  auto Holds = [&](const ASTContext::Span &Sp) {
    return Sp.Begin.Offset <= Begin && End <= Sp.End.Offset;
  };
  auto Inside = [&](size_t At) { return At >= Begin && At < End; };
  // A statement without its `;` is one all the same.
  auto IsSpan = [&](const ASTContext::Span &Sp, size_t E) {
    return Sp.Begin.Offset == Begin && Sp.End.Offset == E;
  };
  const Expr *Value = nullptr;
  for (const ASTContext::Span &Sp : Ctx.Spans)
    if (Sp.E && IsSpan(Sp, End))
      Value = Sp.E; // of two, the outer one: `(a)` is after `a`
  if (Value && (!Value->Ty || Value->Ty->isVoid()))
    Value = nullptr;
  const BlockStmt *Block = nullptr;
  bool Last = false;
  if (!Value) {
    StringRef Rest = Text.substr(End);
    if (Rest.ltrim().starts_with(";"))
      End += Rest.size() - Rest.ltrim().size() + 1;
    // The statements of one block, from one to another.
    std::map<const Stmt *, std::pair<size_t, size_t>> Places;
    std::vector<const BlockStmt *> Blocks = {F->Body};
    for (const ASTContext::Span &Sp : Ctx.Spans)
      if (Sp.S)
        Places[Sp.S] = {Sp.Begin.Offset, Sp.End.Offset};
    for (const auto &[At, _] : Places) {
      if (const auto *B = dyn_cast<BlockStmt>(At))
        Blocks.push_back(B);
      else if (const auto *I = dyn_cast<IfStmt>(At)) {
        Blocks.push_back(I->Then);
        if (const auto *E = llvm::dyn_cast_or_null<BlockStmt>(I->Else))
          Blocks.push_back(E);
      } else if (const auto *W = dyn_cast<WhileStmt>(At))
        Blocks.push_back(W->Body);
      else if (const auto *L = dyn_cast<ForStmt>(At))
        Blocks.push_back(L->Body);
      else if (const auto *M = dyn_cast<MatchStmt>(At))
        for (const MatchStmt::Arm &A : M->Arms)
          Blocks.push_back(A.Body);
    }
    for (const ASTContext::Span &Sp : Ctx.Spans)
      if (const auto *L = llvm::dyn_cast_or_null<LambdaExpr>(Sp.E))
        if (L->Fn && L->Fn->Body)
          Blocks.push_back(L->Fn->Body);
    for (const BlockStmt *B : Blocks) {
      if (!B)
        continue;
      bool Starts = false, Stops = false;
      for (const Stmt *X : B->Stmts) {
        auto It = Places.find(X);
        if (It == Places.end())
          continue;
        Starts |= It->second.first == Begin;
        if (It->second.second == End && Starts) {
          Stops = true;
          Last = X == B->Stmts.back();
        }
      }
      if (Starts && Stops)
        Block = B;
    }
    if (!Block)
      return "the selection is neither an expression nor whole statements";
  }
  P.Begin = Begin;
  P.End = End;
  P.IsExpr = Value != nullptr;
  // What the part declares lives to the end of the block.
  std::set<const Type *> Seen;
  auto Destroys = [&](auto &&Self, const Type *T) -> bool {
    if (!T || !Seen.insert(T).second)
      return false;
    if (isa<TypeParamType>(T) || isa<AssocType>(T))
      return T->isMoveOnly();
    if (const auto *A = dyn_cast<ArrayType>(T))
      return Self(Self, A->getElement());
    if (const auto *A = dyn_cast<HeapArrayType>(T))
      return Self(Self, A->getElement());
    const std::vector<Type *> *Args = nullptr;
    if (ASTContext::instanceOf(T, Args) && Args &&
        llvm::any_of(*Args, [&](const Type *A) { return Self(Self, A); }))
      return true;
    if (const auto *S = dyn_cast<StructType>(T)) {
      const FunctionDecl *Drop = S->getDecl()->origin()->Drop;
      if (Drop && !Drop->Loc.isPrelude())
        return true;
      return llvm::any_of(S->getDecl()->Fields, [&](const FieldDecl *F) {
        return Self(Self, F->Ty);
      });
    }
    if (const auto *E = dyn_cast<EnumType>(T))
      for (const EnumDecl::Variant &V : E->getDecl()->Variants)
        for (const Type *X : V.Payload)
          if (Self(Self, X))
            return true;
    return false;
  };
  if (Block && !Last)
    for (const Stmt *X : Block->Stmts) {
      const auto *L = dyn_cast<LetStmt>(X);
      if (!L || L->Loc.Offset < Begin || L->Loc.Offset >= End)
        continue;
      Seen.clear();
      if (Destroys(Destroys, L->Var->Ty) &&
          llvm::none_of(S.Uses, [&](const Sema::NameUse &U) {
            return U.Decl.Offset == L->Var->Loc.Offset && U.At.Offset >= End;
          }))
        return ("'" + L->Var->Name +
                "' is destroyed at the end of its block: it would be as soon "
                "as the function returns")
            .str();
    }

  // `a = b` copies the elements of an array, `a = f()` takes the array.
  if (Value && isa<HeapArrayType>(Value->Ty))
    for (const ASTContext::Span &Sp : Ctx.Spans)
      if (const auto *X = llvm::dyn_cast_or_null<ExprStmt>(Sp.S))
        if (const auto *A = dyn_cast<AssignExpr>(X->E);
            A && Holds(Sp) &&
            llvm::isa_and_nonnull<HeapArrayType>(A->LHS->Ty) &&
            Text.substr(End).ltrim().starts_with(";"))
          return "the assignment copies the elements of the array, and would "
                 "take the one that a function gives";

  // What leaves the part.
  bool Returns = false, Tries = false;
  std::vector<const ASTContext::Span *> Lambdas;
  for (const ASTContext::Span &Sp : Ctx.Spans)
    if (Sp.E && isa<LambdaExpr>(Sp.E))
      Lambdas.push_back(&Sp);
  auto InLambda = [&](size_t At) {
    return llvm::any_of(Lambdas, [&](const ASTContext::Span *L) {
      return Inside(L->Begin.Offset) && L->Begin.Offset < At &&
             At < L->End.Offset;
    });
  };
  for (const ASTContext::Span &Sp : Ctx.Spans) {
    size_t At = Sp.Begin.Offset;
    if (!Inside(At) || Sp.End.Offset > End || InLambda(At))
      continue;
    if (Sp.S && isa<ReturnStmt>(Sp.S))
      Returns = true;
    if (Sp.E && isa<TryExpr>(Sp.E))
      Tries = true;
    if (Sp.S && (isa<BreakStmt>(Sp.S) || isa<ContinueStmt>(Sp.S)) &&
        llvm::none_of(Ctx.Spans, [&](const ASTContext::Span &L) {
          return L.S && (isa<ForStmt>(L.S) || isa<WhileStmt>(L.S)) &&
                 Inside(L.Begin.Offset) && L.Begin.Offset < At &&
                 At < L.End.Offset;
        }))
      return "a 'break' or a 'continue' of the selection is of a loop that is "
             "not in it";
  }
  // Its result is that of the lambda around it, when there is one.
  Type *Result = F->Ty->getResult();
  const ASTContext::Span *Around = nullptr;
  for (const ASTContext::Span *L : Lambdas)
    if (Holds(*L) && (L->Begin.Offset != Begin || L->End.Offset != End) &&
        (!Around || L->Begin.Offset > Around->Begin.Offset))
      Around = L;
  if (Around)
    Result = cast<LambdaExpr>(Around->E)->Fn->Ty->getResult();
  const ModuleInfo *Here = F->Module;
  auto Unnamed = [](StringRef What) {
    return ("the type of " + What + " has no name: it is that of a lambda")
        .str();
  };
  if (Returns) {
    P.Returns = true;
    if (Result->isVoid()) {
      // The caller goes on after the call: only where there is nothing.
      if (!Last || Block != F->Body)
        return "a 'return' of the selection leaves the function before its end";
    } else if (P.ResultType = spelled(Result, Here); P.ResultType.empty()) {
      return Unnamed("the result");
    }
  } else if (Tries) {
    const auto *E = dyn_cast<EnumType>(Result);
    const std::vector<Type *> *Args = nullptr;
    if (!E || !ASTContext::instanceOf(E, Args) || !Args)
      return "what 'try' returns from the function is not known";
    P.Try = E->getDecl()->origin()->Name.str();
    if (Args->size() > 1)
      P.ErrorType = spelled((*Args)[1], Here);
    if (Args->size() > 1 && P.ErrorType.empty())
      return Unnamed("the error");
  }
  if (Value) {
    P.Type = spelled(Value->Ty, Here);
    if (P.Type.empty())
      return Unnamed("the expression");
  }
  for (const ASTContext::Span &Sp : Ctx.Spans)
    if (const auto *B = llvm::dyn_cast_or_null<BlockStmt>(Sp.S);
        B && B->IsUnsafe && Holds(Sp) && B != Block)
      P.InUnsafe = true;
    else if (B && B->IsUnsafe && B == Block)
      P.InUnsafe = true;
  P.Pure = F->IsPure || F->IsElemental;
  P.Const = F->IsConst;

  // The variables, in the order they are met.
  std::map<uint32_t, size_t> Known; // by declaration
  std::set<uint32_t> Changed;
  bool Generic = false;
  std::set<std::pair<uint32_t, uint32_t>> Met;
  std::vector<Sema::NameUse> Uses = S.Uses;
  llvm::stable_sort(Uses, [](const auto &A, const auto &B) {
    return A.At.Offset < B.At.Offset;
  });
  auto Depends = [&](const Type *T) { Generic |= T->isDependent(); };
  if (Value)
    Depends(Value->Ty);
  if (P.Returns || Tries)
    Depends(Result);
  for (const Sema::NameUse &U : Uses) {
    if (!SM.isInMainFile(U.At) ||
        !Met.insert({U.At.Offset, U.Decl.Offset}).second)
      continue;
    if (U.K == Completion::TypeParameter && Inside(U.At.Offset))
      Generic = true;
    if (U.K != Completion::Variable || !U.Var || !U.Var->Ty)
      continue;
    bool DeclaredIn = Inside(U.Decl.Offset);
    if (DeclaredIn && U.At.Offset >= End) {
      // Given to the rest.
      std::string Name = U.Name.str();
      if (P.IsExpr)
        continue;
      if (!P.DeclaredName.empty() && P.DeclaredName != Name)
        return "'" + P.DeclaredName + "' and '" + Name +
               "' are declared in the selection and used after it: a function "
               "gives one value";
      P.DeclaredName = Name;
      P.Declared = (U.Var->Mutable ? "let mut " : "let ") + Name;
      P.DeclaredType = spelled(U.Var->Ty, Here);
      Depends(U.Var->Ty);
      if (P.DeclaredType.empty())
        return Unnamed("'" + Name + "'");
    }
    if (DeclaredIn || !Inside(U.At.Offset))
      continue;
    auto [It, New] = Known.try_emplace(U.Decl.Offset, P.Params.size());
    if (New) {
      Param Q;
      Q.Name = U.Name.str();
      Q.Type = spelled(U.Var->Ty, Here);
      Depends(U.Var->Ty);
      if (Q.Type.empty())
        return Unnamed("'" + Q.Name + "'");
      P.Params.push_back(std::move(Q));
    }
    Param &Q = P.Params[It->second];
    Q.Uses.push_back(U.At.Offset);
    if (S.Changes.count(U.At.Offset))
      Changed.insert(U.Decl.Offset);
  }
  if (P.Returns && !P.DeclaredName.empty())
    return "a 'return' of the selection leaves the function, and '" +
           P.DeclaredName + "', declared in it, is used after it";
  size_t NumChanged = Changed.size();
  for (const auto &[Decl, I] : Known) {
    Param &Q = P.Params[I];
    const Type *T = nullptr;
    for (const Sema::NameUse &U : Uses)
      if (U.Decl.Offset == Decl && U.Var && U.Var->Ty)
        T = U.Var->Ty;
    bool Copied = !T->isMoveOnly();
    bool Small = T->isReference() || isa<ViewType>(T) || isa<FunctionType>(T) ||
                 isa<TypeParamType>(T) || isa<AssocType>(T) ||
                 (!T->isDependent() && ASTContext::layoutOf(T).Size <= 16);
    bool Array = isa<HeapArrayType>(T);
    // A reference to it may be in another parameter, and what changes one
    // is seen through the other: a copy would not be.
    bool Shared = false, Holder = false;
    for (const Sema::NameUse &U : Uses) {
      if (U.K != Completion::Variable || !U.Var || !U.Var->Ty)
        continue;
      if (U.Decl.Offset == Decl) {
        StringRef Before = Text.take_front(U.At.Offset).rtrim();
        StringRef After = Text.substr(U.At.Offset + Q.Name.size()).ltrim();
        bool Mut = Before.consume_back("mut");
        Before = Before.rtrim();
        Shared |= !Inside(U.At.Offset) &&
                  ((Before.ends_with("&") && !Before.ends_with("&&") &&
                    (Mut || Changed.count(Decl))) ||
                   (isa<ArrayType>(T) &&
                    (After.starts_with("[") || After.starts_with("."))));
      } else if (Known.count(U.Decl.Offset)) {
        Holder |= !U.Var->Ty->isNumeric() && !U.Var->Ty->isBool();
      }
    }
    Shared &= Holder;
    if (Array)
      Q.Elements = StringRef(Q.Type).drop_front(strlen("Array<")).str();
    if (Changed.count(Decl)) {
      if (Array)
        Q.Ways = {Pass::MutView};
      else if (Copied && Small && !Shared && P.Returns && !Result->isVoid())
        Q.Ways = {Pass::Own}; // nothing uses it after
      else if (NumChanged == 1 && Copied && Small && !Shared &&
               P.DeclaredName.empty() && !P.IsExpr && !P.Returns)
        Q.Ways = {Pass::InOut};
    } else if (Array) {
      Q.Ways = {Pass::View, Pass::MutView, Pass::Ref, Pass::Value};
    } else if (Shared && Copied) {
      Q.Ways = {Pass::Ref};
    } else if (Small && (Copied || isa<ViewType>(T) || T->isReference())) {
      Q.Ways = {Pass::Value, Pass::Ref};
    } else {
      Q.Ways = {Pass::Ref, Pass::Value};
    }
    // Two names of the function may be of the same elements: here too.
    Q.MayAlias =
        (T->isReference() || isa<ViewType>(T)) &&
        llvm::any_of(F->Params, [](const VarDecl *V) { return V->MayAlias; });
    bool Mutable = false;
    for (const Sema::NameUse &U : Uses)
      Mutable |= U.Decl.Offset == Decl && U.Var && U.Var->Mutable;
    if (Mutable)
      Q.Ways.push_back(Pass::MutRef);
    // Given away, it is destroyed in the function at the latest: the same
    // only if the part surely gives it away.
    Seen.clear();
    if (!Copied && Destroys(Destroys, T) &&
        llvm::any_of(Ctx.Spans, [&](const ASTContext::Span &Sp) {
          size_t At = Sp.Begin.Offset;
          const auto *B = llvm::dyn_cast_or_null<BinaryExpr>(Sp.E);
          return Inside(At) && Sp.End.Offset <= End && At <= Q.Uses.back() &&
                 Q.Uses.back() < Sp.End.Offset &&
                 (Sp.S ? isa<IfStmt>(Sp.S) || isa<WhileStmt>(Sp.S) ||
                             isa<ForStmt>(Sp.S) || isa<MatchStmt>(Sp.S)
                       : isa<TernaryExpr>(Sp.E) ||
                             (B && (B->Op == BinaryOp::LogAnd ||
                                    B->Op == BinaryOp::LogOr)));
        })) {
      llvm::erase(Q.Ways, Pass::Value);
      continue;
    }
    if (Changed.count(Decl) && !Copied)
      Q.Ways.push_back(Pass::Own);
    else
      llvm::erase(Q.Ways, Pass::MutView);
  }

  // The declaration the function is in, an `impl` perhaps, and what is
  // written of its parameters.
  size_t Depth = 0;
  std::vector<std::string> Wheres;
  for (size_t I = 0; I != Tokens.size(); ++I) {
    const Token &T = Tokens[I];
    size_t At = T.Loc.Offset;
    // Of the `impl`, then of the function.
    bool Own = At >= F->Begin.Offset && At < F->BodyBegin.Offset;
    if (T.is(TK::KwWhere) && (Own || (Depth == 0 && At < F->Begin.Offset))) {
      size_t E = I;
      while (E != Tokens.size() && Tokens[E].isNot(TK::LBrace) &&
             Tokens[E].isNot(TK::Semi))
        ++E;
      if (!Own)
        Wheres.clear();
      size_t From = At + strlen("where");
      Wheres.push_back(
          Text.slice(From, Tokens[E == Tokens.size() ? I : E].Loc.Offset)
              .trim()
              .str());
    }
    if (T.is(TK::LBrace))
      ++Depth;
    else if (T.is(TK::RBrace) && Depth && --Depth == 0) {
      if (At >= End) {
        P.After = At + 1;
        break;
      }
      Wheres.clear();
    }
  }
  if (P.After == 0)
    return "the end of the function is not known";
  if (Generic) {
    for (const GenericParam &G : F->Generics) {
      P.Generics += (P.Generics.empty() ? "<" : ", ") + G.Name.str();
      if (G.ValueTy)
        P.Generics += ": " + G.ValueTy->Name.str();
      P.TypeParams.push_back(G.Name.str());
    }
    P.Generics += ">";
    for (const std::string &W : Wheres)
      P.Where += (P.Where.empty() ? "where " : ", ") + W;
  }
  P.Name = "extracted";
  for (unsigned N = 2; mentions(Text, P.Name); ++N)
    P.Name = "extracted" + std::to_string(N);
  return "";
}

/// The changes that \p P comes to, its variables passed as \p Ways says.
Extraction write(StringRef Text, const Plan &P, const std::vector<Pass> &Ways,
                 bool Unsafe) {
  std::string Signature, Args, Tail, Assigned;
  std::vector<std::string> Heads;
  std::string Out = P.IsExpr ? P.Type : P.DeclaredType;
  std::string Given = P.DeclaredName;
  std::set<size_t> Stars; // the uses of what is behind a reference
  std::set<size_t> Changeable;
  if (!P.Declared.empty())
    Assigned = P.Declared + " = ";
  for (size_t I = 0; I != P.Params.size(); ++I) {
    const Param &Q = P.Params[I];
    std::string Type = Q.Type, Arg = Q.Name;
    switch (Ways[I]) {
    case Pass::Value:
      break;
    case Pass::Own:
      Heads.push_back("let mut " + Q.Name + " = " + Q.Name + ";");
      break;
    case Pass::InOut:
      Heads.push_back("let mut " + Q.Name + " = " + Q.Name + ";");
      // A view is set to another one, not its elements.
      Assigned =
          Q.Name + (StringRef(Q.Type).starts_with("View<") ? " => " : " = ");
      Out = Q.Type;
      Given = Q.Name;
      break;
    case Pass::Ref:
      Type = "&" + Type;
      Arg = "&" + Arg;
      break;
    case Pass::MutRef:
      Type = "&mut " + Type;
      Arg = "&mut " + Arg;
      break;
    case Pass::View:
      Type = "View<" + Q.Elements;
      Arg += ".view()";
      break;
    case Pass::MutView:
      Type = "View<mut " + Q.Elements;
      Arg += ".view_mut()";
      break;
    }
    if (Ways[I] == Pass::Ref || Ways[I] == Pass::MutRef)
      Stars.insert(Q.Uses.begin(), Q.Uses.end());
    if (Ways[I] == Pass::MutRef)
      Changeable.insert(Q.Uses.begin(), Q.Uses.end());
    Signature += (I ? ", " : "");
    if (Q.Replaced && Ways[I] == Pass::MutRef)
      Signature += "[[replaces]] ";
    if (Q.MayAlias && (Ways[I] == Pass::Value || Ways[I] == Pass::InOut))
      Signature += "[[may_alias]] ";
    Signature += Q.Name + ": " + Type;
    Args += (I ? ", " : "") + Arg;
  }
  // The part itself, its lines moved to the margin of a body.
  std::string Body;
  size_t Done = P.Begin;
  for (size_t At : Stars) {
    Body += Text.slice(Done, At);
    Done = At;
    size_t End = At;
    while (End < Text.size() && isNameChar(Text[End]))
      ++End;
    StringRef Next = Text.substr(End).ltrim();
    if (Next.starts_with("(")) {
      Body += ("(*" + Text.slice(At, End) + ")").str();
      Done = End;
    } else if (!Next.starts_with("[") &&
               (!Next.starts_with(".") || Next.starts_with(".."))) {
      // `&v` is what `v` is now.
      if (!Changeable.count(At) && StringRef(Body).ends_with("&") &&
          !StringRef(Body).ends_with("&&"))
        Body.pop_back();
      else
        Body += "*";
    }
  }
  Body += Text.slice(Done, P.End);
  size_t Line = Text.rfind('\n', P.Begin);
  Line = Line == StringRef::npos || P.Begin == 0 ? 0 : Line + 1;
  StringRef Margin = Text.substr(Line).take_while(
      [](char C) { return C == ' ' || C == '\t'; });
  // That of the body of a function in this file.
  std::string Step = "    ";
  if (StringRef Rest = Text.substr(Line); !Rest.empty()) {
    size_t Brace = Text.take_front(P.Begin).rfind("{\n");
    for (size_t B = Text.find("{\n"); B != StringRef::npos && B <= Brace;
         B = Text.find("{\n", B + 1)) {
      size_t L = Text.take_front(B).rfind('\n');
      L = L == StringRef::npos ? 0 : L + 1;
      StringRef Spaces = Text.substr(B + 2).take_while(
          [](char C) { return C == ' ' || C == '\t'; });
      if (Text[L] != ' ' && Text[L] != '\t' && !Spaces.empty()) {
        Step = Spaces.str();
        break;
      }
    }
  }
  if (P.IsExpr) {
    if (P.Try.empty())
      Body = "return " + Body + ";";
    else
      Tail = Body, Body.clear();
  } else if (!Given.empty()) {
    Tail = Given;
  }
  std::string Type = P.Returns ? P.ResultType : Out;
  if (!P.Try.empty()) {
    Type = P.Try + "<" + (Type.empty() ? "Unit" : Type) +
           (P.ErrorType.empty() ? "" : ", " + P.ErrorType) + ">";
    Tail = P.Try + "::" + (P.Try == "Option" ? "Some" : "Ok") + "(" +
           (Tail.empty() ? "Unit {}" : Tail) + ")";
  }
  if (!Tail.empty() && !P.Returns)
    Body += (Body.empty() ? "return " : "\n" + Margin.str() + "return ") +
            Tail + ";";
  // Each line after the first has the margin of the part.
  std::string Lines;
  std::string Inner = Unsafe ? Step + Step : Step;
  for (const std::string &Own : Heads)
    Lines += Inner + Own + "\n";
  llvm::SmallVector<StringRef> Parts;
  StringRef(Body).split(Parts, '\n');
  for (size_t I = 0; I != Parts.size(); ++I) {
    StringRef L = Parts[I];
    if (I)
      L.consume_front(Margin);
    Lines += (L.trim().empty() ? "" : Inner + L.str()) + "\n";
  }
  if (Unsafe)
    Lines = Step + "unsafe {\n" + Lines + Step + "}\n";

  // `extracted::<T>()` when its arguments do not say what `T` is.
  std::string Explicit;
  if (llvm::any_of(P.TypeParams, [&](const std::string &T) {
        return !mentions(Signature, T);
      }))
    Explicit = "::<" + llvm::join(P.TypeParams, ", ") + ">";
  std::string Call = P.Name + Explicit + "(" + Args + ")", Before;
  if (!P.Try.empty())
    Before = "try ";
  if (!P.IsExpr) {
    Before =
        (P.Returns && !P.ResultType.empty() ? "return " : Assigned) + Before;
    Call += ";";
  } else if (!P.Try.empty()) {
    StringRef Next = Text.substr(P.End).ltrim();
    if (Next.starts_with(".") || Next.starts_with("[") ||
        Next.starts_with("(")) {
      Before = "(" + Before;
      Call += ")";
    }
  }
  std::string Function = "\n\n";
  if (P.Pure)
    Function += "[[pure]] ";
  Function += (P.Const ? "const fn " : "fn ") + P.Name + P.Generics + "(" +
              Signature + ")" + (Type.empty() ? "" : " -> " + Type) +
              (P.Where.empty() ? "" : " " + P.Where) + " {\n" + Lines + "}";
  Extraction X;
  X.Changes.push_back({{"", P.Begin}, P.End - P.Begin, Before + Call});
  X.Changes.push_back({{"", P.After}, 0, Function});
  X.Name = P.Begin + Before.size();
  return X;
}

struct Fault {
  std::string Message;
  size_t At; ///< in the file; its end when it is in another one
};
/// The errors of a program, moves included.
bool errorsOf(const CheckRequest &R, const char *Argv0, std::string &Error,
              std::vector<Fault> &Faults) {
  return checkFile(
      R, Argv0, Error,
      [&](const DiagnosticEngine &Diags, const std::vector<CheckedImport> &) {
        const SourceManager &SM = Diags.getSourceManager();
        for (const Diagnostic &D : Diags.getDiagnostics())
          if (D.Level == DiagLevel::Error)
            Faults.push_back({D.Message, SM.isInMainFile(D.Loc)
                                             ? size_t(D.Loc.Offset)
                                             : SM.getBuffer().size()});
      });
}

/// The variable that an error at the byte \p At is about: named there, or
/// the nearest on the line.
Param *blamed(StringRef Text, size_t At, Plan &P) {
  Param *Nearest = nullptr;
  size_t Distance = ~size_t(0);
  size_t Line = Text.take_front(At).rfind('\n');
  Line = Line == StringRef::npos ? 0 : Line + 1;
  StringRef L = Text.substr(Line).take_until([](char C) { return C == '\n'; });
  for (Param &Q : P.Params)
    for (size_t I = 0; (I = L.find(Q.Name, I)) != StringRef::npos; ++I) {
      if (!isWord(L, I, Q.Name) || Q.Way + 1 >= Q.Ways.size())
        continue;
      size_t Here = Line + I;
      size_t D = Here > At ? Here - At : At - Here;
      if (D < Distance) {
        Distance = D;
        Nearest = &Q;
      }
    }
  return Nearest;
}

/// The parameter that has to be `[[replaces]]`, when the error names it.
Param *replaced(StringRef Says, Plan &P) {
  for (Param &Q : P.Params)
    if (!Q.Replaced && Q.Ways[Q.Way] == Pass::MutRef &&
        Says.contains("'" + Q.Name + "'"))
      return &Q;
  return nullptr;
}

} // namespace

bool sverd::extractFunction(const CheckRequest &R, size_t Begin, size_t End,
                            const char *Argv0, std::string &Error,
                            Extraction &Out) {
  Options O;
  std::optional<std::string> Source = readFor(R, Argv0, O, Error);
  if (!Source)
    return false;
  const std::string Text = *Source;
  Plan P;
  P.Begin = std::min(Begin, Text.size());
  P.End = std::min(End, Text.size());
  analyse(
      O, Text, SourceLoc(0),
      [](ASTContext &Ctx) { Ctx.Querying = Ctx.Indexing = true; },
      [&](SourceManager &SM, Sema &S, ASTContext &Ctx, ModuleInfo *) {
        S.findDeclared();
        Out.Refused = plan(Text, S, Ctx, SM, P);
      });
  if (!Out.Refused.empty())
    return true;
  std::vector<Fault> Was;
  if (!errorsOf(R, Argv0, Error, Was))
    return false;

  // Each variable goes from the plainest way to the next one when an error
  // is about it.
  const std::string Path = realPath(R.Path);
  bool Unsafe = false;
  for (;;) {
    std::vector<Pass> Ways;
    for (const Param &Q : P.Params)
      Ways.push_back(Q.Ways[Q.Way]);
    Extraction X = write(Text, P, Ways, Unsafe);
    CheckRequest After = R;
    std::string New = Text;
    for (const TextChange &C : llvm::reverse(X.Changes))
      New.replace(C.At.Offset, C.Length, C.Text);
    After.Open[Path] = New;
    std::vector<Fault> Is;
    if (!errorsOf(After, Argv0, Error, Is))
      return false;
    if (Is.size() <= Was.size()) {
      for (TextChange &C : X.Changes)
        C.At.Path = Path;
      Out = std::move(X);
      return true;
    }
    Fault First = Is[0];
    for (const Fault &F : llvm::reverse(Is))
      if (llvm::none_of(Was,
                        [&](const Fault &W) { return W.Message == F.Message; }))
        First = F;
    StringRef Says = First.Message;
    // The last one is what no way of passing a variable removes.
    Out.Refused = "taken out, it would have an error: " + First.Message;
    if (P.Returns && Says.contains("on all paths")) {
      Out.Refused = "a 'return' of the selection leaves the function, which "
                    "goes on after the selection otherwise";
      return true;
    }
    // What the function has around the part, when the part needs it.
    if (P.InUnsafe && !Unsafe && Says.contains("unsafe")) {
      Unsafe = true;
    } else if (Param *Q = Says.contains("[[replaces]]") ? replaced(Says, P)
                                                        : nullptr) {
      Q->Replaced = true;
    } else if (Param *Q = blamed(New, First.At, P)) {
      ++Q->Way;
    } else {
      return true;
    }
  }
}
