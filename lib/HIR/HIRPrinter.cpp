#include "sverd/HIR/HIR.h"
#include "llvm/ADT/APFloat.h"
#include "llvm/ADT/SmallString.h"
#include <map>

using namespace sverd;
using namespace sverd::hir;
using llvm::cast;
using llvm::raw_ostream;

namespace {

class Printer {
  raw_ostream &OS;
  /// Names carried by several locals of the current function: those are
  /// printed with their id to tell shadowed variables apart.
  std::map<llvm::StringRef, unsigned> NameCount;

  void local(const Local *L) {
    OS << L->Name;
    if (NameCount[L->Name] > 1)
      OS << '#' << L->Id;
  }

  void list(const std::vector<hir::Expr *> &Exprs) {
    for (size_t I = 0; I != Exprs.size(); ++I) {
      OS << (I ? ", " : "");
      expr(Exprs[I]);
    }
  }

public:
  explicit Printer(raw_ostream &OS) : OS(OS) {}

  void expr(const hir::Expr *E) {
    switch (E->getKind()) {
    case hir::Expr::EK_Local:
      local(cast<LocalExpr>(E)->L);
      break;
    case hir::Expr::EK_Field:
      expr(cast<hir::FieldExpr>(E)->Base);
      OS << '.' << cast<hir::FieldExpr>(E)->Field->Name;
      break;
    case hir::Expr::EK_Index:
      expr(cast<hir::IndexExpr>(E)->Base);
      OS << '[';
      expr(cast<hir::IndexExpr>(E)->Index);
      OS << ']';
      break;
    case hir::Expr::EK_Element: {
      const auto *El = cast<ElementExpr>(E);
      // A view is a value: tell it from the place of an array.
      if (!El->Base->isPlace())
        OS << '(';
      expr(El->Base);
      if (!El->Base->isPlace())
        OS << ')';
      OS << (El->Checked ? "[checked " : "[");
      list(El->Indices);
      OS << ']';
      break;
    }
    case hir::Expr::EK_ArrayClone:
      OS << "array-clone(";
      expr(cast<ArrayCloneExpr>(E)->Array);
      OS << ')';
      break;
    case hir::Expr::EK_ArrayNew:
      OS << E->Ty->str() << "::new(";
      list(cast<ArrayNewExpr>(E)->Extents);
      OS << ')';
      break;
    case hir::Expr::EK_ViewOf:
      OS << (cast<ViewType>(E->Ty)->isMut() ? "view_mut(" : "view(");
      expr(cast<ViewOfExpr>(E)->Array);
      OS << ')';
      break;
    case hir::Expr::EK_ViewFromRaw:
      OS << E->Ty->str()
         << (cast<ViewFromRawExpr>(E)->Checked ? "::from_raw-checked("
                                               : "::from_raw(");
      expr(cast<ViewFromRawExpr>(E)->Ptr);
      for (const hir::Expr *X : cast<ViewFromRawExpr>(E)->Extents) {
        OS << ", ";
        expr(X);
      }
      for (const hir::Expr *X : cast<ViewFromRawExpr>(E)->Strides) {
        OS << ", stride ";
        expr(X);
      }
      OS << ')';
      break;
    case hir::Expr::EK_Subview: {
      const auto *Sv = cast<SubviewExpr>(E);
      OS << (Sv->Checked ? "subview-checked(" : "subview(");
      expr(Sv->Base);
      for (const SubviewExpr::Dim &D : Sv->Dims) {
        OS << ", ";
        if (D.Lo)
          expr(D.Lo);
        if (!D.IsRange)
          continue;
        OS << "..";
        if (D.Hi)
          expr(D.Hi);
      }
      OS << ')';
      break;
    }
    case hir::Expr::EK_Split: {
      const auto *Sp = cast<SplitExpr>(E);
      OS << (Sp->Checked ? "split-checked(" : "split(");
      expr(Sp->Base);
      OS << ", ";
      expr(Sp->At);
      if (auto *D = llvm::dyn_cast<DescriptorType>(Sp->Base->Ty);
          D && Sp->Dim + 1 != D->getRank())
        OS << ", dim " << Sp->Dim;
      OS << ')';
      break;
    }
    case hir::Expr::EK_Extent: {
      const auto *Ex = cast<ExtentExpr>(E);
      OS << (Ex->What == ExtentExpr::Data     ? "data("
             : Ex->What == ExtentExpr::Stride ? "stride("
             : Ex->Dim                        ? "extent("
                                              : "len(");
      expr(Ex->Base);
      if (Ex->Dim) {
        OS << ", ";
        expr(Ex->Dim);
      }
      OS << ')';
      break;
    }
    case hir::Expr::EK_Deref:
      OS << "(*";
      expr(cast<hir::DerefExpr>(E)->Ref);
      OS << ')';
      break;
    case hir::Expr::EK_EnumPayload: {
      const auto *P = cast<hir::EnumPayloadExpr>(E);
      const EnumDecl *D = cast<EnumType>(P->Base->Ty)->getDecl();
      OS << '(';
      expr(P->Base);
      OS << " as " << D->Name << "::" << D->Variants[P->Variant].Name << ")."
         << P->Index;
      break;
    }
    case hir::Expr::EK_Materialize:
      OS << "temp(";
      expr(cast<MaterializeExpr>(E)->Value);
      OS << ')';
      break;
    case hir::Expr::EK_IntLit:
      if (E->Ty->isSignedInteger())
        OS << static_cast<int64_t>(cast<hir::IntLitExpr>(E)->Value);
      else
        OS << cast<hir::IntLitExpr>(E)->Value;
      OS << E->Ty->str();
      break;
    case hir::Expr::EK_TypeQuery:
      OS << (cast<hir::TypeQueryExpr>(E)->IsCopy ? "is_copy<" : "sizeof(")
         << cast<hir::TypeQueryExpr>(E)->Of->str()
         << (cast<hir::TypeQueryExpr>(E)->IsCopy ? ">" : ")");
      break;
    case hir::Expr::EK_ParamValue:
      OS << cast<hir::ParamValueExpr>(E)->Param->getName();
      break;
    case hir::Expr::EK_FloatLit: {
      llvm::SmallString<32> Text;
      llvm::APFloat(cast<hir::FloatLitExpr>(E)->Value).toString(Text);
      OS << Text << E->Ty->str();
      break;
    }
    case hir::Expr::EK_BoolLit:
      OS << (cast<hir::BoolLitExpr>(E)->Value ? "true" : "false");
      break;
    case hir::Expr::EK_StringLit:
      OS << '"';
      OS.write_escaped(cast<hir::StringLitExpr>(E)->Value);
      OS << '"';
      break;
    case hir::Expr::EK_Copy:
      OS << (cast<CopyExpr>(E)->Raw ? "raw " : "")
         << (cast<CopyExpr>(E)->IsMove ? "move " : "copy ");
      expr(cast<CopyExpr>(E)->Place);
      break;
    case hir::Expr::EK_AddrOf:
      OS << (cast<hir::AddrOfExpr>(E)->Mut ? "&mut " : "&");
      expr(cast<hir::AddrOfExpr>(E)->Place);
      break;
    case hir::Expr::EK_Unary:
      OS << (cast<hir::UnaryExpr>(E)->Checked ? "checked(" : "(")
         << getSpelling(cast<hir::UnaryExpr>(E)->Op);
      expr(cast<hir::UnaryExpr>(E)->Sub);
      OS << ')';
      break;
    case hir::Expr::EK_EnumLit: {
      const EnumDecl *D = cast<EnumType>(E->Ty)->getDecl();
      OS << D->Name << "::" << D->Variants[cast<EnumLitExpr>(E)->Variant].Name;
      break;
    }
    case hir::Expr::EK_EnumTag:
      OS << "tag(";
      expr(cast<hir::EnumTagExpr>(E)->Place);
      OS << ')';
      break;
    case hir::Expr::EK_EnumMake: {
      const auto *M = cast<hir::EnumMakeExpr>(E);
      const EnumDecl *D = cast<EnumType>(E->Ty)->getDecl();
      OS << D->Name << "::" << D->Variants[M->Variant].Name;
      for (size_t I = 0; I != M->Args.size(); ++I) {
        OS << (I ? ", " : "(");
        expr(M->Args[I]);
      }
      if (!M->Args.empty())
        OS << ')';
      break;
    }
    case hir::Expr::EK_BoundsCheck:
      OS << "bounds(";
      expr(cast<BoundsCheckExpr>(E)->Index);
      if (const Type *V = cast<BoundsCheckExpr>(E)->ExtentValue)
        OS << ", " << V->str() << ')';
      else
        OS << ", " << cast<BoundsCheckExpr>(E)->Extent << ')';
      break;
    case hir::Expr::EK_Math: {
      const auto *M = cast<MathExpr>(E);
      OS << "math." << M->Fn.getName() << '(';
      for (size_t I = 0; I != M->Args.size(); ++I) {
        if (I)
          OS << ", ";
        expr(M->Args[I]);
      }
      OS << ')';
      break;
    }
    case hir::Expr::EK_Panic:
      OS << "panic(";
      expr(cast<PanicExpr>(E)->Message);
      OS << ')';
      break;
    case hir::Expr::EK_Binary:
      OS << (cast<hir::BinaryExpr>(E)->Checked ? "checked(" : "(");
      expr(cast<hir::BinaryExpr>(E)->LHS);
      OS << ' ' << getSpelling(cast<hir::BinaryExpr>(E)->Op) << ' ';
      expr(cast<hir::BinaryExpr>(E)->RHS);
      OS << ')';
      break;
    case hir::Expr::EK_Cast:
      OS << '(';
      expr(cast<hir::CastExpr>(E)->Sub);
      OS << " as " << E->Ty->str() << ')';
      break;
    case hir::Expr::EK_Coerce:
      OS << "coerce<" << E->Ty->str() << ">(";
      expr(cast<CoerceExpr>(E)->Sub);
      OS << ')';
      break;
    case hir::Expr::EK_Call:
      OS << cast<hir::CallExpr>(E)->Callee->Symbol;
      for (size_t I = 0; I != cast<hir::CallExpr>(E)->TypeArgs.size(); ++I)
        OS << (I ? ", " : "::<") << cast<hir::CallExpr>(E)->TypeArgs[I]->str()
           << (I + 1 == cast<hir::CallExpr>(E)->TypeArgs.size() ? ">" : "");
      OS << '(';
      list(cast<hir::CallExpr>(E)->Args);
      OS << ')';
      break;
    case hir::Expr::EK_CallValue:
      OS << "call-value(";
      expr(cast<CallValueExpr>(E)->Callee);
      OS << ")(";
      list(cast<CallValueExpr>(E)->Args);
      OS << ')';
      break;
    case hir::Expr::EK_CallIndirect:
      OS << "(";
      expr(cast<CallIndirectExpr>(E)->Callee);
      OS << ")(";
      list(cast<CallIndirectExpr>(E)->Args);
      OS << ')';
      break;
    case hir::Expr::EK_FnAddr:
      OS << "fn " << cast<FnAddrExpr>(E)->Fn->Symbol;
      break;
    case hir::Expr::EK_FusedCall:
      OS << "fused " << cast<FusedCallExpr>(E)->Callee->Name;
      break;
    case hir::Expr::EK_BlockValue:
      OS << "do ";
      block(cast<BlockValueExpr>(E)->Body, 4);
      OS << " then ";
      expr(cast<BlockValueExpr>(E)->Value);
      break;
    case hir::Expr::EK_Select:
      OS << '(';
      expr(cast<SelectExpr>(E)->Cond);
      OS << " ? ";
      expr(cast<SelectExpr>(E)->Then);
      OS << " : ";
      expr(cast<SelectExpr>(E)->Else);
      OS << ')';
      break;
    case hir::Expr::EK_ArrayLit:
      OS << '[';
      list(cast<hir::ArrayLitExpr>(E)->Elements);
      OS << ']';
      break;
    case hir::Expr::EK_ArrayRepeat:
      OS << '[';
      expr(cast<hir::ArrayRepeatExpr>(E)->Value);
      OS << "; " << cast<ArrayType>(E->Ty)->getSize() << ']';
      break;
    case hir::Expr::EK_StructLit: {
      const auto *L = cast<hir::StructLitExpr>(E);
      const StructDecl *D = cast<StructType>(E->Ty)->getDecl();
      OS << D->Name << " { ";
      for (size_t K = 0; K != L->Fields.size(); ++K) {
        size_t I = L->Order.empty() ? K : L->Order[K];
        OS << (K ? ", " : "") << D->Fields[I]->Name << ": ";
        expr(L->Fields[I]);
      }
      OS << " }";
      break;
    }
    }
  }

