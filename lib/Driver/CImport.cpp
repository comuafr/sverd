//===----------------------------------------------------------------------===//
// `import c "header.h";` (plan §3.15).
//
// Clang parses the header; what it declares is written as Sverd source,
// which the driver then reads as it reads a module. Mapping:
//
//   int, long, ...     the integer of the same width (`char` is `u8`, the
//                      type of the elements of a string literal)
//   size_t, ptrdiff_t  usize, isize
//   float, double      f32, f64
//   T *, const T *     *mut T, *T (`*mut void` for a type not expressed)
//   struct             struct, when all its fields are expressed
//   enum               enum with the values of C, and a constant for each
//                      enumerator, C naming them without the type; its
//                      integer type when it has no name or is not 32 bits
//   function pointer   fn(...) -> R
//   #define N 42       const N: i32 = 42;
//
// A declaration that needs anything else (union, bit-field, `long double`,
// complex, vector, a keyword of Sverd as its name) is left out, and the
// reason kept for the diagnostic of its use.
//===----------------------------------------------------------------------===//

#include "sverd/Driver/CImport.h"
#include "sverd/Lex/Token.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/Decl.h"
#include "clang/AST/RecordLayout.h"
#include "clang/AST/RecursiveASTVisitor.h"
#include "clang/Basic/Diagnostic.h"
#include "clang/Basic/SourceManager.h"
#include "clang/Basic/TargetInfo.h"
#include "clang/CodeGen/CodeGenAction.h"
#include "clang/Frontend/ASTUnit.h"
#include "clang/Lex/MacroInfo.h"
#include "clang/Lex/Preprocessor.h"
#include "clang/Tooling/Tooling.h"
#include "llvm/ADT/APFloat.h"
#include "llvm/ADT/APSInt.h"
#include "llvm/ADT/SmallString.h"
#include "llvm/ADT/StringExtras.h"
#include "llvm/IR/LLVMContext.h"
#include "llvm/IR/Module.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/Path.h"
#include "llvm/Support/raw_ostream.h"

using namespace sverd;

namespace {

bool isSverdWord(llvm::StringRef Name) {
#define X(Kind, Spelling)                                                      \
  if (Name == Spelling)                                                        \
    return true;
  SVERD_KEYWORDS(X)
#undef X
  static const char *const Types[] = {
      "i8",    "i16",  "i32",    "i64",    "isize", "u8",   "u16",
      "u32",   "u64",  "usize",  "f32",    "f64",   "bool", "void",
      "Array", "View", "Option", "Result", "Self",  "c",    "_"};
  for (const char *T : Types)
    if (Name == T)
      return true;
  return false;
}

/// Keeps the first error of the header.
class FirstError : public clang::DiagnosticConsumer {
public:
  std::string Message;
  void HandleDiagnostic(clang::DiagnosticsEngine::Level Level,
                        const clang::Diagnostic &Info) override {
    if (Level < clang::DiagnosticsEngine::Error || !Message.empty())
      return;
    llvm::SmallString<128> Text;
    Info.FormatDiagnostic(Text);
    if (Info.getLocation().isValid() && Info.hasSourceManager()) {
      clang::PresumedLoc P =
          Info.getSourceManager().getPresumedLoc(Info.getLocation());
      if (P.isValid())
        Message = (llvm::Twine(P.getFilename()) + ":" +
                   llvm::Twine(P.getLine()) + ": ")
                      .str();
    }
    Message += Text.str();
  }
};

class Writer {
  clang::ASTContext &C;
  std::set<std::string> &Known;
  std::map<std::string, std::string> &Skipped;
  /// The structs written or being written, and those that cannot be.
  std::map<const clang::RecordDecl *, std::string> Structs;
  std::set<const clang::RecordDecl *> Opaque;
  /// The enums written, and those that are their integer type.
  std::map<const clang::EnumDecl *, std::string> Enums;
  std::string Consts, Types, Functions, Wrappers, Thunks;

  static std::string intType(unsigned Bits, bool Signed) {
    return (Signed ? "i" : "u") + std::to_string(Bits);
  }

  void skip(llvm::StringRef Name, const std::string &Why) {
    if (!Name.empty() && !Known.count(Name.str()))
      Skipped.emplace(Name.str(), Why);
  }

