//===- main.cpp - The language server of Sverd (plan §9, M9) --------------===//
//
// LSP on the standard input and output. A file is checked by the phases of
// `sverdc`, in another process (`sverd-lsp --check`): an error of the
// compiler on a program half written stops that process, not the server.
//
//===----------------------------------------------------------------------===//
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

/// The place of \p Loc, when it is in a file an editor can open.
std::optional<lsp::Location> locationOf(const SourceManager &SM,
                                        SourceLoc Loc) {
  if (!Loc.isValid() || Loc.isPrelude())
    return std::nullopt;
  std::string Path = realPath(SM.getFilename(Loc));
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

void describe(const std::vector<Completion> &Found, llvm::raw_ostream &OS) {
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
    json::Object Item{{"label", C.Name},
                      {"kind", static_cast<int>(KindOf(C.K))},
                      {"sortText", std::to_string(C.Rank) + C.Name}};
    std::string Detail = C.Detail;
    if (size_t N = C.Overloads.size())
      Detail +=
          " (+" + std::to_string(N) + (N == 1 ? " overload)" : " overloads)");
    if (!Detail.empty())
      Item["detail"] = json::fixUTF8(Detail);
    if (!C.Doc.empty())
      Item["documentation"] =
          json::Object{{"kind", "markdown"}, {"value", json::fixUTF8(C.Doc)}};
    A.push_back(std::move(Item));
  }
  OS << json::Value(std::move(A));
}

/// Reads a request on the standard input, writes the diagnostics, or the
/// names that can be at the place it gives.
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
  std::string Error;
  bool Ok;
  if (const json::Object *At = Request->getObject("complete")) {
    std::vector<Completion> Found;
    auto Text = R.Open.find(realPath(R.Path));
    size_t Offset =
        Text == R.Open.end()
            ? 0
            : offsetOf(Text->second, At->getInteger("line").value_or(0),
                       At->getInteger("character").value_or(0));
    Ok = completeFile(R, Offset, Argv0, Error, Found);
    if (Ok)
      describe(Found, llvm::outs());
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
  /// The last completion asked for, which makes one before it useless.
  struct Asked {
    std::string Request;
    lsp::Callback<json::Value> Reply;
  };
  std::optional<Asked> Pending;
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

  void complete() {
    std::unique_lock<std::mutex> L(Lock);
    for (;;) {
      Changed.wait(L, [&] { return Stop || Pending; });
      if (Stop)
        return;
      Asked Now = std::move(*Pending);
      Pending.reset();
      Completing = true;
      L.unlock();
      std::string Failure;
      std::optional<json::Value> Found = check(
          Now.Request,
          [&] {
            std::lock_guard<std::mutex> Guard(Lock);
            return Stop || Pending;
          },
          Failure);
      if (!Failure.empty())
        lsp::Logger::error("completion: {0}", Failure);
      // Nothing when the analysis fails: asked again at the next letter.
      bool Known = Found && Found->getAsArray();
      Now.Reply(completionList(
          Known ? std::move(*Found) : json::Value(json::Array()), !Known));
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

  void onInitialize(const lsp::InitializeParams &,
                    lsp::Callback<json::Value> Reply) {
    Reply(json::Object{
        {"capabilities",
         json::Object{
             {"textDocumentSync", json::Object{{"openClose", true},
                                               {"change", 1}, // the whole text
                                               {"save", true}}},
             {"completionProvider",
              json::Object{{"triggerCharacters", json::Array{".", ":"}}}}}},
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
  void onCompletion(const lsp::CompletionParams &P,
                    lsp::Callback<json::Value> Reply) {
    std::unique_lock<std::mutex> L(Lock);
    auto It = Documents.find(P.textDocument.uri.file().str());
    if (It == Documents.end())
      return Reply(completionList(json::Array(), false));
    // `:` asks for it, and only `::` has something after it.
    StringRef Text = It->second.Text;
    size_t At = offsetOf(Text, P.position.line, P.position.character);
    if (P.context.triggerCharacter == ":" &&
        !Text.take_front(At).ends_with("::"))
      return Reply(completionList(json::Array(), false));
    json::Object Request = requestFor(It->first);
    Request["complete"] = json::Object{{"line", P.position.line},
                                       {"character", P.position.character}};
    std::optional<Asked> Before = std::move(Pending);
    Pending.emplace();
    llvm::raw_string_ostream(Pending->Request)
        << json::Value(std::move(Request));
    Pending->Reply = std::move(Reply);
    Changed.notify_all();
    if (O.LitTest) // the answers come in the order of the questions
      Changed.wait(L, [&] { return !Pending && !Completing; });
    L.unlock();
    if (Before)
      Before->Reply(completionList(json::Array(), true));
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