  void block(const hir::BlockStmt *B, unsigned Indent) {
    OS << "{\n";
    for (const hir::Stmt *S : B->Stmts)
      stmt(S, Indent + 2);
    OS.indent(Indent) << '}';
  }

  void stmt(const hir::Stmt *S, unsigned Indent) {
    OS.indent(Indent);
    switch (S->getKind()) {
    case hir::Stmt::SK_Block:
      block(cast<hir::BlockStmt>(S), Indent);
      break;
    case hir::Stmt::SK_Let: {
      const auto *L = cast<hir::LetStmt>(S);
      OS << "let " << (L->L->Mutable ? "mut " : "");
      local(L->L);
      OS << ": " << L->L->Ty->str();
      if (L->Init) {
        OS << " = ";
        expr(L->Init);
      }
      OS << ';';
      break;
    }
    case hir::Stmt::SK_Assign: {
      const auto *A = cast<AssignStmt>(S);
      if (A->Checked)
        OS << "checked ";
      if (A->Reduce)
        OS << "reduce ";
      if (A->Raw)
        OS << "raw ";
      if (A->DropOld != AssignStmt::DO_No)
        OS << (A->DropOld == AssignStmt::DO_Yes ? "drop " : "drop-if-live ");
      expr(A->Place);
      OS << ' ';
      if (A->HasOp)
        OS << getSpelling(A->Op);
      OS << "= ";
      expr(A->Value);
      OS << ';';
      break;
    }
    case hir::Stmt::SK_Expr:
      expr(cast<hir::ExprStmt>(S)->E);
      OS << ';';
      break;
    case hir::Stmt::SK_If: {
      const auto *I = cast<hir::IfStmt>(S);
      OS << "if ";
      expr(I->Cond);
      OS << ' ';
      block(I->Then, Indent);
      if (I->Else) {
        OS << " else ";
        block(I->Else, Indent);
      }
      break;
    }
    case hir::Stmt::SK_While:
      OS << "while ";
      expr(cast<hir::WhileStmt>(S)->Cond);
      OS << ' ';
      block(cast<hir::WhileStmt>(S)->Body, Indent);
      break;
    case hir::Stmt::SK_For: {
      const auto *F = cast<hir::ForStmt>(S);
      OS << (F->Parallel ? "parallel for " : "for ");
      local(F->Var);
      OS << " in ";
      expr(F->Lo);
      OS << (F->Inclusive ? "..=" : "..");
      expr(F->Hi);
      OS << (F->CheckStep ? " step nonzero " : " step ");
      expr(F->Step);
      OS << ' ';
      block(F->Body, Indent);
      break;
    }
    case hir::Stmt::SK_EnumUnpack: {
      const auto *U = cast<EnumUnpackStmt>(S);
      const EnumDecl *D = cast<EnumType>(U->Src->Ty)->getDecl();
      OS << "let " << D->Name << "::" << D->Variants[U->Variant].Name << '(';
      for (size_t I = 0; I != U->Binds.size(); ++I) {
        OS << (I ? ", " : "");
        if (U->Binds[I])
          local(U->Binds[I]);
        else
          OS << '_';
      }
      OS << ") = unpack ";
      local(U->Src);
      OS << ';';
      break;
    }
    case hir::Stmt::SK_Drop:
      OS << (cast<DropStmt>(S)->IfLive ? "drop-if-live " : "drop ");
      local(cast<DropStmt>(S)->L);
      OS << ';';
      break;
    case hir::Stmt::SK_AliasCheck:
      OS << "check-noalias ";
      local(cast<AliasCheckStmt>(S)->A);
      OS << ", ";
      local(cast<AliasCheckStmt>(S)->B);
      OS << ';';
      break;
    case hir::Stmt::SK_Break:
      OS << "break;";
      break;
    case hir::Stmt::SK_Continue:
      OS << "continue;";
      break;
    case hir::Stmt::SK_Return:
      OS << "return";
      if (cast<hir::ReturnStmt>(S)->Value) {
        OS << ' ';
        expr(cast<hir::ReturnStmt>(S)->Value);
      }
      OS << ';';
      break;
    }
    OS << '\n';
  }