  /// The name of a struct: its tag, or the typedef that names it.
  static std::string recordName(const clang::RecordDecl *RD) {
    if (RD->getIdentifier())
      return RD->getName().str();
    if (const clang::TypedefNameDecl *TD = RD->getTypedefNameForAnonDecl())
      return TD->getName().str();
    return "";
  }

  /// Writes the struct \p RD once; false, with \p Why, when it cannot be.
  bool record(const clang::RecordDecl *RD, std::string &Name,
              std::string &Why) {
    RD = RD->getDefinition();
    if (!RD) {
      Why = "an incomplete struct";
      return false;
    }
    if (auto It = Structs.find(RD); It != Structs.end()) {
      Name = It->second;
      return true;
    }
    if (Opaque.count(RD)) {
      Why = "a struct with a field that is not supported yet";
      return false;
    }
    Name = recordName(RD);
    auto Fail = [&](const char *Reason) {
      Opaque.insert(RD);
      Why = Reason;
      skip(Name, std::string("it is ") + Reason);
      return false;
    };
    if (RD->isUnion())
      return Fail("a union");
    if (Name.empty())
      return Fail("a struct without a name");
    if (isSverdWord(Name))
      return Fail("a struct whose name is a word of Sverd");
    if (RD->hasAttrs() || RD->hasFlexibleArrayMember())
      return Fail("a struct with attributes or a flexible array member");
    // Already there under this name: an earlier header, or a function.
    bool Declared = Known.count("struct " + Name);
    Structs[RD] = Name;
    std::string Body;
    for (const clang::FieldDecl *F : RD->fields()) {
      std::string FieldWhy, T;
      if (F->isBitField() || F->hasAttrs() || !F->getIdentifier() ||
          !type(F->getType(), T, FieldWhy, /*InSignature=*/false)) {
        Structs.erase(RD);
        return Fail("a struct with a field that is not supported yet");
      }
      std::string FName = F->getName().str();
      if (isSverdWord(FName))
        FName += '_';
      Body += "    pub " + FName + ": " + T + ",\n";
    }
    if (Body.empty()) {
      Structs.erase(RD);
      return Fail("an empty struct");
    }
    if (!Declared) {
      Known.insert("struct " + Name);
      Types += "pub struct " + Name + " {\n" + Body + "}\n";
    }
    return true;
  }

  /// The Sverd type of \p Q in \p Out; false, with \p Why, when there is
  /// none. \p InSignature: a parameter or a result, where a struct by
  /// value is written and refused by the language at the call.
  bool type(clang::QualType Q, std::string &Out, std::string &Why,
            bool InSignature) {
    // The typedefs the plan names, before they become `unsigned long`.
    for (clang::QualType T = Q;;) {
      const auto *TT = T->getAs<clang::TypedefType>();
      if (!TT)
        break;
      llvm::StringRef N = TT->getDecl()->getName();
      if (N == "size_t" || N == "uintptr_t") {
        Out = "usize";
        return true;
      }
      if (N == "ptrdiff_t" || N == "ssize_t" || N == "intptr_t") {
        Out = "isize";
        return true;
      }
      T = TT->getDecl()->getUnderlyingType();
    }
    clang::QualType T = Q.getCanonicalType();
    if (T.isVolatileQualified()) {
      Why = "a volatile type";
      return false;
    }
    // `complex<T>` of the library has the layout of `_Complex` (D89).
    if (const auto *CT = T->getAs<clang::ComplexType>()) {
      const auto *ET = CT->getElementType()->getAs<clang::BuiltinType>();
      if (ET && ET->getKind() == clang::BuiltinType::Float) {
        Out = "complex<f32>";
        return true;
      }
      if (ET && ET->getKind() == clang::BuiltinType::Double) {
        Out = "complex<f64>";
        return true;
      }
      Why = "the type '" + T.getAsString() + "'";
      return false;
    }
    if (const auto *BT = T->getAs<clang::BuiltinType>()) {
      if (BT->getKind() == clang::BuiltinType::Bool) {
        Out = "bool";
        return true;
      }
      if (BT->isInteger()) {
        unsigned Bits = unsigned(C.getTypeSize(T));
        if (Bits > 64) {
          Why = "a 128-bit integer";
          return false;
        }
        // `char` is the element of a string literal, `u8` here.
        bool Char = BT->getKind() == clang::BuiltinType::Char_S ||
                    BT->getKind() == clang::BuiltinType::Char_U;
        Out = intType(Bits, !Char && BT->isSignedInteger());
        return true;
      }
      if (BT->getKind() == clang::BuiltinType::Float) {
        Out = "f32";
        return true;
      }
      if (BT->getKind() == clang::BuiltinType::Double) {
        Out = "f64";
        return true;
      }
      if (BT->getKind() == clang::BuiltinType::Void) {
        Out = "void";
        return true;
      }
      Why = "the type '" + T.getAsString() + "'";
      return false;
    }
    if (const auto *ET = T->getAs<clang::EnumType>()) {
      Out = enumName(ET->getDecl());
      if (!Out.empty())
        return true;
      clang::QualType Under = ET->getDecl()->getIntegerType();
      if (Under.isNull()) {
        Why = "an incomplete enum";
        return false;
      }
      return type(Under, Out, Why, InSignature);
    }
    if (const auto *PT = T->getAs<clang::PointerType>()) {
      clang::QualType To = PT->getPointeeType();
      if (const auto *FT = To->getAs<clang::FunctionProtoType>())
        return function(FT, Out, Why);
      if (To->isFunctionType()) {
        Why = "a function without a prototype";
        return false;
      }
      std::string Inner, InnerWhy;
      // What is behind a pointer need not be expressed.
      if (!type(To.getUnqualifiedType(), Inner, InnerWhy,
                /*InSignature=*/false))
        Inner = "void";
      Out = (To.isConstQualified() ? "*" : "*mut ") + Inner;
      return true;
    }
    if (const auto *RT = T->getAs<clang::RecordType>()) {
      std::string Name;
      if (!record(RT->getDecl(), Name, Why))
        return false;
      Out = Name;
      return true;
    }
    if (const auto *AT = C.getAsConstantArrayType(T)) {
      if (InSignature) {
        Why = "an array by value";
        return false;
      }
      std::string Elem;
      if (!type(AT->getElementType(), Elem, Why, false))
        return false;
      if (AT->getSize().getZExtValue() == 0) {
        Why = "an array of no element";
        return false;
      }
      Out = "[" + std::to_string(AT->getSize().getZExtValue()) + "]" + Elem;
      return true;
    }
    Why = "the type '" + T.getAsString() + "'";
    return false;
  }

