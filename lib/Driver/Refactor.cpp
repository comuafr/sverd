//===- Refactor.cpp - The uses of a name, and its renaming ----------------===//
//
// Every name of the program is asked what it is (ASTContext::Indexing), in
// each file that can see the declaration. What is changed is analysed again,
// and compared with what it was: a name that would now be that of something
// else is said, and nothing is changed.
//
//===----------------------------------------------------------------------===//
#include "Analysis.h"
#include "sverd/Lex/Lexer.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/StringExtras.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/Path.h"
#include <set>

using namespace sverd;
using llvm::StringRef;

namespace {

/// What each name of a file, and of those it imports, is.
struct Index {
  struct Name {
    std::string Text;
    /// Its declarations: several for an associated type that two concepts
    /// have, none for what is of the language or is a module.
    std::set<PlaceInFile> Decls;
    Completion::Kind K;
    bool Fixed = false;
  };
  std::map<PlaceInFile, Name> Names;
  std::vector<std::pair<PlaceInFile, PlaceInFile>> Same;
  /// `file:line:column: message`, without the place in Messages.
  std::vector<std::string> Errors, Messages;
};

const char PreludePath[] = "<prelude>";

std::string shownPlace(const SourceManager &SM, SourceLoc Loc) {
  LineCol LC = SM.getLineCol(Loc);
  return (llvm::sys::path::filename(SM.getFilename(Loc)) + ":" +
          llvm::Twine(LC.Line) + ":" + llvm::Twine(LC.Col))
      .str();
}

bool indexFile(const CheckRequest &R, const char *Argv0, std::string &Error,
               Index &Out) {
  Options O;
  std::optional<std::string> Text = readFor(R, Argv0, O, Error);
  if (!Text)
    return false;
  analyse(
      O, std::move(*Text), SourceLoc(0),
      [](ASTContext &Ctx) { Ctx.Querying = Ctx.Indexing = true; },
      [&](SourceManager &SM, Sema &S, ASTContext &, ModuleInfo *) {
        S.findDeclared();
        std::map<std::string, std::string> Paths; // by name of file
        auto PlaceOf = [&](SourceLoc Loc) {
          if (Loc.isPrelude())
            return PlaceInFile{PreludePath, SM.getOffset(Loc)};
          std::string File = SM.getFilename(Loc).str();
          auto [It, New] = Paths.try_emplace(File);
          if (New)
            It->second = realPath(File);
          return PlaceInFile{It->second, SM.getOffset(Loc)};
        };
        for (const Sema::NameUse &U : S.Uses) {
          Index::Name &N = Out.Names[PlaceOf(U.At)];
          N.Text = U.Name.str();
          N.K = U.K;
          N.Fixed |= U.Fixed;
          if (U.Decl.isValid())
            N.Decls.insert(PlaceOf(U.Decl));
        }
        for (const auto &[A, B] : S.SameName)
          if (A.isValid() && B.isValid())
            Out.Same.push_back({PlaceOf(A), PlaceOf(B)});
        for (const Diagnostic &D : S.getDiags().getDiagnostics())
          if (D.Level == DiagLevel::Error) {
            Out.Errors.push_back(shownPlace(SM, D.Loc) + ": " + D.Message);
            Out.Messages.push_back(D.Message);
          }
      });
  return true;
}

/// What a file imports, and whether it has a word.
struct Glance {
  std::set<std::string> Imports;
  bool HasWord = false;
};

Glance glance(StringRef Text, StringRef Word) {
  Glance G;
  llvm::SmallVector<StringRef> Lines;
  Text.split(Lines, '\n');
  for (StringRef L : Lines) {
    L = L.ltrim();
    if (!L.consume_front("import ") || L.ltrim().starts_with("c \""))
      continue;
    StringRef Path = L.take_until([](char C) { return C == ';'; }).trim();
    size_t At = Path.rfind("::");
    G.Imports.insert(
        (At == StringRef::npos ? Path : Path.drop_front(At + 2)).str());
  }
  for (size_t At = 0;
       !G.HasWord && (At = Text.find(Word, At)) != StringRef::npos;
       At += Word.size())
    G.HasWord = (At == 0 || !isNameChar(Text[At - 1])) &&
                (At + Word.size() == Text.size() ||
                 !isNameChar(Text[At + Word.size()]));
  return G;
}

/// The uses of a name, as far as they have been looked for.
class Finder {
  const CheckRequest &R;
  const char *Argv0;
  std::string StdDir;

