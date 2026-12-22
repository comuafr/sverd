#include "sverd/Driver/Driver.h"
#include "Analysis.h"
#include "sverd/AST/ASTContext.h"
#include "sverd/CodeGen/CodeGen.h"
#include "sverd/CodeGen/Interleave.h"
#include "sverd/Driver/CImport.h"
#include "sverd/Driver/Check.h"
#include "sverd/Driver/Version.h"
#include "sverd/HIR/HIR.h"
#include "sverd/Lex/Lexer.h"
#include "sverd/Lower/ASTToHIR.h"
#include "sverd/Lower/Monomorphize.h"
#include "sverd/Parse/Parser.h"
#include "sverd/Sema/Sema.h"
#include "llvm/ADT/StringExtras.h"
#include "llvm/ADT/StringSet.h"
#include "llvm/ADT/StringSwitch.h"
#include "llvm/Analysis/LazyCallGraph.h"
#include "llvm/Analysis/TargetLibraryInfo.h"
#include "llvm/IR/DiagnosticHandler.h"
#include "llvm/IR/DiagnosticInfo.h"
#include "llvm/IR/LegacyPassManager.h"
#include "llvm/IR/PassInstrumentation.h"
#include "llvm/IR/SystemLibraries.h"
#include "llvm/IR/Verifier.h"
#include "llvm/Linker/Linker.h"
#include "llvm/MC/MCSubtargetInfo.h"
#include "llvm/MC/TargetRegistry.h"
#include "llvm/Passes/OptimizationLevel.h"
#include "llvm/Passes/PassBuilder.h"
#include "llvm/Support/CommandLine.h"
#include "llvm/Support/CrashRecoveryContext.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/Support/Path.h"
#include "llvm/Support/Process.h"
#include "llvm/Support/Program.h"
#include "llvm/Support/Regex.h"
#include "llvm/Support/SHA256.h"
#include "llvm/Support/TargetSelect.h"
#include "llvm/Support/ToolOutputFile.h"
#include "llvm/TargetParser/Host.h"
#include "llvm/Transforms/Scalar/DeadStoreElimination.h"
#include "llvm/Transforms/Scalar/EarlyCSE.h"
#include "llvm/Transforms/Scalar/IndVarSimplify.h"
#include "llvm/Transforms/Scalar/LoopPassManager.h"
#include "llvm/Transforms/Scalar/LoopUnrollAndJamPass.h"

using namespace sverd;
using llvm::StringRef;

namespace {

/// What the language declares in every unit (plan §3.12): the two enums a
/// function that can fail returns, and the least to use them.
const char *const PreludeSource = R"sverd(
/// A value that may be absent.
pub enum Option<T> {
    /// No value.
    None,
    /// The value.
    Some(T)
}
/// The value a function computed, or why it could not. `try` takes the
/// value, or returns the error.
pub enum Result<T, E> {
    /// The value.
    Ok(T),
    /// Why there is none.
    Err(E)
}

/// Whether there is a value.
[[pure]] fn is_some<T>(o: &Option<T>) -> bool {
    match o {
        Option::Some(_) => { return true; }
        Option::None => { return false; }
    }
}
/// Whether there is no value.
[[pure]] fn is_none<T>(o: &Option<T>) -> bool {
    match o {
        Option::Some(_) => { return false; }
        Option::None => { return true; }
    }
}
/// The value; a panic when there is none.
fn unwrap<T>(o: Option<T>) -> T {
    match o {
        Option::Some(x) => { return x; }
        Option::None => { panic("unwrap of an Option that is None"); }
    }
}
/// The value, or `other` when there is none.
/// - `other`: What to return when there is none.
fn unwrap_or<T>(o: Option<T>, other: T) -> T {
    match o {
        Option::Some(x) => { return x; }
        Option::None => { return other; }
    }
}
/// What `a` and `b` refer to, exchanged.
/// - `a`: One of the two.
/// - `b`: The other.
fn swap<T>(a: &mut T, b: &mut T) where T: Copy {
    let t = *a;
    *a = *b;
    *b = t;
}
/// Whether it is a value, not an error.
[[pure]] fn is_ok<T, E>(r: &Result<T, E>) -> bool {
    match r {
        Result::Ok(_) => { return true; }
        Result::Err(_) => { return false; }
    }
}
/// Whether it is an error.
[[pure]] fn is_err<T, E>(r: &Result<T, E>) -> bool {
    match r {
        Result::Ok(_) => { return false; }
        Result::Err(_) => { return true; }
    }
}
/// The value; a panic when it is an error.
fn unwrap<T, E>(r: Result<T, E>) -> T {
    match r {
        Result::Ok(x) => { return x; }
        Result::Err(_) => { panic("unwrap of a Result that is Err"); }
    }
}

/// A type with a neutral value for `+`.
pub concept Zero<T> { fn zero() -> T; }
/// A number: it is copied, has a zero, `+` and `*`.
pub concept Numeric<T> requires Copy<T>, Zero<T> {
    fn operator+(a: T, b: T) -> T;
    fn operator*(a: T, b: T) -> T;
}
impl Zero<f64> for f64 { [[pure]] fn zero() -> f64 { return 0.0; } }
impl Zero<f32> for f32 { [[pure]] fn zero() -> f32 { return 0.0; } }
impl Zero<i8> for i8 { [[pure]] fn zero() -> i8 { return 0; } }
impl Zero<i16> for i16 { [[pure]] fn zero() -> i16 { return 0; } }
impl Zero<i32> for i32 { [[pure]] fn zero() -> i32 { return 0; } }
impl Zero<i64> for i64 { [[pure]] fn zero() -> i64 { return 0; } }
impl Zero<isize> for isize { [[pure]] fn zero() -> isize { return 0; } }
impl Zero<u8> for u8 { [[pure]] fn zero() -> u8 { return 0; } }
impl Zero<u16> for u16 { [[pure]] fn zero() -> u16 { return 0; } }
impl Zero<u32> for u32 { [[pure]] fn zero() -> u32 { return 0; } }
impl Zero<u64> for u64 { [[pure]] fn zero() -> u64 { return 0; } }
impl Zero<usize> for usize { [[pure]] fn zero() -> usize { return 0; } }
/// A type with a neutral value for `*`.
pub concept One<T> { fn one() -> T; }
/// A type whose values are ordered by `<`.
pub concept Ordered<T> requires Copy<T> { fn operator<(a: T, b: T) -> bool; }
impl One<f64> for f64 { [[pure]] fn one() -> f64 { return 1.0; } }
impl One<f32> for f32 { [[pure]] fn one() -> f32 { return 1.0; } }
impl One<i8> for i8 { [[pure]] fn one() -> i8 { return 1; } }
impl One<i16> for i16 { [[pure]] fn one() -> i16 { return 1; } }
impl One<i32> for i32 { [[pure]] fn one() -> i32 { return 1; } }
impl One<i64> for i64 { [[pure]] fn one() -> i64 { return 1; } }
impl One<isize> for isize { [[pure]] fn one() -> isize { return 1; } }
impl One<u8> for u8 { [[pure]] fn one() -> u8 { return 1; } }
impl One<u16> for u16 { [[pure]] fn one() -> u16 { return 1; } }
impl One<u32> for u32 { [[pure]] fn one() -> u32 { return 1; } }
impl One<u64> for u64 { [[pure]] fn one() -> u64 { return 1; } }
impl One<usize> for usize { [[pure]] fn one() -> usize { return 1; } }
/// `Zero`, with a `zero()` that a constant can use.
pub concept ConstZero<T> { const fn zero() -> T; }
/// `Numeric`, with operations that a constant can use.
pub concept ConstNumeric<T> requires Copy<T>, ConstZero<T> {
    const fn operator+(a: T, b: T) -> T;
    const fn operator*(a: T, b: T) -> T;
}
impl ConstZero<f64> for f64 { [[pure]] const fn zero() -> f64 { return 0.0; } }
impl ConstZero<f32> for f32 { [[pure]] const fn zero() -> f32 { return 0.0; } }
impl ConstZero<i8> for i8 { [[pure]] const fn zero() -> i8 { return 0; } }
impl ConstZero<i16> for i16 { [[pure]] const fn zero() -> i16 { return 0; } }
impl ConstZero<i32> for i32 { [[pure]] const fn zero() -> i32 { return 0; } }
impl ConstZero<i64> for i64 { [[pure]] const fn zero() -> i64 { return 0; } }
impl ConstZero<isize> for isize { [[pure]] const fn zero() -> isize { return 0; } }
impl ConstZero<u8> for u8 { [[pure]] const fn zero() -> u8 { return 0; } }
impl ConstZero<u16> for u16 { [[pure]] const fn zero() -> u16 { return 0; } }
impl ConstZero<u32> for u32 { [[pure]] const fn zero() -> u32 { return 0; } }
impl ConstZero<u64> for u64 { [[pure]] const fn zero() -> u64 { return 0; } }
impl ConstZero<usize> for usize { [[pure]] const fn zero() -> usize { return 0; } }
)sverd"
#include "Math.inc"
#include "Std.inc"
#include "StdCollections.inc"
    ;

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
    "  -fthreads           run the iterations of 'parallel for' on threads\n"
    "                      (OpenMP runtime; OMP_NUM_THREADS sets how many)\n"
    "  -f[no-]unroll-and-jam  fuse two passes of the outer loop of a pair in\n"
    "                      the inner one, where they write the same\n"
    "                      elements (default: at -O3)\n"
    "  -f[no-]tile         cut into tiles the loop nests that read a block\n"
    "                      of an array again and again, as a product of\n"
    "                      matrices does (experimental; default: off)\n"
    "  -ftile-size=<n>x<bytes>  the tiles of -ftile: iterations of the outer\n"
    "                      loops, bytes of the innermost (default: 64x2048)\n"
    "  -f[no-]interchange  reorder the loops of a 'parallel for' so that the\n"
    "                      innermost walks the first index of its arrays\n"
    "                      (default: at -O3, without the debug checks)\n"
    "  -f[no-]fuse         run a loop nest in the one before it when they\n"
    "                      go over the same elements, as two array\n"
    "                      assignments in a row do (default: at -O3,\n"
    "                      without the debug checks)\n"
    "  -fthreads-min=<n>   fewest iterations that are worth threads, for\n"
    "                      the simplest body; a body that costs more needs\n"
    "                      fewer (default: 1000)\n"
    "  -fveclib=<lib>      vector math library, so that a loop calling exp,\n"
    "                      log, sin... vectorises: none (default), libmvec,\n"
    "                      SVML, AMDLIBM, SLEEF, ArmPL, MASSV, Accelerate,\n"
    "                      Darwin_libsystem_m\n"
    "  -fchecks, -fno-checks  debug checks: array bounds, integer overflow,\n"
    "                      division by zero (default: on at -O0 only)\n"
    "  -Wtemporary         warn when an array assignment needs a temporary\n"
    "  -l<lib> -L<dir>     a library to link with, a directory to look for\n"
    "                      libraries in\n"
    "  <file.o> <file.a>   objects and archives to link with\n"
    "  -I <dir>            look for imported modules in <dir> too\n"
    "  --build-dir <dir>   compile each module to its own object, kept in\n"
    "                      <dir> with its interface; a module is compiled\n"
    "                      again only when its source, or the interface of\n"
    "                      a module it imports, changed\n"
    "  -v                  with --build-dir, say which modules are compiled\n"
    "  --emit-interface <file>  write the interface of the module\n"
    "  --interfaces <dir>  read imported modules from their interfaces in\n"
    "                      <dir>: their code is in other objects\n"
    "  -Warray-copy        warn when 'a = b' copies every element of an array\n"
    "  -fno-prelude        do not declare 'Option', 'Result' and their\n"
    "                      functions\n"
    "  -fcheck-alias, -fno-check-alias  check at run time, on entry to\n"
    "                      each function, that its reference parameters do\n"
    "                      not overlap (default: with the debug checks)\n"
    "  -fno-assert         remove the calls to assert\n"
    "  -g                  emit debug information (source lines)\n"
    "  -fcore-dump         a panic leaves a core dump, where the system\n"
    "                      writes them (default: a panic leaves none)\n"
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
    if (A == "--print-prelude") {
      // For the language server: the file an editor opens on a declaration
      // of the prelude.
      llvm::outs() << PreludeSource;
      Exit = 0;
      return false;
    }
    if (A == "--version") {
      llvm::outs() << "sverdc " << getVersion() << ", LLVM " << SVERD_LLVM_MAJOR
                   << '\n';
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
    } else if (A == "-fthreads" || A == "-fno-threads") {
      O.CG.Threads = A == "-fthreads";
    } else if (A == "-funroll-and-jam" || A == "-fno-unroll-and-jam") {
      O.UnrollAndJam = A == "-funroll-and-jam";
    } else if (A == "-ftile" || A == "-fno-tile") {
      O.Tile = A == "-ftile";
    } else if (A.consume_front("-ftile-size=")) {
      auto [Outer, Inner] = A.split('x');
      if (Outer.getAsInteger(10, O.TileSize.Outer) ||
          Inner.getAsInteger(10, O.TileSize.InnerBytes) ||
          O.TileSize.Outer == 0 || O.TileSize.InnerBytes == 0 ||
          O.TileSize.Outer > 1u << 30 || O.TileSize.InnerBytes > 1u << 30)
        return Fail("-ftile-size= takes '<iterations>x<bytes>', two positive "
                    "numbers");
    } else if (A == "-finterchange" || A == "-fno-interchange") {
      O.Interchange = A == "-finterchange";
    } else if (A == "-ffuse" || A == "-fno-fuse") {
      O.Fuse = A == "-ffuse";
    } else if (A.consume_front("-fthreads-min=")) {
      if (A.getAsInteger(10, O.CG.ThreadsMin) || O.CG.ThreadsMin == 0)
        return Fail("-fthreads-min= takes a positive number");
    } else if (A == "-fcore-dump" || A == "-fno-core-dump") {
      O.CG.CoreDump = A == "-fcore-dump";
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
    } else if (A == "--build-dir" || A == "--interfaces" ||
               A == "--emit-interface") {
      if (++I == Argc)
        return Fail("'" + A + "' needs a path");
      (A == "--build-dir"    ? O.BuildDir
       : A == "--interfaces" ? O.Interfaces
                             : O.EmitInterface) = Argv[I];
    } else if (A == "-v") {
      O.Verbose = true;
    } else if (A == "-fno-prelude") {
      O.Prelude = false;
    } else if (A == "-fcheck-alias" || A == "-fno-check-alias") {
      O.CheckAlias = A == "-fcheck-alias";
    } else if (A == "-fcheck-alias=strict") {
      return Fail("'-fcheck-alias=strict' is not supported yet");
    } else if (A == "-fassert" || A == "-fno-assert") {
      O.Lower.Asserts = A == "-fassert";
    } else if (A == "--verify") {
      O.Verify = true;
    } else if ((A.starts_with("-l") || A.starts_with("-L")) && A.size() > 2) {
      O.LinkArgs.push_back(A.str());
    } else if (A.ends_with(".o") || A.ends_with(".a")) {
      O.LinkArgs.push_back(A.str());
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
  O.Lower.CheckAlias = O.CheckAlias < 0 ? O.Lower.Checks : O.CheckAlias != 0;
  O.CG.UnrollAndJam =
      O.UnrollAndJam < 0 ? O.OptLevel >= 3 : O.UnrollAndJam != 0;
  // Nothing is reordered with the debug checks: a panic would come at
  // another iteration.
  if (O.Interchange < 0)
    O.Interchange = O.OptLevel >= 3;
  if (O.Fuse < 0)
    O.Fuse = O.OptLevel >= 3;
  if (O.Lower.Checks) {
    O.Interchange = 0;
    O.Fuse = 0;
  }
  if (O.Act == Action::Link && O.Output == "-")
    return Fail("a program cannot be written to standard output ('-o -')");
  if (!O.March.empty() && O.March != "native") {
    llvm::InitializeNativeTarget();
    llvm::Triple TT(llvm::sys::getDefaultTargetTriple());
    std::string Error;
    const llvm::Target *T = llvm::TargetRegistry::lookupTarget(TT, Error);
    std::unique_ptr<llvm::MCSubtargetInfo> STI(
        T ? T->createMCSubtargetInfo(TT, "", "") : nullptr);
    if (STI && !STI->isCPUStringValid(O.March))
      return Fail("unknown CPU '" + O.March + "' in -march=");
  }
  if (!O.BuildDir.empty() &&
      (!O.Interfaces.empty() || !O.EmitInterface.empty()))
    return Fail("'--build-dir' goes without '--interfaces' and "
                "'--emit-interface'");
  if (!O.BuildDir.empty() && O.Act == Action::EmitAST)
    O.BuildDir.clear(); // one file, no import read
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

/// The first of \p Dirs that has the file \p File; empty when none has.
std::string findModuleFile(const llvm::Twine &File,
                           const std::vector<std::string> &Dirs) {
  for (const std::string &Dir : Dirs) {
    llvm::SmallString<256> Path(Dir);
    llvm::sys::path::append(Path, File);
    if (llvm::sys::fs::exists(Path))
      return std::string(Path);
  }
  return {};
}

/// The file of the module \p Name that `import dir::Name;` names (D87).
std::string moduleFile(StringRef Dir, StringRef Name) {
  return ((Dir.empty() ? "" : Dir + "/") + Name + ".sverd").str();
}

/// The directory of the modules of the library: `std` next to the
/// compiler, or `../lib/sverd/std` once installed.
std::string findStdDir(const char *Argv0) {
  static int Anchor;
  std::string Exe = llvm::sys::fs::getMainExecutable(Argv0, &Anchor);
  llvm::StringRef Dir = llvm::sys::path::parent_path(Exe);
  for (const char *Rel : {"std", "../lib/sverd/std"}) {
    llvm::SmallString<256> Path(Dir);
    llvm::sys::path::append(Path, Rel);
    if (llvm::sys::fs::is_directory(Path))
      return std::string(Path);
  }
  return "";
}

/// Where the modules the file \p From imports are looked for.
std::vector<std::string> moduleDirs(StringRef From, const Options &O) {
  std::vector<std::string> Dirs = {llvm::sys::path::parent_path(From).str()};
  Dirs.insert(Dirs.end(), O.ImportDirs.begin(), O.ImportDirs.end());
  if (!O.StdDir.empty())
    Dirs.push_back(O.StdDir);
  return Dirs;
}

} // namespace