  /// `fn(A, B) -> R` for a pointer to a function.
  bool function(const clang::FunctionProtoType *FT, std::string &Out,
                std::string &Why) {
    if (FT->isVariadic()) {
      Why = "a pointer to a variadic function";
      return false;
    }
    Out = "fn(";
    if (FT->getReturnType()->isRecordType()) {
      Why = "a pointer to a function that returns a struct by value";
      return false;
    }
    for (unsigned I = 0; I != FT->getNumParams(); ++I) {
      std::string P;
      if (FT->getParamType(I)->isRecordType()) {
        Why = "a pointer to a function that takes a struct by value";
        return false;
      }
      if (!type(FT->getParamType(I), P, Why, true))
        return false;
      Out += (I ? ", " : "") + P;
    }
    Out += ")";
    std::string R;
    if (!type(FT->getReturnType(), R, Why, true))
      return false;
    if (R != "void")
      Out += " -> " + R;
    return true;
  }

public:
  Writer(clang::ASTContext &C, std::set<std::string> &Known,
         std::map<std::string, std::string> &Skipped)
      : C(C), Known(Known), Skipped(Skipped) {}

  void functionDecl(const clang::FunctionDecl *FD) {
    if (!FD->getIdentifier() || !FD->isExternallyVisible() ||
        FD->isInlineSpecified())
      return;
    std::string Name = FD->getName().str();
    if (llvm::StringRef(Name).starts_with("__") || Known.count(Name))
      return;
    const auto *FT = FD->getType()->getAs<clang::FunctionProtoType>();
    if (!FT)
      return skip(Name, "it has no prototype");
    if (isSverdWord(Name))
      return skip(Name, "its name is a word of Sverd");
    std::string Line = "    fn " + Name + "(", Why, T;
    auto IsByValue = [](clang::QualType Q) {
      return Q->isRecordType() || Q->isAnyComplexType();
    };
    bool ByValue = IsByValue(FT->getReturnType());
    for (unsigned I = 0; I != FT->getNumParams(); ++I)
      ByValue |= IsByValue(FT->getParamType(I));
    if (ByValue)
      return thunk(Name, FT);
    for (unsigned I = 0; I != FT->getNumParams(); ++I) {
      if (!type(FT->getParamType(I), T, Why, true))
        return skip(Name, "it takes " + Why);
      Line += (I ? ", a" : "a") + std::to_string(I) + ": " + T;
    }
    if (FT->isVariadic())
      Line += FT->getNumParams() ? ", ..." : "...";
    Line += ")";
    if (!type(FT->getReturnType(), T, Why, true))
      return skip(Name, "it returns " + Why);
    if (T != "void")
      Line += " -> " + T;
    Known.insert(Name);
    Skipped.erase(Name);
    Functions += Line + ";\n";
  }

