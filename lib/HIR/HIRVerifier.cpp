#include "sverd/HIR/HIR.h"
#include <set>

using namespace sverd;
using namespace sverd::hir;
using llvm::cast;
using llvm::dyn_cast;
using llvm::isa;

namespace {

class Verifier {
  DiagnosticEngine &Diags;
  const Function *F = nullptr;
  std::set<const Local *> Declared;
  unsigned LoopDepth = 0;
  bool Ok = true;

  void fail(SourceLoc Loc, const llvm::Twine &Message) {
    Diags.error(Loc, "HIR verifier: " + Message + " (in '" + F->Symbol + "')");
    Ok = false;
  }

  /// `From` may be used where `To` is expected without a Coerce node.
  static bool same(const Type *From, const Type *To) { return From == To; }

  void place(const hir::Expr *E) {
    if (!E->isPlace())
      fail(E->Loc, "expected a place");
    expr(E);
  }

  void value(const hir::Expr *E) {
    if (E->isPlace())
      fail(E->Loc, "a place is used as a value without 'copy'");
    expr(E);
  }

  /// The base of an element access: the place of an array, or the value
  /// of a view.
  const DescriptorType *container(const hir::Expr *E) {
    if (isa<ViewType>(E->Ty))
      value(E);
    else
      place(E);
    const auto *D = dyn_cast<DescriptorType>(E->Ty);
    if (!D)
      fail(E->Loc, "expected an array or a view");
    return D;
  }

  bool isISize(const Type *T) {
    const auto *B = dyn_cast<BuiltinType>(T);
    return B && B->getBuiltinKind() == BuiltinType::ISize;
  }

  /// One extent per dimension, or an array of them.
  void extents(const std::vector<hir::Expr *> &Extents, unsigned Rank,
               SourceLoc Loc) {
    for (const hir::Expr *X : Extents)
      value(X);
    const auto *All =
        Extents.size() == 1 ? dyn_cast<ArrayType>(Extents[0]->Ty) : nullptr;
    if (All && isISize(All->getElement()) && All->getSize() == Rank)
      return;
    if (Extents.size() != Rank)
      fail(Loc, "extents are not those of the rank");
    for (const hir::Expr *X : Extents)
      if (!isISize(X->Ty))
        fail(Loc, "extent is not an isize");
  }