  /// The files of the language under \p Dir; those of the compiler are not
  /// of the program.
  void listFiles(StringRef Dir, bool Deep, std::set<std::string> &Files) {
    // A directory that holds much else, such as that of the user, is left
    // after some time.
    unsigned Left = 20000;
    std::vector<std::string> Todo = {Dir.str()};
    while (!Todo.empty()) {
      std::string At = std::move(Todo.back());
      Todo.pop_back();
      std::error_code EC;
      for (llvm::sys::fs::directory_iterator It(At, EC, /*follow=*/false), End;
           !EC && It != End && Left; It.increment(EC), --Left) {
        StringRef Name = llvm::sys::path::filename(It->path());
        if (It->type() == llvm::sys::fs::file_type::directory_file) {
          if (Deep && !Name.starts_with(".") && Name != "node_modules" &&
              realPath(It->path()) != StdDir)
            Todo.push_back(It->path());
        } else if (Name.ends_with(".sverd")) {
          Files.insert(realPath(It->path()));
        }
      }
    }
  }

public:
  std::map<std::string, Index> Files; // by path of the file analysed
  std::set<PlaceInFile> Decls;        // of the name, in all the files
  std::string Name;
  std::string Failure;

  Finder(const CheckRequest &R, const char *Argv0) : R(R), Argv0(Argv0) {
    Options O;
    std::string Ignored;
    readFor(R, Argv0, O, Ignored);
    StdDir = O.StdDir.empty() ? "" : realPath(O.StdDir);
  }

  bool inLibrary(StringRef Path) const {
    return Path == PreludePath ||
           (!StdDir.empty() && Path.starts_with(StdDir) &&
            Path.drop_front(StdDir.size()).starts_with("/"));
  }

  bool add(const std::string &Path) {
    if (Files.count(Path))
      return true;
    CheckRequest Other = R;
    Other.Path = Path;
    return indexFile(Other, Argv0, Failure, Files[Path]);
  }

  /// The declarations that go with those known.
  void close() {
    for (size_t Before = 0; Before != Decls.size();) {
      Before = Decls.size();
      for (const auto &[Path, I] : Files) {
        for (const auto &[A, B] : I.Same) {
          if (Decls.count(A))
            Decls.insert(B);
          if (Decls.count(B))
            Decls.insert(A);
        }
        for (const auto &[At, N] : I.Names)
          if (N.Text == Name &&
              llvm::any_of(N.Decls, [&](const PlaceInFile &D) {
                return Decls.count(D) != 0;
              }))
            Decls.insert(N.Decls.begin(), N.Decls.end());
      }
    }
  }

  /// The files that can see the declarations, the name being written there.
  bool addOthers(const std::vector<std::string> &Roots) {
    std::set<std::string> Near;
    for (const std::string &Root : Roots)
      listFiles(Root, /*Deep=*/true, Near);
    for (const std::string &Dir : R.ImportDirs)
      listFiles(Dir, /*Deep=*/false, Near);
    std::set<std::string> Seen; // the directories read already
    std::map<std::string, Glance> Glances;
    Options O;
    O.Open = &R.Open;
    for (size_t Before = 0; Before != Decls.size();) {
      Before = Decls.size();
      std::set<std::string> Dirs = {
          llvm::sys::path::parent_path(realPath(R.Path)).str()};
      for (const PlaceInFile &D : Decls)
        if (!inLibrary(D.Path) && llvm::sys::path::is_absolute(D.Path))
          Dirs.insert(llvm::sys::path::parent_path(D.Path).str());
      for (const std::string &Dir : Dirs)
        if (Seen.insert(Dir).second)
          listFiles(Dir, /*Deep=*/false, Near);
      for (const auto &File : R.Open)
        if (StringRef(File.first).ends_with(".sverd"))
          Near.insert(File.first);
      for (const std::string &Path : Near)
        if (!Glances.count(Path))
          if (auto Text = readSource(Path, O))
            Glances[Path] = glance(*Text, Name);
      // Those that import the module of a declaration, through others or
      // not: by name alone, which is at worst too many.
      std::set<std::string> Modules, Files;
      for (const PlaceInFile &D : Decls) {
        Modules.insert(llvm::sys::path::stem(D.Path).str());
        Files.insert(D.Path);
      }
      for (size_t Known = 0; Known != Files.size();) {
        Known = Files.size();
        for (const auto &[Path, G] : Glances)
          if (llvm::any_of(G.Imports, [&](const std::string &I) {
                return Modules.count(I) != 0;
              })) {
            Files.insert(Path);
            Modules.insert(llvm::sys::path::stem(Path).str());
          }
      }
      for (const std::string &Path : Files)
        if (auto It = Glances.find(Path);
            It != Glances.end() && It->second.HasWord && !inLibrary(Path))
          if (!add(Path))
            return false;
      close();
    }
    return true;
  }

