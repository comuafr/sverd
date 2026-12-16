//===- main.cpp - The language server of Sverd (plan §9, M9) --------------===//
//
// LSP on the standard input and output. A file is checked by the phases of
// `sverdc`, in another process (`sverd-lsp --check`): an error of the
// compiler on a program half written stops that process, not the server.
//
//===----------------------------------------------------------------------===//
#include "Symbols.h"
#include "sverd/Driver/Check.h"
#include "sverd/Lex/Lexer.h"
#include "llvm/ADT/ScopeExit.h"
#include "llvm/Support/ConvertUTF.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/LSP/Transport.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/Support/Path.h"
#include "llvm/Support/Program.h"
#include "llvm/Support/Signals.h"
#include <chrono>
#include <condition_variable>
#include <csignal>
#include <thread>

using namespace sverd;
using llvm::StringRef;
namespace lsp = llvm::lsp;
namespace json = llvm::json;

namespace {

std::string realPath(StringRef Path) {
  llvm::SmallString<256> Real;
  if (llvm::sys::fs::real_path(Path, Real))
    return Path.str();
  return std::string(Real);
}

//===----------------------------------------------------------------------===//
// sverd-lsp --check: one analysis
//===----------------------------------------------------------------------===//

/// The characters of a position of LSP are UTF-16 code units.
int utf16Length(StringRef Text) {
  int N = 0;
  for (unsigned char C : Text)
    if ((C & 0xC0) != 0x80)
      N += C >= 0xF0 ? 2 : 1;
  return N;
}

/// The token at \p Loc.
lsp::Range rangeOf(const SourceManager &SM, SourceLoc Loc) {
  LineCol LC = SM.getLineCol(Loc);
  StringRef Line = SM.getLineText(Loc);
  size_t Begin = std::min<size_t>(LC.Col ? LC.Col - 1 : 0, Line.size());
  DiagnosticEngine Ignored(SM, llvm::nulls());
  Ignored.setQuiet(true);
  Token T = Lexer(Ignored, Line.substr(Begin), 0).next();
  size_t Length = T.Loc.Offset == 0 ? T.Text.size() : 0;
  int First = utf16Length(Line.take_front(Begin));
  int Last = First + utf16Length(Line.substr(Begin, Length));
  int L = LC.Line ? LC.Line - 1 : 0;
  return lsp::Range(lsp::Position(L, First), lsp::Position(L, Last));
}

/// The place of \p Loc, when it is in a file an editor can open; that of
/// the prelude is \p Prelude.
std::optional<lsp::Location> locationOf(const SourceManager &SM, SourceLoc Loc,
                                        StringRef Prelude = "") {
  if (!Loc.isValid() || (Loc.isPrelude() && Prelude.empty()))
    return std::nullopt;
  std::string Path = realPath(Loc.isPrelude() ? Prelude : SM.getFilename(Loc));
  if (!llvm::sys::path::is_absolute(Path))
    return std::nullopt; // `<import c "...">`
  auto URI = lsp::URIForFile::fromFile(Path);
  if (!URI) {
    llvm::consumeError(URI.takeError());
    return std::nullopt;
  }
  return lsp::Location(*URI, rangeOf(SM, Loc));
}

void describe(const DiagnosticEngine &Engine,
              const std::vector<CheckedImport> &Imports,
              llvm::raw_ostream &OS) {
  const SourceManager &SM = Engine.getSourceManager();
  std::vector<lsp::Diagnostic> Out;
  auto Relate = [&](SourceLoc Loc, StringRef Message) {
    lsp::Diagnostic &D = Out.back();
    if (std::optional<lsp::Location> At = locationOf(SM, Loc)) {
      if (!D.relatedInformation)
        D.relatedInformation.emplace();
      D.relatedInformation->emplace_back(*At, Message.str());
    } else {
      D.message += "\nnote: " + Message.str();
    }
  };
  const size_t MaxShown = 200;
  for (const Diagnostic &D : Engine.getDiagnostics()) {
    if (D.Level == DiagLevel::Note) {
      if (!Out.empty())
        Relate(D.Loc, D.Message);
      continue;
    }
    bool Here = !D.Loc.isValid() || SM.isInMainFile(D.Loc);
    if (!Here && D.Level == DiagLevel::Warning)
      continue; // shown when that file is the one open
    if (Out.size() == MaxShown)
      break;
    lsp::Diagnostic &N = Out.emplace_back();
    N.severity = D.Level == DiagLevel::Error ? lsp::DiagnosticSeverity::Error
                                             : lsp::DiagnosticSeverity::Warning;
    N.source = "sverd";
    N.message = D.Message;
    if (Here) {
      if (D.Loc.isValid())
        N.range = rangeOf(SM, D.Loc);
      continue;
    }
    // An error of an imported file is shown at its import.
    StringRef File = llvm::sys::path::filename(SM.getFilename(D.Loc));
    LineCol LC = SM.getLineCol(D.Loc);
    N.message =
        llvm::formatv("in {0}:{1}:{2}: {3}", File, LC.Line, LC.Col, D.Message);
    for (const CheckedImport &I : Imports)
      if (I.Name == llvm::sys::path::stem(File) || File.contains(I.Name))
        N.range = rangeOf(SM, I.Loc);
    Relate(D.Loc, "the error is here");
  }
  // Written here: the values refer to the strings of Out.
  json::Array A;
  for (const lsp::Diagnostic &D : Out)
    A.push_back(lsp::toJSON(D));
  OS << json::Value(std::move(A));
}

/// The byte of \p Text at a position of LSP.
size_t offsetOf(StringRef Text, int64_t Line, int64_t Character) {
  size_t At = 0;
  for (; Line > 0; --Line) {
    size_t End = Text.find('\n', At);
    if (End == StringRef::npos)
      return Text.size();
    At = End + 1;
  }
  while (At < Text.size() && Text[At] != '\n' && Character > 0) {
    size_t Next = At + 1;
    while (Next < Text.size() && (Text[Next] & 0xC0) == 0x80)
      ++Next;
    Character -= utf16Length(Text.slice(At, Next));
    At = Next;
  }
  return At;
}

/// \p Arguments: what a call takes, and not every name.
void describe(const std::vector<Completion> &Found, bool Arguments,
              llvm::raw_ostream &OS) {
  auto KindOf = [](Completion::Kind K) {
    using Kind = lsp::CompletionItemKind;
    switch (K) {
    case Completion::Keyword:
      return Kind::Keyword;
    case Completion::Variable:
      return Kind::Variable;
    case Completion::Constant:
      return Kind::Constant;
    case Completion::Function:
      return Kind::Function;
    case Completion::Method:
      return Kind::Method;
    case Completion::Field:
      return Kind::Field;
    case Completion::Struct:
      return Kind::Struct;
    case Completion::Enum:
      return Kind::Enum;
    case Completion::Variant:
      return Kind::EnumMember;
    case Completion::Concept:
      return Kind::Interface;
    case Completion::Type:
      return Kind::Class;
    case Completion::TypeParameter:
      return Kind::TypeParameter;
    case Completion::Module:
      return Kind::Module;
    }
    return Kind::Text;
  };
  json::Array A;
  for (const Completion &C : Found) {
    json::Object Item{
        {"label", C.Name},
        {"kind", static_cast<int>(KindOf(C.K))},
        {"sortText", std::to_string(std::min(C.Rank, 9u)) + C.Name}};
    std::string Detail = C.Detail;
    if (size_t N = C.Overloads.size())
      Detail +=
          " (+" + std::to_string(N) + (N == 1 ? " overload)" : " overloads)");
    if (!Detail.empty())
      Item["detail"] = json::fixUTF8(Detail);
    if (!C.Doc.empty())
      Item["documentation"] =
          json::Object{{"kind", "markdown"}, {"value", json::fixUTF8(C.Doc)}};
    if (Arguments)
      Item["argument"] = true;
    A.push_back(std::move(Item));
  }
  OS << json::Value(std::move(A));
}

json::Value markdown(StringRef Text) {
  return json::Object{{"kind", "markdown"}, {"value", json::fixUTF8(Text)}};
}

/// The answer to `textDocument/signatureHelp`.
void describe(const CallHelp &Help, llvm::raw_ostream &OS) {
  if (Help.Signatures.empty()) {
    OS << "null";
    return;
  }
  json::Array Signatures;
  for (const Signature &S : Help.Signatures) {
    json::Array Params;
    for (const Signature::Param &P : S.Params) {
      json::Object O{{"label", json::fixUTF8(P.Text)}};
      if (!P.Doc.empty())
        O["documentation"] = markdown(P.Doc);
      Params.push_back(std::move(O));
    }
    std::string Doc = S.Doc;
    // An editor may show one signature at a time, without the others.
    if (Help.Signatures.size() > 1) {
      Doc += Doc.empty() ? "Also:" : "\n\nAlso:";
      for (const Signature &Other : Help.Signatures)
        if (&Other != &S)
          Doc += "\n- `" + Other.Label + "`";
    }
    json::Object O{{"label", json::fixUTF8(S.Label)},
                   {"parameters", std::move(Params)}};
    if (!Doc.empty())
      O["documentation"] = markdown(Doc);
    Signatures.push_back(std::move(O));
  }
  const Signature &Shown = Help.Signatures[Help.Active];
  unsigned Param = Help.Param;
  if (Shown.Variadic && !Shown.Params.empty())
    Param = std::min<unsigned>(Param, Shown.Params.size() - 1);
  OS << json::Value(json::Object{{"signatures", std::move(Signatures)},
                                 {"activeSignature", Help.Active},
                                 {"activeParameter", Param}});
}

/// What a name is, for `textDocument/hover` and `textDocument/definition`.
void describe(const SourceManager &SM, const std::vector<Completion> &Found,
              StringRef Prelude, llvm::raw_ostream &OS) {
  std::string Text;
  json::Array Places;
  std::string LastDoc;
  for (const Completion &C : Found) {
    std::string Shown = C.Detail.empty() ? C.Name : C.Detail;
    if (!Text.empty())
      Text += "\n\n";
    Text += "```sverd\n" + Shown + "\n```";
    // Overloads often share theirs.
    if (!C.Doc.empty() && C.Doc != LastDoc)
      Text += "\n\n" + C.Doc;
    LastDoc = C.Doc;
    std::optional<lsp::Location> At;
    if (C.File.empty()) {
      At = locationOf(SM, C.Loc, Prelude);
    } else if (auto URI = lsp::URIForFile::fromFile(realPath(C.File))) {
      At = lsp::Location(*URI, lsp::Range(lsp::Position(0, 0)));
    } else {
      llvm::consumeError(URI.takeError());
    }
    if (At)
      // Its own copy of the URI: that of `lsp::toJSON` refers to At's.
      Places.push_back(json::Object{{"uri", At->uri.uri().str()},
                                    {"range", lsp::toJSON(At->range)}});
  }
  OS << json::Value(json::Object{{"text", json::fixUTF8(Text)},
                                 {"places", std::move(Places)}});
}

/// The positions of a text.
class Lines {
  StringRef Text;
  std::vector<size_t> Starts = {0};

