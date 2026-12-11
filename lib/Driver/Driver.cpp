#include "sverd/Driver/Driver.h"
#include "sverd/AST/ASTContext.h"
#include "sverd/CodeGen/CodeGen.h"
#include "sverd/HIR/HIR.h"
#include "sverd/Lex/Lexer.h"
#include "sverd/Lower/ASTToHIR.h"
#include "sverd/Lower/Monomorphize.h"
#include "sverd/Parse/Parser.h"
#include "sverd/Sema/Sema.h"
#include "llvm/ADT/StringExtras.h"
#include "llvm/ADT/StringSwitch.h"
#include "llvm/Analysis/TargetLibraryInfo.h"
#include "llvm/IR/LegacyPassManager.h"
#include "llvm/IR/SystemLibraries.h"
#include "llvm/IR/Verifier.h"
#include "llvm/MC/TargetRegistry.h"
#include "llvm/Passes/PassBuilder.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/Support/Path.h"
#include "llvm/Support/Program.h"
#include "llvm/Support/Regex.h"
#include "llvm/Support/TargetSelect.h"
#include "llvm/Support/ToolOutputFile.h"
#include "llvm/TargetParser/Host.h"

using namespace sverd;
using llvm::StringRef;

namespace {

enum class Action { EmitAST, EmitHIR, EmitLLVM, EmitAsm, EmitObject, Link };

struct Options {
  std::string Input;
  std::string Output;
  Action Act = Action::Link;
  unsigned OptLevel = 2;
  std::string March;
  bool Verify = false;
  bool Prelude = true;
  bool WarnTemporary = false;
  bool WarnArrayCopy = false;
  /// `-I dir`: where an imported module is looked for, after the
  /// directory of the file that imports it.
  std::vector<std::string> ImportDirs;
  /// `-fveclib=`: where the vector variants of `exp`, `log`, `sin`... are
  /// (plan §6.2).
  llvm::VectorLibrary VecLib = llvm::VectorLibrary::NoLibrary;
  /// -1: follow the optimisation level (on at -O0).
  int Checks = -1;
  LowerOptions Lower;
  CodeGenOptions CG;
};

/// What the language declares in every unit (plan §3.12): the two enums a
/// function that can fail returns, and the least to use them.
const char *const PreludeSource = R"sverd(
pub enum Option<T> { None, Some(T) }
pub enum Result<T, E> { Ok(T), Err(E) }

[[pure]] fn is_some<T>(o: &Option<T>) -> bool {
    match o {
        Option::Some(_) => { return true; }
        Option::None => { return false; }
    }
}
[[pure]] fn is_none<T>(o: &Option<T>) -> bool {
    match o {
        Option::Some(_) => { return false; }
        Option::None => { return true; }
    }
}
fn unwrap<T>(o: Option<T>) -> T {
    match o {
        Option::Some(x) => { return x; }
        Option::None => { panic("unwrap of an Option that is None"); }
    }
}
fn unwrap_or<T>(o: Option<T>, other: T) -> T {
    match o {
        Option::Some(x) => { return x; }
        Option::None => { return other; }
    }
}
[[pure]] fn is_ok<T, E>(r: &Result<T, E>) -> bool {
    match r {
        Result::Ok(_) => { return true; }
        Result::Err(_) => { return false; }
    }
}
[[pure]] fn is_err<T, E>(r: &Result<T, E>) -> bool {
    match r {
        Result::Ok(_) => { return false; }
        Result::Err(_) => { return true; }
    }
}
fn unwrap<T, E>(r: Result<T, E>) -> T {
    match r {
        Result::Ok(x) => { return x; }
        Result::Err(_) => { panic("unwrap of a Result that is Err"); }
    }
}
)sverd";