  /// Every use in the files analysed.
  std::set<PlaceInFile> uses() const {
    std::set<PlaceInFile> Uses;
    for (const auto &[Path, I] : Files)
      for (const auto &[At, N] : I.Names)
        if (N.Text == Name && !inLibrary(At.Path) &&
            llvm::any_of(N.Decls,
                         [&](const PlaceInFile &D) { return Decls.count(D); }))
          Uses.insert(At);
    return Uses;
  }

  /// Why the name is not to be changed.
  std::string fixed(Completion::Kind K) const {
    if (StringRef(Name).starts_with("operator"))
      return "an operator has no other name";
    if (K == Completion::Module)
      return "'" + Name + "' is a module: its name is that of its file";
    if (Decls.empty())
      return "'" + Name + "' is of the language";
    for (const PlaceInFile &D : Decls) {
      if (inLibrary(D.Path))
        return "'" + Name +
               "' is of the library, or a concept of the library "
               "requires it";
      if (!llvm::sys::path::is_absolute(D.Path))
        return "'" + Name + "' is of a C header";
    }
    for (const auto &[Path, I] : Files)
      for (const auto &[At, N] : I.Names)
        if (N.Fixed && N.Text == Name &&
            llvm::any_of(N.Decls,
                         [&](const PlaceInFile &D) { return Decls.count(D); }))
          return Name == "main"   ? "'main' is where the program starts"
                 : Name == "drop" ? "'drop' is the destructor of its type"
                                  : "'" + Name +
                                        "' is a C or Fortran symbol, known "
                                        "under this name outside";
    return "";
  }
};

/// The name of \p I that holds the byte \p Offset of \p Path.
const std::pair<const PlaceInFile, Index::Name> *
nameAt(const Index &I, const std::string &Path, size_t Offset) {
  auto It = I.Names.upper_bound({Path, Offset});
  if (It == I.Names.begin())
    return nullptr;
  --It;
  if (It->first.Path != Path ||
      Offset > It->first.Offset + It->second.Text.size())
    return nullptr;
  return &*It;
}

/// Fills \p F with what is at \p Offset. \p K is what it is; nothing when
/// it is not known.
bool find(Finder &F, const CheckRequest &R, size_t Offset,
          const std::vector<std::string> &Roots, bool Here,
          std::optional<Completion::Kind> &K) {
  std::string Path = realPath(R.Path);
  if (!F.add(Path))
    return false;
  const auto *At = nameAt(F.Files[Path], Path, Offset);
  if (!At) {
    // `len`, `sqrt`: told from what is not understood.
    Options O;
    O.Open = &R.Open;
    if (auto Text = readSource(R.Path, O)) {
      size_t Begin = std::min(Offset, Text->size()), End = Begin;
      while (Begin != 0 && isNameChar((*Text)[Begin - 1]))
        --Begin;
      while (End != Text->size() && isNameChar((*Text)[End]))
        ++End;
      StringRef Word = StringRef(*Text).slice(Begin, End);
      if (!languageDoc(Word).empty()) {
        F.Name = Word.str();
        K = Completion::Keyword;
      }
    }
    return true;
  }
  K = At->second.K;
  F.Name = At->second.Text;
  F.Decls = At->second.Decls;
  F.close();
  // What is of a function is not seen elsewhere.
  bool Local = *K == Completion::Variable || *K == Completion::TypeParameter;
  if (Here || Local || F.Decls.empty() || *K == Completion::Module)
    return true;
  return F.addOthers(Roots);
}

/// The identifier \p Name is of the language: a keyword, or no name at all.
bool isName(StringRef Name) {
  std::string Text = Name.str();
  SourceManager SM("", Text);
  DiagnosticEngine Quiet(SM, llvm::nulls());
  Quiet.setQuiet(true);
  Lexer Lex(Quiet, Text, 0);
  Token T = Lex.next();
  return T.is(TokenKind::Identifier) && T.Text == Name && Name != "_" &&
         Lex.next().is(TokenKind::Eof);
}

/// Where the byte \p P is once each of \p Uses has changed its length by
/// \p Delta.
PlaceInFile shifted(PlaceInFile P, const std::set<PlaceInFile> &Uses,
                    ptrdiff_t Delta) {
  ptrdiff_t Before =
      std::distance(Uses.lower_bound({P.Path, 0}), Uses.lower_bound(P));
  P.Offset += Before * Delta;
  return P;
}

} // namespace

