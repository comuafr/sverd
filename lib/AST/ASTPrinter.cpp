#include "sverd/AST/AST.h"
#include "llvm/Support/Format.h"

using namespace sverd;

const char *sverd::getMathFnName(MathFn F) {
  switch (F) {
  case MathFn::Sqrt:
    return "sqrt";
  case MathFn::Exp:
    return "exp";
  case MathFn::Log:
    return "log";
  case MathFn::Sin:
    return "sin";
  case MathFn::Cos:
    return "cos";
  case MathFn::Tan:
    return "tan";
  case MathFn::Floor:
    return "floor";
  case MathFn::Ceil:
    return "ceil";
  case MathFn::Pow:
    return "pow";
  case MathFn::Hypot:
    return "hypot";
  case MathFn::Fma:
    return "fma";
  case MathFn::Abs:
    return "abs";
  case MathFn::Min:
    return "min";
  case MathFn::Max:
    return "max";
  }
  llvm_unreachable("unknown math function");
}

unsigned sverd::getMathFnArity(MathFn F) {
  switch (F) {
  case MathFn::Pow:
  case MathFn::Hypot:
  case MathFn::Min:
  case MathFn::Max:
    return 2;
  case MathFn::Fma:
    return 3;
  default:
    return 1;
  }
}
using llvm::cast;
using llvm::raw_ostream;

const char *sverd::getSpelling(UnaryOp Op) {
  switch (Op) {
  case UnaryOp::Neg:
    return "-";
  case UnaryOp::Not:
    return "!";
  case UnaryOp::BitNot:
    return "~";
  }
  return "";
}

bool sverd::isElementOp(BinaryOp Op) {
  switch (Op) {
  case BinaryOp::Mul:
  case BinaryOp::Div:
  case BinaryOp::Rem:
  case BinaryOp::Add:
  case BinaryOp::Sub:
  case BinaryOp::Shl:
  case BinaryOp::Shr:
  case BinaryOp::BitAnd:
  case BinaryOp::BitXor:
  case BinaryOp::BitOr:
    return true;
  default:
    return false;
  }
}

const char *sverd::getSpelling(BinaryOp Op) {
  static const char *const Names[] = {
      "*", "/", "%",  "+", "-",  "<<", ">>", "&",  "^",
      "|", "<", "<=", ">", ">=", "==", "!=", "&&", "||"};
  return Names[static_cast<unsigned>(Op)];
}

const char *sverd::getSpelling(ReduceOp Op) {
  switch (Op) {
  case ReduceOp::Add:
    return "+";
  case ReduceOp::Mul:
    return "*";
  case ReduceOp::Min:
    return "min";
  case ReduceOp::Max:
    return "max";
  case ReduceOp::And:
    return "&";
  case ReduceOp::Or:
    return "|";
  case ReduceOp::Xor:
    return "^";
  case ReduceOp::LogAnd:
    return "&&";
  case ReduceOp::LogOr:
    return "||";
  }
  return "";
}

namespace {

class Printer {
  raw_ostream &OS;
  unsigned Depth = 0;

  raw_ostream &line() {
    OS << '\n';
    OS.indent(Depth * 2);
    return OS;
  }

  struct Nest {
    Printer &P;
    explicit Nest(Printer &P) : P(P) { ++P.Depth; }
    ~Nest() { --P.Depth; }
  };

public:
  explicit Printer(raw_ostream &OS) : OS(OS) {}

  void type(const TypeRepr *T) {
    if (!T) {
      OS << "void";
      return;
    }
    switch (T->K) {
    case TypeRepr::Value:
      inlineExpr(T->Size);
      return;
    case TypeRepr::Named:
      OS << T->Name;
      return;
    case TypeRepr::Assoc:
      if (T->Inner)
        type(T->Inner);
      else
        OS << T->Name;
      OS << "::" << T->Member;
      return;
    case TypeRepr::Array:
      OS << "[";
      inlineExpr(T->Size);
      OS << "]";
      type(T->Inner);
      return;
    case TypeRepr::Reference:
      OS << (T->Mut ? "&mut " : "&");
      type(T->Inner);
      return;
    case TypeRepr::Pointer:
      OS << (T->Mut ? "*mut " : "*");
      type(T->Inner);
      return;
    case TypeRepr::Function:
      OS << "fn(";
      for (size_t I = 0; I != T->Params.size(); ++I) {
        if (I)
          OS << ", ";
        type(T->Params[I]);
      }
      OS << ")";
      if (T->Inner) {
        OS << " -> ";
        type(T->Inner);
      }
      return;
    case TypeRepr::Instance:
      OS << T->Name;
      typeArgs(T->Args);
      return;
    case TypeRepr::Generic:
      OS << T->Name << (T->Mut ? "<mut " : "<");
      type(T->Inner);
      if (T->Size) {
        OS << ", ";
        inlineExpr(T->Size);
      }
      if (!T->Layout.empty())
        OS << ", " << T->Layout;
      OS << ">";
      return;
    }
  }