std::string sverd::realPath(StringRef Path) {
  llvm::SmallString<256> Real;
  if (llvm::sys::fs::real_path(Path, Real))
    return Path.str();
  return std::string(Real);
}

llvm::ErrorOr<std::string> sverd::readSource(StringRef Path, const Options &O) {
  if (O.Open) {
    auto It = O.Open->find(realPath(Path));
    if (It != O.Open->end())
      return It->second;
  }
  auto Buffer = llvm::MemoryBuffer::getFile(Path, /*IsText=*/true);
  if (!Buffer)
    return Buffer.getError();
  return (*Buffer)->getBuffer().str();
}

namespace {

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
  /// The declarations of every C header imported so far are those of one
  /// module, so that a type two headers share is one type.
  ModuleInfo *CModule = nullptr;
  std::set<std::string> CKnown;
  std::set<std::string> CHeaders;

  /// `import c "header.h";` in the file \p Path.
  void loadC(ModuleInfo::Import &I, StringRef Path) {
    if (!CModule) {
      CModule = Ctx.make<ModuleInfo>();
      CModule->Name = "c";
      for (const ModuleInfo *Other : TU.Modules)
        if (Other->Name == "c")
          Diags.error(I.Loc, "a module named 'c' cannot be used with "
                             "'import c'");
      TU.Modules.insert(TU.Modules.begin(), CModule);
    }
    I.Module = CModule;
    if (!CHeaders.insert(I.Name.str()).second)
      return;
    CImport C = importCHeader(I.Name, moduleDirs(Path, O), CKnown, TU.CSkipped);
    if (!C.Error.empty()) {
      Diags.error(I.Loc,
                  "cannot import the C header '" + I.Name + "': " + C.Error);
      return;
    }
    uint32_t Base = SM.addFile(("<import c \"" + I.Name + "\">").str(), C.Text);
    UnitMark Mark(TU);
    StringRef Saved = TU.ModuleName;
    TU.ModuleName = CModule->Name;
    Lexer Lex(SM, Diags, Base);
    Parser P(Lex, Ctx, Diags);
    P.parseItems(TU);
    TU.ModuleName = Saved;
    Mark.tag(TU, CModule);
    for (size_t F = Mark.Functions; F != TU.Functions.size(); ++F) {
      TU.Functions[F]->IsPub = true;
      TU.Functions[F]->IsCWrapper = TU.Functions[F]->Body != nullptr;
    }
    if (!C.Thunks.empty())
      TU.CThunks.push_back({C.Thunks, moduleDirs(Path, O)});
  }

  std::string find(const ModuleInfo::Import &I, StringRef From) const {
    if (!O.Interfaces.empty())
      return findModuleFile(I.Name + ".sverdi", {O.Interfaces});
    return findModuleFile(moduleFile(I.Dir, I.Name), moduleDirs(From, O));
  }

public:
  ModuleLoader(SourceManager &SM, DiagnosticEngine &Diags, ASTContext &Ctx,
               TranslationUnit &TU, const Options &O)
      : SM(SM), Diags(Diags), Ctx(Ctx), TU(TU), O(O) {}