const char *const Usage =
    "usage: sverdc [options] <file.sverd>\n"
    "\n"
    "  -o <file>           output file ('-' for standard output)\n"
    "  -c                  compile to an object file, do not link\n"
    "  -S                  compile to assembly\n"
    "  --emit-ast          print the syntax tree and stop\n"
    "  --emit-hir          print the HIR and stop\n"
    "  --emit-llvm         print the LLVM IR, after optimisation at the\n"
    "                      requested level\n"
    "  -O0 -O1 -O2 -O3     optimisation level (default: -O2)\n"
    "  -march=<cpu>        target CPU; 'native' for this machine (default:\n"
    "                      the generic baseline of the target)\n"
    "  -ffp-contract=on|off  allow fused multiply-add (default: on)\n"
    "  -fveclib=<lib>      vector math library, so that a loop calling exp,\n"
    "                      log, sin... vectorises: none (default), libmvec,\n"
    "                      SVML, AMDLIBM, SLEEF, ArmPL, MASSV, Accelerate,\n"
    "                      Darwin_libsystem_m\n"
    "  -fchecks, -fno-checks  debug checks: array bounds, integer overflow,\n"
    "                      division by zero (default: on at -O0 only)\n"
    "  -Wtemporary         warn when an array assignment needs a temporary\n"
    "  -I <dir>            look for imported modules in <dir> too\n"
    "  -Warray-copy        warn when 'a = b' copies every element of an array\n"
    "  -fno-prelude        do not declare 'Option', 'Result' and their\n"
    "                      functions\n"
    "  -fcheck-alias       check at run time, on entry to each function,\n"
    "                      that its reference parameters do not overlap\n"
    "  -fno-assert         remove the calls to assert\n"
    "  -g                  emit debug information (source lines)\n"
    "  -fno-noalias        do not tell LLVM that reference parameters do\n"
    "                      not alias\n"
    "  --verify            check diagnostics against 'expected-error'\n"
    "                      comments instead of printing them\n"
    "  --version, --help\n";

bool parseArgs(int Argc, const char *const *Argv, Options &O, int &Exit) {
  auto Fail = [&](const llvm::Twine &Message) {
    llvm::errs() << "sverdc: error: " << Message << '\n';
    Exit = 2;
    return false;
  };
  for (int I = 1; I < Argc; ++I) {
    StringRef A = Argv[I];
    if (A == "--help" || A == "-h") {
      llvm::outs() << Usage;
      Exit = 0;
      return false;
    }
    if (A == "--version") {
      llvm::outs() << "sverdc 0.1 (M0), LLVM " << SVERD_LLVM_MAJOR << '\n';
      Exit = 0;
      return false;
    }
    if (A == "-o") {
      if (++I == Argc)
        return Fail("missing file name after '-o'");
      O.Output = Argv[I];
    } else if (A == "-c") {
      O.Act = Action::EmitObject;
    } else if (A == "-S") {
      O.Act = Action::EmitAsm;
    } else if (A == "--emit-ast") {
      O.Act = Action::EmitAST;
    } else if (A == "--emit-hir") {
      O.Act = Action::EmitHIR;
    } else if (A == "--emit-llvm") {
      O.Act = Action::EmitLLVM;
    } else if (A == "-O0" || A == "-O1" || A == "-O2" || A == "-O3") {
      O.OptLevel = A[2] - '0';
    } else if (A.consume_front("-march=") || A.consume_front("-mcpu=")) {
      O.March = A.str();
    } else if (A.consume_front("-fveclib=")) {
      using VL = llvm::VectorLibrary;
      auto Lib = llvm::StringSwitch<std::optional<VL>>(A)
                     .Case("none", VL::NoLibrary)
                     .Case("libmvec", VL::LIBMVEC)
                     .Case("SVML", VL::SVML)
                     .Case("AMDLIBM", VL::AMDLIBM)
                     .Case("SLEEF", VL::SLEEFGNUABI)
                     .Case("ArmPL", VL::ArmPL)
                     .Case("MASSV", VL::MASSV)
                     .Case("Accelerate", VL::Accelerate)
                     .Case("Darwin_libsystem_m", VL::DarwinLibSystemM)
                     .Default(std::nullopt);
      if (!Lib)
        return Fail("unknown vector library '" + A + "' in -fveclib=");
      O.VecLib = *Lib;
    } else if (A == "-ffp-contract=on" || A == "-ffp-contract=off") {
      O.CG.FPContract = A.ends_with("on");
    } else if (A == "-g") {
      O.CG.DebugInfo = true;
    } else if (A == "-fno-noalias") {
      O.CG.NoAlias = false;
    } else if (A == "-fchecks" || A == "-fno-checks") {
      O.Checks = A == "-fchecks";
    } else if (A == "-Wtemporary") {
      O.WarnTemporary = true;
    } else if (A == "-Warray-copy") {
      O.WarnArrayCopy = true;
    } else if (A == "-I") {
      if (++I == Argc)
        return Fail("'-I' needs a directory");
      O.ImportDirs.push_back(Argv[I]);
    } else if (A.starts_with("-I")) {
      O.ImportDirs.push_back(A.substr(2).str());
    } else if (A == "-fno-prelude") {
      O.Prelude = false;
    } else if (A == "-fcheck-alias") {
      O.Lower.CheckAlias = true;
    } else if (A == "-fassert" || A == "-fno-assert") {
      O.Lower.Asserts = A == "-fassert";
    } else if (A == "--verify") {
      O.Verify = true;
    } else if (A.starts_with("-") && A != "-") {
      return Fail("unknown option '" + A + "'");
    } else if (!O.Input.empty()) {
      return Fail("more than one input file");
    } else {
      O.Input = A.str();
    }
  }
  if (O.Input.empty())
    return Fail("no input file");
  O.Lower.Checks = O.Checks < 0 ? O.OptLevel == 0 : O.Checks != 0;
  return true;
}

