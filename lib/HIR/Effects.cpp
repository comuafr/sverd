#include "sverd/HIR/HIR.h"
#include <map>
#include <set>

using llvm::cast;
using llvm::dyn_cast;
using llvm::isa;
using llvm::Twine;

// `[[pure]]` (plan §3.16, §7). A pure function writes only to its own
// variables: its parameters reach nothing it could write, it has no
// `unsafe` block (Sema), and it calls only pure functions. What LLVM is
// told of it is another matter: the effects are read here from the
// elaborated HIR, checks and destructions included, never from the
// declaration.

namespace sverd {
namespace hir {
namespace {

class Analysis {
  Module &M;
  DiagnosticEngine &Diags;

  struct Info {
    Effects Fx;
    bool Loops = false;
    std::set<Function *> Callees;
  };
  std::map<const Function *, Info> Infos;
  std::set<const Function *> Lambdas;
  Function *F = nullptr;
  Info *I = nullptr;

  enum Access { Read, Write, Address };

  /// One error for all the instances of a generic function.
  std::set<std::pair<uint32_t, std::string>> Reported;

  void error(SourceLoc Loc, const Twine &What) {
    if (Reported.insert({Loc.Offset, What.str()}).second)
      Diags.error(Loc, "the pure function '" + F->Name + "' " + What);
  }

  void impure(SourceLoc Loc, const Twine &What) {
    if (F->IsPure)
      error(Loc, What);
  }

  /// Memory reached through the pointer \p Base holds: that of an argument
  /// when it is a parameter itself.
  void through(const Expr *Base, Access A) {
    if (A == Address)
      return;
    if (A == Write) {
      I->Fx.Writes = true;
      return;
    }
    const auto *C = dyn_cast<CopyExpr>(Base);
    const auto *L = C ? dyn_cast<LocalExpr>(C->Place) : nullptr;
    bool Param = L && L->L->IsParam;
    if (!Param)
      I->Fx.Reads = Effects::Any;
    else if (I->Fx.Reads == Effects::None)
      I->Fx.Reads = Effects::Args;
  }

  void place(const Expr *E, Access A) {
    switch (E->getKind()) {
    case Expr::EK_Local:
      return;
    case Expr::EK_Field:
      return place(cast<FieldExpr>(E)->Base, A);
    case Expr::EK_Index:
      value(cast<IndexExpr>(E)->Index);
      return place(cast<IndexExpr>(E)->Base, A);
    case Expr::EK_EnumPayload:
      return place(cast<EnumPayloadExpr>(E)->Base, A);
    case Expr::EK_Element: {
      const auto *El = cast<ElementExpr>(E);
      I->Fx.Panics |= El->Checked;
      for (const Expr *Idx : El->Indices)
        value(Idx);
      if (isa<ViewType>(El->Base->Ty)) {
        value(El->Base);
        through(El->Base, A);
      } else {
        // The elements of an array are on the heap.
        place(El->Base, Address);
        if (A == Write)
          I->Fx.Writes = true;
        else if (A == Read)
          I->Fx.Reads = Effects::Any;
      }
      return;
    }
    case Expr::EK_Deref:
      value(cast<DerefExpr>(E)->Ref);
      return through(cast<DerefExpr>(E)->Ref, A);
    case Expr::EK_Materialize:
      return value(cast<MaterializeExpr>(E)->Value);
    default:
      return value(E);
    }
  }

  void values(const std::vector<Expr *> &Es) {
    for (const Expr *E : Es)
      value(E);
  }

