#include "sverd/Lower/ASTToHIR.h"
#include <map>

using namespace sverd;
using llvm::cast;
using llvm::dyn_cast;
using llvm::isa;

//===----------------------------------------------------------------------===//
// Mangling
//===----------------------------------------------------------------------===//

static void mangleType(const Type *T, std::string &Out) {
  switch (T->getKind()) {
  case Type::TK_Builtin: {
    // One letter per builtin, in the order of BuiltinType::BuiltinKind.
    static const char Codes[] = "csilzhtjmyfdbv";
    Out += Codes[cast<BuiltinType>(T)->getBuiltinKind()];
    return;
  }
  case Type::TK_Reference:
    Out += cast<ReferenceType>(T)->isMut() ? 'M' : 'R';
    mangleType(cast<ReferenceType>(T)->getPointee(), Out);
    return;
  case Type::TK_Pointer:
    Out += cast<PointerType>(T)->isMut() ? 'Q' : 'P';
    mangleType(cast<PointerType>(T)->getPointee(), Out);
    return;
  case Type::TK_Array:
    Out += 'A' + std::to_string(cast<ArrayType>(T)->getSize()) + '_';
    mangleType(cast<ArrayType>(T)->getElement(), Out);
    return;
  case Type::TK_Struct: {
    llvm::StringRef Name = cast<StructType>(T)->getDecl()->Name;
    Out += std::to_string(Name.size()) + Name.str();
    return;
  }
  case Type::TK_Enum: {
    llvm::StringRef Name = cast<EnumType>(T)->getDecl()->Name;
    Out += std::to_string(Name.size()) + Name.str();
    return;
  }
  case Type::TK_Function:
  case Type::TK_TypeParam:
  case Type::TK_Error:
    Out += '?';
    return;
  }
}

std::string sverd::mangle(llvm::StringRef Module, llvm::StringRef Name,
                          const FunctionType *Ty) {
  std::string Out = "_Sv";
  Out += std::to_string(Module.size()) + Module.str();
  Out += std::to_string(Name.size()) + Name.str();
  if (Ty->getParams().empty())
    Out += 'v';
  for (const Type *P : Ty->getParams())
    mangleType(P, Out);
  return Out;
}

//===----------------------------------------------------------------------===//
// Lowering
//===----------------------------------------------------------------------===//

namespace {

/// Whether \p Op on integers of type \p T has an undefined case that the
/// debug checks catch.
bool isCheckedOp(BinaryOp Op, const Type *T) {
  switch (Op) {
  case BinaryOp::Add:
  case BinaryOp::Sub:
  case BinaryOp::Mul:
    return T->isSignedInteger();
  case BinaryOp::Div:
  case BinaryOp::Rem:
  case BinaryOp::Shl:
  case BinaryOp::Shr:
    return T->isInteger();
  default:
    return false;
  }
}

class Lowering {
  ASTContext &Ctx;
  LowerOptions Opts;
  std::map<const FunctionDecl *, hir::Function *> Functions;
  std::map<const VarDecl *, hir::Local *> Locals;
  hir::Function *Cur = nullptr;

  hir::Local *makeLocal(const VarDecl *V) {
    auto *L = Ctx.make<hir::Local>();
    L->Id = Cur->Locals.size();
    L->Name = V->Name;
    L->Ty = V->Ty;
    L->Mutable = V->Mutable;
    L->IsParam = V->IsParam;
    L->MayAlias = V->MayAlias;
    Cur->Locals.push_back(L);
    Locals[V] = L;
    return L;
  }

  hir::Expr *coerce(hir::Expr *E, Type *To) {
    if (E->Ty == To)
      return E;
    return Ctx.make<hir::CoerceExpr>(E, To, E->Loc);
  }

  /// Place reached from \p E after dereferencing every reference: `r.x` and
  /// `r[i]` deref automatically (plan §3.4).
  hir::Expr *lowerBasePlace(const Expr *E) {
    if (!isa<ReferenceType>(E->Ty))
      return lowerPlace(E);
    hir::Expr *Ref = lowerValue(E);
    for (;;) {
      Type *Pointee = cast<ReferenceType>(Ref->Ty)->getPointee();
      hir::Expr *Place = Ctx.make<hir::DerefExpr>(Ref, Pointee, E->Loc);
      if (!isa<ReferenceType>(Pointee))
        return Place;
      Ref = Ctx.make<hir::CopyExpr>(Place, E->Loc);
    }
  }