  /// A value of the type \p Q for a variable that C fills: zeros. False
  /// when the type has none (a pointer to a function is never null).
  bool zero(clang::QualType Q, std::string &Out) {
    clang::QualType T = Q.getCanonicalType();
    if (T->isBooleanType()) {
      Out = "false";
    } else if (const auto *CT = T->getAs<clang::ComplexType>()) {
      const auto *ET = CT->getElementType()->getAs<clang::BuiltinType>();
      Out = ET && ET->getKind() == clang::BuiltinType::Float
                ? "complex(0.0f32, 0.0f32)"
                : "complex(0.0, 0.0)";
    } else if (const auto *ET = T->getAs<clang::EnumType>()) {
      std::string Name = enumName(ET->getDecl());
      if (Name.empty())
        Out = "0";
      else
        Out =
            Name + "::" +
            ET->getDecl()->getDefinition()->enumerator_begin()->getName().str();
    } else if (T->isIntegerType()) {
      Out = "0";
    } else if (T->isFloatingType()) {
      Out = "0.0";
    } else if (T->isFunctionPointerType()) {
      return false;
    } else if (T->isPointerType()) {
      std::string P, Why;
      if (!type(T, P, Why, false))
        return false;
      Out = "(0usize as " + P + ")";
    } else if (const auto *AT = C.getAsConstantArrayType(T)) {
      std::string E;
      if (!zero(AT->getElementType(), E))
        return false;
      Out = "[" + E + "; " + std::to_string(AT->getSize().getZExtValue()) + "]";
    } else if (const auto *RT = T->getAs<clang::RecordType>()) {
      std::string Name, Why;
      if (!record(RT->getDecl(), Name, Why))
        return false;
      Out = Name + " { ";
      bool First = true;
      for (const clang::FieldDecl *F :
           RT->getDecl()->getDefinition()->fields()) {
        std::string V;
        if (!zero(F->getType(), V))
          return false;
        std::string FName = F->getName().str();
        if (isSverdWord(FName))
          FName += '_';
        Out += (First ? "" : ", ") + FName + ": " + V;
        First = false;
      }
      Out += " }";
    } else {
      return false;
    }
    return true;
  }

  /// A function that takes or returns a struct by value (plan §6.7): a C
  /// thunk passes the structs by pointer, and a Sverd function of the name
  /// and signature of the C one calls the thunk.
  void thunk(const std::string &Name, const clang::FunctionProtoType *FT) {
    if (FT->isVariadic())
      return skip(Name, "it is variadic and passes a struct or a complex "
                        "number by value");
    clang::PrintingPolicy Policy(C.getLangOpts());
    auto CType = [&](clang::QualType Q) {
      return "__typeof__(" + Q.getUnqualifiedType().getAsString(Policy) + ")";
    };
    std::string Why, T;
    clang::QualType Ret = FT->getReturnType();
    bool RetStruct = Ret->isRecordType() || Ret->isAnyComplexType();
    std::string RetTy, Zero;
    if (!type(Ret, RetTy, Why, false))
      return skip(Name, "it returns " + Why);
    if (RetStruct && !zero(Ret, Zero))
      return skip(Name, "it returns a struct with a pointer to a function");
    std::string Sym = "__sverd_thunk_" + Name;
    std::string Decl = "    fn " + Sym + "(", Params, Call, CParams, CArgs;
    if (RetStruct) {
      Decl += "out: *mut " + RetTy;
      Call = "&mut r as *mut " + RetTy;
      CParams = CType(Ret) + " *out";
    }
    for (unsigned I = 0; I != FT->getNumParams(); ++I) {
      clang::QualType P = FT->getParamType(I);
      if (!type(P, T, Why, false))
        return skip(Name, "it takes " + Why);
      std::string A = "a" + std::to_string(I);
      bool Struct = P->isRecordType() || P->isAnyComplexType();
      Params += (I ? ", " : "") + A + ": " + T;
      Decl +=
          (Decl.back() == '(' ? "" : ", ") + A + ": " + (Struct ? "*" + T : T);
      Call += (Call.empty() ? "" : ", ") + (Struct ? "&" + A + " as *" + T : A);
      CParams += (CParams.empty() ? "" : ", ") + CType(P) +
                 (Struct ? " const *" : " ") + A;
      CArgs += (I ? ", " : "") + (Struct ? "*" + A : A);
    }
    bool Void = RetTy == "void";
    Decl += ")" + (RetStruct || Void ? "" : " -> " + RetTy) + ";\n";
    Known.insert(Name);
    Skipped.erase(Name);
    Functions += Decl;
    std::string Body;
    if (RetStruct)
      Body = "let mut r: " + RetTy + " = " + Zero + "; " + Sym + "(" + Call +
             "); return r;";
    else
      Body = (Void ? "" : "return ") + Sym + "(" + Call + ");";
    Wrappers += "[[inline]] pub fn " + Name + "(" + Params + ")" +
                (Void ? "" : " -> " + RetTy) + " { unsafe { " + Body + " } }\n";
    Thunks += "__attribute__((always_inline)) " +
              (RetStruct || Void ? "void" : CType(Ret)) + " " + Sym + "(" +
              (CParams.empty() ? "void" : CParams) + ") { " +
              (RetStruct ? "*out = "
               : Void    ? ""
                         : "return ") +
              Name + "(" + CArgs + "); }\n";
  }