  void expr(const hir::Expr *E) {
    if (!E->Ty || E->Ty->isError()) {
      fail(E->Loc, "expression without a valid type");
      return;
    }
    switch (E->getKind()) {
    case hir::Expr::EK_Local:
      if (!Declared.count(cast<LocalExpr>(E)->L))
        fail(E->Loc, "use of a local before its declaration");
      break;
    case hir::Expr::EK_Field: {
      const auto *FE = cast<hir::FieldExpr>(E);
      place(FE->Base);
      const auto *ST = dyn_cast<StructType>(FE->Base->Ty);
      if (!ST || ST->getDecl()->findField(FE->Field->Name) != FE->Field)
        fail(E->Loc, "field access on a type that does not have the field");
      break;
    }
    case hir::Expr::EK_Index: {
      const auto *IE = cast<hir::IndexExpr>(E);
      place(IE->Base);
      value(IE->Index);
      const auto *AT = dyn_cast<ArrayType>(IE->Base->Ty);
      if (!AT || AT->getElement() != E->Ty)
        fail(E->Loc, "index on a non-array or with a wrong element type");
      if (!IE->Index->Ty->isSignedInteger() ||
          cast<BuiltinType>(IE->Index->Ty)->getBuiltinKind() !=
              BuiltinType::ISize)
        fail(E->Loc, "index is not an isize");
      break;
    }
    case hir::Expr::EK_Element: {
      const auto *El = cast<ElementExpr>(E);
      const DescriptorType *D = container(El->Base);
      for (const hir::Expr *I : El->Indices) {
        value(I);
        if (!isISize(I->Ty))
          fail(E->Loc, "index is not an isize");
      }
      if (D && (D->getRank() != El->Indices.size() || D->getElement() != E->Ty))
        fail(E->Loc, "element access with a wrong rank or element type");
      break;
    }
    case hir::Expr::EK_ArrayClone:
      place(cast<ArrayCloneExpr>(E)->Array);
      if (!isa<HeapArrayType>(E->Ty))
        fail(E->Loc, "clone of what is not an array");
      break;
    case hir::Expr::EK_ArrayNew: {
      const auto *N = cast<ArrayNewExpr>(E);
      const auto *A = dyn_cast<HeapArrayType>(E->Ty);
      if (!A)
        fail(E->Loc, "malformed array allocation");
      else
        extents(N->Extents, A->getRank(), E->Loc);
      break;
    }
    case hir::Expr::EK_ViewOf: {
      const auto *V = cast<ViewOfExpr>(E);
      place(V->Array);
      const auto *A = dyn_cast<HeapArrayType>(V->Array->Ty);
      const auto *VT = dyn_cast<ViewType>(E->Ty);
      if (!A || !VT || A->getRank() != VT->getRank() ||
          A->getElement() != VT->getElement())
        fail(E->Loc, "view of something else than a matching array");
      break;
    }
    case hir::Expr::EK_ViewFromRaw: {
      const auto *V = cast<ViewFromRawExpr>(E);
      const auto *VT = dyn_cast<ViewType>(E->Ty);
      const auto *PT = dyn_cast<PointerType>(V->Ptr->Ty);
      value(V->Ptr);
      if (!VT || !PT || PT->getPointee() != VT->getElement() ||
          (VT->isMut() && !PT->isMut()))
        fail(E->Loc, "view of something else than a matching pointer");
      else
        extents(V->Extents, VT->getRank(), E->Loc);
      if (VT && !V->Strides.empty() &&
          V->Strides.size() !=
              (VT->isStrided() ? VT->getRank() : VT->getRank() - 1))
        fail(E->Loc, "strides are not those the layout of the view keeps");
      for (const hir::Expr *X : V->Strides) {
        value(X);
        if (!isISize(X->Ty))
          fail(E->Loc, "stride is not an isize");
      }
      break;
    }
    case hir::Expr::EK_Subview: {
      const auto *Sv = cast<SubviewExpr>(E);
      const DescriptorType *D = container(Sv->Base);
      unsigned Kept = 0;
      for (const SubviewExpr::Dim &Dim : Sv->Dims) {
        Kept += Dim.IsRange;
        if (!Dim.IsRange && (!Dim.Lo || Dim.Hi))
          fail(E->Loc, "malformed index of a sub-view");
        for (const hir::Expr *X : {Dim.Lo, Dim.Hi})
          if (X) {
            value(X);
            if (!isISize(X->Ty))
              fail(E->Loc, "bound of a sub-view is not an isize");
          }
      }
      const auto *VT = dyn_cast<ViewType>(E->Ty);
      if (!D || !VT || D->getRank() != Sv->Dims.size() ||
          VT->getRank() != Kept || Kept == 0 ||
          VT->getElement() != D->getElement())
        fail(E->Loc, "sub-view with a wrong rank or element type");
      break;
    }
    case hir::Expr::EK_Split: {
      const auto *Sp = cast<SplitExpr>(E);
      const DescriptorType *D = container(Sp->Base);
      value(Sp->At);
      const auto *ST = dyn_cast<StructType>(E->Ty);
      const ViewType *Half = ST ? ST->getDecl()->SplitOf : nullptr;
      if (!isISize(Sp->At->Ty))
        fail(E->Loc, "position of a split is not an isize");
      if (!D || !Half || Half->getRank() != D->getRank() ||
          Half->getElement() != D->getElement())
        fail(E->Loc, "split with a wrong rank or element type");
      else if (Sp->Dim >= D->getRank() ||
               (Sp->Dim + 1 != D->getRank() &&
                Half->getLayout() != ViewLayout::Strided))
        fail(E->Loc, "split along a dimension its halves cannot have");
      break;
    }
    case hir::Expr::EK_Extent: {
      const auto *Ex = cast<ExtentExpr>(E);
      container(Ex->Base);
      if (Ex->Dim) {
        value(Ex->Dim);
        if (!isISize(Ex->Dim->Ty))
          fail(E->Loc, "dimension is not an isize");
      }
      if (Ex->What == hir::ExtentExpr::Data ? !E->Ty->isPointer()
                                            : !isISize(E->Ty))
        fail(E->Loc, "extent is not an isize");
      break;
    }
    case hir::Expr::EK_EnumPayload: {
      const auto *P = cast<hir::EnumPayloadExpr>(E);
      place(P->Base);
      const auto *ET = dyn_cast<EnumType>(P->Base->Ty);
      if (!ET || P->Variant >= ET->getDecl()->Variants.size() ||
          P->Index >= ET->getDecl()->Variants[P->Variant].Payload.size() ||
          ET->getDecl()->Variants[P->Variant].Payload[P->Index] != E->Ty)
        fail(E->Loc, "payload that the variant does not carry");
      break;
    }
    case hir::Expr::EK_Deref: {
      const auto *DE = cast<hir::DerefExpr>(E);
      value(DE->Ref);
      const Type *Pointee = nullptr;
      if (const auto *RT = dyn_cast<ReferenceType>(DE->Ref->Ty))
        Pointee = RT->getPointee();
      else if (const auto *PT = dyn_cast<PointerType>(DE->Ref->Ty))
        Pointee = PT->getPointee();
      if (Pointee != E->Ty)
        fail(E->Loc, "deref of a non-reference");
      break;
    }
    case hir::Expr::EK_Materialize:
      value(cast<MaterializeExpr>(E)->Value);
      break;
    case hir::Expr::EK_IntLit:
      if (!E->Ty->isInteger())
        fail(E->Loc, "integer literal of non-integer type");
      break;
    case hir::Expr::EK_ParamValue:
      fail(E->Loc, "value of a generic parameter left after monomorphisation");
      break;
    case hir::Expr::EK_TypeQuery:
      fail(E->Loc, "query on a generic type left after monomorphisation");
      break;
    case hir::Expr::EK_FloatLit:
      if (!E->Ty->isFloat())
        fail(E->Loc, "float literal of non-float type");
      break;
    case hir::Expr::EK_BoolLit:
      if (!E->Ty->isBool())
        fail(E->Loc, "bool literal of non-bool type");
      break;
    case hir::Expr::EK_StringLit:
      break;
    case hir::Expr::EK_Copy:
      place(cast<CopyExpr>(E)->Place);
      if (E->Ty->isMoveOnly() != cast<CopyExpr>(E)->IsMove)
        fail(E->Loc, "copy of a move-only value, or move of a Copy one");
      break;
    case hir::Expr::EK_AddrOf: {
      const auto *AE = cast<hir::AddrOfExpr>(E);
      place(AE->Place);
      const auto *RT = dyn_cast<ReferenceType>(E->Ty);
      if (!RT || RT->getPointee() != AE->Place->Ty || RT->isMut() != AE->Mut)
        fail(E->Loc, "address-of with an inconsistent type");
      break;
    }
    case hir::Expr::EK_Unary:
      value(cast<hir::UnaryExpr>(E)->Sub);
      break;
    case hir::Expr::EK_EnumLit: {
      const auto *ET = dyn_cast<EnumType>(E->Ty);
      if (!ET ||
          cast<EnumLitExpr>(E)->Variant >= ET->getDecl()->Variants.size())
        fail(E->Loc, "enum literal that names no variant");
      else if (ET->hasPayload())
        fail(E->Loc, "enum literal of an enum with payloads");
      break;
    }
    case hir::Expr::EK_EnumTag:
      place(cast<hir::EnumTagExpr>(E)->Place);
      if (!cast<hir::EnumTagExpr>(E)->Place->Ty->isSum())
        fail(E->Loc, "tag of a value that has none");
      break;
    case hir::Expr::EK_EnumMake: {
      const auto *M = cast<hir::EnumMakeExpr>(E);
      const auto *ET = dyn_cast<EnumType>(E->Ty);
      if (!ET || !ET->hasPayload() ||
          M->Variant >= ET->getDecl()->Variants.size() ||
          ET->getDecl()->Variants[M->Variant].Payload.size() !=
              M->Args.size()) {
        fail(E->Loc, "variant with a wrong type");
        break;
      }
      for (size_t I = 0; I != M->Args.size(); ++I) {
        value(M->Args[I]);
        if (M->Args[I]->Ty != ET->getDecl()->Variants[M->Variant].Payload[I])
          fail(M->Args[I]->Loc, "payload of a wrong type");
      }
      break;
    }
    case hir::Expr::EK_BoundsCheck:
      value(cast<BoundsCheckExpr>(E)->Index);
      if (E->Ty != cast<BoundsCheckExpr>(E)->Index->Ty)
        fail(E->Loc, "bounds check with a wrong type");
      if (cast<BoundsCheckExpr>(E)->ExtentValue)
        fail(E->Loc, "bounds check against the size of a generic array");
      break;
    case hir::Expr::EK_Math: {
      const auto *M = cast<MathExpr>(E);
      if (M->Args.size() != M->Fn.getArity())
        fail(E->Loc, "math function with a wrong number of arguments");
      for (const hir::Expr *A : M->Args) {
        value(A);
        if (A->Ty != E->Ty)
          fail(E->Loc, "math function with arguments of different types");
      }
      bool IntOK = M->Fn == MathFn::Min || M->Fn == MathFn::Max ||
                   (M->Fn == MathFn::Abs && E->Ty->isSignedInteger());
      if (!E->Ty->isFloat() && !(E->Ty->isInteger() && IntOK))
        fail(E->Loc, "math function on a type it does not accept");
      break;
    }
    case hir::Expr::EK_Panic:
      value(cast<PanicExpr>(E)->Message);
      if (!E->Ty->isVoid() || !cast<PanicExpr>(E)->Message->Ty->isPointer())
        fail(E->Loc, "malformed panic");
      break;
    case hir::Expr::EK_Binary: {
      const auto *BE = cast<hir::BinaryExpr>(E);
      value(BE->LHS);
      value(BE->RHS);
      // `p.offset(n)`: a pointer and a number of elements.
      if (BE->LHS->Ty->isPointer() && BE->Op == BinaryOp::Add) {
        if (!BE->RHS->Ty->isInteger() || E->Ty != BE->LHS->Ty)
          fail(E->Loc, "offset of a pointer with wrong types");
        break;
      }
      if (!same(BE->LHS->Ty, BE->RHS->Ty))
        fail(E->Loc, "binary operands of different types");
      if ((isComparison(BE->Op) || isLogical(BE->Op)) ? !E->Ty->isBool()
                                                      : E->Ty != BE->LHS->Ty)
        fail(E->Loc, "binary expression with a wrong result type");
      break;
    }
    case hir::Expr::EK_Cast:
      value(cast<hir::CastExpr>(E)->Sub);
      break;
    case hir::Expr::EK_Coerce:
      value(cast<CoerceExpr>(E)->Sub);
      break;
    case hir::Expr::EK_CallValue:
      fail(E->Loc, "call through a type parameter in concrete HIR");
      break;
    case hir::Expr::EK_Call: {
      const auto *CE = cast<hir::CallExpr>(E);
      const FunctionType *FT = CE->Callee->Ty;
      if (CE->Callee->SlotConcept)
        fail(E->Loc, "call of a requirement of a concept in concrete HIR");
      if (!CE->TypeArgs.empty() || CE->Callee->isGeneric())
        fail(E->Loc, "call of a generic function in concrete HIR");
      if (CE->Args.size() < FT->getParams().size() ||
          (CE->Args.size() > FT->getParams().size() && !FT->isVariadic()))
        fail(E->Loc, "call with a wrong number of arguments");
      for (size_t I = 0; I != CE->Args.size(); ++I) {
        value(CE->Args[I]);
        if (I < FT->getParams().size() &&
            !same(CE->Args[I]->Ty, FT->getParams()[I]))
          fail(CE->Args[I]->Loc, "argument type differs from parameter type");
      }
      if (E->Ty != FT->getResult())
        fail(E->Loc, "call with a wrong result type");
      break;
    }
    case hir::Expr::EK_CallIndirect: {
      const auto *CE = cast<CallIndirectExpr>(E);
      value(CE->Callee);
      const auto *FT = dyn_cast<FunctionType>(CE->Callee->Ty);
      if (!FT || FT->isVariadic() ||
          FT->getParams().size() != CE->Args.size()) {
        fail(E->Loc, "indirect call through a wrong type");
        break;
      }
      for (size_t I = 0; I != CE->Args.size(); ++I) {
        value(CE->Args[I]);
        if (!same(CE->Args[I]->Ty, FT->getParams()[I]))
          fail(CE->Args[I]->Loc, "argument type differs from parameter type");
      }
      if (E->Ty != FT->getResult())
        fail(E->Loc, "call with a wrong result type");
      break;
    }
    case hir::Expr::EK_FnAddr:
      if (E->Ty != cast<FnAddrExpr>(E)->Fn->Ty)
        fail(E->Loc, "function value with a wrong type");
      break;
    case hir::Expr::EK_FusedCall:
      fail(E->Loc, "a call with a '[[fused]]' argument was not made in place");
      break;
    case hir::Expr::EK_BlockValue:
      block(cast<BlockValueExpr>(E)->Body);
      value(cast<BlockValueExpr>(E)->Value);
      break;
    case hir::Expr::EK_Select: {
      const auto *SE = cast<SelectExpr>(E);
      value(SE->Cond);
      value(SE->Then);
      value(SE->Else);
      if (!SE->Cond->Ty->isBool() || !same(SE->Then->Ty, SE->Else->Ty))
        fail(E->Loc, "ill-typed select");
      break;
    }
    case hir::Expr::EK_ArrayLit: {
      const auto *AL = cast<hir::ArrayLitExpr>(E);
      const auto *AT = dyn_cast<ArrayType>(E->Ty);
      if (!AT || AT->getSize() != AL->Elements.size())
        fail(E->Loc, "array literal with a wrong type");
      for (const hir::Expr *El : AL->Elements) {
        value(El);
        if (AT && El->Ty != AT->getElement())
          fail(El->Loc, "array element of a wrong type");
      }
      break;
    }
    case hir::Expr::EK_ArrayRepeat: {
      const auto *AR = cast<hir::ArrayRepeatExpr>(E);
      value(AR->Value);
      const auto *AT = dyn_cast<ArrayType>(E->Ty);
      if (!AT || AT->getElement() != AR->Value->Ty)
        fail(E->Loc, "array repeat with a wrong type");
      break;
    }
    case hir::Expr::EK_StructLit: {
      const auto *SL = cast<hir::StructLitExpr>(E);
      const auto *ST = dyn_cast<StructType>(E->Ty);
      if (!ST || ST->getDecl()->Fields.size() != SL->Fields.size()) {
        fail(E->Loc, "struct literal with a wrong type");
        break;
      }
      for (size_t I = 0; I != SL->Fields.size(); ++I) {
        value(SL->Fields[I]);
        if (SL->Fields[I]->Ty != ST->getDecl()->Fields[I]->Ty)
          fail(SL->Fields[I]->Loc, "struct field of a wrong type");
      }
      break;
    }
    }
  }