/// `--verify`: every diagnostic must be announced by a comment on its line,
///   // expected-error {{text}}
///   // expected-error@+1 {{text}}    on the next line
///   // expected-note 2 {{text}}      twice
/// and every such comment must be matched by a diagnostic.
int verifyDiagnostics(const SourceManager &SM, const DiagnosticEngine &Diags) {
  struct Expected {
    unsigned Line;
    DiagLevel Level;
    std::string Text;
    bool Matched = false;
  };
  std::vector<Expected> Expectations;
  llvm::Regex Pattern("expected-(error|warning|note)(@([+-][0-9]+))? "
                      "*([0-9]+)? *\\{\\{(.*)\\}\\}");
  for (unsigned Line = 1; Line <= SM.getNumLines(); ++Line) {
    StringRef Text = SM.getLineText(Line);
    size_t Comment = Text.find("//");
    if (Comment == StringRef::npos)
      continue;
    StringRef Rest = Text.substr(Comment);
    // Several expectations may share a line.
    for (;;) {
      size_t Next = Rest.find("expected-");
      if (Next == StringRef::npos)
        break;
      Rest = Rest.substr(Next);
      size_t End = Rest.find("}}");
      if (End == StringRef::npos)
        break;
      StringRef One = Rest.substr(0, End + 2);
      Rest = Rest.substr(End + 2);
      llvm::SmallVector<StringRef, 6> Groups;
      if (!Pattern.match(One, &Groups))
        continue;
      Expected E;
      E.Level = Groups[1] == "error"     ? DiagLevel::Error
                : Groups[1] == "warning" ? DiagLevel::Warning
                                         : DiagLevel::Note;
      int Offset = 0;
      if (!Groups[3].empty())
        Groups[3].getAsInteger(10, Offset);
      E.Line = Line + Offset;
      E.Text = Groups[5].str();
      unsigned Count = 1;
      if (!Groups[4].empty())
        Groups[4].getAsInteger(10, Count);
      Expectations.insert(Expectations.end(), Count, E);
    }
  }

  bool Ok = true;
  for (const Diagnostic &D : Diags.getDiagnostics()) {
    // A diagnostic in the prelude is on no line of the file. A note there
    // only says where a function of the language is.
    if (D.Loc.isPrelude() && D.Level == DiagLevel::Note)
      continue;
    unsigned Line = D.Loc.isPrelude() ? 0 : SM.getLineCol(D.Loc).Line;
    bool Found = false;
    // The comments read are those of the file compiled.
    if (!D.Loc.isPrelude() && D.Loc.isValid() && !SM.isInMainFile(D.Loc)) {
      // A note there says where a declaration of the module is.
      if (D.Level == DiagLevel::Note)
        continue;
      llvm::errs() << SM.getFilename(D.Loc) << ':' << Line
                   << ": unexpected diagnostic: " << D.Message << '\n';
      Ok = false;
      continue;
    }
    for (Expected &E : Expectations) {
      if (E.Matched || E.Line != Line || E.Level != D.Level ||
          !StringRef(D.Message).contains(E.Text))
        continue;
      E.Matched = Found = true;
      break;
    }
    if (!Found) {
      llvm::errs() << SM.getFilename() << ':' << Line
                   << ": unexpected diagnostic: " << D.Message << '\n';
      Ok = false;
    }
  }
  for (const Expected &E : Expectations) {
    if (E.Matched)
      continue;
    llvm::errs() << SM.getFilename() << ':' << E.Line
                 << ": expected diagnostic not produced: " << E.Text << '\n';
    Ok = false;
  }
  return Ok ? 0 : 1;
}