  const std::string &thunks() const { return Thunks; }

  void constant(const std::string &Name, const std::string &Ty,
                const std::string &Value) {
    if (Name.empty() || llvm::StringRef(Name).starts_with("__") ||
        Known.count(Name))
      return;
    if (isSverdWord(Name))
      return skip(Name, "its name is a word of Sverd");
    Known.insert(Name);
    Skipped.erase(Name);
    Consts += "pub const " + Name + ": " + Ty + " = " + Value + ";\n";
  }

  /// The Sverd enum of \p ED, written once; empty when the C enum is only
  /// its integer type: no name, not 32 bits, or no enumerator.
  std::string enumName(const clang::EnumDecl *ED) {
    ED = ED->getDefinition();
    if (!ED)
      return "";
    if (auto It = Enums.find(ED); It != Enums.end())
      return It->second;
    std::string &Name = Enums[ED];
    std::string N = ED->getIdentifier() ? ED->getName().str() : "";
    if (N.empty())
      if (const clang::TypedefNameDecl *TD = ED->getTypedefNameForAnonDecl())
        N = TD->getName().str();
    if (N.empty() || isSverdWord(N) || llvm::StringRef(N).starts_with("__") ||
        C.getTypeSize(ED->getIntegerType()) != 32 || ED->enumerators().empty())
      return "";
    // Declared by an earlier header: the same type.
    if (Known.count("struct " + N))
      return Name = N;
    // A variant per value; a second name of a value is a constant.
    std::string Body, Aliases;
    std::map<int32_t, std::string> ByValue;
    for (const clang::EnumConstantDecl *E : ED->enumerators()) {
      std::string EName = E->getName().str();
      if (isSverdWord(EName))
        return "";
      int32_t V = int32_t(E->getInitVal().getZExtValue());
      auto [It, New] = ByValue.emplace(V, EName);
      if (New)
        Body += (Body.empty() ? "" : ", ") + EName + " = " + std::to_string(V);
      Aliases += "pub const " + EName + ": " + N + " = " + N +
                 "::" + It->second + ";\n";
    }
    for (const clang::EnumConstantDecl *E : ED->enumerators())
      if (Known.count(E->getName().str()))
        return "";
    for (const clang::EnumConstantDecl *E : ED->enumerators()) {
      Known.insert(E->getName().str());
      Skipped.erase(E->getName().str());
    }
    Known.insert("struct " + N);
    Types += "pub enum " + N + " { " + Body + " }\n" + Aliases;
    return Name = N;
  }

  void enumDecl(const clang::EnumDecl *ED) {
    ED = ED->getDefinition();
    if (!ED || !enumName(ED).empty())
      return;
    std::string T, Why;
    if (!type(ED->getIntegerType(), T, Why, false))
      return;
    for (const clang::EnumConstantDecl *E : ED->enumerators())
      constant(E->getName().str(), T, llvm::toString(E->getInitVal(), 10));
  }