  void function(const Function *F) {
    NameCount.clear();
    for (const Local *L : F->Locals)
      ++NameCount[L->Name];

    if (F->Inline == InlineKind::Always)
      OS << "[[inline]] ";
    if (F->Inline == InlineKind::Never)
      OS << "[[noinline]] ";
    if (F->IsCold)
      OS << "[[cold]] ";
    if (F->IsPure)
      OS << "[[pure]] ";
    OS << (F->Link == Linkage::External    ? "external "
           : F->Link == Linkage::LinkOnce  ? "linkonce "
           : F->Link == Linkage::Available ? "available "
                                           : "internal ")
       << (F->IsExternC ? "extern \"C\" " : "") << "fn " << F->Symbol << '(';
    for (size_t I = 0; I != F->Ty->getParams().size(); ++I) {
      OS << (I ? ", " : "");
      if (I < F->Params.size()) {
        if (F->Params[I]->MayAlias)
          OS << "[[may_alias]] ";
        if (F->Params[I]->Replaces)
          OS << "[[replaces]] ";
        local(F->Params[I]);
        OS << ": ";
      }
      OS << F->Ty->getParams()[I]->str();
    }
    if (F->Ty->isVariadic())
      OS << (F->Ty->getParams().empty() ? "..." : ", ...");
    OS << ") -> " << F->Ty->getResult()->str();
    if (!F->Body) {
      OS << ";\n";
      return;
    }
    OS << ' ';
    block(F->Body, 0);
    OS << '\n';
  }
};

} // namespace

void hir::print(const Module &M, raw_ostream &OS) {
  OS << "module " << M.Name << '\n';
  Printer P(OS);
  for (const Function *F : M.Functions) {
    OS << '\n';
    P.function(F);
  }
}