  void typeArgs(const std::vector<TypeRepr *> &Args) {
    for (size_t I = 0; I != Args.size(); ++I) {
      OS << (I ? ", " : "<");
      type(Args[I]);
    }
    if (!Args.empty())
      OS << '>';
  }

  void generics(const std::vector<GenericParam> &Params) {
    for (size_t I = 0; I != Params.size(); ++I) {
      OS << (I ? ", " : "<") << Params[I].Name;
      if (Params[I].ValueTy) {
        OS << ": ";
        type(Params[I].ValueTy);
      }
    }
    if (!Params.empty())
      OS << '>';
  }

  void where(const std::vector<WherePredicate> &Preds) {
    for (size_t I = 0; I != Preds.size(); ++I) {
      OS << (I ? ", " : " where ");
      if (Preds[I].Bound) {
        OS << Preds[I].Param << ": ";
        type(Preds[I].Bound);
      } else {
        inlineExpr(Preds[I].Cond);
      }
    }
  }

  /// Array sizes are almost always literals: print those on one line.
  /// A constant expression inside a type, on one line.
  void inlineExpr(const Expr *E) {
    if (const auto *I = llvm::dyn_cast<IntLitExpr>(E)) {
      OS << I->Value << I->Suffix;
    } else if (const auto *N = llvm::dyn_cast<NameExpr>(E)) {
      OS << N->Name;
    } else if (const auto *P = llvm::dyn_cast<ParenExpr>(E)) {
      OS << '(';
      inlineExpr(P->Sub);
      OS << ')';
    } else if (const auto *U = llvm::dyn_cast<UnaryExpr>(E)) {
      OS << getSpelling(U->Op);
      inlineExpr(U->Sub);
    } else if (const auto *B = llvm::dyn_cast<BinaryExpr>(E)) {
      inlineExpr(B->LHS);
      OS << ' ' << getSpelling(B->Op) << ' ';
      inlineExpr(B->RHS);
    } else if (const auto *C = llvm::dyn_cast<CallExpr>(E)) {
      inlineExpr(C->Callee);
      OS << '(';
      for (size_t I = 0; I != C->Args.size(); ++I) {
        OS << (I ? ", " : "");
        inlineExpr(C->Args[I]);
      }
      OS << ')';
    } else if (const auto *Q = llvm::dyn_cast<TypeQueryExpr>(E)) {
      bool IsCopy = Q->Q == TypeQueryExpr::IsCopy;
      OS << (IsCopy ? "is_copy<" : "sizeof(");
      type(Q->Repr);
      OS << (IsCopy ? '>' : ')');
    } else {
      OS << "<expr>";
    }
  }