  lsp::Range range(size_t Begin, size_t End) const {
    return lsp::Range(position(Begin), position(End));
  }

public:
  explicit Lines(StringRef Text) : Text(Text) {
    for (size_t I = 0; I != Text.size(); ++I)
      if (Text[I] == '\n')
        Starts.push_back(I + 1);
  }
  lsp::Position position(size_t Offset) const {
    size_t Line = llvm::upper_bound(Starts, Offset) - Starts.begin() - 1;
    return lsp::Position(Line, utf16Length(Text.slice(Starts[Line], Offset)));
  }
  json::Array symbols(const std::vector<Symbol> &All) const {
    json::Array Out;
    for (const Symbol &S : All) {
      json::Object O{
          {"name", json::fixUTF8(S.Name)},
          {"detail", json::fixUTF8(S.Detail)},
          {"kind", static_cast<int>(S.Kind)},
          {"range", lsp::toJSON(range(S.Begin, S.End))},
          {"selectionRange", lsp::toJSON(range(S.NameBegin, S.NameEnd))}};
      if (!S.Children.empty())
        O["children"] = symbols(S.Children);
      Out.push_back(std::move(O));
    }
    return Out;
  }
};

/// The texts of the files an answer is about.
class Texts {
  const CheckRequest &R;
  std::map<std::string, std::string> Read;

public:
  explicit Texts(const CheckRequest &R) : R(R) {}
  StringRef of(const std::string &Path) {
    if (auto It = R.Open.find(Path); It != R.Open.end())
      return It->second;
    auto [It, New] = Read.try_emplace(Path);
    if (New)
      if (auto Buffer = llvm::MemoryBuffer::getFile(Path, /*IsText=*/true))
        It->second = (*Buffer)->getBuffer().str();
    return It->second;
  }
  lsp::Position position(const std::string &Path, size_t Offset) {
    StringRef Before = of(Path).take_front(Offset);
    size_t Line = Before.rfind('\n');
    Line = Line == StringRef::npos ? 0 : Line + 1;
    return lsp::Position(Before.count('\n'),
                         utf16Length(Before.drop_front(Line)));
  }
  json::Value range(const PlaceInFile &P, size_t Length) {
    return lsp::toJSON(lsp::Range(position(P.Path, P.Offset),
                                  position(P.Path, P.Offset + Length)));
  }
};

std::optional<std::string> uriOf(StringRef Path) {
  auto URI = lsp::URIForFile::fromFile(Path);
  if (!URI) {
    llvm::consumeError(URI.takeError());
    return std::nullopt;
  }
  return URI->uri().str();
}

/// A `WorkspaceEdit`.
json::Value changesOf(const std::vector<TextChange> &Changes, Texts &T) {
  json::Object Files;
  for (const TextChange &C : Changes)
    if (std::optional<std::string> URI = uriOf(C.At.Path)) {
      json::Value &Edits = Files.try_emplace(*URI, json::Array()).first->second;
      Edits.getAsArray()->push_back(
          json::Object{{"range", T.range(C.At, C.Length)},
                       {"newText", json::fixUTF8(C.Text)}});
    }
  return json::Object{{"changes", std::move(Files)}};
}

/// `textDocument/references`, `documentHighlight`, `prepareRename`.
void describe(const Occurrences &Found, StringRef Ask, bool Declarations,
              const PlaceInFile &Cursor, Texts &T, llvm::raw_ostream &OS) {
  if (Ask == "prepareRename") {
    if (Found.Name.empty())
      OS << json::Value(json::Object{{"error", "there is no name here"}});
    else if (!Found.Fixed.empty())
      OS << json::Value(json::Object{{"error", Found.Fixed}});
    else
      for (const PlaceInFile &U : Found.Uses)
        if (U.Path == Cursor.Path && U.Offset <= Cursor.Offset &&
            Cursor.Offset <= U.Offset + Found.Name.size()) {
          OS << json::Value(
              json::Object{{"range", T.range(U, Found.Name.size())},
                           {"placeholder", Found.Name}});
          return;
        }
    return;
  }
  json::Array Places;
  for (const PlaceInFile &U : Found.Uses) {
    if (!Declarations && llvm::is_contained(Found.Declarations, U))
      continue;
    json::Object O{{"range", T.range(U, Found.Name.size())}};
    if (Ask == "references")
      if (std::optional<std::string> URI = uriOf(U.Path))
        O["uri"] = *URI;
    Places.push_back(std::move(O));
  }
  OS << json::Value(std::move(Places));
}

/// Reads a request on the standard input, writes the diagnostics, or what
/// it asks of a place.
int runCheck(const char *Argv0) {
  llvm::sys::PrintStackTraceOnErrorSignal(Argv0);
  auto Input = llvm::MemoryBuffer::getSTDIN();
  if (!Input)
    return 2;
  llvm::Expected<json::Value> Parsed = json::parse((*Input)->getBuffer());
  const json::Object *Request = Parsed ? Parsed->getAsObject() : nullptr;
  if (!Request) {
    if (!Parsed)
      llvm::consumeError(Parsed.takeError());
    return 2;
  }
  CheckRequest R;
  R.Path = Request->getString("path").value_or("").str();
  if (const json::Object *Open = Request->getObject("open"))
    for (const auto &File : *Open)
      R.Open[StringRef(File.first).str()] =
          File.second.getAsString().value_or("").str();
  if (const json::Array *Dirs = Request->getArray("dirs"))
    for (const json::Value &Dir : *Dirs)
      R.ImportDirs.push_back(Dir.getAsString().value_or("").str());
  std::vector<std::string> Roots;
  if (const json::Array *Dirs = Request->getArray("roots"))
    for (const json::Value &Dir : *Dirs)
      Roots.push_back(Dir.getAsString().value_or("").str());
  std::string Error;
  bool Ok = true;
  size_t Offset = 0;
  auto Text = R.Open.find(realPath(R.Path));
  if (const json::Object *At = Request->getObject("at");
      At && Text != R.Open.end())
    Offset = offsetOf(Text->second, At->getInteger("line").value_or(0),
                      At->getInteger("character").value_or(0));
  StringRef Ask = Request->getString("ask").value_or("");
  if (Ask == "completion") {
    std::vector<Completion> Found;
    // After `(` or `,`, what the call takes; all the names when there is
    // nothing to say of it and the editor was asked.
    StringRef Before =
        Text == R.Open.end()
            ? StringRef()
            : StringRef(Text->second).take_front(Offset).rtrim(" \t");
    bool InCall = false, Opens = Before.ends_with("(") || Before.ends_with(",");
    if (Opens)
      Ok = completeArgument(R, Offset, Argv0, Error, Found, InCall);
    bool Arguments = !Found.empty();
    if (Ok && Found.empty() &&
        (!Opens || Request->getBoolean("invoked").value_or(false)))
      Ok = completeFile(R, Offset, Argv0, Error, Found);
    if (Ok)
      describe(Found, Arguments, llvm::outs());
  } else if (Ask == "signatureHelp") {
    CallHelp Help;
    Ok = helpWithCall(R, Offset, Argv0, Error, Help);
    if (Ok)
      describe(Help, llvm::outs());
  } else if (Ask == "hover" || Ask == "definition") {
    Ok = lookupFile(
        R, Offset, Argv0, Error,
        [&](const SourceManager &SM, const std::vector<Completion> &Found) {
          describe(SM, Found, preludeFile(Argv0), llvm::outs());
        });
  } else if (Ask == "references" || Ask == "documentHighlight" ||
             Ask == "prepareRename") {
    Occurrences Occ;
    Ok = findOccurrences(R, Offset, Roots, /*Here=*/Ask != "references", Argv0,
                         Error, Occ);
    Texts T(R);
    if (Ok)
      describe(Occ, Ask, Request->getBoolean("declaration").value_or(true),
               {realPath(R.Path), Offset}, T, llvm::outs());
  } else if (Ask == "codeAction") {
    Extraction X;
    size_t End = Offset;
    if (const json::Object *To = Request->getObject("to");
        To && Text != R.Open.end())
      End = offsetOf(Text->second, To->getInteger("line").value_or(0),
                     To->getInteger("character").value_or(0));
    Ok = extractFunction(R, Offset, End, Argv0, Error, X);
    Texts T(R);
    json::Object Action{{"title", "Extract function"},
                        {"kind", "refactor.extract.function"}};
    if (!X.Refused.empty()) {
      Action["disabled"] = json::Object{{"reason", json::fixUTF8(X.Refused)}};
    } else if (Ok) {
      Action["edit"] = changesOf(X.Changes, T);
      // Where an editor can ask for a better name.
      std::string New = Text->second;
      for (const TextChange &C : llvm::reverse(X.Changes))
        New.replace(C.At.Offset, C.Length, C.Text);
      Action["data"] =
          json::Object{{"name", lsp::toJSON(Lines(New).position(X.Name))}};
    }
    if (Ok)
      llvm::outs() << json::Value(json::Array{std::move(Action)});
  } else if (Ask == "rename") {
    std::vector<TextChange> Changes;
    std::string Refused;
    Ok = renameAt(R, Offset, Request->getString("newName").value_or(""), Roots,
                  Argv0, Error, Changes, Refused);
    Texts T(R);
    if (Ok)
      llvm::outs() << (Refused.empty()
                           ? changesOf(Changes, T)
                           : json::Value(json::Object{
                                 {"error", json::fixUTF8(Refused)}}));
  } else if (std::string Prelude = preludeFile(Argv0);
             !Prelude.empty() && realPath(R.Path) == realPath(Prelude)) {
    // Read with every program, it is not one.
    llvm::outs() << "[]";
  } else
    Ok = checkFile(R, Argv0, Error,
                   [](const DiagnosticEngine &Diags,
                      const std::vector<CheckedImport> &Imports) {
                     describe(Diags, Imports, llvm::outs());
                   });
  if (!Ok)
    llvm::errs() << "sverd-lsp: cannot read '" << R.Path << "': " << Error
                 << '\n';
  llvm::outs().flush();
  return Ok ? 0 : 2;
}

//===----------------------------------------------------------------------===//
// The server
//===----------------------------------------------------------------------===//

struct ServerOptions {
  std::string Program;
  std::vector<std::string> ImportDirs;
  /// For the tests: messages between `// -----` lines, and a message is
  /// read once what the one before asked for is done.
  bool LitTest = false;
};

/// A place in a file, and how it came to be asked.
struct PlaceParams : lsp::TextDocumentPositionParams {
  std::string Trigger;
  /// Asked by the user, not by a character that was typed.
  bool Invoked = false;
  /// `textDocument/references`: with the declarations.
  bool Declaration = true;
  /// `textDocument/rename`.
  std::string NewName;
  /// `textDocument/codeAction`: the end of the selection.
  lsp::Position End;
};

/// What is selected, for `textDocument/codeAction`.
struct SelectionParams : PlaceParams {
  /// The kinds of action asked for; any when empty.
  std::vector<std::string> Only;
};

bool fromJSON(const json::Value &Value, SelectionParams &P, json::Path Path) {
  json::ObjectMapper O(Value, Path);
  lsp::Range Selected;
  if (!O || !O.map("textDocument", P.textDocument) || !O.map("range", Selected))
    return false;
  P.position = Selected.start;
  P.End = Selected.end;
  if (const json::Object *Context = Value.getAsObject()->getObject("context"))
    if (const json::Array *Only = Context->getArray("only"))
      for (const json::Value &K : *Only)
        P.Only.push_back(K.getAsString().value_or("").str());
  return true;
}

/// What the server needs of `initialize`.
struct Opening {
  std::vector<std::string> Roots;
};

bool fromJSON(const json::Value &Value, Opening &P, json::Path) {
  const json::Object *O = Value.getAsObject();
  if (!O)
    return false;
  auto Add = [&](StringRef URI) {
    auto File = lsp::URIForFile::fromURI(URI);
    if (!File)
      return llvm::consumeError(File.takeError());
    std::string Path = realPath(File->file());
    // That of an editor started anywhere is not a program.
    if (Path != llvm::sys::path::root_path(Path) &&
        llvm::sys::fs::is_directory(Path) && !llvm::is_contained(P.Roots, Path))
      P.Roots.push_back(Path);
  };
  if (const json::Array *Folders = O->getArray("workspaceFolders"))
    for (const json::Value &F : *Folders)
      if (const json::Object *Folder = F.getAsObject())
        Add(Folder->getString("uri").value_or(""));
  if (auto Root = O->getString("rootUri"); Root && P.Roots.empty())
    Add(*Root);
  return true;
}

bool fromJSON(const json::Value &Value, PlaceParams &P, json::Path Path) {
  if (!lsp::fromJSON(Value, static_cast<lsp::TextDocumentPositionParams &>(P),
                     Path))
    return false;
  if (const json::Object *Context = Value.getAsObject()->getObject("context")) {
    P.Trigger = Context->getString("triggerCharacter").value_or("").str();
    P.Invoked = Context->getInteger("triggerKind").value_or(0) == 1;
    P.Declaration = Context->getBoolean("includeDeclaration").value_or(true);
  }
  P.NewName = Value.getAsObject()->getString("newName").value_or("").str();
  return true;
}

class Server {
  using Clock = std::chrono::steady_clock;
  struct Document {
    lsp::URIForFile URI;
    std::string Text;
    int64_t Version = 0;
    bool Dirty = false;
    Clock::time_point Due;
  };