  void recordDecl(const clang::RecordDecl *RD) {
    if (!RD->isThisDeclarationADefinition() || RD->isUnion())
      return;
    std::string Name, Why;
    if (!recordName(RD).empty())
      record(RD, Name, Why);
  }

  /// `#define N 42`, `#define X (-1.5)`: a literal, perhaps negated or in
  /// parentheses.
  void macro(llvm::StringRef Name, const clang::MacroInfo *MI,
             clang::Preprocessor &PP) {
    if (MI->isFunctionLike() || MI->getNumTokens() == 0 ||
        MI->getNumTokens() > 4)
      return;
    llvm::ArrayRef<clang::Token> Toks = MI->tokens();
    while (Toks.size() >= 3 && Toks.front().is(clang::tok::l_paren) &&
           Toks.back().is(clang::tok::r_paren))
      Toks = Toks.slice(1, Toks.size() - 2);
    bool Negative = false;
    if (Toks.size() == 2 && Toks[0].is(clang::tok::minus)) {
      Negative = true;
      Toks = Toks.slice(1);
    }
    if (Toks.size() != 1 || !Toks[0].is(clang::tok::numeric_constant))
      return;
    std::string S = PP.getSpelling(Toks[0]);
    llvm::StringRef Body(S);
    bool Hex = Body.starts_with_insensitive("0x");
    bool Float = !Hex && Body.find_first_of(".eE") != llvm::StringRef::npos;
    if (Float) {
      bool Single = Body.ends_with_insensitive("f");
      Body = Body.rtrim("fFlL");
      llvm::APFloat V(0.0);
      auto St = V.convertFromString(Body, llvm::APFloat::rmNearestTiesToEven);
      if (!St) {
        llvm::consumeError(St.takeError());
        return;
      }
      if (!V.isFinite())
        return;
      llvm::SmallString<32> Text;
      V.toString(Text, 17, 0, false);
      std::string Out = Text.str().str();
      if (Out.find_first_of(".eE") == std::string::npos)
        Out += ".0";
      // `1E+20` is not a literal of Sverd without its `.0`.
      if (Out.find('.') == std::string::npos) {
        size_t E = Out.find_first_of("eE");
        Out.insert(E, ".0");
      }
      constant(Name.str(), Single ? "f32" : "f64", (Negative ? "-" : "") + Out);
      return;
    }
    size_t End = Body.find_first_of("uUlL");
    llvm::StringRef Suffix =
        End == llvm::StringRef::npos ? "" : Body.substr(End);
    llvm::StringRef Digits = Body.substr(0, End);
    if (!Suffix.empty() &&
        Suffix.find_first_not_of("uUlL") != llvm::StringRef::npos)
      return;
    llvm::APInt V;
    if (Digits.getAsInteger(0, V) || V.getActiveBits() > 64)
      return;
    uint64_t U = V.getZExtValue();
    bool Unsigned = Suffix.contains_insensitive("u");
    bool Long = Suffix.contains_insensitive("l");
    std::string Ty;
    if (Unsigned)
      Ty = !Long && U <= UINT32_MAX ? "u32" : "u64";
    else if (!Long && U <= uint64_t(INT32_MAX))
      Ty = "i32";
    else if (U <= uint64_t(INT64_MAX))
      Ty = !Long && Hex && U <= UINT32_MAX ? "u32" : "i64";
    else
      Ty = "u64";
    if (Negative && Ty[0] == 'u')
      return;
    constant(Name.str(), Ty, (Negative ? "-" : "") + std::to_string(U));
  }

  std::string text() const {
    std::string Out = Consts + Types;
    if (!Functions.empty())
      Out += "extern \"C\" {\n" + Functions + "}\n";
    return Out + Wrappers;
  }
};

} // namespace

/// The headers that Clang adds to those of C (`stddef.h`, `immintrin.h`):
/// installed with sverdc, else those of the LLVM it was built with.
static const std::string &resourceDir() {
  static const std::string Dir = [] {
    static int Anchor;
    llvm::SmallString<256> Path(llvm::sys::path::parent_path(
        llvm::sys::fs::getMainExecutable(nullptr, &Anchor)));
    llvm::sys::path::append(Path, "../lib/sverd/clang");
    return llvm::sys::fs::is_directory(Path)
               ? std::string(Path)
               : std::string(SVERD_CLANG_RESOURCE_DIR);
  }();
  return Dir;
}