  void expr(const Expr *E) {
    line() << '(';
    Nest N(*this);
    switch (E->getKind()) {
    case Expr::EK_IntLit:
      OS << "int " << cast<IntLitExpr>(E)->Value << cast<IntLitExpr>(E)->Suffix;
      break;
    case Expr::EK_FloatLit:
      OS << "float " << llvm::format("%g", cast<FloatLitExpr>(E)->Value)
         << cast<FloatLitExpr>(E)->Suffix;
      break;
    case Expr::EK_BoolLit:
      OS << "bool " << (cast<BoolLitExpr>(E)->Value ? "true" : "false");
      break;
    case Expr::EK_StringLit:
      OS << "string \"";
      OS.write_escaped(cast<StringLitExpr>(E)->Value);
      OS << '"';
      break;
    case Expr::EK_Name:
      OS << "name " << cast<NameExpr>(E)->Name;
      typeArgs(cast<NameExpr>(E)->TypeArgs);
      break;
    case Expr::EK_Path:
      OS << "path ";
      if (cast<PathExpr>(E)->QualRepr)
        type(cast<PathExpr>(E)->QualRepr);
      else
        OS << cast<PathExpr>(E)->Qualifier;
      OS << "::" << cast<PathExpr>(E)->Name;
      typeArgs(cast<PathExpr>(E)->TypeArgs);
      break;
    case Expr::EK_TypeQuery: {
      const auto *Q = cast<TypeQueryExpr>(E);
      OS << (Q->Q == TypeQueryExpr::SizeOf ? "sizeof " : "is_copy ");
      type(Q->Repr);
      break;
    }
    case Expr::EK_Paren:
      OS << "paren";
      expr(cast<ParenExpr>(E)->Sub);
      break;
    case Expr::EK_Unary:
      OS << "unary " << getSpelling(cast<UnaryExpr>(E)->Op);
      expr(cast<UnaryExpr>(E)->Sub);
      break;
    case Expr::EK_Binary:
      OS << "binary " << getSpelling(cast<BinaryExpr>(E)->Op);
      expr(cast<BinaryExpr>(E)->LHS);
      expr(cast<BinaryExpr>(E)->RHS);
      break;
    case Expr::EK_Assign: {
      const auto *A = cast<AssignExpr>(E);
      OS << "assign ";
      if (A->HasOp)
        OS << getSpelling(A->Op);
      OS << (A->Rebind ? "=>" : "=");
      expr(A->LHS);
      expr(A->RHS);
      break;
    }
    case Expr::EK_Ternary:
      OS << "ternary";
      expr(cast<TernaryExpr>(E)->Cond);
      expr(cast<TernaryExpr>(E)->Then);
      expr(cast<TernaryExpr>(E)->Else);
      break;
    case Expr::EK_Call:
      OS << "call";
      expr(cast<CallExpr>(E)->Callee);
      for (const Expr *A : cast<CallExpr>(E)->Args)
        expr(A);
      break;
    case Expr::EK_Index:
      OS << "index";
      expr(cast<IndexExpr>(E)->Base);
      for (const Expr *I : cast<IndexExpr>(E)->Indices)
        expr(I);
      break;
    case Expr::EK_Range:
      // A missing bound is the start or the end of the dimension.
      OS << "range" << (cast<RangeExpr>(E)->Lo ? "" : " from-start")
         << (cast<RangeExpr>(E)->Hi ? "" : " to-end");
      if (cast<RangeExpr>(E)->Lo)
        expr(cast<RangeExpr>(E)->Lo);
      if (cast<RangeExpr>(E)->Hi)
        expr(cast<RangeExpr>(E)->Hi);
      break;
    case Expr::EK_Field:
      OS << "field " << cast<FieldExpr>(E)->Name;
      expr(cast<FieldExpr>(E)->Base);
      break;
    case Expr::EK_Cast:
      OS << "cast ";
      type(cast<CastExpr>(E)->To);
      expr(cast<CastExpr>(E)->Sub);
      break;
    case Expr::EK_AddrOf:
      OS << (cast<AddrOfExpr>(E)->Mut ? "addr-of mut" : "addr-of");
      expr(cast<AddrOfExpr>(E)->Sub);
      break;
    case Expr::EK_Deref:
      OS << "deref";
      expr(cast<DerefExpr>(E)->Sub);
      break;
    case Expr::EK_Try:
      OS << "try";
      expr(cast<TryExpr>(E)->Sub);
      break;
    case Expr::EK_ArrayLit:
      OS << "array";
      for (const Expr *El : cast<ArrayLitExpr>(E)->Elements)
        expr(El);
      break;
    case Expr::EK_ArrayRepeat:
      OS << "array-repeat";
      expr(cast<ArrayRepeatExpr>(E)->Value);
      expr(cast<ArrayRepeatExpr>(E)->Count);
      break;
    case Expr::EK_Lambda: {
      const auto *L = cast<LambdaExpr>(E);
      OS << "lambda [";
      for (size_t I = 0; I != L->Captures.size(); ++I)
        OS << (I ? ", " : "")
           << (L->Captures[I].Kind == LambdaExpr::ByCopy  ? ""
               : L->Captures[I].Kind == LambdaExpr::ByRef ? "&"
                                                          : "&mut ")
           << L->Captures[I].Name;
      OS << "] (";
      for (size_t I = 0; I != L->Fn->Params.size(); ++I) {
        OS << (I ? ", " : "");
        var(L->Fn->Params[I]);
      }
      OS << ") -> ";
      type(L->Fn->RetRepr);
      if (L->Fn->Body)
        stmt(L->Fn->Body);
      break;
    }
    case Expr::EK_StructLit:
      OS << "struct-lit " << cast<StructLitExpr>(E)->Name;
      typeArgs(cast<StructLitExpr>(E)->TypeArgs);
      for (const auto &F : cast<StructLitExpr>(E)->Fields) {
        line() << "(init " << F.Name;
        {
          Nest N2(*this);
          expr(F.Value);
        }
        OS << ')';
      }
      break;
    }
    OS << ')';
  }