  const ServerOptions &O;
  lsp::OutgoingNotification<lsp::PublishDiagnosticsParams> Publish;

  std::mutex Lock;
  std::condition_variable Changed;
  std::map<std::string, Document> Documents;
  /// Counts the changes: an analysis started before one is stale.
  uint64_t Generation = 0;
  bool Busy = false, Stop = false;
  /// What is asked of a place, by kind: the last one of a kind makes one
  /// before it useless.
  struct Asked {
    std::string Request;
    /// Given nothing when there is no answer, or when it is not awaited any
    /// more.
    llvm::unique_function<void(std::optional<json::Value>)> Answer;
  };
  std::map<std::string, Asked> Pending;
  std::vector<std::string> Roots;
  bool Completing = false;
  std::thread Worker, Completer;

  /// Runs `sverd-lsp --check`; nothing when \p Stale or when it fails,
  /// then with the reason in \p Failure.
  std::optional<json::Value> check(const std::string &Request,
                                   llvm::function_ref<bool()> Stale,
                                   std::string &Failure) {
    llvm::SmallString<128> In, Out;
    int InFD;
    if (llvm::sys::fs::createTemporaryFile("sverd-lsp", "in", InFD, In) ||
        llvm::sys::fs::createTemporaryFile("sverd-lsp", "out", Out)) {
      Failure = "cannot write a temporary file";
      return std::nullopt;
    }
    auto Remove = llvm::scope_exit([&] {
      llvm::sys::fs::remove(In);
      llvm::sys::fs::remove(Out);
    });
    {
      llvm::raw_fd_ostream OS(InFD, /*shouldClose=*/true);
      OS << Request;
    }
    std::optional<StringRef> Redirects[] = {StringRef(In), StringRef(Out),
                                            StringRef("")};
    StringRef Args[] = {O.Program, "--check"};
    const unsigned MemoryMB = 4096, Seconds = 20;
    bool Failed = false;
    llvm::sys::ProcessInfo Child = llvm::sys::ExecuteNoWait(
        O.Program, Args, std::nullopt, Redirects, MemoryMB, &Failure, &Failed);
    if (Failed)
      return std::nullopt;
    auto Start = Clock::now();
    for (;;) {
      // With 0 the state is only read, and the child is stopped below: a
      // time limit of Wait() is an alarm, a signal the reader would get.
      llvm::sys::ProcessInfo Result =
          llvm::sys::Wait(Child, 0, &Failure, nullptr, /*Polling=*/true);
      if (Result.Pid == Child.Pid) {
        if (Result.ReturnCode == 0)
          break;
        Failure =
            llvm::formatv("the analysis failed ({0}){1}", Result.ReturnCode,
                          Failure.empty() ? "" : ": " + Failure);
        return std::nullopt;
      }
      bool Late = Clock::now() - Start > std::chrono::seconds(Seconds);
      if (Late || Stale()) {
#ifndef _WIN32
        ::kill(Child.Pid, SIGKILL);
#endif
        llvm::sys::Wait(Child, std::nullopt);
        Failure = Late ? "the analysis takes too long" : "";
        return std::nullopt;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    auto Buffer = llvm::MemoryBuffer::getFile(Out);
    if (!Buffer) {
      Failure = Buffer.getError().message();
      return std::nullopt;
    }
    llvm::Expected<json::Value> Value = json::parse((*Buffer)->getBuffer());
    if (!Value) {
      Failure = llvm::toString(Value.takeError());
      return std::nullopt;
    }
    return std::move(*Value);
  }

  /// What an analysis is given: the file \p Path, and the texts of those
  /// that are open.
  json::Object requestFor(StringRef Path) {
    json::Object Open;
    for (const auto &[Path, D] : Documents)
      Open[realPath(Path)] = json::fixUTF8(D.Text);
    return json::Object{{"path", Path.str()},
                        {"open", std::move(Open)},
                        {"dirs", json::Array(O.ImportDirs)}};
  }

  static json::Value completionList(json::Value Items, bool Incomplete) {
    return json::Object{{"isIncomplete", Incomplete},
                        {"items", std::move(Items)}};
  }

  using Answer = llvm::unique_function<void(std::optional<json::Value>)>;
  static Answer orNull(lsp::Callback<json::Value> Reply) {
    return
        [Reply = std::move(Reply)](std::optional<json::Value> Found) mutable {
          Reply(Found ? std::move(*Found) : json::Value(nullptr));
        };
  }
  /// What the user asked for is done, or they are told why it is not.
  static Answer orWhyNot(lsp::Callback<json::Value> Reply) {
    return
        [Reply = std::move(Reply)](std::optional<json::Value> Found) mutable {
          const json::Object *O = Found ? Found->getAsObject() : nullptr;
          if (O && !O->getString("error"))
            return Reply(std::move(*Found));
          Reply(llvm::make_error<lsp::LSPError>(O ? O->getString("error")->str()
                                                  : "the analysis failed",
                                                lsp::ErrorCode::RequestFailed));
        };
  }

  /// Asks \p Ask of the place \p P; \p Answer is called later.
  void ask(const char *Ask, const PlaceParams &P,
           llvm::unique_function<void(std::optional<json::Value>)> Answer) {
    std::unique_lock<std::mutex> L(Lock);
    auto It = Documents.find(P.textDocument.uri.file().str());
    if (It == Documents.end())
      return Answer(std::nullopt);
    json::Object Request = requestFor(It->first);
    Request["ask"] = Ask;
    Request["at"] = json::Object{{"line", P.position.line},
                                 {"character", P.position.character}};
    Request["to"] = lsp::toJSON(P.End);
    Request["invoked"] = P.Invoked;
    Request["declaration"] = P.Declaration;
    Request["newName"] = json::fixUTF8(P.NewName);
    Request["roots"] = json::Array(Roots);
    Asked Now;
    llvm::raw_string_ostream(Now.Request) << json::Value(std::move(Request));
    Now.Answer = std::move(Answer);
    Asked Before = std::exchange(Pending[Ask], std::move(Now));
    Changed.notify_all();
    if (O.LitTest) // the answers come in the order of the questions
      Changed.wait(L, [&] { return Pending.empty() && !Completing; });
    L.unlock();
    if (Before.Answer)
      Before.Answer(std::nullopt);
  }

  void complete() {
    std::unique_lock<std::mutex> L(Lock);
    for (;;) {
      Changed.wait(L, [&] { return Stop || !Pending.empty(); });
      if (Stop)
        return;
      std::string Kind = Pending.begin()->first;
      Asked Now = std::move(Pending.begin()->second);
      Pending.erase(Pending.begin());
      Completing = true;
      L.unlock();
      std::string Failure;
      std::optional<json::Value> Found = check(
          Now.Request,
          [&] {
            std::lock_guard<std::mutex> Guard(Lock);
            return Stop || Pending.count(Kind);
          },
          Failure);
      if (!Failure.empty())
        lsp::Logger::error("{0}: {1}", Kind, Failure);
      Now.Answer(std::move(Found));
      L.lock();
      Completing = false;
      Changed.notify_all();
    }
  }

  void work() {
    std::unique_lock<std::mutex> L(Lock);
    for (;;) {
      Document *Next = nullptr;
      for (auto &[Path, D] : Documents)
        if (D.Dirty && (!Next || D.Due < Next->Due))
          Next = &D;
      if (Stop)
        return;
      if (!Next) {
        Changed.wait(L);
        continue;
      }
      if (Next->Due > Clock::now()) {
        Changed.wait_until(L, Next->Due);
        continue;
      }
      std::string Path = Next->URI.file().str();
      std::string Request;
      llvm::raw_string_ostream(Request) << json::Value(requestFor(Path));
      lsp::PublishDiagnosticsParams Params(Next->URI, Next->Version);
      Next->Dirty = false;
      Busy = true;
      uint64_t Started = Generation;
      L.unlock();

      auto Stale = [&] {
        std::lock_guard<std::mutex> Guard(Lock);
        return Stop || Generation != Started;
      };
      std::string Failure;
      std::optional<json::Value> Found = check(Request, Stale, Failure);
      if (!Found && !Failure.empty()) {
        lsp::Diagnostic D;
        D.severity = lsp::DiagnosticSeverity::Warning;
        D.source = "sverd";
        D.message = "sverd-lsp: this file could not be checked: " + Failure;
        Params.diagnostics.push_back(std::move(D));
      } else if (Found) {
        json::Path::Root Root;
        if (!fromJSON(*Found, Params.diagnostics, Root))
          lsp::Logger::error("the analysis gave something unexpected");
      }

      L.lock();
      Busy = false;
      auto It = Documents.find(Path);
      if (It != Documents.end()) {
        if (Generation != Started) {
          // Again, after the change.
          It->second.Dirty = true;
        } else if (Found || !Failure.empty()) {
          L.unlock();
          Publish(Params);
          L.lock();
        }
      }
      Changed.notify_all();
    }
  }

  /// What is open may import \p First: everything is checked again, it
  /// before the others.
  void touch(StringRef First, bool Wait) {
    ++Generation;
    auto Now = Clock::now();
    auto Delay = std::chrono::milliseconds(Wait && !O.LitTest ? 200 : 0);
    for (auto &[Path, D] : Documents) {
      D.Dirty = true;
      D.Due = Now + Delay +
              std::chrono::milliseconds(Path == First || O.LitTest ? 0 : 50);
    }
    Changed.notify_all();
  }

  /// In the tests, waits for the answers.
  void settle(std::unique_lock<std::mutex> &L) {
    if (!O.LitTest)
      return;
    Changed.wait(L, [&] {
      for (const auto &[Path, D] : Documents)
        if (D.Dirty)
          return false;
      return !Busy;
    });
  }

public:
  Server(const ServerOptions &O, lsp::MessageHandler &Handler)
      : O(O),
        Publish(Handler.outgoingNotification<lsp::PublishDiagnosticsParams>(
            "textDocument/publishDiagnostics")),
        Worker([this] { work(); }), Completer([this] { complete(); }) {
    Handler.method("initialize", this, &Server::onInitialize);
    Handler.notification("initialized", this, &Server::onInitialized);
    Handler.method("shutdown", this, &Server::onShutdown);
    Handler.notification("textDocument/didOpen", this, &Server::onOpen);
    Handler.notification("textDocument/didChange", this, &Server::onChange);
    Handler.notification("textDocument/didSave", this, &Server::onSave);
    Handler.notification("textDocument/didClose", this, &Server::onClose);
    Handler.method("textDocument/completion", this, &Server::onCompletion);
    Handler.method("textDocument/signatureHelp", this,
                   &Server::onSignatureHelp);
    Handler.method("textDocument/hover", this, &Server::onHover);
    Handler.method("textDocument/definition", this, &Server::onDefinition);
    Handler.method("textDocument/references", this, &Server::onReferences);
    Handler.method("textDocument/documentHighlight", this,
                   &Server::onHighlight);
    Handler.method("textDocument/prepareRename", this,
                   &Server::onPrepareRename);
    Handler.method("textDocument/rename", this, &Server::onRename);
    Handler.method("textDocument/documentSymbol", this, &Server::onSymbols);
    Handler.method("textDocument/codeAction", this, &Server::onCodeAction);
  }
  ~Server() {
    {
      std::lock_guard<std::mutex> Guard(Lock);
      Stop = true;
    }
    Changed.notify_all();
    Worker.join();
    Completer.join();
  }

  void onInitialize(const Opening &P, lsp::Callback<json::Value> Reply) {
    {
      std::lock_guard<std::mutex> Guard(Lock);
      Roots = P.Roots;
    }
    Reply(json::Object{
        {"capabilities",
         json::Object{
             {"textDocumentSync", json::Object{{"openClose", true},
                                               {"change", 1}, // the whole text
                                               {"save", true}}},
             {"completionProvider",
              json::Object{
                  {"triggerCharacters", json::Array{".", ":", "(", ","}}}},
             {"signatureHelpProvider",
              json::Object{{"triggerCharacters", json::Array{"(", ","}}}},
             {"hoverProvider", true},
             {"definitionProvider", true},
             {"referencesProvider", true},
             {"documentHighlightProvider", true},
             {"documentSymbolProvider", true},
             {"codeActionProvider",
              json::Object{{"codeActionKinds",
                            json::Array{"refactor.extract.function"}}}},
             {"renameProvider", json::Object{{"prepareProvider", true}}}}},
        {"serverInfo", json::Object{{"name", "sverd-lsp"}}}});
  }
  void onInitialized(const lsp::NoParams &) {}
  void onShutdown(const lsp::NoParams &, lsp::Callback<std::nullptr_t> Reply) {
    Reply(nullptr);
  }

  void onOpen(const lsp::DidOpenTextDocumentParams &P) {
    std::unique_lock<std::mutex> L(Lock);
    Document &D = Documents[P.textDocument.uri.file().str()];
    D.URI = P.textDocument.uri;
    D.Text = P.textDocument.text;
    D.Version = P.textDocument.version;
    touch(D.URI.file(), /*Wait=*/false);
    settle(L);
  }
  void onChange(const lsp::DidChangeTextDocumentParams &P) {
    std::unique_lock<std::mutex> L(Lock);
    auto It = Documents.find(P.textDocument.uri.file().str());
    if (It == Documents.end() || P.contentChanges.empty())
      return;
    It->second.Text = P.contentChanges.back().text;
    It->second.Version = P.textDocument.version;
    touch(It->first, /*Wait=*/true);
    settle(L);
  }
  void onSave(const lsp::DidSaveTextDocumentParams &P) {
    std::unique_lock<std::mutex> L(Lock);
    touch(P.textDocument.uri.file(), /*Wait=*/false);
    settle(L);
  }
  void onCompletion(const PlaceParams &P, lsp::Callback<json::Value> Reply) {
    // `:` asks for it, and only `::` has something after it.
    if (P.Trigger == ":") {
      std::lock_guard<std::mutex> Guard(Lock);
      auto It = Documents.find(P.textDocument.uri.file().str());
      if (It != Documents.end() &&
          !StringRef(It->second.Text)
               .take_front(offsetOf(It->second.Text, P.position.line,
                                    P.position.character))
               .ends_with("::"))
        return Reply(completionList(json::Array(), true));
    }
    ask("completion", P,
        [Reply = std::move(Reply)](std::optional<json::Value> Found) mutable {
          // Nothing when the analysis fails: asked again at the next letter.
          // The arguments a call takes are not all the names there are: asked
          // again too, as when there is nothing to say of a call: an editor
          // that has a whole list keeps it for the letters that follow.
          bool Known = Found && Found->getAsArray();
          bool Partial = !Known || Found->getAsArray()->empty();
          if (Known)
            for (const json::Value &Item : *Found->getAsArray())
              if (const json::Object *O = Item.getAsObject())
                Partial |= O->getBoolean("argument").value_or(false);
          Reply(completionList(
              Known ? std::move(*Found) : json::Value(json::Array()), Partial));
        });
  }
  void onSignatureHelp(const PlaceParams &P, lsp::Callback<json::Value> Reply) {
    ask("signatureHelp", P,
        [Reply = std::move(Reply)](std::optional<json::Value> Found) mutable {
          Reply(Found ? std::move(*Found) : json::Value(nullptr));
        });
  }
  void onHover(const PlaceParams &P, lsp::Callback<json::Value> Reply) {
    ask("hover", P,
        [Reply = std::move(Reply)](std::optional<json::Value> Found) mutable {
          const json::Object *O = Found ? Found->getAsObject() : nullptr;
          StringRef Text = O ? O->getString("text").value_or("") : "";
          if (Text.empty())
            return Reply(json::Value(nullptr));
          Reply(json::Object{{"contents", markdown(Text)}});
        });
  }
  void onDefinition(const PlaceParams &P, lsp::Callback<json::Value> Reply) {
    ask("definition", P,
        [Reply = std::move(Reply)](std::optional<json::Value> Found) mutable {
          json::Object *O = Found ? Found->getAsObject() : nullptr;
          json::Array *Places = O ? O->getArray("places") : nullptr;
          if (!Places || Places->empty())
            return Reply(json::Value(nullptr));
          Reply(json::Value(std::move(*Places)));
        });
  }
  void onReferences(const PlaceParams &P, lsp::Callback<json::Value> Reply) {
    ask("references", P, orNull(std::move(Reply)));
  }
  void onHighlight(const PlaceParams &P, lsp::Callback<json::Value> Reply) {
    ask("documentHighlight", P, orNull(std::move(Reply)));
  }
  void onPrepareRename(const PlaceParams &P, lsp::Callback<json::Value> Reply) {
    ask("prepareRename", P, orWhyNot(std::move(Reply)));
  }
  void onRename(const PlaceParams &P, lsp::Callback<json::Value> Reply) {
    ask("rename", P, orWhyNot(std::move(Reply)));
  }
  void onCodeAction(const SelectionParams &P,
                    lsp::Callback<json::Value> Reply) {
    bool Wanted = P.Only.empty();
    for (StringRef K : P.Only)
      Wanted |= K.empty() || K == "refactor" || K == "refactor.extract" ||
                K == "refactor.extract.function";
    if (!Wanted || P.position == P.End)
      return Reply(json::Value(json::Array()));
    ask("codeAction", P, orNull(std::move(Reply)));
  }
  void onSymbols(const lsp::DocumentSymbolParams &P,
                 lsp::Callback<json::Value> Reply) {
    std::string Text;
    {
      std::lock_guard<std::mutex> Guard(Lock);
      auto It = Documents.find(P.textDocument.uri.file().str());
      if (It == Documents.end())
        return Reply(json::Value(nullptr));
      Text = It->second.Text;
    }
    Lines L(Text);
    Reply(json::Value(L.symbols(symbolsOf(Text))));
  }
  void onClose(const lsp::DidCloseTextDocumentParams &P) {
    std::unique_lock<std::mutex> L(Lock);
    auto It = Documents.find(P.textDocument.uri.file().str());
    if (It == Documents.end())
      return;
    lsp::PublishDiagnosticsParams None(It->second.URI, It->second.Version);
    Documents.erase(It);
    // After what the worker may be about to say of this file.
    ++Generation;
    Changed.wait(L, [&] { return !Busy; });
    L.unlock();
    Publish(None);
    L.lock();
    touch("", /*Wait=*/false);
    settle(L);
  }
};

int usage() {
  llvm::errs() << "usage: sverd-lsp [-I <dir>]...\n"
                  "The language server of Sverd, started by an editor: it "
                  "speaks LSP on its standard input and output.\n";
  return 1;
}

} // namespace

int main(int Argc, char **Argv) {
  static int Anchor;
  ServerOptions O;
  for (int I = 1; I < Argc; ++I) {
    StringRef Arg = Argv[I];
    if (Arg == "--check")
      return runCheck(Argv[0]);
    if (Arg == "--lit-test")
      O.LitTest = true;
    else if (Arg == "--stdio")
      ; // what it always does; some clients add it
    else if (Arg == "-I" && I + 1 < Argc)
      O.ImportDirs.push_back(Argv[++I]);
    else if (Arg.starts_with("-I") && Arg.size() > 2)
      O.ImportDirs.push_back(Arg.drop_front(2).str());
    else
      return usage();
  }
  O.Program = llvm::sys::fs::getMainExecutable(Argv[0], &Anchor);
  lsp::JSONTransport Transport(stdin, llvm::outs(),
                               O.LitTest ? lsp::JSONStreamStyle::Delimited
                                         : lsp::JSONStreamStyle::Standard,
                               /*PrettyOutput=*/O.LitTest);
  lsp::MessageHandler Handler(Transport);
  Server S(O, Handler);
  if (llvm::Error Error = Transport.run(Handler)) {
    llvm::errs() << "sverd-lsp: " << llvm::toString(std::move(Error)) << '\n';
    return 1;
  }
  return 0;
}