  hir::Expr *lowerPlace(const Expr *E) {
    switch (E->getKind()) {
    case Expr::EK_Paren:
      return lowerPlace(cast<ParenExpr>(E)->Sub);
    case Expr::EK_Name:
      return Ctx.make<hir::LocalExpr>(Locals.at(cast<NameExpr>(E)->Var),
                                      E->Loc);
    case Expr::EK_Deref:
      return Ctx.make<hir::DerefExpr>(lowerValue(cast<DerefExpr>(E)->Sub),
                                      E->Ty, E->Loc);
    case Expr::EK_Field: {
      const auto *F = cast<FieldExpr>(E);
      return Ctx.make<hir::FieldExpr>(lowerBasePlace(F->Base), F->Field,
                                      E->Loc);
    }
    case Expr::EK_Index: {
      const auto *I = cast<IndexExpr>(E);
      hir::Expr *Base = lowerBasePlace(I->Base);
      hir::Expr *Index = lowerValue(I->Indices[0]);
      // Sema has already checked constant indices.
      if (Opts.Checks && !isa<hir::IntLitExpr>(Index))
        Index = Ctx.make<hir::BoundsCheckExpr>(
            Index, cast<ArrayType>(Base->Ty)->getSize(), Index->Loc);
      return Ctx.make<hir::IndexExpr>(Base, Index, E->Ty, E->Loc);
    }
    default:
      // A temporary: `f().x`, `[1, 2, 3][i]`.
      return Ctx.make<hir::MaterializeExpr>(lowerValue(E), E->Loc);
    }
  }

  hir::Expr *lowerValue(const Expr *E) {
    SourceLoc Loc = E->Loc;
    switch (E->getKind()) {
    case Expr::EK_IntLit:
      return Ctx.make<hir::IntLitExpr>(cast<IntLitExpr>(E)->Value, E->Ty, Loc);
    case Expr::EK_FloatLit:
      return Ctx.make<hir::FloatLitExpr>(cast<FloatLitExpr>(E)->Value, E->Ty,
                                         Loc);
    case Expr::EK_BoolLit:
      return Ctx.make<hir::BoolLitExpr>(cast<BoolLitExpr>(E)->Value, E->Ty,
                                        Loc);
    case Expr::EK_StringLit:
      return Ctx.make<hir::StringLitExpr>(cast<StringLitExpr>(E)->Value, E->Ty,
                                          Loc);
    case Expr::EK_Paren:
      return lowerValue(cast<ParenExpr>(E)->Sub);
    case Expr::EK_Path:
      return Ctx.make<hir::EnumLitExpr>(cast<PathExpr>(E)->Variant, E->Ty, Loc);
    case Expr::EK_Name:
    case Expr::EK_Deref:
    case Expr::EK_Field:
    case Expr::EK_Index:
      return Ctx.make<hir::CopyExpr>(lowerPlace(E), Loc);
    case Expr::EK_Unary: {
      const auto *U = cast<UnaryExpr>(E);
      // `-128i8`: fold the sign into the literal, whose magnitude alone
      // would not fit.
      if (U->Op == UnaryOp::Neg)
        if (const auto *I = dyn_cast<IntLitExpr>(U->Sub))
          return Ctx.make<hir::IntLitExpr>(0 - I->Value, E->Ty, Loc);
      auto *UE = Ctx.make<hir::UnaryExpr>(U->Op, lowerValue(U->Sub), Loc);
      UE->Checked =
          Opts.Checks && U->Op == UnaryOp::Neg && E->Ty->isSignedInteger();
      return UE;
    }
    case Expr::EK_Binary: {
      const auto *B = cast<BinaryExpr>(E);
      auto *BE = Ctx.make<hir::BinaryExpr>(B->Op, lowerValue(B->LHS),
                                           lowerValue(B->RHS), E->Ty, Loc);
      BE->Checked = Opts.Checks && isCheckedOp(B->Op, B->LHS->Ty);
      return BE;
    }
    case Expr::EK_Ternary: {
      const auto *T = cast<TernaryExpr>(E);
      return Ctx.make<hir::SelectExpr>(lowerValue(T->Cond),
                                       coerce(lowerValue(T->Then), E->Ty),
                                       coerce(lowerValue(T->Else), E->Ty), Loc);
    }
    case Expr::EK_Cast: {
      hir::Expr *Sub = lowerValue(cast<CastExpr>(E)->Sub);
      if (Sub->Ty == E->Ty)
        return Sub;
      return Ctx.make<hir::CastExpr>(Sub, E->Ty, Loc);
    }
    case Expr::EK_AddrOf: {
      const auto *A = cast<AddrOfExpr>(E);
      return Ctx.make<hir::AddrOfExpr>(lowerPlace(A->Sub), A->Mut, E->Ty, Loc);
    }
    case Expr::EK_Call: {
      const auto *C = cast<CallExpr>(E);
      if (C->Builtin == BuiltinFn::Panic)
        return makePanic(coerce(lowerValue(C->Args[0]), stringType()),
                         C->Callee->Loc);
      hir::Function *Callee = Functions.at(C->Target);
      std::vector<hir::Expr *> Args;
      for (size_t I = 0; I != C->Args.size(); ++I) {
        hir::Expr *A = lowerValue(C->Args[I]);
        if (I < C->Target->Params.size())
          A = coerce(A, C->Target->Params[I]->Ty);
        Args.push_back(A);
      }
      return Ctx.make<hir::CallExpr>(Callee, std::move(Args), E->Ty, Loc);
    }
    case Expr::EK_ArrayLit: {
      Type *Elem = cast<ArrayType>(E->Ty)->getElement();
      std::vector<hir::Expr *> Elements;
      for (const Expr *El : cast<ArrayLitExpr>(E)->Elements)
        Elements.push_back(coerce(lowerValue(El), Elem));
      return Ctx.make<hir::ArrayLitExpr>(std::move(Elements), E->Ty, Loc);
    }
    case Expr::EK_ArrayRepeat:
      return Ctx.make<hir::ArrayRepeatExpr>(
          lowerValue(cast<ArrayRepeatExpr>(E)->Value), E->Ty, Loc);
    case Expr::EK_StructLit: {
      const auto *L = cast<StructLitExpr>(E);
      std::vector<hir::Expr *> Fields(L->Struct->Fields.size());
      for (const auto &Init : L->Fields) {
        const FieldDecl *FD = L->Struct->findField(Init.Name);
        Fields[FD->Index] = coerce(lowerValue(Init.Value), FD->Ty);
      }
      return Ctx.make<hir::StructLitExpr>(std::move(Fields), E->Ty, Loc);
    }
    case Expr::EK_Assign:
      break; // Sema gives assignments the type void: never a value
    }
    llvm_unreachable("expression cannot be lowered as a value");
  }