/// How many declarations of each kind a unit has: those after a mark are
/// the ones of the file parsed since.
struct UnitMark {
  size_t Concepts, Impls, Consts, Structs, Enums, Functions;
  explicit UnitMark(const TranslationUnit &TU)
      : Concepts(TU.Concepts.size()), Impls(TU.ConceptImpls.size()),
        Consts(TU.Consts.size()), Structs(TU.Structs.size()),
        Enums(TU.Enums.size()), Functions(TU.Functions.size()) {}
  void tag(TranslationUnit &TU, const ModuleInfo *M) const {
    for (size_t I = Concepts; I != TU.Concepts.size(); ++I)
      TU.Concepts[I]->Module = M;
    for (size_t I = Impls; I != TU.ConceptImpls.size(); ++I)
      TU.ConceptImpls[I]->Module = M;
    for (size_t I = Consts; I != TU.Consts.size(); ++I)
      TU.Consts[I]->Module = M;
    for (size_t I = Structs; I != TU.Structs.size(); ++I)
      TU.Structs[I]->Module = M;
    for (size_t I = Enums; I != TU.Enums.size(); ++I)
      TU.Enums[I]->Module = M;
    for (size_t I = Functions; I != TU.Functions.size(); ++I)
      TU.Functions[I]->Module = M;
  }
};

std::string defaultModuleName(StringRef Path);

/// Reads the modules \p M imports, and those they import (plan §3.14): a
/// module `foo` is the file `foo.sverd`, next to the file that imports it
/// or in a directory given with `-I`. Their declarations join the unit.
class ModuleLoader {
  SourceManager &SM;
  DiagnosticEngine &Diags;
  ASTContext &Ctx;
  TranslationUnit &TU;
  const Options &O;
  struct Loaded {
    std::string Path;
    ModuleInfo *Module;
    bool Done;
  };
  std::vector<Loaded> Files;

  std::string find(StringRef Name, StringRef From) const {
    std::vector<std::string> Dirs = {llvm::sys::path::parent_path(From).str()};
    Dirs.insert(Dirs.end(), O.ImportDirs.begin(), O.ImportDirs.end());
    for (const std::string &Dir : Dirs) {
      llvm::SmallString<256> Path(Dir);
      llvm::sys::path::append(Path, Name + ".sverd");
      if (llvm::sys::fs::exists(Path))
        return std::string(Path);
    }
    return {};
  }