CImport sverd::importCHeader(llvm::StringRef Header,
                             const std::vector<std::string> &Dirs,
                             std::set<std::string> &Known,
                             std::map<std::string, std::string> &Skipped) {
  CImport Result;
  std::vector<std::string> Args = {"-xc", "-std=gnu17", "-w", "-resource-dir",
                                   resourceDir()};
  for (const std::string &Dir : Dirs) {
    Args.push_back("-I");
    Args.push_back(Dir.empty() ? "." : Dir);
  }
  std::string Code = ("#include \"" + Header + "\"\n").str();
  FirstError Errors;
  std::unique_ptr<clang::ASTUnit> AST =
      clang::tooling::buildASTFromCodeWithArgs(
          Code, Args, "sverd_import.c", "sverdc",
          std::make_shared<clang::PCHContainerOperations>(),
          clang::tooling::getClangStripDependencyFileAdjuster(),
          clang::tooling::FileContentMappings(), &Errors);
  if (!Errors.Message.empty() || !AST) {
    Result.Error =
        Errors.Message.empty() ? "Clang could not read it" : Errors.Message;
    return Result;
  }
  clang::ASTContext &C = AST->getASTContext();
  Writer W(C, Known, Skipped);
  // Functions first: a struct and a function may share a name in C
  // (`stat`), and the function is what a call names.
  std::vector<const clang::Decl *> Decls;
  for (const clang::Decl *D : C.getTranslationUnitDecl()->decls())
    Decls.push_back(D);
  for (const clang::Decl *D : Decls)
    if (const auto *ED = llvm::dyn_cast<clang::EnumDecl>(D))
      W.enumDecl(ED);
  clang::Preprocessor &PP = AST->getPreprocessor();
  std::vector<std::pair<std::string, const clang::MacroInfo *>> Macros;
  for (const auto &M : PP.macros())
    if (const clang::MacroInfo *MI = PP.getMacroInfo(M.first);
        MI && !MI->isBuiltinMacro() &&
        !PP.getSourceManager().isWrittenInBuiltinFile(MI->getDefinitionLoc()) &&
        !PP.getSourceManager().isWrittenInCommandLineFile(
            MI->getDefinitionLoc()))
      Macros.emplace_back(M.first->getName().str(), MI);
  llvm::sort(Macros,
             [](const auto &A, const auto &B) { return A.first < B.first; });
  for (const auto &[Name, MI] : Macros)
    W.macro(Name, MI, PP);
  for (const clang::Decl *D : Decls)
    if (const auto *FD = llvm::dyn_cast<clang::FunctionDecl>(D))
      W.functionDecl(FD);
  for (const clang::Decl *D : Decls)
    if (const auto *RD = llvm::dyn_cast<clang::RecordDecl>(D))
      W.recordDecl(RD);
  Result.Text = W.text();
  if (!W.thunks().empty())
    Result.Thunks = ("#include \"" + Header + "\"\n").str() + W.thunks();
  return Result;
}

namespace {
/// Keeps the module Clang made.
class EmitThunks : public clang::EmitLLVMOnlyAction {
  std::unique_ptr<llvm::Module> &Out;

public:
  EmitThunks(llvm::LLVMContext &Context, std::unique_ptr<llvm::Module> &Out)
      : clang::EmitLLVMOnlyAction(&Context), Out(Out) {}
  void EndSourceFileAction() override {
    clang::EmitLLVMOnlyAction::EndSourceFileAction();
    Out = takeModule();
  }
};
} // namespace

std::unique_ptr<llvm::Module>
sverd::compileCThunks(llvm::StringRef Source,
                      const std::vector<std::string> &Dirs,
                      llvm::LLVMContext &Context, std::string &Error) {
  std::vector<std::string> Args = {"-xc", "-std=gnu17",    "-w",
                                   "-O2", "-resource-dir", resourceDir()};
  for (const std::string &Dir : Dirs) {
    Args.push_back("-I");
    Args.push_back(Dir.empty() ? "." : Dir);
  }
  std::unique_ptr<llvm::Module> M;
  bool OK = clang::tooling::runToolOnCodeWithArgs(
      std::make_unique<EmitThunks>(Context, M), Source, Args, "sverd_thunks.c",
      "sverdc");
  if (!OK || !M) {
    Error = "Clang could not compile the thunks of the C functions that "
            "pass structs by value";
    return nullptr;
  }
  return M;
}