  Type *stringType() { return Ctx.getPointer(Ctx.getU8(), /*Mut=*/false); }

  hir::Expr *makePanic(hir::Expr *Message, SourceLoc Loc) {
    return Ctx.make<hir::PanicExpr>(Message, Ctx.getVoid(), Loc);
  }

  /// `assert(c)` is `if !c { panic("assertion failed"); }`.
  hir::Stmt *lowerAssert(const CallExpr *C) {
    SourceLoc Loc = C->Callee->Loc;
    if (!Opts.Asserts)
      return Ctx.make<hir::BlockStmt>(std::vector<hir::Stmt *>(), Loc);
    hir::Expr *Failed =
        Ctx.make<hir::UnaryExpr>(UnaryOp::Not, lowerValue(C->Args[0]), Loc);
    hir::Expr *Message =
        Ctx.make<hir::StringLitExpr>("assertion failed", stringType(), Loc);
    hir::Stmt *Panic = Ctx.make<hir::ExprStmt>(makePanic(Message, Loc), Loc);
    auto *Then = Ctx.make<hir::BlockStmt>(std::vector<hir::Stmt *>{Panic}, Loc);
    return Ctx.make<hir::IfStmt>(Failed, Then, nullptr, Loc);
  }

  hir::BlockStmt *lowerBlock(const BlockStmt *B) {
    std::vector<hir::Stmt *> Stmts;
    for (const Stmt *S : B->Stmts)
      Stmts.push_back(lowerStmt(S));
    return Ctx.make<hir::BlockStmt>(std::move(Stmts), B->Loc);
  }

  hir::Stmt *lowerFor(const ForStmt *F, size_t Index) {
    const ForStmt::Iter &It = F->Iters[Index];
    hir::Expr *Lo = lowerValue(It.Lo);
    hir::Expr *Hi = lowerValue(It.Hi);
    hir::Expr *Step =
        It.Step ? lowerValue(It.Step)
                : Ctx.make<hir::IntLitExpr>(1, Ctx.getISize(), It.Var->Loc);
    hir::Local *Var = makeLocal(It.Var);
    hir::BlockStmt *Body;
    if (Index + 1 == F->Iters.size())
      Body = lowerBlock(F->Body);
    else
      Body = Ctx.make<hir::BlockStmt>(
          std::vector<hir::Stmt *>{lowerFor(F, Index + 1)}, F->Loc);
    auto *For =
        Ctx.make<hir::ForStmt>(Var, Lo, Hi, Step, It.Inclusive, Body, F->Loc);
    For->CheckStep = Opts.Checks && !isa<hir::IntLitExpr>(Step);
    return For;
  }