bool sverd::findOccurrences(const CheckRequest &R, size_t Offset,
                            const std::vector<std::string> &Roots, bool Here,
                            const char *Argv0, std::string &Error,
                            Occurrences &Found) {
  Finder F(R, Argv0);
  std::optional<Completion::Kind> K;
  if (!find(F, R, Offset, Roots, Here, K)) {
    Error = F.Failure;
    return false;
  }
  if (!K)
    return true;
  Found.Name = F.Name;
  for (const PlaceInFile &U : F.uses())
    if (!Here || U.Path == realPath(R.Path))
      Found.Uses.push_back(U);
  Found.Declarations.assign(F.Decls.begin(), F.Decls.end());
  Found.Fixed = F.fixed(*K);
  return true;
}

bool sverd::renameAt(const CheckRequest &R, size_t Offset, StringRef Name,
                     const std::vector<std::string> &Roots, const char *Argv0,
                     std::string &Error, std::vector<TextChange> &Changes,
                     std::string &Refused) {
  Finder F(R, Argv0);
  std::optional<Completion::Kind> K;
  if (!find(F, R, Offset, Roots, /*Here=*/false, K)) {
    Error = F.Failure;
    return false;
  }
  if (!K) {
    Refused = "what this is is not known";
    return true;
  }
  Refused = F.fixed(*K);
  if (!Refused.empty() || Name == F.Name)
    return true;
  if (!isName(Name)) {
    Refused = "'" + Name.str() + "' is not a name";
    return true;
  }
  std::set<PlaceInFile> Uses = F.uses();
  // In a file that has errors, a place where the name is written and that
  // was not understood may be one of its uses.
  Options O;
  O.Open = &R.Open;
  for (const auto &[Path, I] : F.Files) {
    if (I.Errors.empty())
      continue;
    auto Text = readSource(Path, O);
    if (!Text)
      continue;
    SourceManager SM(Path, *Text);
    DiagnosticEngine Quiet(SM, llvm::nulls());
    Quiet.setQuiet(true);
    Lexer Lex(Quiet, SM.getBuffer(), 0);
    for (Token T = Lex.next(); T.isNot(TokenKind::Eof); T = Lex.next())
      if (T.is(TokenKind::Identifier) && T.Text == F.Name &&
          !I.Names.count({Path, T.Loc.Offset})) {
        Refused = "what '" + F.Name + "' is at " + shownPlace(SM, T.Loc) +
                  " is not known, for the file has errors: " + I.Errors[0];
        return true;
      }
  }
  // The same files, changed.
  CheckRequest After = R;
  for (auto It = Uses.begin(); It != Uses.end();) {
    const std::string Path = It->Path;
    auto Text = readSource(Path, O);
    if (!Text) {
      Error = Text.getError().message();
      return false;
    }
    std::string New;
    size_t Done = 0;
    for (; It != Uses.end() && It->Path == Path; ++It) {
      New += StringRef(*Text).slice(Done, It->Offset);
      New += Name;
      Done = It->Offset + F.Name.size();
      Changes.push_back({*It, F.Name.size(), Name.str()});
    }
    New += StringRef(*Text).substr(Done);
    After.Open[Path] = std::move(New);
  }
  auto Refuse = [&](std::string Why) {
    Changes.clear();
    Refused = std::move(Why);
    return true;
  };
  ptrdiff_t Delta = ptrdiff_t(Name.size()) - ptrdiff_t(F.Name.size());
  for (const auto &[Path, Was] : F.Files) {
    After.Path = Path;
    Index Is;
    if (!indexFile(After, Argv0, Error, Is))
      return false;
    if (Is.Errors.size() > Was.Errors.size()) {
      size_t New = 0;
      while (New + 1 < Is.Messages.size() &&
             llvm::is_contained(Was.Messages, Is.Messages[New]))
        ++New;
      return Refuse("the program would have an error, " + Is.Errors[New]);
    }
    auto It = Is.Names.begin();
    for (const auto &[At, N] : Was.Names) {
      std::set<PlaceInFile> Decls;
      for (const PlaceInFile &D : N.Decls)
        Decls.insert(shifted(D, Uses, Delta));
      if (It != Is.Names.end() && It->first == shifted(At, Uses, Delta) &&
          It->second.Decls == Decls) {
        ++It;
        continue;
      }
      auto Text = readSource(At.Path, O);
      SourceManager SM(At.Path, Text ? *Text : "");
      return Refuse("'" + N.Text + "' at " +
                    shownPlace(SM, SourceLoc(At.Offset)) +
                    " would not be what it was: '" + Name.str() +
                    "' is the name of something else there");
    }
  }
  return true;
}