  static std::string real(StringRef Path) {
    llvm::SmallString<256> Real;
    if (llvm::sys::fs::real_path(Path, Real))
      return Path.str();
    return std::string(Real);
  }

public:
  ModuleLoader(SourceManager &SM, DiagnosticEngine &Diags, ASTContext &Ctx,
               TranslationUnit &TU, const Options &O)
      : SM(SM), Diags(Diags), Ctx(Ctx), TU(TU), O(O) {}

  /// \p M, read from \p Path, has its imports in TU.Imports.
  void load(ModuleInfo *M, StringRef Path) {
    size_t Self = Files.size();
    Files.push_back({real(Path), M, false});
    M->Imports = std::move(TU.Imports);
    TU.Imports.clear();
    TU.Modules.push_back(M);
    for (ModuleInfo::Import &I : M->Imports) {
      for (const ModuleInfo::Import &J : M->Imports)
        if (&J != &I && J.Module && J.Name == I.Name)
          Diags.error(I.Loc, "module '" + I.Name + "' is imported twice");
      std::string Found = find(I.Name, Path);
      if (Found.empty()) {
        Diags.error(I.Loc, "cannot find the module '" + I.Name +
                               "': no file '" + I.Name +
                               ".sverd' next to this one or in a "
                               "directory given with '-I'");
        continue;
      }
      std::string Real = real(Found);
      bool Known = false;
      for (size_t K = 0; K != Files.size(); ++K) {
        if (Files[K].Path != Real)
          continue;
        Known = true;
        if (!Files[K].Done)
          Diags.error(I.Loc, "the import of '" + I.Name +
                                 "' is circular: that module imports this "
                                 "one, directly or not");
        else
          I.Module = Files[K].Module;
      }
      if (Known)
        continue;
      auto Buffer = llvm::MemoryBuffer::getFile(Found, /*IsText=*/true);
      if (!Buffer) {
        Diags.error(I.Loc, "cannot read '" + Found +
                               "': " + Buffer.getError().message());
        continue;
      }
      uint32_t Base = SM.addFile(Found, (*Buffer)->getBuffer().str());
      UnitMark Mark(TU);
      StringRef Saved = TU.ModuleName;
      TU.ModuleName = Ctx.intern(defaultModuleName(Found));
      Lexer Lex(SM, Diags, Base);
      Parser(Lex, Ctx, Diags).parseInto(TU);
      auto *Sub = Ctx.make<ModuleInfo>();
      Sub->Name = TU.ModuleName;
      TU.ModuleName = Saved;
      Mark.tag(TU, Sub);
      if (Sub->Name != I.Name)
        Diags.error(I.Loc, "the file '" + Found + "' declares the module '" +
                               Sub->Name + "', not '" + I.Name + "'");
      for (const ModuleInfo *Other : TU.Modules)
        if (Other->Name == Sub->Name)
          Diags.error(I.Loc, "two modules of the program are named '" +
                                 Sub->Name + "'");
      for (size_t F = Mark.Functions; F != TU.Functions.size(); ++F)
        if (TU.Functions[F]->Name == "main" && !TU.Functions[F]->ImplOf)
          Diags.error(TU.Functions[F]->Loc,
                      "an imported module cannot define 'main'");
      I.Module = Sub;
      load(Sub, Found);
    }
    Files[Self].Done = true;
  }
};

std::string defaultModuleName(StringRef Path) {
  std::string Name = llvm::sys::path::stem(Path).str();
  for (char &C : Name)
    if (!llvm::isAlnum(C) && C != '_')
      C = '_';
  if (Name.empty() || llvm::isDigit(Name[0]))
    Name.insert(Name.begin(), '_');
  return Name;
}