  hir::Stmt *lowerStmt(const Stmt *S) {
    SourceLoc Loc = S->Loc;
    switch (S->getKind()) {
    case Stmt::SK_Block:
      return lowerBlock(cast<BlockStmt>(S));
    case Stmt::SK_Let: {
      const VarDecl *V = cast<LetStmt>(S)->Var;
      // Lower the initializer first: it cannot see the new variable.
      hir::Expr *Init = coerce(lowerValue(V->Init), V->Ty);
      return Ctx.make<hir::LetStmt>(makeLocal(V), Init, Loc);
    }
    case Stmt::SK_Expr: {
      const Expr *E = cast<ExprStmt>(S)->E;
      while (const auto *P = dyn_cast<ParenExpr>(E))
        E = P->Sub;
      if (const auto *A = dyn_cast<AssignExpr>(E)) {
        hir::Expr *Place = lowerPlace(A->LHS);
        hir::Expr *Value = coerce(lowerValue(A->RHS), Place->Ty);
        auto *AS =
            Ctx.make<hir::AssignStmt>(Place, Value, A->HasOp, A->Op, Loc);
        AS->Checked = Opts.Checks && A->HasOp && isCheckedOp(A->Op, Place->Ty);
        return AS;
      }
      if (const auto *C = dyn_cast<CallExpr>(E))
        if (C->Builtin == BuiltinFn::Assert)
          return lowerAssert(C);
      return Ctx.make<hir::ExprStmt>(lowerValue(E), Loc);
    }
    case Stmt::SK_Return: {
      const Expr *V = cast<ReturnStmt>(S)->Value;
      return Ctx.make<hir::ReturnStmt>(
          V ? coerce(lowerValue(V), Cur->Ty->getResult()) : nullptr, Loc);
    }
    case Stmt::SK_Break:
      return Ctx.make<hir::BreakStmt>(Loc);
    case Stmt::SK_Continue:
      return Ctx.make<hir::ContinueStmt>(Loc);
    case Stmt::SK_If: {
      const auto *I = cast<IfStmt>(S);
      hir::Expr *Cond = lowerValue(I->Cond);
      hir::BlockStmt *Then = lowerBlock(I->Then);
      hir::BlockStmt *Else = nullptr;
      if (I->Else) {
        if (const auto *EB = dyn_cast<BlockStmt>(I->Else))
          Else = lowerBlock(EB);
        else
          Else = Ctx.make<hir::BlockStmt>(
              std::vector<hir::Stmt *>{lowerStmt(I->Else)}, I->Else->Loc);
      }
      return Ctx.make<hir::IfStmt>(Cond, Then, Else, Loc);
    }
    case Stmt::SK_While: {
      const auto *W = cast<WhileStmt>(S);
      hir::Expr *Cond = lowerValue(W->Cond);
      return Ctx.make<hir::WhileStmt>(Cond, lowerBlock(W->Body), Loc);
    }
    case Stmt::SK_For:
      return lowerFor(cast<ForStmt>(S), 0);
    }
    llvm_unreachable("unknown statement");
  }

public:
  Lowering(ASTContext &Ctx, const LowerOptions &Opts) : Ctx(Ctx), Opts(Opts) {}

  hir::Module run(const TranslationUnit &TU) {
    hir::Module M;
    M.Name = TU.ModuleName;
    for (const FunctionDecl *FD : TU.Functions) {
      // A C function may be declared several times; keep one.
      hir::Function *Existing = nullptr;
      if (FD->IsExternC && !FD->Body)
        for (auto &[Decl, Fn] : Functions)
          if (Decl->IsExternC && Decl->Name == FD->Name)
            Existing = Fn;
      if (Existing) {
        Functions[FD] = Existing;
        continue;
      }
      auto *F = Ctx.make<hir::Function>();
      F->Name = FD->Name;
      F->Ty = FD->Ty;
      F->Loc = FD->Loc;
      F->IsExternC = FD->IsExternC;
      F->Inline = FD->Inline;
      F->IsCold = FD->IsCold;
      bool IsMain = FD->Name == "main" && !FD->IsExternC;
      if (!FD->ExportName.empty())
        F->Symbol = FD->ExportName.str();
      else if (FD->IsExternC || IsMain)
        F->Symbol = FD->Name.str();
      else
        F->Symbol = mangle(TU.ModuleName, FD->Name, FD->Ty);
      F->Link = FD->IsPub || IsMain || !FD->Body ? hir::Linkage::External
                                                 : hir::Linkage::Internal;
      Functions[FD] = F;
      M.Functions.push_back(F);
    }
    for (const FunctionDecl *FD : TU.Functions) {
      if (!FD->Body)
        continue;
      Cur = Functions.at(FD);
      for (const VarDecl *P : FD->Params)
        Cur->Params.push_back(makeLocal(P));
      Cur->Body = lowerBlock(FD->Body);
    }
    return M;
  }
};

} // namespace

hir::Module sverd::lowerToHIR(const TranslationUnit &TU, ASTContext &Ctx,
                              const LowerOptions &Options) {
  return Lowering(Ctx, Options).run(TU);
}