  void value(const Expr *E) {
    if (!E)
      return;
    switch (E->getKind()) {
    case Expr::EK_Local:
    case Expr::EK_Field:
    case Expr::EK_Index:
    case Expr::EK_Element:
    case Expr::EK_Deref:
    case Expr::EK_EnumPayload:
    case Expr::EK_Materialize:
      return place(E, Address);
    case Expr::EK_IntLit:
    case Expr::EK_FloatLit:
    case Expr::EK_BoolLit:
    case Expr::EK_StringLit:
    case Expr::EK_FnAddr:
    case Expr::EK_EnumLit:
    case Expr::EK_ParamValue:
    case Expr::EK_TypeQuery:
      return;
    case Expr::EK_Copy:
      return place(cast<CopyExpr>(E)->Place, Read);
    case Expr::EK_AddrOf:
      return place(cast<AddrOfExpr>(E)->Place, Address);
    case Expr::EK_Unary:
      I->Fx.Panics |= cast<UnaryExpr>(E)->Checked;
      return value(cast<UnaryExpr>(E)->Sub);
    case Expr::EK_Binary:
      I->Fx.Panics |= cast<BinaryExpr>(E)->Checked;
      value(cast<BinaryExpr>(E)->LHS);
      return value(cast<BinaryExpr>(E)->RHS);
    case Expr::EK_Cast:
      I->Fx.Panics |= cast<CastExpr>(E)->Checked &&
                      cast<CastExpr>(E)->Sub->Ty->isFloat() &&
                      E->Ty->isInteger();
      return value(cast<CastExpr>(E)->Sub);
    case Expr::EK_Coerce:
      return value(cast<CoerceExpr>(E)->Sub);
    case Expr::EK_Call: {
      const auto *C = cast<CallExpr>(E);
      values(C->Args);
      I->Callees.insert(C->Callee);
      if (!C->Callee->Body && C->Callee->Fx.Known) {
        // A function of another module: its interface says what it does.
        const Effects &Fx = C->Callee->Fx;
        I->Fx.Panics |= Fx.Panics;
        I->Fx.Writes |= Fx.Writes;
        I->Fx.Unknown |= Fx.Unknown;
        I->Fx.Foreign |= Fx.Unknown;
        I->Loops |= !Fx.Returns;
        if (Fx.Reads != Effects::None)
          I->Fx.Reads = Effects::Any;
        I->Callees.erase(C->Callee);
        if (!C->Callee->IsPure)
          impure(E->Loc,
                 "calls '" + C->Callee->Name + "', which is not '[[pure]]'");
      } else if (!C->Callee->Body && !C->Callee->IsExternC) {
        I->Fx.Unknown = true;
        I->Fx.Foreign = true;
        if (!C->Callee->IsPure)
          impure(E->Loc,
                 "calls '" + C->Callee->Name + "', which is not '[[pure]]'");
      } else if (!C->Callee->Body) {
        I->Fx.Unknown = true;
        // The memory functions of the runtime touch only the blocks given
        // to them; a panic does not come back.
        llvm::StringRef Sym = C->Callee->Symbol;
        I->Fx.Foreign |=
            !Sym.starts_with("sverd_mem_") && !Sym.starts_with("sverd_panic");
        impure(E->Loc, "calls '" + C->Callee->Name +
                           "', a function of another language");
      } else if (!C->Callee->IsPure) {
        impure(E->Loc,
               "calls '" + C->Callee->Name + "', which is not '[[pure]]'");
      }
      return;
    }
    case Expr::EK_CallIndirect:
      value(cast<CallIndirectExpr>(E)->Callee);
      values(cast<CallIndirectExpr>(E)->Args);
      I->Fx.Unknown = true;
      I->Fx.Foreign = true;
      return impure(E->Loc, "calls a function through a value: what it does "
                            "is not known");
    case Expr::EK_CallValue:
      value(cast<CallValueExpr>(E)->Callee);
      values(cast<CallValueExpr>(E)->Args);
      I->Fx.Unknown = true;
      I->Fx.Foreign = true;
      return;
    case Expr::EK_FusedCall:
      return; // made in place by the monomorphisation
    case Expr::EK_BlockValue:
      stmt(cast<BlockValueExpr>(E)->Body);
      return value(cast<BlockValueExpr>(E)->Value);
    case Expr::EK_Select:
      value(cast<SelectExpr>(E)->Cond);
      value(cast<SelectExpr>(E)->Then);
      return value(cast<SelectExpr>(E)->Else);
    case Expr::EK_ArrayLit:
      return values(cast<ArrayLitExpr>(E)->Elements);
    case Expr::EK_ArrayRepeat:
      return value(cast<ArrayRepeatExpr>(E)->Value);
    case Expr::EK_StructLit:
      return values(cast<StructLitExpr>(E)->Fields);
    case Expr::EK_BoundsCheck:
      I->Fx.Panics = true;
      return value(cast<BoundsCheckExpr>(E)->Index);
    case Expr::EK_Panic:
      I->Fx.Panics = true;
      return value(cast<PanicExpr>(E)->Message);
    case Expr::EK_Math:
      if (cast<MathExpr>(E)->Checked && E->Ty->isSignedInteger())
        I->Fx.Panics = true;
      return values(cast<MathExpr>(E)->Args);
    case Expr::EK_ArrayNew:
      // An allocation, which fails with a panic.
      I->Fx.Writes = I->Fx.Panics = true;
      return values(cast<ArrayNewExpr>(E)->Extents);
    case Expr::EK_ArrayClone:
      I->Fx.Writes = I->Fx.Panics = true;
      I->Fx.Reads = Effects::Any;
      return place(cast<ArrayCloneExpr>(E)->Array, Address);
    case Expr::EK_ViewOf:
      return place(cast<ViewOfExpr>(E)->Array, Address);
    case Expr::EK_ViewFromRaw:
      I->Fx.Panics |= cast<ViewFromRawExpr>(E)->Checked;
      value(cast<ViewFromRawExpr>(E)->Ptr);
      values(cast<ViewFromRawExpr>(E)->Extents);
      return values(cast<ViewFromRawExpr>(E)->Strides);
    case Expr::EK_Subview: {
      const auto *S = cast<SubviewExpr>(E);
      I->Fx.Panics |= S->Checked;
      container(S->Base);
      for (const SubviewExpr::Dim &D : S->Dims) {
        value(D.Lo);
        value(D.Hi);
      }
      return;
    }
    case Expr::EK_Split:
      I->Fx.Panics |= cast<SplitExpr>(E)->Checked;
      container(cast<SplitExpr>(E)->Base);
      return value(cast<SplitExpr>(E)->At);
    case Expr::EK_Extent:
      container(cast<ExtentExpr>(E)->Base);
      return value(cast<ExtentExpr>(E)->Dim);
    case Expr::EK_EnumMake:
      return values(cast<EnumMakeExpr>(E)->Args);
    case Expr::EK_EnumTag:
      return place(cast<EnumTagExpr>(E)->Place, Read);
    }
  }