std::unique_ptr<llvm::TargetMachine> createTargetMachine(Options &O) {
  llvm::InitializeNativeTarget();
  llvm::InitializeNativeTargetAsmPrinter();
  llvm::InitializeNativeTargetAsmParser();

  llvm::Triple TT(llvm::sys::getDefaultTargetTriple());
  std::string Error;
  const llvm::Target *T = llvm::TargetRegistry::lookupTarget(TT, Error);
  if (!T) {
    llvm::errs() << "sverdc: error: " << Error << '\n';
    return nullptr;
  }
  // Without -march, target the generic baseline so the binary runs anywhere.
  if (O.March == "native") {
    O.CG.CPU = llvm::sys::getHostCPUName().str();
    std::vector<std::string> Features;
    for (const auto &F : llvm::sys::getHostCPUFeatures())
      Features.push_back((F.second ? "+" : "-") + F.first().str());
    std::sort(Features.begin(), Features.end());
    O.CG.Features = llvm::join(Features, ",");
  } else if (!O.March.empty()) {
    O.CG.CPU = O.March;
  } else {
    O.CG.CPU = TT.isX86() ? "x86-64" : "generic";
  }
  llvm::CodeGenOptLevel Level = O.OptLevel == 0   ? llvm::CodeGenOptLevel::None
                                : O.OptLevel == 1 ? llvm::CodeGenOptLevel::Less
                                : O.OptLevel == 2
                                    ? llvm::CodeGenOptLevel::Default
                                    : llvm::CodeGenOptLevel::Aggressive;
  return std::unique_ptr<llvm::TargetMachine>(
      T->createTargetMachine(TT, O.CG.CPU, O.CG.Features, llvm::TargetOptions(),
                             llvm::Reloc::PIC_, std::nullopt, Level));
}

void optimize(llvm::Module &M, llvm::TargetMachine &TM, unsigned OptLevel,
              llvm::VectorLibrary VecLib) {
  llvm::PassBuilder PB(&TM);
  llvm::LoopAnalysisManager LAM;
  llvm::FunctionAnalysisManager FAM;
  llvm::CGSCCAnalysisManager CGAM;
  llvm::ModuleAnalysisManager MAM;
  llvm::TargetLibraryInfoImpl TLII(TM.getTargetTriple(), VecLib);
  FAM.registerPass([&] { return llvm::TargetLibraryAnalysis(TLII); });
  PB.registerModuleAnalyses(MAM);
  PB.registerCGSCCAnalyses(CGAM);
  PB.registerFunctionAnalyses(FAM);
  PB.registerLoopAnalyses(LAM);
  PB.crossRegisterProxies(LAM, FAM, CGAM, MAM);

  llvm::ModulePassManager MPM;
  if (OptLevel == 0) {
    MPM = PB.buildO0DefaultPipeline(llvm::OptimizationLevel::O0);
  } else {
    llvm::OptimizationLevel Level = OptLevel == 1 ? llvm::OptimizationLevel::O1
                                    : OptLevel == 2
                                        ? llvm::OptimizationLevel::O2
                                        : llvm::OptimizationLevel::O3;
    MPM = PB.buildPerModuleDefaultPipeline(Level);
  }
  MPM.run(M, MAM);
}

bool emitFile(llvm::Module &M, llvm::TargetMachine &TM, StringRef Path,
              llvm::CodeGenFileType Type, llvm::VectorLibrary VecLib) {
  std::error_code EC;
  llvm::ToolOutputFile Out(Path, EC, llvm::sys::fs::OF_None);
  if (EC) {
    llvm::errs() << "sverdc: error: cannot write '" << Path
                 << "': " << EC.message() << '\n';
    return false;
  }
  llvm::legacy::PassManager PM;
  // The back end replaces what is left of the vector intrinsics.
  PM.add(new llvm::TargetLibraryInfoWrapperPass(
      llvm::TargetLibraryInfoImpl(TM.getTargetTriple(), VecLib)));
  if (TM.addPassesToEmitFile(PM, Out.os(), nullptr, Type)) {
    llvm::errs() << "sverdc: error: the target cannot emit this file type\n";
    return false;
  }
  PM.run(M);
  Out.keep();
  return true;
}