  void block(const hir::BlockStmt *B) {
    for (const hir::Stmt *S : B->Stmts)
      stmt(S);
  }

  void stmt(const hir::Stmt *S) {
    switch (S->getKind()) {
    case hir::Stmt::SK_Block:
      block(cast<hir::BlockStmt>(S));
      break;
    case hir::Stmt::SK_Let: {
      const auto *L = cast<hir::LetStmt>(S);
      if (L->Init)
        value(L->Init);
      if (L->Init && L->Init->Ty != L->L->Ty)
        fail(S->Loc, "initializer type differs from the variable type");
      Declared.insert(L->L);
      break;
    }
    case hir::Stmt::SK_Assign: {
      const auto *A = cast<AssignStmt>(S);
      place(A->Place);
      value(A->Value);
      if (A->Place->Ty != A->Value->Ty)
        fail(S->Loc, "assignment between different types");
      break;
    }
    case hir::Stmt::SK_Expr:
      value(cast<hir::ExprStmt>(S)->E);
      break;
    case hir::Stmt::SK_If: {
      const auto *I = cast<hir::IfStmt>(S);
      value(I->Cond);
      if (!I->Cond->Ty->isBool())
        fail(S->Loc, "condition is not a bool");
      block(I->Then);
      if (I->Else)
        block(I->Else);
      break;
    }
    case hir::Stmt::SK_While: {
      const auto *W = cast<hir::WhileStmt>(S);
      value(W->Cond);
      if (!W->Cond->Ty->isBool())
        fail(S->Loc, "condition is not a bool");
      ++LoopDepth;
      block(W->Body);
      --LoopDepth;
      break;
    }
    case hir::Stmt::SK_For: {
      const auto *L = cast<hir::ForStmt>(S);
      for (const hir::Expr *E : {L->Lo, L->Hi, L->Step}) {
        value(E);
        if (E->Ty != L->Var->Ty)
          fail(E->Loc, "loop bound or step is not an isize");
      }
      if (L->Var->Mutable)
        fail(S->Loc, "loop variable is mutable");
      Declared.insert(L->Var);
      ++LoopDepth;
      block(L->Body);
      --LoopDepth;
      break;
    }
    case hir::Stmt::SK_EnumUnpack: {
      const auto *U = cast<EnumUnpackStmt>(S);
      const auto *ET = dyn_cast<EnumType>(U->Src->Ty);
      if (!Declared.count(U->Src) || !ET || !ET->hasPayload() ||
          U->Variant >= ET->getDecl()->Variants.size() ||
          ET->getDecl()->Variants[U->Variant].Payload.size() !=
              U->Binds.size()) {
        fail(S->Loc, "unpacking of a wrong variant");
        break;
      }
      for (size_t I = 0; I != U->Binds.size(); ++I)
        if (Local *L = U->Binds[I]) {
          if (L->Ty != ET->getDecl()->Variants[U->Variant].Payload[I])
            fail(S->Loc, "unpacked local of a wrong type");
          Declared.insert(L);
        }
      break;
    }
    case hir::Stmt::SK_Drop: {
      const auto *D = cast<DropStmt>(S);
      if (!Declared.count(D->L) || !D->L->Ty->isMoveOnly())
        fail(S->Loc, "drop of an unknown or Copy local");
      if (D->IfLive && !D->L->DropFlag)
        fail(S->Loc, "conditional drop of a local without a drop flag");
      break;
    }
    case hir::Stmt::SK_AliasCheck: {
      const auto *C = cast<AliasCheckStmt>(S);
      auto Kind = [](const Type *T) { // 0: neither, 1: read-only, 2: mutable
        if (const auto *R = dyn_cast<ReferenceType>(T))
          return R->isMut() ? 2 : 1;
        if (const auto *V = dyn_cast<ViewType>(T))
          return V->isMut() ? 2 : 1;
        return 0;
      };
      int KA = Kind(C->A->Ty), KB = Kind(C->B->Ty);
      if (!KA || !KB || KA + KB < 3 || !C->A->IsParam || !C->B->IsParam)
        fail(S->Loc, "alias check that is not on two reference or view "
                     "parameters, one of them mutable");
      break;
    }
    case hir::Stmt::SK_Break:
    case hir::Stmt::SK_Continue:
      if (LoopDepth == 0)
        fail(S->Loc, "break or continue outside of a loop");
      break;
    case hir::Stmt::SK_Return: {
      const hir::Expr *V = cast<hir::ReturnStmt>(S)->Value;
      const Type *Ret = F->Ty->getResult();
      if (V)
        value(V);
      if (V ? V->Ty != Ret : !Ret->isVoid())
        fail(S->Loc, "return value does not match the function type");
      break;
    }
    }
  }

public:
  explicit Verifier(DiagnosticEngine &Diags) : Diags(Diags) {}

  bool run(const Module &M) {
    for (const Function *Fn : M.Functions) {
      F = Fn;
      Declared.clear();
      LoopDepth = 0;
      if (Fn->Symbol.empty())
        fail(Fn->Loc, "function without a symbol");
      for (const Local *P : Fn->Params)
        Declared.insert(P);
      if (Fn->Body) {
        if (Fn->Params.size() != Fn->Ty->getParams().size())
          fail(Fn->Loc, "parameter count differs from the function type");
        block(Fn->Body);
      }
    }
    return Ok;
  }
};

} // namespace

bool hir::verify(const Module &M, DiagnosticEngine &Diags) {
  return Verifier(Diags).run(M);
}