  /// The base of a view operation: the value of a view, or the place of an
  /// array, whose descriptor alone is read.
  void container(const Expr *E) {
    if (isa<ViewType>(E->Ty))
      value(E);
    else
      place(E, Address);
  }

  /// Whether destroying a \p T calls a `drop` of the program.
  bool hasDestructor(const Type *T, std::set<const Type *> &Seen) {
    if (!Seen.insert(T).second)
      return false;
    if (const auto *S = dyn_cast<StructType>(T)) {
      if (M.Destructors.count(S->getDecl()))
        return true;
      for (const FieldDecl *Fd : S->getDecl()->Fields)
        if (hasDestructor(Fd->Ty, Seen))
          return true;
      return false;
    }
    if (const auto *D = dyn_cast<DescriptorType>(T))
      return hasDestructor(D->getElement(), Seen);
    if (const auto *A = dyn_cast<ArrayType>(T))
      return hasDestructor(A->getElement(), Seen);
    if (const auto *En = dyn_cast<EnumType>(T)) {
      for (const EnumDecl::Variant &V : En->getDecl()->Variants)
        for (const Type *P : V.Payload)
          if (hasDestructor(P, Seen))
            return true;
    }
    return false;
  }

  void dropped(const Local *L, SourceLoc Loc) {
    // Memory is given back, or a destructor runs.
    I->Fx.Writes = true;
    std::set<const Type *> Seen;
    if (hasDestructor(L->Ty, Seen)) {
      I->Fx.Unknown = true;
      I->Fx.Foreign = true;
      impure(Loc, "destroys '" + L->Name + "', whose type has a 'drop'");
    }
  }