/// Prints to the file named by `-o`, or to standard output.
bool printTo(StringRef Path,
             llvm::function_ref<void(llvm::raw_ostream &)> Print) {
  if (Path.empty() || Path == "-") {
    Print(llvm::outs());
    return true;
  }
  std::error_code EC;
  llvm::raw_fd_ostream OS(Path, EC);
  if (EC) {
    llvm::errs() << "sverdc: error: cannot write '" << Path
                 << "': " << EC.message() << '\n';
    return false;
  }
  Print(OS);
  return true;
}

/// The runtime library sits next to the compiler, or in ../lib once
/// installed.
std::string findRuntime(const char *Argv0) {
  static int Anchor;
  std::string Exe = llvm::sys::fs::getMainExecutable(Argv0, &Anchor);
  llvm::StringRef Dir = llvm::sys::path::parent_path(Exe);
  for (const char *Rel : {"libsverd_rt.a", "../lib/libsverd_rt.a"}) {
    llvm::SmallString<256> Path(Dir);
    llvm::sys::path::append(Path, Rel);
    if (llvm::sys::fs::exists(Path))
      return std::string(Path);
  }
  return "";
}

int link(StringRef Object, StringRef Output, const char *Argv0,
         llvm::VectorLibrary VecLib) {
  std::string Runtime = findRuntime(Argv0);
  if (Runtime.empty()) {
    llvm::errs() << "sverdc: error: runtime library libsverd_rt.a not found "
                    "next to the compiler\n";
    return 1;
  }
  // The system C compiler knows the startup files and the C library.
  std::string Linker;
  for (const char *Name : {"cc", "clang", "gcc"}) {
    if (auto Path = llvm::sys::findProgramByName(Name)) {
      Linker = *Path;
      break;
    }
  }
  if (Linker.empty()) {
    llvm::errs() << "sverdc: error: no C compiler found to link with\n";
    return 1;
  }
  std::vector<StringRef> Args = {Linker, Object, Runtime, "-o", Output};
  // The other libraries are not part of the system: the user links them.
  if (VecLib == llvm::VectorLibrary::LIBMVEC)
    Args.push_back("-lmvec");
  Args.push_back("-lm");
  std::string Error;
  int RC =
      llvm::sys::ExecuteAndWait(Linker, Args, std::nullopt, {}, 0, 0, &Error);
  if (RC != 0)
    llvm::errs() << "sverdc: error: linking failed"
                 << (Error.empty() ? "" : ": " + Error) << '\n';
  return RC == 0 ? 0 : 1;
}

} // namespace