  void var(const VarDecl *V) {
    OS << (V->Mutable ? "mut " : "") << V->Name;
    if (V->TyRepr) {
      OS << ": ";
      type(V->TyRepr);
    }
  }

  void stmt(const Stmt *S) {
    line() << '(';
    Nest N(*this);
    switch (S->getKind()) {
    case Stmt::SK_Block:
      OS << (cast<BlockStmt>(S)->IsUnsafe ? "unsafe-block" : "block");
      for (const Stmt *Sub : cast<BlockStmt>(S)->Stmts)
        stmt(Sub);
      break;
    case Stmt::SK_Let:
      OS << "let ";
      var(cast<LetStmt>(S)->Var);
      if (cast<LetStmt>(S)->Var->Init)
        expr(cast<LetStmt>(S)->Var->Init);
      break;
    case Stmt::SK_Expr:
      OS << "expr";
      expr(cast<ExprStmt>(S)->E);
      break;
    case Stmt::SK_Return:
      OS << "return";
      if (cast<ReturnStmt>(S)->Value)
        expr(cast<ReturnStmt>(S)->Value);
      break;
    case Stmt::SK_Break:
      OS << "break";
      break;
    case Stmt::SK_Continue:
      OS << "continue";
      break;
    case Stmt::SK_If:
      OS << "if";
      expr(cast<IfStmt>(S)->Cond);
      stmt(cast<IfStmt>(S)->Then);
      if (cast<IfStmt>(S)->Else)
        stmt(cast<IfStmt>(S)->Else);
      break;
    case Stmt::SK_While:
      OS << "while";
      expr(cast<WhileStmt>(S)->Cond);
      stmt(cast<WhileStmt>(S)->Body);
      break;
    case Stmt::SK_Match: {
      const auto *M = cast<MatchStmt>(S);
      OS << "match";
      expr(M->Subject);
      for (const MatchStmt::Arm &A : M->Arms) {
        line() << "(arm ";
        if (A.K == MatchStmt::Arm::Wildcard) {
          OS << '_';
        } else if (A.K == MatchStmt::Arm::Literal) {
          OS << "literal";
        } else {
          OS << A.Qualifier << "::" << A.Name;
          for (size_t I = 0; I != A.Bindings.size(); ++I)
            OS << (I ? ", " : "(") << A.Bindings[I].Name;
          if (A.HasParens)
            OS << (A.Bindings.empty() ? "()" : ")");
        }
        {
          Nest Inner(*this);
          if (A.Lit)
            expr(A.Lit);
          stmt(A.Body);
        }
        OS << ')';
      }
      break;
    }
    case Stmt::SK_For:
      OS << (cast<ForStmt>(S)->IsParallel ? "parallel for" : "for");
      if (cast<ForStmt>(S)->HasReduce) {
        // One clause for each run of variables of the same operation.
        const auto &Reds = cast<ForStmt>(S)->Reductions;
        for (size_t I = 0; I != Reds.size(); ++I) {
          if (I == 0 || Reds[I].Op != Reds[I - 1].Op)
            OS << (I ? ")" : "") << " reduce(" << getSpelling(Reds[I].Op)
               << ':';
          OS << ' ' << Reds[I].Name;
        }
        OS << ')';
      }
      for (const ForStmt::Iter &It : cast<ForStmt>(S)->Iters) {
        line() << "(iter " << It.Var->Name
               << (It.Elements    ? " in"
                   : It.Inclusive ? " ..="
                                  : " ..");
        {
          Nest N2(*this);
          expr(It.Lo);
          if (It.Hi)
            expr(It.Hi);
          if (It.Step)
            expr(It.Step);
        }
        OS << ')';
      }
      stmt(cast<ForStmt>(S)->Body);
      break;
    }
    OS << ')';
  }