  void stmt(const Stmt *S) {
    if (!S)
      return;
    switch (S->getKind()) {
    case Stmt::SK_Block:
      for (const Stmt *Sub : cast<BlockStmt>(S)->Stmts)
        stmt(Sub);
      return;
    case Stmt::SK_Let:
      if (!cast<LetStmt>(S)->Init)
        return;
      return value(cast<LetStmt>(S)->Init);
    case Stmt::SK_Assign: {
      const auto *A = cast<AssignStmt>(S);
      I->Fx.Panics |= A->Checked;
      value(A->Value);
      place(A->Place, Write);
      if (A->HasOp)
        place(A->Place, Read);
      if (A->DropOld != AssignStmt::DO_No)
        I->Fx.Writes = true;
      return;
    }
    case Stmt::SK_Expr:
      return value(cast<ExprStmt>(S)->E);
    case Stmt::SK_If:
      value(cast<IfStmt>(S)->Cond);
      stmt(cast<IfStmt>(S)->Then);
      return stmt(cast<IfStmt>(S)->Else);
    case Stmt::SK_While:
      // Nothing says it ends.
      I->Loops = true;
      value(cast<WhileStmt>(S)->Cond);
      return stmt(cast<WhileStmt>(S)->Body);
    case Stmt::SK_For: {
      const auto *Fo = cast<ForStmt>(S);
      I->Fx.Panics |= Fo->CheckStep || Fo->CheckRange;
      // A step the compiler does not know could be zero.
      I->Loops |= !isa<IntLitExpr>(Fo->Step);
      value(Fo->Lo);
      value(Fo->Hi);
      value(Fo->Step);
      // What the threads call to start and to join their parts.
      for (const ForStmt::Reduction &R : Fo->Reductions)
        if (R.Neutral) {
          value(R.Neutral);
          value(R.Combine);
        }
      return stmt(Fo->Body);
    }
    case Stmt::SK_Break:
    case Stmt::SK_Continue:
      return;
    case Stmt::SK_Return:
      return value(cast<ReturnStmt>(S)->Value);
    case Stmt::SK_Drop:
      return dropped(cast<DropStmt>(S)->L, S->Loc);
    case Stmt::SK_AliasCheck:
      I->Fx.Panics = true;
      return;
    case Stmt::SK_EnumUnpack:
      for (const Local *B : cast<EnumUnpackStmt>(S)->Binds)
        if (!B)
          dropped(cast<EnumUnpackStmt>(S)->Src, S->Loc);
      return;
    }
  }

  /// A type through which something that is not the function's could be
  /// written: its name, or null.
  const Type *writable(const Type *T, std::set<const Type *> &Seen) {
    if (!Seen.insert(T).second)
      return nullptr;
    if (const auto *R = dyn_cast<ReferenceType>(T))
      return R->isMut() ? T : writable(R->getPointee(), Seen);
    if (const auto *P = dyn_cast<PointerType>(T))
      return P->isMut() ? T : writable(P->getPointee(), Seen);
    if (const auto *V = dyn_cast<ViewType>(T))
      return V->isMut() ? T : writable(V->getElement(), Seen);
    if (const auto *D = dyn_cast<DescriptorType>(T))
      return writable(D->getElement(), Seen);
    if (const auto *A = dyn_cast<ArrayType>(T))
      return writable(A->getElement(), Seen);
    if (const auto *S = dyn_cast<StructType>(T)) {
      for (const FieldDecl *Fd : S->getDecl()->Fields)
        if (const Type *W = writable(Fd->Ty, Seen))
          return W;
      return nullptr;
    }
    if (const auto *En = dyn_cast<EnumType>(T)) {
      for (const EnumDecl::Variant &V : En->getDecl()->Variants)
        for (const Type *P : V.Payload)
          if (const Type *W = writable(P, Seen))
            return W;
    }
    return nullptr;
  }