int sverd::runDriver(int Argc, const char *const *Argv) {
  Options O;
  int Exit = 0;
  if (!parseArgs(Argc, Argv, O, Exit))
    return Exit;

  auto Buffer = llvm::MemoryBuffer::getFile(O.Input, /*IsText=*/true);
  if (!Buffer) {
    llvm::errs() << "sverdc: error: cannot read '" << O.Input
                 << "': " << Buffer.getError().message() << '\n';
    return 2;
  }
  SourceManager SM(O.Input, (*Buffer)->getBuffer().str());
  DiagnosticEngine Diags(SM, llvm::errs());
  Diags.setQuiet(O.Verify);

  ASTContext Ctx;
  std::string ModuleName = defaultModuleName(O.Input);
  TranslationUnit TU;
  TU.ModuleName = ModuleName;
  if (O.Prelude) {
    SM.setPrelude(PreludeSource);
    Lexer PreludeLex(SM, Diags, Lexer::PreludeTag());
    Parser(PreludeLex, Ctx, Diags).parseItems(TU);
  }
  UnitMark Mark(TU);
  Lexer Lex(SM, Diags);
  Parser P(Lex, Ctx, Diags);
  P.parseInto(TU);
  auto *Root = Ctx.make<ModuleInfo>();
  Root->Name = TU.ModuleName;
  Mark.tag(TU, Root);

  if (O.Act == Action::EmitAST && !O.Verify) {
    if (Diags.hasErrors())
      return 1;
    return printTo(O.Output, [&](llvm::raw_ostream &OS) { printAST(TU, OS); })
               ? 0
               : 1;
  }

  // The modules imported, after `--emit-ast`, which shows one file.
  ModuleLoader(SM, Diags, Ctx, TU, O).load(Root, O.Input);

  // Sema needs a syntactically valid tree.
  if (!Diags.hasErrors()) {
    Sema S(Ctx, Diags);
    S.WarnTemporary = O.WarnTemporary;
    S.WarnArrayCopy = O.WarnArrayCopy;
    S.check(TU);
  }
  // Moves are checked on the HIR, where the destructions are inserted too.
  hir::Module HIR;
  if (!Diags.hasErrors()) {
    HIR = lowerToHIR(TU, Ctx, O.Lower);
    if (monomorphize(HIR, Ctx, Diags) && hir::elaborate(HIR, Ctx, Diags))
      hir::analyzeEffects(HIR, Diags);
  }
  if (O.Verify)
    return verifyDiagnostics(SM, Diags);
  if (Diags.hasErrors())
    return 1;

  if (!hir::verify(HIR, Diags)) {
    llvm::errs() << "sverdc: internal error: invalid HIR; please report it\n";
    return 3;
  }
  if (O.Act == Action::EmitHIR)
    return printTo(O.Output,
                   [&](llvm::raw_ostream &OS) { hir::print(HIR, OS); })
               ? 0
               : 1;

  std::unique_ptr<llvm::TargetMachine> TM = createTargetMachine(O);
  if (!TM)
    return 1;
  llvm::LLVMContext Context;
  std::unique_ptr<llvm::Module> M = generateLLVM(HIR, Context, *TM, O.CG, SM);
  if (llvm::verifyModule(*M, &llvm::errs())) {
    llvm::errs()
        << "sverdc: internal error: invalid LLVM IR; please report it\n";
    return 3;
  }
  optimize(*M, *TM, O.OptLevel, O.VecLib);

  switch (O.Act) {
  case Action::EmitLLVM:
    return printTo(O.Output,
                   [&](llvm::raw_ostream &OS) { M->print(OS, nullptr); })
               ? 0
               : 1;
  case Action::EmitAsm:
  case Action::EmitObject: {
    bool Asm = O.Act == Action::EmitAsm;
    std::string Out = O.Output;
    if (Out.empty()) {
      llvm::SmallString<128> Path(llvm::sys::path::filename(O.Input));
      llvm::sys::path::replace_extension(Path, Asm ? "s" : "o");
      Out = std::string(Path);
    }
    return emitFile(*M, *TM, Out,
                    Asm ? llvm::CodeGenFileType::AssemblyFile
                        : llvm::CodeGenFileType::ObjectFile,
                    O.VecLib)
               ? 0
               : 1;
  }
  case Action::Link: {
    llvm::SmallString<128> Object;
    if (std::error_code EC =
            llvm::sys::fs::createTemporaryFile("sverdc", "o", Object)) {
      llvm::errs() << "sverdc: error: cannot create a temporary file: "
                   << EC.message() << '\n';
      return 1;
    }
    int RC = 1;
    if (emitFile(*M, *TM, Object, llvm::CodeGenFileType::ObjectFile, O.VecLib))
      RC = link(Object, O.Output.empty() ? "a.out" : O.Output, Argv[0],
                O.VecLib);
    llvm::sys::fs::remove(Object);
    return RC;
  }
  default:
    return 0;
  }
}