  void function(const FunctionDecl *F) {
    OS << '(' << (F->IsPub ? "pub " : "") << (F->IsExternC ? "extern-c " : "")
       << (F->IsConst ? "const " : "") << "fn ";
    // The parameters of an `impl<T>` block are with the type; those of
    // the function itself follow its name.
    auto Own = F->Generics.begin() + F->NumImplGenerics;
    if (F->ImplOf && !F->ConceptImpl) {
      generics({F->Generics.begin(), Own});
      type(F->ImplOf);
      OS << "::";
    }
    OS << F->Name;
    generics({Own, F->Generics.end()});
    OS << " (";
    for (size_t I = 0; I != F->Params.size(); ++I) {
      OS << (I ? ", " : "");
      var(F->Params[I]);
    }
    if (F->IsVariadic)
      OS << (F->Params.empty() ? "..." : ", ...");
    OS << ") -> ";
    type(F->RetRepr);
    where(F->Where);
    if (F->Body) {
      Nest N(*this);
      stmt(F->Body);
    }
    OS << ")\n";
  }

  void conceptDecl(const ConceptDecl *C) {
    OS << '(' << (C->IsPub ? "pub " : "") << "concept " << C->Name;
    generics(C->Generics);
    for (size_t I = 0; I != C->Requires.size(); ++I) {
      OS << (I ? ", " : " requires ") << C->Requires[I].Name;
      typeArgs(C->Requires[I].Args);
    }
    OS << '\n';
    for (const ConceptDecl::Associated &A : C->AssocTypes) {
      OS << "  (type " << A.Name;
      const char *Sep = ": ";
      if (A.IsCopy) {
        OS << Sep << "Copy";
        Sep = ", ";
      }
      for (const ConceptDecl::Associated::Bound &B : A.Bounds) {
        OS << Sep << B.Name;
        Sep = ", ";
      }
      OS << ")\n";
    }
    for (const FunctionDecl *F : C->Requirements) {
      OS << "  ";
      function(F);
    }
    OS << ")\n";
  }

  void conceptImpl(const ConceptImplDecl *I) {
    OS << "(impl";
    generics(I->Generics);
    OS << ' ';
    type(I->ConceptRepr);
    OS << " for ";
    type(I->ForRepr);
    where(I->Where);
    OS << '\n';
    Nest N(*this);
    for (const ConceptImplDecl::Associated &A : I->AssocTypes) {
      OS << "  (type " << A.Name << " = ";
      type(A.Repr);
      OS << ")\n";
    }
    for (const FunctionDecl *F : I->Functions) {
      OS << "  ";
      function(F);
    }
    OS << ")\n";
  }

  void constDecl(const ConstDecl *C) {
    OS << '(' << (C->IsPub ? "pub " : "") << "const " << C->Name << ": ";
    type(C->TyRepr);
    {
      Nest N(*this);
      expr(C->Init);
    }
    OS << ")\n";
  }

  void structDecl(const StructDecl *S) {
    OS << '(' << (S->IsPub ? "pub " : "") << "struct " << S->Name;
    generics(S->Generics);
    where(S->Where);
    for (const FieldDecl *F : S->Fields) {
      OS << "\n  (field " << F->Name << ": ";
      type(F->TyRepr);
      OS << ')';
    }
    OS << ")\n";
  }
};

} // namespace

void sverd::printAST(const TranslationUnit &TU, raw_ostream &OS) {
  OS << "(module " << TU.ModuleName << ")\n";
  Printer P(OS);
  // What the prelude declares is the same in every unit: left out.
  for (const EnumDecl *E : TU.Enums) {
    if (E->Loc.isPrelude())
      continue;
    OS << '(' << (E->IsPub ? "pub " : "") << "enum " << E->Name;
    P.generics(E->Generics);
    P.where(E->Where);
    for (const auto &V : E->Variants) {
      OS << ' ' << V.Name;
      for (size_t I = 0; I != V.PayloadReprs.size(); ++I) {
        OS << (I ? ", " : "(");
        P.type(V.PayloadReprs[I]);
      }
      if (!V.PayloadReprs.empty())
        OS << ')';
      if (V.HasValue)
        OS << '=' << V.Value;
    }
    OS << ")\n";
  }
  for (const StructDecl *S : TU.Structs)
    P.structDecl(S);
  for (const ConceptDecl *C : TU.Concepts)
    if (!C->Loc.isPrelude())
      P.conceptDecl(C);
  for (const ConstDecl *C : TU.Consts)
    P.constDecl(C);
  for (const ConceptImplDecl *I : TU.ConceptImpls)
    if (!I->Loc.isPrelude())
      P.conceptImpl(I);
  for (const FunctionDecl *F : TU.Functions) {
    if (F->Loc.isPrelude())
      continue;
    if (!F->ConceptImpl)
      P.function(F);
  }
}