  bool reaches(const Function *From, const Function *To,
               std::set<const Function *> &Seen) {
    for (const Function *C : Infos[From].Callees) {
      if (C == To)
        return true;
      if (C->Body && Seen.insert(C).second && reaches(C, To, Seen))
        return true;
    }
    return false;
  }

public:
  Analysis(Module &M, DiagnosticEngine &Diags) : M(M), Diags(Diags) {}

  void run() {
    for (const auto &KV : M.ClosureFns)
      Lambdas.insert(KV.second);
    for (Function *Fn : M.Functions) {
      if (!Fn->Body || Fn->isGeneric())
        continue;
      F = Fn;
      I = &Infos[Fn];
      // The captures of a lambda are variables of the function around it.
      if (Fn->IsPure && !Lambdas.count(Fn))
        for (const Type *P : Fn->Ty->getParams()) {
          std::set<const Type *> Seen;
          if (const Type *W = writable(P, Seen))
            error(Fn->Loc, "cannot take a '" + W->str() +
                               "': it writes only to its own variables");
        }
      stmt(Fn->Body);
    }
    // A recursive function may not return, and so may whoever calls it.
    for (auto &KV : Infos) {
      std::set<const Function *> Seen;
      if (reaches(KV.first, KV.first, Seen))
        KV.second.Loops = true;
    }
    // What a function does includes what it calls.
    for (bool Changed = true; Changed;) {
      Changed = false;
      for (auto &KV : Infos) {
        Info &In = KV.second;
        Effects Old = In.Fx;
        bool OldLoops = In.Loops;
        for (const Function *C : In.Callees) {
          auto It = Infos.find(C);
          if (It == Infos.end()) {
            In.Fx.Unknown = true;
            // A function of another language was judged at the call, by
            // its name.
            In.Fx.Foreign |= C->Body || !C->IsExternC;
            continue;
          }
          const Info &Callee = It->second;
          In.Fx.Panics |= Callee.Fx.Panics;
          In.Fx.Writes |= Callee.Fx.Writes;
          In.Fx.Unknown |= Callee.Fx.Unknown;
          In.Fx.Foreign |= Callee.Fx.Foreign;
          In.Loops |= Callee.Loops;
          // Its arguments are not all those of the caller.
          if (Callee.Fx.Reads != Effects::None)
            In.Fx.Reads = Effects::Any;
        }
        Changed |= Old.Panics != In.Fx.Panics || Old.Writes != In.Fx.Writes ||
                   Old.Unknown != In.Fx.Unknown ||
                   Old.Foreign != In.Fx.Foreign || Old.Reads != In.Fx.Reads ||
                   OldLoops != In.Loops;
      }
    }
    for (Function *Fn : M.Functions) {
      auto It = Infos.find(Fn);
      if (It == Infos.end())
        continue;
      Fn->Fx = It->second.Fx;
      Fn->Fx.Known = true;
      std::set<const Function *> Seen;
      Fn->Fx.Returns = !Fn->Fx.Panics && !Fn->Fx.Unknown && !It->second.Loops &&
                       !reaches(Fn, Fn, Seen);
    }
  }
};

} // namespace

bool analyzeEffects(Module &M, DiagnosticEngine &Diags) {
  unsigned Before = Diags.getNumErrors();
  Analysis(M, Diags).run();
  return Diags.getNumErrors() == Before;
}

} // namespace hir
} // namespace sverd