  /// \p M, read from \p Path, has its imports in TU.Imports.
  void load(ModuleInfo *M, StringRef Path) {
    size_t Self = Files.size();
    Files.push_back({realPath(Path), M, false});
    M->Imports = std::move(TU.Imports);
    TU.Imports.clear();
    TU.Modules.push_back(M);
    for (ModuleInfo::Import &I : M->Imports) {
      if (I.IsC) {
        loadC(I, Path);
        // One import of the C module is enough for the names.
        for (const ModuleInfo::Import &J : M->Imports)
          if (&J != &I && J.Module == I.Module)
            I.Module = nullptr;
        continue;
      }
      for (const ModuleInfo::Import &J : M->Imports)
        if (&J != &I && !J.IsC && J.Module && J.Name == I.Name)
          Diags.error(I.Loc, "module '" + I.Name + "' is imported twice");
      std::string Found = find(I, Path);
      if (Found.empty() && !O.Interfaces.empty()) {
        Diags.error(I.Loc, "cannot find the interface of the module '" +
                               I.Name + "': no file '" + I.Name +
                               ".sverdi' in '" + O.Interfaces + "'");
        continue;
      }
      if (Found.empty()) {
        Diags.error(I.Loc, "cannot find the module '" + I.Name +
                               "': no file '" + moduleFile(I.Dir, I.Name) +
                               "' next to this one or in a "
                               "directory given with '-I'");
        continue;
      }
      std::string Real = realPath(Found);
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
      auto Text = readSource(Found, O);
      if (!Text) {
        Diags.error(I.Loc, "cannot read '" + Found +
                               "': " + Text.getError().message());
        continue;
      }
      uint32_t Base = SM.addFile(Found, *Text);
      UnitMark Mark(TU);
      StringRef Saved = TU.ModuleName;
      TU.ModuleName = Ctx.intern(defaultModuleName(Found));
      Lexer Lex(SM, Diags, Base);
      Parser P(Lex, Ctx, Diags);
      P.Interface = !O.Interfaces.empty();
      P.parseInto(TU);
      auto *Sub = Ctx.make<ModuleInfo>();
      Sub->Name = TU.ModuleName;
      Sub->IsInterface = P.Interface;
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

/// LLVM warns when it does not do a transformation a loop asks for. Here
/// the loop asks because CodeGen thought it worth trying (unroll-and-jam),
/// not because the program said so: nothing to tell the user.
struct QuietHints : llvm::DiagnosticHandler {
  bool handleDiagnostics(const llvm::DiagnosticInfo &DI) override {
    return DI.getKind() == llvm::DK_OptimizationFailure;
  }
};

void optimize(llvm::Module &M, llvm::TargetMachine &TM, unsigned OptLevel,
              llvm::VectorLibrary VecLib, bool UnrollAndJam) {
  // GVN replaces the load of `y[i]` by the value `y[i + 1]` had one
  // iteration earlier whenever nothing in the loop writes `y`, which the
  // views of Sverd nearly always prove. The vectorizer then keeps a
  // recurrence, two shuffles for each vector, where it had a second load.
  // The default pipeline builds its own GVN: only the option reaches it.
  auto &Registered = llvm::cl::getRegisteredOptions();
  if (auto It = Registered.find("enable-load-in-loop-pre");
      It != Registered.end())
    It->second->addOccurrence(0, "enable-load-in-loop-pre", "false");
  // The dependence analysis, which only unroll-and-jam uses here, and only
  // on the loops CodeGen marked: a subscript stays in its extent, as the
  // language has it. LLVM cannot prove it of an extent it does not know.
  if (auto It = Registered.find("da-disable-delinearization-checks");
      UnrollAndJam && It != Registered.end())
    It->second->addOccurrence(0, "da-disable-delinearization-checks", "true");
  // The rest of a loop vectorized by 8 lanes (`f32` on AVX2, `f64` on
  // AVX-512) is vectorized too, by fewer lanes: LLVM does it only from 16
  // lanes on, and leaves up to 7 turns one element at a time, each as long
  // as a vector turn. A row of 60 `f32` of a 5 x 5 stencil spends a third
  // of its time there (D110).
  if (auto It = Registered.find("epilogue-vectorization-minimum-VF");
      It != Registered.end())
    It->second->addOccurrence(0, "epilogue-vectorization-minimum-VF", "8");

  // The SLP vectorizer is off in the default tuning: Clang and Flang turn
  // it on from -O2, and so does this.
  llvm::PipelineTuningOptions PTO;
  PTO.SLPVectorization = OptLevel >= 2;
  // Argument promotion (-O3) loads the fields of a read-only reference in
  // each caller, with the alias scopes of the loads it replaces in the
  // callee, and makes a new call without those of the old one: what
  // CodeGen gave to the reads and the writes of a function with read-only
  // parameters (D108) is lost. Not where a call has some.
  llvm::PassInstrumentationCallbacks PIC;
  PIC.registerShouldRunOptionalPassCallback(
      [](llvm::StringRef Pass, llvm::Any IR) {
        if (Pass != "ArgumentPromotionPass")
          return true;
        const auto *SCC = llvm::any_cast<const llvm::LazyCallGraph::SCC *>(&IR);
        if (!SCC)
          return true;
        for (const llvm::LazyCallGraph::Node &N : **SCC)
          for (const llvm::User *U : N.getFunction().users())
            if (const auto *Call = llvm::dyn_cast<llvm::CallBase>(U);
                Call && (Call->hasMetadata(llvm::LLVMContext::MD_alias_scope) ||
                         Call->hasMetadata(llvm::LLVMContext::MD_noalias)))
              return false;
        return true;
      });
  llvm::PassBuilder PB(&TM, PTO, std::nullopt, &PIC);
  // Unroll-and-jam before the vectorizer, which then sees one inner loop
  // (plan §7). The pass of the default pipeline comes after, too late.
  if (UnrollAndJam)
    PB.registerVectorizerStartEPCallback([](llvm::FunctionPassManager &FPM,
                                            llvm::OptimizationLevel Level) {
      FPM.addPass(llvm::createFunctionToLoopPassAdaptor(
          llvm::LoopUnrollAndJamPass(static_cast<int>(Level))));
      // The fused passes each have their counter, and read and write
      // the same element: one counter, one read, one write.
      FPM.addPass(
          llvm::createFunctionToLoopPassAdaptor(llvm::IndVarSimplifyPass()));
      FPM.addPass(llvm::EarlyCSEPass(/*UseMemorySSA=*/true));
      FPM.addPass(llvm::DSEPass());
    });
  // The loop vectorizer splits arrays of pairs (`complex<T>`) into their
  // first and second numbers with shuffles across the register; the
  // arithmetic is done on the pairs instead (D111).
  PB.registerVectorizerEndEPCallback(
      [](llvm::FunctionPassManager &FPM, llvm::OptimizationLevel) {
        FPM.addPass(InterleavePairsPass());
      });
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

/// The directory of the OpenMP runtime of LLVM: installed with sverdc, else
/// the one of the LLVM it was built with; empty for that of the system.
std::string findOpenMP(const char *Argv0) {
  static int Anchor;
  llvm::SmallString<256> Path(llvm::sys::path::parent_path(
      llvm::sys::fs::getMainExecutable(Argv0, &Anchor)));
  llvm::sys::path::append(Path, "../lib/sverd/libomp.so");
  if (llvm::sys::fs::exists(Path))
    return realPath(llvm::sys::path::parent_path(Path));
#ifdef SVERD_OMP_DIR
  return SVERD_OMP_DIR;
#else
  return "";
#endif
}

int link(const std::vector<std::string> &Objects, StringRef Output,
         const char *Argv0, llvm::VectorLibrary VecLib, bool Threads,
         const std::vector<std::string> &Extra) {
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
  std::vector<StringRef> Args = {Linker};
  Args.insert(Args.end(), Objects.begin(), Objects.end());
  Args.insert(Args.end(), Extra.begin(), Extra.end());
  Args.insert(Args.end(), {Runtime, "-o", Output});
  // The other libraries are not part of the system: the user links them.
  if (VecLib == llvm::VectorLibrary::LIBMVEC)
    Args.push_back("-lmvec");
  Args.push_back("-lm");
  std::string OmpDir = Threads ? findOpenMP(Argv0) : "";
  std::string OmpSearch = "-L" + OmpDir, OmpPath = "-Wl,-rpath," + OmpDir;
  if (!OmpDir.empty())
    Args.insert(Args.end(), {OmpSearch, OmpPath});
  if (Threads)
    Args.push_back("-lomp");
  std::string Error;
  int RC =
      llvm::sys::ExecuteAndWait(Linker, Args, std::nullopt, {}, 0, 0, &Error);
  if (RC != 0)
    llvm::errs() << "sverdc: error: linking failed"
                 << (Error.empty() ? "" : ": " + Error) << '\n';
  return RC == 0 ? 0 : 1;
}

/// The tokens of the file being compiled.
std::vector<Token> lexMainFile(const SourceManager &SM) {
  DiagnosticEngine Quiet(SM, llvm::nulls());
  Quiet.setQuiet(true);
  Lexer Lex(SM, Quiet);
  std::vector<Token> Tokens;
  do
    Tokens.push_back(Lex.next());
  while (!Tokens.back().is(TokenKind::Eof));
  return Tokens;
}

/// Before the interface of the module \p Root is written (plan §3.14):
/// marks the functions that the code of another object may call. The
/// interface gives the body of a generic, of a `const fn` and of an
/// `[[inline]]` function, which other modules instantiate, evaluate and
/// inline: so the functions these bodies name are called from there. A
/// type satisfies a concept with functions of its module or of that of the
/// concept, whichever module asks: so are those which could be such
/// witnesses. Names are compared, not declarations: too many functions
/// may be marked, never too few.
void markExported(const SourceManager &SM, TranslationUnit &TU,
                  const ModuleInfo *Root, const std::vector<Token> &Tokens) {
  auto Identifiers = [&](SourceLoc Begin, SourceLoc End,
                         llvm::function_ref<void(StringRef)> Each) {
    auto It = std::lower_bound(
        Tokens.begin(), Tokens.end(), Begin.Offset,
        [](const Token &T, uint32_t Offset) { return T.Loc.Offset < Offset; });
    // The names in the holes of an interpolated string are names of the
    // body too.
    DiagnosticEngine Quiet(SM, llvm::nulls());
    Quiet.setQuiet(true);
    auto InHoles = [&](auto &&Self, StringRef Text) -> void {
      Lexer::scanInterp(Text, nullptr, [&](size_t, StringRef Hole) {
        Lexer Lex(Quiet, Hole, 0);
        for (Token T = Lex.next(); !T.is(TokenKind::Eof); T = Lex.next()) {
          if (T.is(TokenKind::Identifier))
            Each(T.Text);
          else if (T.is(TokenKind::InterpString))
            Self(Self, T.Text);
        }
      });
    };
    for (; It != Tokens.end() && It->Loc.Offset < End.Offset; ++It) {
      if (It->is(TokenKind::Identifier))
        Each(It->Text);
      else if (It->is(TokenKind::InterpString))
        InHoles(InHoles, It->Text);
    }
  };
  std::set<StringRef> Types, Named;
  for (const StructDecl *S : TU.Structs)
    if (S->Module == Root)
      Types.insert(S->Name);
  for (const EnumDecl *E : TU.Enums)
    if (E->Module == Root)
      Types.insert(E->Name);
  for (const ConceptDecl *C : TU.Concepts)
    if (C->Module == Root)
      for (const FunctionDecl *R : C->Requirements)
        Named.insert(R->Name);
  for (const FunctionDecl *F : TU.Functions)
    if (F->Module == Root && F->keptInInterface())
      Identifiers(F->Begin, F->End, [&](StringRef Id) { Named.insert(Id); });
  for (FunctionDecl *F : TU.Functions) {
    if (F->Module != Root || !F->Body)
      continue;
    bool OfType = false;
    Identifiers(F->Begin, F->BodyBegin,
                [&](StringRef Id) { OfType |= Types.count(Id) != 0; });
    // A C symbol is there for the linker, `pub` or not.
    F->Exported = F->IsPub || F->keptInInterface() || F->ImplOf ||
                  !F->ExportName.empty() || F->IsExternC || F->ConceptImpl ||
                  F->IsOperator || F->Name == "drop" || Named.count(F->Name) ||
                  OfType;
  }
}

/// Writes the interface of the module \p Root: its source, token by token,
/// without the functions no other object calls and without the bodies no
/// other module needs. Comments and layout are not part of it, so that it
/// changes only when what it says does.
bool writeInterface(const TranslationUnit &TU, const ModuleInfo *Root,
                    const std::vector<Token> &Tokens, const hir::Module &HIR,
                    StringRef Path) {
  struct Edit {
    uint32_t Begin, End;
    std::string Text;
  };
  std::vector<Edit> Edits;
  for (const FunctionDecl *F : TU.Functions) {
    if (F->Module != Root || !F->Body || F->keptInInterface())
      continue;
    if (!F->Exported) {
      Edits.push_back({F->Begin.Offset, F->End.Offset, ""});
      continue;
    }
    // What a pure function does, for the callers in other objects.
    auto It = HIR.Decls.find(F);
    if (F->IsPure && It != HIR.Decls.end() && It->second->Fx.Known) {
      const hir::Effects &Fx = It->second->Fx;
      std::string Code = {char('0' + Fx.Panics), char('0' + Fx.Writes),
                          char('0' + Fx.Unknown), char('0' + int(Fx.Reads)),
                          char('0' + Fx.Returns)};
      Edits.push_back(
          {F->Begin.Offset, F->Begin.Offset, "[[fx(\"" + Code + "\")]]"});
    }
    Edits.push_back({F->BodyBegin.Offset, F->End.Offset, ";"});
  }
  std::stable_sort(
      Edits.begin(), Edits.end(),
      [](const Edit &A, const Edit &B) { return A.Begin < B.Begin; });
  std::string Out = "// Interface of the module '" + Root->Name.str() +
                    "', written by sverdc. Do not edit.\n";
  auto Emit = [&](StringRef Text) {
    if (Text.empty())
      return;
    Out += Text;
    Out += Text == ";" || Text == "{" || Text == "}" ? '\n' : ' ';
  };
  size_t E = 0;
  std::vector<bool> Emitted(Edits.size());
  for (const Token &T : Tokens) {
    uint32_t At = T.Loc.Offset;
    bool Inside = false;
    while (E != Edits.size() && Edits[E].Begin <= At) {
      if (!Emitted[E])
        Emit(Edits[E].Text);
      Emitted[E] = true;
      if (At < Edits[E].End) {
        Inside = true;
        break;
      }
      ++E;
    }
    if (T.is(TokenKind::Eof))
      break;
    if (!Inside)
      Emit(T.Text);
  }
  std::error_code EC;
  llvm::raw_fd_ostream OS(Path, EC);
  if (EC) {
    llvm::errs() << "sverdc: error: cannot write '" << Path
                 << "': " << EC.message() << '\n';
    return false;
  }
  OS << Out;
  return true;
}

/// Reads the prelude and the main file into \p TU; returns its module.
ModuleInfo *parseMainFile(SourceManager &SM, DiagnosticEngine &Diags,
                          ASTContext &Ctx, TranslationUnit &TU, bool Prelude) {
  if (Prelude) {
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
  return Root;
}

/// Compiles one file: the whole program with the modules it imports read
/// from their sources, or one module when they are read from interfaces.
int compile(Options O, const char *Argv0) {
  auto Buffer = llvm::MemoryBuffer::getFile(O.Input, /*IsText=*/true);
  if (!Buffer) {
    llvm::errs() << "sverdc: error: cannot read '" << O.Input
                 << "': " << Buffer.getError().message() << '\n';
    return 2;
  }
  SourceManager SM(O.Input, (*Buffer)->getBuffer().str());
  DiagnosticEngine Diags(SM, llvm::errs());
  Diags.setQuiet(O.Verify);
  Diags.setMainFileWarningsOnly(!O.Interfaces.empty());
  O.Lower.Separate = !O.Interfaces.empty() || !O.EmitInterface.empty();

  ASTContext Ctx;
  std::string ModuleName = defaultModuleName(O.Input);
  TranslationUnit TU;
  TU.ModuleName = ModuleName;
  ModuleInfo *Root = parseMainFile(SM, Diags, Ctx, TU, O.Prelude);

  if (O.Act == Action::EmitAST && !O.Verify) {
    if (Diags.hasErrors())
      return 1;
    return printTo(O.Output, [&](llvm::raw_ostream &OS) { printAST(TU, OS); })
               ? 0
               : 1;
  }

  // The modules imported, after `--emit-ast`, which shows one file.
  ModuleLoader(SM, Diags, Ctx, TU, O).load(Root, O.Input);

  std::vector<Token> Tokens;
  if (!O.EmitInterface.empty()) {
    for (const FunctionDecl *F : TU.Functions)
      if (F->Module == Root && F->Name == "main" && !F->ImplOf && !F->IsExternC)
        Diags.error(F->Loc, "an imported module cannot define 'main'");
    Tokens = lexMainFile(SM);
    markExported(SM, TU, Root, Tokens);
  }

  // Sema needs a syntactically valid tree.
  // It lives until the instances are made: the monomorphisation asks it
  // for the witnesses of the types it meets (ASTContext::FindWitnesses).
  std::optional<Sema> S;
  if (!Diags.hasErrors()) {
    S.emplace(Ctx, Diags);
    S->WarnTemporary = O.WarnTemporary;
    S->WarnArrayCopy = O.WarnArrayCopy;
    S->check(TU);
  }
  // Moves are checked on the HIR, where the destructions are inserted too.
  hir::Module HIR;
  if (!Diags.hasErrors()) {
    HIR = lowerToHIR(TU, Ctx, O.Lower);
    if (monomorphize(HIR, Ctx, Diags) && hir::elaborate(HIR, Ctx, Diags) &&
        hir::analyzeEffects(HIR, Diags) && !Diags.hasErrors()) {
      // The passes on loops see one function at a time: the small ones
      // called are put in their callers first.
      if (O.Fuse > 0)
        hir::inlineCalls(HIR, Ctx, O.CG.NoAlias);
      if (O.Interchange > 0)
        hir::interchangeLoops(HIR);
      if (O.Fuse > 0)
        hir::fuseLoops(HIR, Ctx, O.CG.NoAlias, O.CG.Threads);
      if (O.Tile)
        hir::tileLoops(HIR, Ctx, O.CG.Threads, O.TileSize);
    }
  }
  if (O.Verify)
    return verifyDiagnostics(SM, Diags);
  if (Diags.hasErrors())
    return 1;

  // A program starts somewhere: said here rather than by the linker.
  if (O.Act == Action::Link && !O.Verify) {
    bool HasMain = false;
    for (const FunctionDecl *F : TU.Functions)
      HasMain |= F->Module == Root && F->Name == "main" && !F->ImplOf;
    if (!HasMain) {
      llvm::errs() << "sverdc: error: '" << O.Input
                   << "' has no 'main' function: nothing to link a program "
                      "from (use '-c' for an object file)\n";
      return 1;
    }
  }
  if (!hir::verify(HIR, Diags)) {
    llvm::errs() << "sverdc: internal error: invalid HIR; please report it\n";
    return 3;
  }
  if (!O.EmitInterface.empty() &&
      !writeInterface(TU, Root, Tokens, HIR, O.EmitInterface))
    return 1;
  if (O.Act == Action::EmitHIR)
    return printTo(O.Output,
                   [&](llvm::raw_ostream &OS) { hir::print(HIR, OS); })
               ? 0
               : 1;

  std::unique_ptr<llvm::TargetMachine> TM = createTargetMachine(O);
  if (!TM)
    return 1;
  llvm::LLVMContext Context;
  Context.setDiagnosticHandler(std::make_unique<QuietHints>());
  std::unique_ptr<llvm::Module> M = generateLLVM(HIR, Context, *TM, O.CG, SM);
  // The thunks of the C functions that pass structs by value (plan §6.7):
  // compiled by Clang, private to this object, and only those it calls.
  for (const TranslationUnit::CThunkSource &T : TU.CThunks) {
    std::string Error;
    std::unique_ptr<llvm::Module> Thunks =
        compileCThunks(T.Source, T.Dirs, Context, Error);
    // A thunk is code of this module like any other: it gets the CPU and
    // the features of the functions around it, not those Clang chose for
    // its own default. Clang has already written the passing of each
    // struct into the IR, which is all that the ABI needs of it. Without
    // this, the inliner of AArch64 leaves the thunk as a call: a callee
    // that names features its caller does not is not inlined there.
    if (Thunks)
      for (llvm::Function &F : *Thunks) {
        if (F.isDeclaration())
          continue;
        F.removeFnAttr("target-cpu");
        F.removeFnAttr("tune-cpu");
        F.removeFnAttr("target-features");
        if (!O.CG.CPU.empty())
          F.addFnAttr("target-cpu", O.CG.CPU);
        if (!O.CG.Features.empty())
          F.addFnAttr("target-features", O.CG.Features);
      }
    if (!Thunks || llvm::Linker::linkModules(*M, std::move(Thunks))) {
      llvm::errs() << "sverdc: error: "
                   << (Error.empty() ? "cannot link the C thunks" : Error)
                   << '\n';
      return 1;
    }
  }
  // Those of the functions the program declares that pass a complex number
  // by value: the same, from the declarations alone.
  if (!HIR.ExternThunks.empty()) {
    std::string Error;
    std::unique_ptr<llvm::Module> Thunks =
        compileCThunks(HIR.ExternThunks, {}, Context, Error);
    if (Thunks)
      for (llvm::Function &F : *Thunks) {
        if (F.isDeclaration())
          continue;
        F.removeFnAttr("target-cpu");
        F.removeFnAttr("tune-cpu");
        F.removeFnAttr("target-features");
        if (!O.CG.CPU.empty())
          F.addFnAttr("target-cpu", O.CG.CPU);
        if (!O.CG.Features.empty())
          F.addFnAttr("target-features", O.CG.Features);
      }
    if (!Thunks || llvm::Linker::linkModules(*M, std::move(Thunks))) {
      llvm::errs() << "sverdc: error: cannot compile the thunks of the "
                      "functions that pass a complex number by value\n";
      return 1;
    }
  }
  // A wrapper nothing calls goes first: its thunk names a C function the
  // program may not link.
  auto CallsThunk = [](const llvm::Function &F) {
    for (const llvm::BasicBlock &BB : F)
      for (const llvm::Instruction &I : BB)
        if (const auto *CB = llvm::dyn_cast<llvm::CallBase>(&I))
          if (const llvm::Function *Callee = CB->getCalledFunction();
              Callee && Callee->getName().starts_with("__sverd_thunk_"))
            return true;
    return false;
  };
  for (llvm::Function &F : llvm::make_early_inc_range(*M))
    if (!F.isDeclaration() && F.isDiscardableIfUnused() && F.use_empty() &&
        CallsThunk(F))
      F.eraseFromParent();
  for (llvm::Function &F : llvm::make_early_inc_range(*M)) {
    if (!F.getName().starts_with("__sverd_thunk_"))
      continue;
    // The declaration the wrapper called, when there was no thunk source.
    if (F.isDeclaration()) {
      if (F.use_empty())
        F.eraseFromParent();
      continue;
    }
    if (F.use_empty())
      F.eraseFromParent();
    else
      F.setLinkage(llvm::GlobalValue::InternalLinkage);
  }
  if (llvm::verifyModule(*M, &llvm::errs())) {
    llvm::errs()
        << "sverdc: internal error: invalid LLVM IR; please report it\n";
    return 3;
  }
  optimize(*M, *TM, O.OptLevel, O.VecLib, O.CG.UnrollAndJam);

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
      RC = link({std::string(Object)}, O.Output.empty() ? "a.out" : O.Output,
                Argv0, O.VecLib, O.CG.Threads, O.LinkArgs);
    llvm::sys::fs::remove(Object);
    return RC;
  }
  default:
    return 0;
  }
}

std::string hashOf(StringRef Text) {
  auto Digest = llvm::SHA256::hash(llvm::arrayRefFromStringRef(Text));
  return llvm::toHex(Digest, /*LowerCase=*/true);
}

std::string readFile(StringRef Path) {
  auto Buffer = llvm::MemoryBuffer::getFile(Path, /*IsText=*/true);
  return Buffer ? (*Buffer)->getBuffer().str() : std::string();
}

/// `--build-dir` (plan §3.14): compiles each module of the program to its
/// own object, the modules it imports first, then links them. A module is
/// compiled again when its source changed, when the interface of a module
/// it imports did, directly or not, or when the compiler or its options
/// did; otherwise its object and its interface are those of the last time.
class Builder {
  const Options &O;
  const char *Argv0;
  SourceManager &SM;
  DiagnosticEngine &Diags;
  struct Unit {
    std::string Name, Path, Real, Object, Interface, InterfaceHash;
    /// What its `import c` lines give: a header that changes is a source
    /// that changes.
    std::string CHash;
    std::set<Unit *> Needs; // the modules it imports, directly or not
    bool Done = false, Ok = false;
  };
  std::deque<Unit> Units;
  std::string Common;

  std::string inDir(const llvm::Twine &File) const {
    llvm::SmallString<256> Path(O.BuildDir);
    llvm::sys::path::append(Path, File);
    return std::string(Path);
  }

  /// What the object of \p U was made from.
  std::string keyOf(const Unit &U, StringRef Source) const {
    std::string Key = Common + hashOf(Source) + '\n';
    std::map<std::string, std::string> Sorted;
    for (const Unit *N : U.Needs)
      Sorted[N->Name] = N->InterfaceHash;
    for (const auto &[Name, Hash] : Sorted)
      Key += Name + ' ' + Hash + '\n';
    Key += U.CHash;
    for (const Unit *N : U.Needs)
      Key += N->CHash;
    return hashOf(Key);
  }

  /// The module in the file \p Path, whose text is in the buffer at
  /// \p Base (none for the file given to the compiler).
  Unit *visit(StringRef Path, std::optional<uint32_t> Base) {
    Unit &U = Units.emplace_back();
    U.Path = Path.str();
    U.Real = realPath(Path);
    U.Name = defaultModuleName(Path);
    DiagnosticEngine Quiet(SM, llvm::nulls());
    Quiet.setQuiet(true);
    Lexer Lex = Base ? Lexer(SM, Quiet, *Base) : Lexer(SM, Quiet);
    std::vector<Token> Tokens;
    do
      Tokens.push_back(Lex.next());
    while (!Tokens.back().is(TokenKind::Eof));
    if (Tokens.size() > 2 && Tokens[0].is(TokenKind::KwModule) &&
        Tokens[1].is(TokenKind::Identifier)) {
      U.Name = Tokens[1].Text.str();
      for (size_t I = 2;
           I + 1 < Tokens.size() && Tokens[I].is(TokenKind::ColonColon) &&
           Tokens[I + 1].is(TokenKind::Identifier);
           I += 2)
        U.Name = Tokens[I + 1].Text.str();
    }
    std::set<std::string> Imported;
    unsigned Before = Diags.getNumErrors();
    bool Ready = true;
    for (size_t I = 0; I + 3 < Tokens.size(); ++I)
      if (Tokens[I].is(TokenKind::KwImport) &&
          Tokens[I + 1].is(TokenKind::Identifier) &&
          Tokens[I + 2].is(TokenKind::StringLiteral) &&
          Tokens[I + 3].is(TokenKind::Semi)) {
        // Errors are those of the compilation of the module.
        std::set<std::string> Known;
        std::map<std::string, std::string> Skipped;
        U.CHash += hashOf(importCHeader(Tokens[I + 2].Text.trim('"'),
                                        moduleDirs(Path, O), Known, Skipped)
                              .Text) +
                   '\n';
      }
    for (size_t I = 0; I + 2 < Tokens.size(); ++I) {
      if (!Tokens[I].is(TokenKind::KwImport) ||
          !Tokens[I + 1].is(TokenKind::Identifier))
        continue;
      // `import io::raw;`: the module `raw`, in the directory `io`.
      SourceLoc Loc = Tokens[I].Loc;
      std::string Name = Tokens[I + 1].Text.str(), Dir;
      size_t End = I + 2;
      while (End + 1 < Tokens.size() && Tokens[End].is(TokenKind::ColonColon) &&
             Tokens[End + 1].is(TokenKind::Identifier)) {
        Dir += (Dir.empty() ? "" : "/") + Name;
        Name = Tokens[End + 1].Text.str();
        End += 2;
      }
      if (!Tokens[End].is(TokenKind::Semi))
        continue;
      if (!Imported.insert(Name).second) {
        Diags.error(Loc, "module '" + Name + "' is imported twice");
        continue;
      }
      std::string Found =
          findModuleFile(moduleFile(Dir, Name), moduleDirs(Path, O));
      if (Found.empty()) {
        Diags.error(Loc, "cannot find the module '" + Name + "': no file '" +
                             moduleFile(Dir, Name) +
                             "' next to this one or in a directory "
                             "given with '-I'");
        continue;
      }
      std::string Real = realPath(Found);
      Unit *Dep = nullptr;
      for (Unit &Other : Units)
        if (Other.Real == Real)
          Dep = &Other;
      if (Dep && !Dep->Done) {
        Diags.error(Loc, "the import of '" + Name +
                             "' is circular: that module imports this one, "
                             "directly or not");
        continue;
      }
      if (!Dep) {
        auto Buffer = llvm::MemoryBuffer::getFile(Found, /*IsText=*/true);
        if (!Buffer) {
          Diags.error(Loc, "cannot read '" + Found +
                               "': " + Buffer.getError().message());
          continue;
        }
        Dep = visit(Found, SM.addFile(Found, (*Buffer)->getBuffer().str()));
        if (Dep->Name != Name)
          Diags.error(Loc, "the file '" + Found + "' declares the module '" +
                               Dep->Name + "', not '" + Name + "'");
        for (const Unit &Other : Units)
          if (&Other != Dep && Other.Name == Dep->Name)
            Diags.error(Loc, "two modules of the program are named '" +
                                 Dep->Name + "'");
      }
      Ready &= Dep->Ok;
      U.Needs.insert(Dep);
      U.Needs.insert(Dep->Needs.begin(), Dep->Needs.end());
    }
    U.Done = true;
    U.Object = inDir(U.Name + ".o");
    U.Interface = inDir(U.Name + ".sverdi");
    if (!Ready || Diags.getNumErrors() != Before || !Base)
      return &U; // the file given is compiled last, by run
    U.Ok = make(U, SM.getFileText(*Base), /*IsRoot=*/false);
    return &U;
  }

  bool make(Unit &U, StringRef Source, bool IsRoot) {
    std::string Stamp = inDir(U.Name + ".key");
    std::string Key = keyOf(U, Source);
    // The stamp also says what the two files were: one that was cut short
    // or edited since is made again.
    auto Made = [&] {
      return Key + '\n' + hashOf(readFile(U.Object)) + '\n' +
             (IsRoot ? "" : hashOf(readFile(U.Interface)));
    };
    bool Fresh = llvm::sys::fs::exists(U.Object) &&
                 (IsRoot || llvm::sys::fs::exists(U.Interface)) &&
                 readFile(Stamp) == Made();
    if (O.Verbose)
      llvm::errs() << "sverdc: " << (Fresh ? "up to date: " : "compiling: ")
                   << U.Name << '\n';
    if (!Fresh) {
      llvm::sys::fs::remove(Stamp);
      Options C = O;
      C.BuildDir.clear();
      C.Interfaces = O.BuildDir;
      // Each file is written under another name, then renamed: another
      // build in the same directory never reads half a file.
      std::string Part =
          ".part" + std::to_string(llvm::sys::Process::getProcessId());
      C.Input = U.Path;
      C.Output = U.Object + Part;
      C.Act = Action::EmitObject;
      C.Verify = false;
      if (!IsRoot)
        C.EmitInterface = U.Interface + Part;
      bool Done = compile(C, Argv0) == 0;
      if (Done && !IsRoot)
        Done = !llvm::sys::fs::rename(C.EmitInterface, U.Interface);
      Done = Done && !llvm::sys::fs::rename(C.Output, U.Object);
      if (!Done) {
        llvm::sys::fs::remove(C.Output);
        llvm::sys::fs::remove(C.EmitInterface);
        return false;
      }
      {
        std::error_code EC;
        llvm::raw_fd_ostream OS(Stamp + Part, EC);
        OS << Made();
      }
      llvm::sys::fs::rename(Stamp + Part, Stamp);
    }
    if (!IsRoot)
      U.InterfaceHash = hashOf(readFile(U.Interface));
    return true;
  }

public:
  Builder(const Options &O, const char *Argv0, SourceManager &SM,
          DiagnosticEngine &Diags)
      : O(O), Argv0(Argv0), SM(SM), Diags(Diags) {
    // The compiler itself and what it was asked.
    static int Anchor;
    std::string Exe = llvm::sys::fs::getMainExecutable(Argv0, &Anchor);
    llvm::sys::fs::file_status Status;
    llvm::sys::fs::status(Exe, Status);
    llvm::raw_string_ostream OS(Common);
    OS << Exe << ' ' << Status.getSize() << ' '
       << Status.getLastModificationTime().time_since_epoch().count() << '\n'
       << O.OptLevel << ' ' << O.March << ' ' << int(O.VecLib) << ' '
       << O.Prelude << O.WarnTemporary << O.WarnArrayCopy << O.Lower.Checks
       << O.Lower.CheckAlias << O.Lower.Asserts << O.CG.FPContract
       << O.CG.DebugInfo << O.CG.NoAlias << O.CG.Threads << O.CG.UnrollAndJam
       << O.CG.CoreDump << O.Tile << O.Interchange << O.Fuse << ' '
       << O.TileSize.Outer << ' ' << O.TileSize.InnerBytes << ' '
       << O.CG.ThreadsMin << '\n';
  }

  int run() {
    if (std::error_code EC = llvm::sys::fs::create_directories(O.BuildDir)) {
      llvm::errs() << "sverdc: error: cannot create '" << O.BuildDir
                   << "': " << EC.message() << '\n';
      return 1;
    }
    Unit *Root = visit(O.Input, std::nullopt);
    for (const Unit &U : Units)
      if (&U != Root && U.Name == Root->Name && !Diags.hasErrors())
        Diags.error(SourceLoc(0),
                    "two modules of the program are named '" + U.Name + "'");
    if (Diags.hasErrors())
      return 1;
    for (const Unit *U : Root->Needs)
      if (!U->Ok)
        return 1;
    // Anything but a program: the file given, against the interfaces.
    if (O.Act != Action::Link || O.Verify) {
      Options C = O;
      C.BuildDir.clear();
      C.Interfaces = O.BuildDir;
      return compile(C, Argv0);
    }
    if (!make(*Root, SM.getBuffer(), /*IsRoot=*/true))
      return 1;
    std::vector<std::string> Objects = {Root->Object};
    for (const Unit &U : Units)
      if (&U != Root)
        Objects.push_back(U.Object);
    return link(Objects, O.Output.empty() ? "a.out" : O.Output, Argv0, O.VecLib,
                O.CG.Threads, O.LinkArgs);
  }
};

} // namespace

namespace {

/// The names in the part of the text between \p Begin and \p End.
void namesIn(const SourceManager &SM, SourceLoc Begin, SourceLoc End,
             llvm::StringSet<> &Names) {
  StringRef Text = SM.getTextFrom(Begin).take_front(End.Offset - Begin.Offset);
  while (!Text.empty()) {
    StringRef Word =
        Text.take_while([](char C) { return llvm::isAlnum(C) || C == '_'; });
    if (!Word.empty())
      Names.insert(Word);
    Text = Text.drop_front(std::max<size_t>(Word.size(), 1));
  }
}

/// Takes out of \p Diags, from \p First on, what may only follow from the
/// errors of syntax: what is in the damaged part of the program, and what
/// is said elsewhere of a name declared there.
void dropConsequences(DiagnosticEngine &Diags, size_t First,
                      const TranslationUnit &TU) {
  const SourceManager &SM = Diags.getSourceManager();
  llvm::StringSet<> Lost;
  Lost.insert("error"); // the type `<error>`
  bool Unknown = false;
  for (const TranslationUnit::Damage &D : TU.Damages) {
    if (D.Fn)
      Lost.insert(D.Fn->Name);
    if (!D.Fn || D.Lost)
      namesIn(SM, D.Begin, D.End, Lost);
    Unknown |= D.Lost;
  }
  auto In = [](SourceLoc Loc, const TranslationUnit::Damage &D) {
    return Loc.Offset >= D.Begin.Offset && Loc.Offset < D.End.Offset;
  };
  Diags.drop(First, [&](const Diagnostic &Diag) {
    for (const TranslationUnit::Damage &D : TU.Damages) {
      if (!In(Diag.Loc, D))
        continue;
      // Before the statement that has the error, the body is what was
      // written; not what a statement around that one says of itself.
      if (!D.Fn || D.Stmts.empty() ||
          Diag.Loc.Offset <= D.Fn->BodyBegin.Offset ||
          Diag.Loc.Offset >= D.Stmts.back().Offset)
        return true;
      for (SourceLoc Around : D.Stmts)
        if (Around.Offset == Diag.Loc.Offset)
          return true;
    }
    // What is quoted in the message.
    StringRef Text = Diag.Message;
    // A name that is not found, an operator, the function a concept
    // requires may be what was lost.
    if (Unknown)
      for (StringRef Says :
           {"satisfy", "no overload", "undeclared", "unknown", "no function",
            "no field", "cannot deduce", "not a 'const fn'"})
        if (Text.contains(Says))
          return true;
    for (size_t At = 0; (At = Text.find('\'', At)) != StringRef::npos;) {
      size_t End = Text.find('\'', At + 1);
      StringRef Quoted = Text.slice(At + 1, End);
      while (!Quoted.empty()) {
        StringRef Word = Quoted.take_while(
            [](char C) { return llvm::isAlnum(C) || C == '_'; });
        if (Lost.contains(Word))
          return true;
        Quoted = Quoted.drop_front(std::max<size_t>(Word.size(), 1));
      }
      if (End == StringRef::npos)
        break;
      At = End + 1;
    }
    return false;
  });
}

/// Leaves the functions that have errors without a body, as those of
/// another object, so that the moves of the others are checked. False when
/// an error is not in a function: what the others are is not known.
bool setAsideBroken(TranslationUnit &TU, const DiagnosticEngine &Diags) {
  for (const TranslationUnit::Damage &D : TU.Damages)
    if (D.Lost)
      return false;
  std::vector<FunctionDecl *> Broken;
  for (FunctionDecl *F : TU.Functions) {
    bool Damaged =
        llvm::any_of(TU.Damages, [&](const TranslationUnit::Damage &D) {
          return D.Fn == F;
        });
    if (F->Body && (Damaged || F->BodyHasErrors))
      Broken.push_back(F);
  }
  auto InBroken = [&](SourceLoc Loc) {
    return llvm::any_of(Broken, [&](const FunctionDecl *F) {
      return (Loc.Offset >= F->BodyBegin.Offset &&
              Loc.Offset < F->End.Offset) ||
             Loc.Offset == F->Loc.Offset;
    });
  };
  for (const Diagnostic &D : Diags.getDiagnostics())
    if (D.Level == DiagLevel::Error && !InBroken(D.Loc) &&
        llvm::none_of(TU.Damages, [&](const TranslationUnit::Damage &Da) {
          return D.Loc.Offset >= Da.Begin.Offset &&
                 D.Loc.Offset <= Da.End.Offset;
        }))
      return false;
  for (FunctionDecl *F : Broken)
    if (F->IsConst) // a constant, a size may need it
      return false;
  llvm::erase_if(TU.Lambdas,
                 [&](const FunctionDecl *L) { return InBroken(L->Loc); });
  for (FunctionDecl *F : Broken) {
    F->Body = nullptr;
    F->IsImported = true;
  }
  return true;
}

} // namespace

bool sverd::checkFile(
    const CheckRequest &R, const char *Argv0, std::string &Error,
    llvm::function_ref<void(const DiagnosticEngine &,
                            const std::vector<CheckedImport> &)>
        Done) {
  Options O;
  O.Input = R.Path;
  O.ImportDirs = R.ImportDirs;
  O.StdDir = findStdDir(Argv0);
  O.Open = &R.Open;
  auto Text = readSource(O.Input, O);
  if (!Text) {
    Error = Text.getError().message();
    return false;
  }
  SourceManager SM(O.Input, *Text);
  DiagnosticEngine Diags(SM, llvm::nulls());
  Diags.setQuiet(true);
  ASTContext Ctx;
  std::string ModuleName = defaultModuleName(O.Input);
  TranslationUnit TU;
  TU.ModuleName = ModuleName;
  Ctx.Recover = true;
  ModuleInfo *Root = parseMainFile(SM, Diags, Ctx, TU, O.Prelude);
  ModuleLoader(SM, Diags, Ctx, TU, O).load(Root, O.Input);
  // The phases of compile(), each on what has no error for those before:
  // an error of syntax in a function does not hide those of the others.
  // Sema lives until the instances are made.
  std::optional<Sema> S;
  bool Parsed = Diags.getNumErrors() == TU.SyntaxErrors;
  if (Parsed) {
    size_t First = Diags.getDiagnostics().size();
    S.emplace(Ctx, Diags);
    S->check(TU);
    Parsed = !Diags.hasErrors() || setAsideBroken(TU, Diags);
    if (!TU.Damages.empty())
      dropConsequences(Diags, First, TU);
  }
  if (Parsed) {
    size_t First = Diags.getDiagnostics().size();
    auto Moves = [&] {
      hir::Module HIR = lowerToHIR(TU, Ctx, O.Lower);
      if (monomorphize(HIR, Ctx, Diags) && hir::elaborate(HIR, Ctx, Diags) &&
          !First)
        hir::analyzeEffects(HIR, Diags);
    };
    if (!Diags.hasErrors()) {
      Moves();
    } else {
      // These phases are made for a program without errors: should one
      // stop on this one, what is known already is said all the same.
      llvm::CrashRecoveryContext::Enable();
      if (!llvm::CrashRecoveryContext().RunSafely(Moves))
        Diags.drop(First, [](const Diagnostic &) { return true; });
      llvm::CrashRecoveryContext::Disable();
    }
  }
  std::vector<CheckedImport> Imports;
  for (const ModuleInfo::Import &I : Root->Imports)
    Imports.push_back({I.Loc, I.Name.str()});
  Done(Diags, Imports);
  return true;
}

namespace {} // namespace

bool sverd::isNameChar(char C) { return llvm::isAlnum(C) || C == '_'; }

namespace {

/// The `///` lines before the declaration at \p Loc.
std::string commentBefore(const SourceManager &SM, SourceLoc Loc) {
  std::vector<StringRef> Lines;
  // `struct Point { x: f64 }`: the comment is that of the struct.
  if (Loc.isValid() && SM.getLineText(Loc)
                               .take_front(SM.getLineCol(Loc).Col - 1)
                               .find_first_of("{(,") != StringRef::npos)
    return "";
  while (Loc.isValid()) {
    LineCol LC = SM.getLineCol(Loc);
    if (LC.Line <= 1 || LC.Col > Loc.Offset)
      break;
    Loc = SourceLoc(Loc.Offset - LC.Col); // the end of the line before
    StringRef Line = SM.getLineText(Loc).trim();
    if (Line.starts_with("[[") && Lines.empty())
      continue;
    // `//` too in a program, whose comments may all be so; not a ruler.
    if (!Line.consume_front("///") &&
        (Loc.isPrelude() || !SM.isInMainFile(Loc) || Line.starts_with("//--") ||
         Line.starts_with("//=") || !Line.consume_front("//")))
      break;
    Line.consume_front(" ");
    Lines.push_back(Line);
  }
  std::reverse(Lines.begin(), Lines.end());
  return llvm::join(Lines, "\n");
}

/// The modules whose file is in one of \p Dirs, under \p Sub.
void completeModules(const std::vector<std::string> &Dirs, StringRef Sub,
                     StringRef Self, std::vector<Completion> &Found) {
  std::set<std::string> Names;
  for (const std::string &Dir : Dirs) {
    llvm::SmallString<256> Path(Dir.empty() ? "." : Dir);
    llvm::sys::path::append(Path, Sub);
    std::error_code EC;
    for (llvm::sys::fs::directory_iterator It(Path, EC), End; !EC && It != End;
         It.increment(EC)) {
      StringRef Stem = llvm::sys::path::stem(It->path());
      if (Stem.empty() || llvm::isDigit(Stem[0]) ||
          !llvm::all_of(Stem, isNameChar) || realPath(It->path()) == Self)
        continue;
      if (llvm::sys::path::extension(It->path()) == ".sverd")
        Names.insert(Stem.str());
    }
  }
  for (const std::string &Name : Names)
    Found.push_back({Completion::Module, Name, "module"});
}

} // namespace

namespace {} // namespace

void sverd::analyse(const Options &O, std::string Text, SourceLoc Cursor,
                    llvm::function_ref<void(ASTContext &)> Ask,
                    llvm::function_ref<void(SourceManager &, Sema &,
                                            ASTContext &, ModuleInfo *)>
                        Done) {
  SourceManager SM(O.Input, std::move(Text));
  DiagnosticEngine Diags(SM, llvm::nulls());
  Diags.setQuiet(true);
  ASTContext Ctx;
  Ctx.CompletionName = CompletionMarker;
  Ctx.CompletionLoc = Cursor;
  Ask(Ctx);
  std::string ModuleName = defaultModuleName(O.Input);
  TranslationUnit TU;
  TU.ModuleName = ModuleName;
  ModuleInfo *Root = parseMainFile(SM, Diags, Ctx, TU, O.Prelude);
  ModuleLoader(SM, Diags, Ctx, TU, O).load(Root, O.Input);
  Sema S(Ctx, Diags);
  S.check(TU);
  Done(SM, S, Ctx, Root);
}

std::optional<std::string> sverd::readFor(const CheckRequest &R,
                                          const char *Argv0, Options &O,
                                          std::string &Error) {
  O.Input = R.Path;
  O.ImportDirs = R.ImportDirs;
  O.StdDir = findStdDir(Argv0);
  O.Open = &R.Open;
  auto Source = readSource(O.Input, O);
  if (!Source) {
    Error = Source.getError().message();
    return std::nullopt;
  }
  return std::move(*Source);
}

namespace {

/// Where a call is written.
struct CallSite {
  size_t NameBegin, NameEnd; ///< `f`
  size_t End;                ///< its `)`, or the cursor when it has none
  unsigned Param = 0;
};

/// The innermost call of \p Text whose parentheses hold \p Offset.
std::optional<CallSite> callAt(const std::string &Text, size_t Offset) {
  SourceManager SM("", Text);
  DiagnosticEngine Quiet(SM, llvm::nulls());
  Quiet.setQuiet(true);
  Lexer Lex(Quiet, Text, 0);
  std::vector<Token> Tokens;
  size_t Cursor = std::string::npos;
  for (Token T = Lex.next(); T.isNot(TokenKind::Eof); T = Lex.next()) {
    if (Cursor == std::string::npos && T.Loc.Offset >= Offset)
      Cursor = Tokens.size();
    Tokens.push_back(T);
  }
  Cursor = std::min(Cursor, Tokens.size());
  using TK = TokenKind;
  struct Open {
    size_t At;
    unsigned Commas = 0;
  };
  std::vector<Open> Stack;
  for (size_t I = 0; I != Cursor; ++I) {
    const Token &T = Tokens[I];
    if (T.is(TK::LParen) || T.is(TK::LBracket) || T.is(TK::LBrace))
      Stack.push_back({I});
    else if (T.is(TK::RParen) || T.is(TK::RBracket) || T.is(TK::RBrace)) {
      if (!Stack.empty())
        Stack.pop_back();
    } else if (T.is(TK::Comma) && !Stack.empty())
      ++Stack.back().Commas;
    else if (T.is(TK::ColonColon) && I + 1 < Cursor &&
             Tokens[I + 1].is(TK::Less)) {
      // `f::<i32, f64>`: these commas are not those of the call.
      int Depth = 0;
      for (++I; I != Cursor; ++I) {
        Depth += Tokens[I].is(TK::Less);
        Depth -= Tokens[I].is(TK::Greater) + 2 * Tokens[I].is(TK::Shr);
        if (Depth <= 0)
          break;
      }
      if (I == Cursor)
        break;
    }
  }
  // Those that are open between the call and the cursor: `f((a +`.
  unsigned Inside = 0;
  for (; !Stack.empty(); Stack.pop_back(), ++Inside) {
    Open In = Stack.back();
    if (Tokens[In.At].is(TK::LBrace))
      return std::nullopt; // a block, a struct literal
    if (Tokens[In.At].is(TK::LBracket) || In.At == 0)
      continue;
    size_t Name = In.At - 1;
    if (Tokens[Name].is(TK::RBracket))
      return std::nullopt; // the parameters of a lambda
    if (Tokens[Name].is(TK::Greater) || Tokens[Name].is(TK::Shr)) {
      int Depth = 0;
      do {
        Depth += Tokens[Name].is(TK::Greater) + 2 * Tokens[Name].is(TK::Shr);
        Depth -= Tokens[Name].is(TK::Less);
      } while (Depth > 0 && Name-- != 0);
      if (Depth > 0 || Name < 2)
        continue;
      Name -= Tokens[Name - 1].is(TK::ColonColon) ? 2 : 1;
    }
    if (Tokens[Name].isNot(TK::Identifier))
      continue; // `(a + b)`
    if (Name != 0 && Tokens[Name - 1].is(TK::KwFn))
      return std::nullopt; // its declaration
    CallSite C;
    C.NameBegin = Tokens[Name].Loc.Offset;
    C.NameEnd = C.NameBegin + Tokens[Name].Text.size();
    C.End = Offset;
    C.Param = In.Commas;
    // Its end: not past the statement.
    int Depth = 0;
    for (size_t I = Cursor; I != Tokens.size(); ++I) {
      const Token &T = Tokens[I];
      if (T.is(TK::LParen) || T.is(TK::LBracket))
        ++Depth;
      else if (T.is(TK::Semi) || T.is(TK::LBrace) || T.is(TK::RBrace))
        break;
      else if (T.is(TK::RParen) || T.is(TK::RBracket)) {
        if (Depth) {
          --Depth;
        } else if (Inside) {
          --Inside;
        } else {
          if (T.is(TK::RParen))
            C.End = T.Loc.Offset + 1;
          break;
        }
      }
    }
    return C;
  }
  return std::nullopt;
}

/// What the comment of a function says of its parameter \p Name, in a line
/// `- \`name\`: ...`.
std::string paramDoc(StringRef Doc, StringRef Name) {
  llvm::SmallVector<StringRef> Lines;
  Doc.split(Lines, '\n');
  std::string Text;
  for (StringRef L : Lines) {
    if (!Text.empty()) {
      if (!L.starts_with("  "))
        break;
      Text += " " + L.trim().str();
    } else if (L.consume_front("- `") && L.consume_front(Name) &&
               L.consume_front("`:"))
      Text = L.trim().str();
  }
  return Text;
}

/// Whether a value of type \p Has is of the type \p Want, where a name of
/// \p Generics stands for any.
bool fits(StringRef Want, StringRef Has,
          const std::vector<std::string> &Generics) {
  if (Want == Has)
    return true;
  if (Generics.empty())
    return false;
  std::string Pattern = "^";
  while (!Want.empty()) {
    StringRef Word = Want.take_while(isNameChar);
    if (Word.empty()) {
      Pattern += llvm::Regex::escape(Want.take_front());
      Want = Want.drop_front();
      continue;
    }
    Pattern += llvm::is_contained(Generics, Word) ? ".+" : Word.str();
    Want = Want.drop_front(Word.size());
  }
  return llvm::Regex(Pattern + "$").match(Has);
}

} // namespace

std::string sverd::preludeFile(const char *Argv0) {
  std::string Std = findStdDir(Argv0);
  if (Std.empty())
    return "";
  llvm::SmallString<256> Path(llvm::sys::path::parent_path(Std));
  llvm::sys::path::append(Path, "prelude.sverd");
  return llvm::sys::fs::exists(Path) ? std::string(Path) : "";
}

bool sverd::helpWithCall(const CheckRequest &R, size_t Offset,
                         const char *Argv0, std::string &Error,
                         CallHelp &Help) {
  Options O;
  std::optional<std::string> Text = readFor(R, Argv0, O, Error);
  if (!Text)
    return false;
  std::optional<CallSite> C = callAt(*Text, std::min(Offset, Text->size()));
  if (!C)
    return true;
  Help.Param = C->Param;
  std::string Name = Text->substr(C->NameBegin, C->NameEnd - C->NameBegin);
  // The call is its name alone: what is written of its arguments does not
  // matter, and may not be complete.
  std::string Marked = Text->substr(0, C->NameBegin) + CompletionMarker + " " +
                       Text->substr(C->End);
  analyse(
      O, std::move(Marked), SourceLoc(C->NameBegin),
      [&](ASTContext &Ctx) { Ctx.SignaturesOf = Name; },
      [&](SourceManager &SM, Sema &S, ASTContext &, ModuleInfo *) {
        Help.Signatures = std::move(S.Signatures);
        for (Signature &Sig : Help.Signatures) {
          if (Sig.Doc.empty())
            Sig.Doc = commentBefore(SM, Sig.Loc);
        }
      });
  llvm::stable_sort(
      Help.Signatures,
      [](const Signature &A, const Signature &B) { return A.Rank < B.Rank; });
  std::string Doc;
  for (const Signature &S : Help.Signatures)
    if (Doc.empty())
      Doc = S.Doc;
  for (Signature &S : Help.Signatures) {
    if (S.Doc.empty())
      S.Doc = Doc;
    for (Signature::Param &P : S.Params)
      P.Doc = paramDoc(S.Doc, StringRef(P.Text).split(':').first);
  }
  // The first that takes as many arguments.
  for (size_t I = 0; I != Help.Signatures.size(); ++I)
    if (Help.Param < Help.Signatures[I].Params.size() ||
        Help.Signatures[I].Variadic) {
      Help.Active = I;
      break;
    }
  return true;
}

bool sverd::completeArgument(const CheckRequest &R, size_t Offset,
                             const char *Argv0, std::string &Error,
                             std::vector<Completion> &Found, bool &InCall) {
  CallHelp Help;
  if (!helpWithCall(R, Offset, Argv0, Error, Help))
    return false;
  InCall = !Help.Signatures.empty();
  if (!InCall)
    return true;
  std::vector<Completion> Names;
  if (!completeFile(R, Offset, Argv0, Error, Names))
    return false;
  std::set<std::string> Seen;
  unsigned Order = 0;
  // The signature the editor shows comes first.
  std::rotate(Help.Signatures.begin(), Help.Signatures.begin() + Help.Active,
              Help.Signatures.begin() + Help.Active + 1);
  for (const Signature &S : Help.Signatures) {
    if (Help.Param >= S.Params.size())
      continue;
    const Signature::Param &P = S.Params[Help.Param];
    std::string Doc = "Argument `" + P.Text + "`";
    if (!P.Doc.empty())
      Doc += ": " + P.Doc;
    if (!S.Doc.empty())
      Doc += "\n\n" + S.Doc;
    // What the program has before the values that can be written.
    auto Add = [&](Completion::Kind K, const std::string &Text,
                   const std::string &Detail, bool IsValue = false) {
      if (Seen.insert(Text).second)
        Found.push_back(
            {K, Text, Detail, SourceLoc(), 2 * Order + IsValue, {}, Doc});
    };
    for (const Completion &C : Names) {
      if (C.K != Completion::Variable && C.K != Completion::Constant)
        continue;
      StringRef Has = C.Detail, Want = P.Type;
      bool IsArray = Has.starts_with("Array<");
      if (fits(Want, Has, S.Generics))
        Add(C.K, C.Name, C.Detail);
      else if (Want.starts_with("&mut ")) {
        if (C.Mutable && fits(Want.drop_front(5), Has, S.Generics))
          Add(C.K, "&mut " + C.Name, C.Detail);
      } else if (Want.starts_with("&")) {
        if (C.K == Completion::Variable &&
            fits(Want.drop_front(), Has, S.Generics))
          Add(C.K, "&" + C.Name, C.Detail);
      } else if (IsArray &&
                 fits(Want, ("View<" + Has.drop_front(6)).str(), S.Generics))
        Add(C.K, C.Name + ".view()", C.Detail);
      else if (IsArray && C.Mutable &&
               fits(Want, ("View<mut " + Has.drop_front(6)).str(), S.Generics))
        Add(C.K, C.Name + ".view_mut()", C.Detail);
      else if (Want == "str" && Has == "String")
        Add(C.K, C.Name + ".as_str()", C.Detail);
    }
    for (const std::string &V : P.Values)
      Add(StringRef(V).contains("::") ? Completion::Variant
                                      : Completion::Keyword,
          V, P.Type, /*IsValue=*/true);
    ++Order;
  }
  return true;
}

bool sverd::lookupFile(const CheckRequest &R, size_t Offset, const char *Argv0,
                       std::string &Error,
                       llvm::function_ref<void(const SourceManager &,
                                               const std::vector<Completion> &)>
                           Done) {
  Options O;
  std::optional<std::string> Source = readFor(R, Argv0, O, Error);
  if (!Source)
    return false;
  StringRef Text = *Source;
  Offset = std::min(Offset, Text.size());
  size_t Begin = Offset, End = Offset;
  while (Begin != 0 && isNameChar(Text[Begin - 1]))
    --Begin;
  while (End != Text.size() && isNameChar(Text[End]))
    ++End;
  StringRef Name = Text.slice(Begin, End);
  std::vector<Completion> Found;
  if (Name.empty() || llvm::isDigit(Name.front())) {
    Done(SourceManager("", ""), Found);
    return true;
  }
  // The file a module is in.
  auto ModuleFile = [&](StringRef Sub, StringRef Module) -> std::string {
    for (const std::string &Dir : moduleDirs(O.Input, O)) {
      llvm::SmallString<256> Path(Dir.empty() ? "." : Dir);
      llvm::sys::path::append(Path, Sub, Module + ".sverd");
      if (llvm::sys::fs::exists(Path))
        return std::string(Path);
    }
    return "";
  };
  size_t LineBegin = Text.rfind('\n', Begin);
  LineBegin = LineBegin == StringRef::npos ? 0 : LineBegin + 1;
  if (StringRef Path = Text.slice(LineBegin, Begin).ltrim();
      Path.consume_front("import ")) {
    std::string Sub;
    for (Path = Path.ltrim(); Path.contains("::");) {
      auto [Dir, Rest] = Path.split("::");
      Sub += (Sub.empty() ? "" : "/") + Dir.str();
      Path = Rest;
    }
    Completion C{Completion::Module, Name.str(), "module " + Name.str()};
    C.File = ModuleFile(Sub, Name);
    if (!C.File.empty())
      Found.push_back(std::move(C));
    Done(SourceManager("", ""), Found);
    return true;
  }
  auto Finish = [&](SourceManager &SM, ModuleInfo *Root) {
    for (Completion &C : Found) {
      if (C.Doc.empty())
        C.Doc = commentBefore(SM, C.Loc);
      if (C.K == Completion::Module)
        for (const ModuleInfo::Import &I : Root->Imports)
          if (I.Name == C.Name)
            C.File = ModuleFile(I.Dir, I.Name);
    }
    Done(SM, Found);
  };
  bool Known = false;
  analyse(
      O, Text.str(), SourceLoc(Begin),
      [](ASTContext &Ctx) { Ctx.Querying = true; },
      [&](SourceManager &SM, Sema &S, ASTContext &, ModuleInfo *Root) {
        S.findDeclared();
        if (!S.Use)
          return;
        Known = true;
        Found.push_back(std::move(*S.Use));
        Finish(SM, Root);
      });
  if (Known)
    return true;
  // A name of the language, or in what could not be checked: what the
  // completion would offer there under this name.
  analyse(
      O,
      Text.take_front(Begin).str() + CompletionMarker + Text.substr(End).str(),
      SourceLoc(Begin), [&](ASTContext &Ctx) { Ctx.SignaturesOf = Name; },
      [&](SourceManager &SM, Sema &S, ASTContext &, ModuleInfo *Root) {
        S.completeDropped(Root);
        std::set<uint32_t> Seen;
        for (Signature &Sig : S.Signatures)
          if (!Sig.Loc.isValid() || Seen.insert(Sig.Loc.Offset).second)
            Found.push_back({Completion::Function,
                             Name.str(),
                             Sig.Label,
                             Sig.Loc,
                             Sig.Rank,
                             {},
                             Sig.Doc});
        llvm::stable_sort(Found, [](const Completion &A, const Completion &B) {
          return A.Rank < B.Rank;
        });
        if (Found.empty())
          for (Completion &C : S.Completions)
            if (C.Name == Name && C.K != Completion::Keyword)
              Found.push_back(C);
        // An attribute, a word of the language: not in a comment.
        if (StringRef Doc = languageDoc(Name); Found.empty() && !Doc.empty()) {
          SourceManager Alone("", Text.str());
          DiagnosticEngine Quiet(Alone, llvm::nulls());
          Quiet.setQuiet(true);
          Lexer Lex(Quiet, Text, 0);
          Token T = Lex.next();
          while (T.isNot(TokenKind::Eof) && T.Loc.Offset < Begin)
            T = Lex.next();
          if (T.isNot(TokenKind::Eof) && T.Loc.Offset == Begin)
            Found.push_back({Completion::Keyword,
                             Name.str(),
                             Name.str(),
                             SourceLoc(),
                             0,
                             {},
                             Doc.str()});
        }
        Finish(SM, Root);
      });
  return true;
}

bool sverd::completeFile(const CheckRequest &R, size_t Offset,
                         const char *Argv0, std::string &Error,
                         std::vector<Completion> &Found) {
  Options O;
  std::optional<std::string> Source = readFor(R, Argv0, O, Error);
  if (!Source)
    return false;
  StringRef Text = *Source;
  Offset = std::min(Offset, Text.size());
  // The name begun, and its end when the cursor is inside it.
  size_t Begin = Offset, End = Offset;
  while (Begin != 0 && isNameChar(Text[Begin - 1]))
    --Begin;
  while (End != Text.size() && isNameChar(Text[End]))
    ++End;
  if (Begin != Offset && llvm::isDigit(Text[Begin]))
    return true; // a number
  StringRef Before = Text.take_front(Begin);
  if (Before.ends_with(".") && !Before.ends_with("..") && Before.size() > 1 &&
      llvm::isDigit(Before[Before.size() - 2])) {
    StringRef Number = Before.drop_back();
    size_t From = Number.size();
    while (From != 0 && isNameChar(Number[From - 1]))
      --From;
    if (llvm::isDigit(Number[From]))
      return true; // `1.`
  }
  StringRef Line = Before.substr(Before.rfind('\n') + 1);
  // `import io::`: the files, and not what they declare.
  if (StringRef Path = Line.ltrim(); Path.consume_front("import ")) {
    std::string Sub;
    Path = Path.ltrim();
    while (!Path.empty()) {
      auto [Dir, Rest] = Path.split("::");
      if (Rest.data() == Dir.end() || !llvm::all_of(Dir, isNameChar))
        return true;
      Sub += (Sub.empty() ? "" : "/") + Dir.str();
      Path = Rest;
    }
    completeModules(moduleDirs(O.Input, O), Sub, realPath(O.Input), Found);
    if (Sub.empty())
      Found.push_back({Completion::Keyword, "c", "import c \"header.h\";"});
    return true;
  }
  // An attribute.
  if (size_t Open = Line.rfind("[[");
      Open != StringRef::npos &&
      (Line.take_front(Open).trim().empty() ||
       Line.take_front(Open).rtrim().ends_with("]]") ||
       Line.take_front(Open).contains("fn ")) &&
      !Line.substr(Open).contains(']') &&
      llvm::all_of(Line.substr(Open + 2), [](char C) {
        return isNameChar(C) || C == ',' || C == ' ';
      })) {
    for (const char *Name : {"inline", "noinline", "cold", "pure", "elemental",
                             "may_alias", "replaces", "fused", "export_name"})
      Found.push_back({Completion::Keyword,
                       Name,
                       "attribute",
                       SourceLoc(),
                       0,
                       {},
                       languageDoc(Name).str()});
    return true;
  }

  std::string Marked = Before.str() + CompletionMarker + Text.substr(End).str();
  auto Place = ASTContext::CP_None;
  analyse(
      O, std::move(Marked), SourceLoc(Begin), [](ASTContext &) {},
      [&](SourceManager &SM, Sema &S, ASTContext &Ctx, ModuleInfo *Root) {
        S.completeDropped(Root);
        Place = Ctx.CompletionAt;
        Found = std::move(S.Completions);
        for (Completion &C : Found)
          if (C.Doc.empty()) {
            C.Doc = commentBefore(SM, C.Loc);
            // That of another overload, when the first has none.
            for (SourceLoc Loc : C.Overloads)
              if (C.Doc.empty())
                C.Doc = commentBefore(SM, Loc);
          }
      });
  if (Found.empty() && Place == ASTContext::CP_Item)
    for (const char *Name : {"fn", "struct", "enum", "impl", "concept", "const",
                             "import", "pub", "extern", "module"})
      Found.push_back({Completion::Keyword, Name, ""});
  return true;
}

int sverd::runDriver(int Argc, const char *const *Argv) {
  Options O;
  int Exit = 0;
  if (!parseArgs(Argc, Argv, O, Exit))
    return Exit;
  O.StdDir = findStdDir(Argv[0]);
  if (O.BuildDir.empty())
    return compile(O, Argv[0]);

  auto Buffer = llvm::MemoryBuffer::getFile(O.Input, /*IsText=*/true);
  if (!Buffer) {
    llvm::errs() << "sverdc: error: cannot read '" << O.Input
                 << "': " << Buffer.getError().message() << '\n';
    return 2;
  }
  SourceManager SM(O.Input, (*Buffer)->getBuffer().str());
  DiagnosticEngine Diags(SM, llvm::errs());
  return Builder(O, Argv[0], SM, Diags).run();
}
