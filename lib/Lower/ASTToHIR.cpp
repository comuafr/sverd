#include "sverd/Lower/ASTToHIR.h"
#include "sverd/Lower/Monomorphize.h"
#include "llvm/ADT/StringExtras.h"
#include <functional>
#include <map>
#include <set>

using namespace sverd;
using llvm::cast;
using llvm::dyn_cast;
using llvm::isa;

//===----------------------------------------------------------------------===//
// Mangling
//===----------------------------------------------------------------------===//

void sverd::mangleType(const Type *T, std::string &Out, bool Qualify,
                       bool *Unstable) {
  switch (T->getKind()) {
  case Type::TK_Builtin: {
    // One letter per builtin, in the order of BuiltinType::BuiltinKind.
    static const char Codes[] = "csilzhtjmyfdbv";
    Out += Codes[cast<BuiltinType>(T)->getBuiltinKind()];
    return;
  }
  case Type::TK_Reference:
    Out += cast<ReferenceType>(T)->isMut() ? 'M' : 'R';
    mangleType(cast<ReferenceType>(T)->getPointee(), Out, Qualify, Unstable);
    return;
  case Type::TK_Pointer:
    Out += cast<PointerType>(T)->isMut() ? 'Q' : 'P';
    mangleType(cast<PointerType>(T)->getPointee(), Out, Qualify, Unstable);
    return;
  case Type::TK_Array:
    // `A3_`, or in the name of a generic `A` and the size as a value.
    Out += 'A';
    if (cast<ArrayType>(T)->hasKnownSize())
      Out += std::to_string(cast<ArrayType>(T)->getSize()) + '_';
    else
      mangleType(cast<ArrayType>(T)->getSizeValue(), Out, Qualify, Unstable);
    mangleType(cast<ArrayType>(T)->getElement(), Out, Qualify, Unstable);
    return;
  case Type::TK_ConstInt: {
    // A value among generic arguments: `v3_`, `vn3_` for -3.
    int64_t V = cast<ConstIntType>(T)->getValue();
    Out += V < 0 ? "vn" + std::to_string(0 - static_cast<uint64_t>(V))
                 : "v" + std::to_string(V);
    Out += '_';
    return;
  }
  case Type::TK_ConstExpr: {
    const auto *X = cast<ConstExprType>(T);
    static const char *const Codes[] = {"pl", "mi", "ml", "dv", "rm", "ng"};
    Out += 'x';
    Out += Codes[X->getOp()];
    mangleType(X->getLHS(), Out, Qualify, Unstable);
    if (X->getRHS())
      mangleType(X->getRHS(), Out, Qualify, Unstable);
    return;
  }
  case Type::TK_HeapArray:
  case Type::TK_View: {
    // H: Array; V and W: View and View<mut>; X and Y: the same, Strided.
    const auto *D = cast<DescriptorType>(T);
    const auto *V = dyn_cast<ViewType>(T);
    Out += !V ? 'H' : "VWXY"[V->isMut() + 2 * V->isStrided()];
    // The rank of a generic over it, in the name of the generic only.
    if (D->getRankParam())
      mangleType(D->getRankParam(), Out, Qualify, Unstable);
    else
      Out += std::to_string(D->getRank());
    Out += '_';
    mangleType(D->getElement(), Out, Qualify, Unstable);
    return;
  }
  case Type::TK_Struct: {
    if (const ViewType *Half = cast<StructType>(T)->getDecl()->SplitOf) {
      Out += 'S';
      mangleType(Half, Out, Qualify, Unstable);
      return;
    }
    const StructDecl *D = cast<StructType>(T)->getDecl();
    if (D->ClosureOf) {
      Out += 'L' + std::to_string(D->origin()->ClosureId) + '_';
      // That of a generic function: one per instance.
      for (const Type *A : D->TypeArgs)
        mangleType(A, Out, Qualify, Unstable);
      if (Unstable)
        *Unstable = true;
      return;
    }
    if (const ModuleInfo *M = D->origin()->Module; M && Qualify)
      Out += 'Q' + std::to_string(M->Name.size()) + M->Name.str();
    llvm::StringRef Name = D->origin()->Name;
    Out += std::to_string(Name.size()) + Name.str();
    if (!D->TypeArgs.empty()) {
      Out += 'I';
      for (const Type *A : D->TypeArgs)
        mangleType(A, Out, Qualify, Unstable);
      Out += 'E';
    }
    return;
  }
  case Type::TK_Enum: {
    const EnumDecl *D = cast<EnumType>(T)->getDecl();
    if (const ModuleInfo *M = D->origin()->Module; M && Qualify)
      Out += 'Q' + std::to_string(M->Name.size()) + M->Name.str();
    llvm::StringRef Name = D->origin()->Name;
    Out += std::to_string(Name.size()) + Name.str();
    if (!D->TypeArgs.empty()) {
      Out += 'I';
      for (const Type *A : D->TypeArgs)
        mangleType(A, Out, Qualify, Unstable);
      Out += 'E';
    }
    return;
  }
  case Type::TK_Function: {
    // F <parameters> E <result>, as in the Itanium C++ ABI.
    const auto *F = cast<FunctionType>(T);
    Out += 'F';
    for (const Type *P : F->getParams())
      mangleType(P, Out, Qualify, Unstable);
    Out += 'E';
    mangleType(F->getResult(), Out, Qualify, Unstable);
    return;
  }
  case Type::TK_TypeParam:
    // In the name of a generic, which its instances complete.
    Out += 'T' + std::to_string(cast<TypeParamType>(T)->getIndex()) + '_';
    return;
  case Type::TK_Assoc: {
    // As a type parameter, in the name of a generic only.
    const auto *A = cast<AssocType>(T);
    Out += 'A';
    if (const auto *TP = dyn_cast<TypeParamType>(A->getBase()))
      Out += std::to_string(TP->getIndex()) + '_';
    else
      mangleType(A->getBase(), Out, Qualify, Unstable);
    Out += std::to_string(A->getName().size()) + A->getName().str();
    return;
  }
  case Type::TK_Error:
    Out += '?';
    return;
  }
}

/// Two-letter code of an operator, after the Itanium C++ ABI; the compound
/// form has its second letter in upper case.
static std::string operatorCode(llvm::StringRef Op) {
  static const struct {
    const char *Spelling, *Code;
  } Codes[] = {{"+", "pl"},  {"-", "mi"},  {"*", "ml"},  {"/", "dv"},
               {"%", "rm"},  {"&", "an"},  {"|", "or"},  {"^", "eo"},
               {"<<", "ls"}, {">>", "rs"}, {"==", "eq"}, {"!=", "ne"},
               {"<", "lt"},  {"<=", "le"}, {">", "gt"},  {">=", "ge"},
               {"!", "nt"},  {"~", "co"},  {"[]", "ix"}};
  for (const auto &C : Codes)
    if (Op == C.Spelling)
      return C.Code;
  std::string Code = operatorCode(Op.drop_back()); // `op=`
  Code[1] = llvm::toUpper(Code[1]);
  return Code;
}

std::string sverd::mangle(llvm::StringRef Module, const FunctionDecl *F) {
  std::string Out = "_Sv";
  Out += std::to_string(Module.size()) + Module.str();
  // A function of `impl Concept<X> for X` is one of the concept and of
  // the type.
  if (F->ConceptImpl && F->ConceptImpl->Concept) {
    llvm::StringRef C = F->ConceptImpl->Concept->Name;
    Out += 'C' + std::to_string(C.size()) + C.str();
    // `Mul<Mat, Vec>` and `Mul<Mat, Mat>` are two impls for `Mat`.
    if (!F->ConceptImpl->Concept->TypeArgs.empty()) {
      Out += 'I';
      for (const Type *A : F->ConceptImpl->Concept->TypeArgs)
        mangleType(A, Out);
      Out += 'E';
    }
  }
  if (F->ImplTy) {
    Out += 'N';
    mangleType(F->ImplTy, Out);
  }
  if (F->IsOperator)
    Out += 'O' + operatorCode(F->Name.drop_front(strlen("operator")));
  else
    Out += std::to_string(F->Name.size()) + F->Name.str();
  if (F->Ty->getParams().empty())
    Out += 'v';
  for (const Type *P : F->Ty->getParams())
    mangleType(P, Out);
  return Out;
}

//===----------------------------------------------------------------------===//
// Lowering
//===----------------------------------------------------------------------===//

namespace {

class Lowering {
  ASTContext &Ctx;
  LowerOptions Opts;
  std::map<const FunctionDecl *, hir::Function *> Functions;
  std::map<const hir::Function *, const FunctionDecl *> Decls;
  std::map<const VarDecl *, hir::Local *> Locals;
  hir::Function *Cur = nullptr;
  /// Number of enclosing `unsafe` blocks.
  unsigned UnsafeDepth = 0;
  /// In the body of a lambda, for the variable that stands for each
  /// capture: the environment parameter and the field.
  std::map<const VarDecl *, std::pair<hir::Local *, FieldDecl *>> Captured;
  /// When lowering for constant evaluation (plan §3.10), functions are
  /// declared as they are met; these are the ones whose body is still to
  /// lower.
  bool OnDemand = false;
  std::vector<const FunctionDecl *> Pending;

  hir::Function *function(const FunctionDecl *FD) {
    auto It = Functions.find(FD);
    if (It != Functions.end())
      return It->second;
    assert(OnDemand && "function was not declared");
    auto *F = Ctx.make<hir::Function>();
    F->Name = FD->Name;
    F->Ty = FD->Ty;
    F->Loc = FD->Loc;
    for (const GenericParam &P : FD->Generics)
      F->TypeParams.push_back(P.Ty);
    Functions[FD] = F;
    Decls[F] = FD;
    // What a concept requires of a type parameter has no body: the call
    // becomes that of a witness in each instance.
    if (FD->SlotConcept) {
      F->SlotConcept = FD->SlotConcept;
      F->SlotIndex = FD->SlotIndex;
      F->SlotSelf = FD->SlotSelf;
      return F;
    }
    Pending.push_back(FD);
    return F;
  }

  /// The value of a constant, as the literal that makes it.
  hir::Expr *lowerConst(const ConstValue &V, Type *Ty, SourceLoc Loc) {
    switch (V.K) {
    case ConstValue::Integer:
      if (Ty->isBool())
        return Ctx.make<hir::BoolLitExpr>(V.Int != 0, Ty, Loc);
      if (Ty->isEnum())
        return Ctx.make<hir::EnumLitExpr>(V.Int, Ty, Loc);
      return Ctx.make<hir::IntLitExpr>(V.Int, Ty, Loc);
    case ConstValue::Floating:
      return Ctx.make<hir::FloatLitExpr>(V.Float, Ty, Loc);
    case ConstValue::Aggregate: {
      std::vector<hir::Expr *> Elems;
      if (auto *A = dyn_cast<ArrayType>(Ty)) {
        for (const ConstValue &E : V.Elems)
          Elems.push_back(lowerConst(E, A->getElement(), Loc));
        return Ctx.make<hir::ArrayLitExpr>(std::move(Elems), Ty, Loc);
      }
      const StructDecl *S = cast<StructType>(Ty)->getDecl();
      for (size_t I = 0; I != V.Elems.size(); ++I)
        Elems.push_back(lowerConst(V.Elems[I], S->Fields[I]->Ty, Loc));
      return Ctx.make<hir::StructLitExpr>(std::move(Elems), Ty, Loc);
    }
    case ConstValue::Void:
      break;
    }
    llvm_unreachable("a constant has a value");
  }

  hir::Local *makeLocal(const VarDecl *V) {
    auto *L = Ctx.make<hir::Local>();
    L->Id = Cur->Locals.size();
    L->Name = V->Name;
    L->Ty = V->Ty;
    L->Mutable = V->Mutable;
    L->IsParam = V->IsParam;
    L->MayAlias = V->MayAlias;
    L->Replaces = V->Replaces;
    Cur->Locals.push_back(L);
    Locals[V] = L;
    return L;
  }

  /// A compiler temporary.
  /// The statements to put ahead of the one being lowered.
  std::vector<hir::Stmt *> Ahead;

  hir::Local *makeTemp(llvm::StringRef Name, Type *Ty) {
    auto *L = Ctx.make<hir::Local>();
    L->Id = Cur->Locals.size();
    L->Name = Name;
    L->Ty = Ty;
    L->Mutable = false;
    L->IsParam = false;
    L->MayAlias = false;
    Cur->Locals.push_back(L);
    return L;
  }

  /// Whether passing a value of type \p ArgTy for \p ParamTy borrows it
  /// implicitly, as the operands of user operators do.
  static bool isAutoRef(Type *ArgTy, Type *ParamTy) {
    auto *R = dyn_cast<ReferenceType>(ParamTy);
    return R && ArgTy != ParamTy && R->getPointee() == ArgTy;
  }

  static Type *stripReferences(Type *T) {
    while (auto *R = dyn_cast<ReferenceType>(T))
      T = R->getPointee();
    return T;
  }

  /// The base of an element access or of `len`, `extent`: the place of an
  /// array, the value of a view; references are followed.
  hir::Expr *lowerContainer(const Expr *E) {
    if (isa<ViewType>(E->Ty))
      return lowerValue(E);
    hir::Expr *Place = lowerBasePlace(E);
    if (isa<ViewType>(Place->Ty))
      return Ctx.make<hir::CopyExpr>(Place, E->Loc);
    return Place;
  }

  /// A view of \p E, an array or already a view.
  hir::Expr *lowerView(const Expr *E, Type *ViewTy) {
    hir::Expr *Base = lowerContainer(E);
    if (isa<ViewType>(Base->Ty))
      return coerce(Base, ViewTy);
    return Ctx.make<hir::ViewOfExpr>(Base, ViewTy, E->Loc);
  }

  hir::Expr *lowerSubview(const IndexExpr *I) {
    hir::Expr *Base = lowerContainer(I->Base);
    std::vector<hir::SubviewExpr::Dim> Dims;
    for (const Expr *Idx : I->Indices) {
      if (const auto *R = dyn_cast<RangeExpr>(Idx))
        Dims.push_back({true, R->Lo ? lowerValue(R->Lo) : nullptr,
                        R->Hi ? lowerValue(R->Hi) : nullptr, R->Loc});
      else
        Dims.push_back({false, lowerValue(Idx), nullptr, Idx->Loc});
    }
    return Ctx.make<hir::SubviewExpr>(Base, std::move(Dims), Opts.Checks, I->Ty,
                                      I->Loc);
  }

  hir::Expr *lowerDescriptorCall(const CallExpr *C) {
    SourceLoc Loc = C->Loc;
    if (C->Builtin == BuiltinFn::ArrayNew) {
      std::vector<hir::Expr *> Extents;
      for (const Expr *A : C->Args)
        Extents.push_back(lowerValue(A));
      return Ctx.make<hir::ArrayNewExpr>(std::move(Extents), C->Ty, Loc);
    }
    if (C->Builtin == BuiltinFn::ArrayLike ||
        C->Builtin == BuiltinFn::ViewFromRawLike) {
      // The extents of the argument, a place: one read per dimension, or
      // one marked for all of them when the rank is a parameter.
      bool Raw = C->Builtin == BuiltinFn::ViewFromRawLike;
      hir::Expr *Ptr = Raw ? lowerValue(C->Args[0]) : nullptr;
      Type *ISize = Ctx.getISize();
      auto *D = cast<DescriptorType>(C->Ty);
      std::vector<hir::Expr *> Extents;
      for (unsigned I = 0, N = D->getRankParam() ? 1 : D->getRank(); I != N;
           ++I) {
        auto *X = Ctx.make<hir::ExtentExpr>(
            lowerContainer(C->Args[Raw]),
            Ctx.make<hir::IntLitExpr>(I, ISize, Loc), ISize, Loc);
        X->NestDim = D->getRankParam() != nullptr;
        Extents.push_back(X);
      }
      if (Raw)
        return Ctx.make<hir::ViewFromRawExpr>(Ptr, std::move(Extents),
                                              Opts.Checks, C->Ty, Loc);
      return Ctx.make<hir::ArrayNewExpr>(std::move(Extents), C->Ty, Loc);
    }
    if (C->Builtin == BuiltinFn::ViewFromRaw ||
        C->Builtin == BuiltinFn::ViewFromRawStrides) {
      unsigned Rank = cast<ViewType>(C->Ty)->getRank();
      hir::Expr *Ptr = lowerValue(C->Args[0]);
      std::vector<hir::Expr *> Extents, Strides;
      for (size_t I = 1; I != C->Args.size(); ++I)
        (I <= Rank ? Extents : Strides).push_back(lowerValue(C->Args[I]));
      auto *Raw = Ctx.make<hir::ViewFromRawExpr>(Ptr, std::move(Extents),
                                                 Opts.Checks, C->Ty, Loc);
      Raw->Strides = std::move(Strides);
      return Raw;
    }
    const Expr *Recv = cast<FieldExpr>(C->Callee)->Base;
    // `p.read()`: the value at a raw pointer, moved out of it.
    if (C->Builtin == BuiltinFn::PtrRead) {
      auto *V = Ctx.make<hir::CopyExpr>(
          Ctx.make<hir::DerefExpr>(lowerValue(Recv), C->Ty, Loc), Loc);
      V->Raw = true;
      return V;
    }
    // `p.offset(n)`: an addition the back end reads in elements.
    if (C->Builtin == BuiltinFn::PtrOffset)
      return Ctx.make<hir::BinaryExpr>(BinaryOp::Add, lowerValue(Recv),
                                       lowerValue(C->Args[0]), C->Ty, Loc);
    if (C->Builtin == BuiltinFn::View || C->Builtin == BuiltinFn::ViewMut)
      return lowerView(Recv, C->Ty);
    hir::Expr *Base = lowerContainer(Recv);
    if (C->Builtin == BuiltinFn::SplitAt) {
      auto *S = Ctx.make<hir::SplitExpr>(Base, lowerValue(C->Args[0]),
                                         C->SplitDim, Opts.Checks, C->Ty, Loc);
      S->LastDim = C->SplitLast;
      return S;
    }
    hir::Expr *Dim = nullptr;
    if (C->Builtin == BuiltinFn::Extent || C->Builtin == BuiltinFn::Stride) {
      Dim = lowerValue(C->Args[0]);
      // The instance says what a rank that is a parameter is.
      const auto *D = cast<DescriptorType>(Base->Ty);
      if (Opts.Checks && (!isa<hir::IntLitExpr>(Dim) || D->getRankParam())) {
        auto *Check =
            Ctx.make<hir::BoundsCheckExpr>(Dim, D->getRank(), Dim->Loc);
        Check->ExtentValue = D->getRankParam();
        Dim = Check;
      }
    }
    auto *X = Ctx.make<hir::ExtentExpr>(Base, Dim, C->Ty, Loc);
    if (C->Builtin == BuiltinFn::Stride)
      X->What = hir::ExtentExpr::Stride;
    else if (C->Builtin == BuiltinFn::AsPtr ||
             C->Builtin == BuiltinFn::AsMutPtr)
      X->What = hir::ExtentExpr::Data;
    return X;
  }

  hir::Expr *lowerArg(const Expr *A, Type *ParamTy) {
    // An array passed for a view parameter is not moved (plan §3.6).
    if (isa<ViewType>(ParamTy) && isa<HeapArrayType>(stripReferences(A->Ty)))
      return lowerView(A, ParamTy);
    if (isAutoRef(A->Ty, ParamTy))
      return Ctx.make<hir::AddrOfExpr>(lowerPlace(A),
                                       cast<ReferenceType>(ParamTy)->isMut(),
                                       ParamTy, A->Loc);
    return coerce(lowerValue(A), ParamTy);
  }

  /// \p TypeArgs: for a generic target, what its type parameters stand
  /// for; the call has the signature they give.
  hir::Expr *lowerCallTo(const FunctionDecl *Target,
                         llvm::ArrayRef<const Expr *> Args, SourceLoc Loc,
                         const std::vector<Type *> &TypeArgs = {}) {
    TypeMap Map = ASTContext::makeTypeMap(Target->Generics, TypeArgs);
    std::vector<hir::Expr *> Lowered;
    for (size_t I = 0; I != Args.size(); ++I)
      Lowered.push_back(
          I < Target->Params.size()
              ? lowerArg(Args[I], Ctx.substitute(Target->Params[I]->Ty, Map))
              : lowerValue(Args[I]));
    // The lengths of the character arguments, after all of them.
    if (Target->IsFortran)
      for (size_t I = 0; I != Args.size(); ++I)
        if (Target->Params[I]->Ty == Ctx.getPointer(Ctx.getU8(), false)) {
          const Expr *A = Args[I];
          while (const auto *P = dyn_cast<ParenExpr>(A))
            A = P->Sub;
          Lowered.push_back(Ctx.make<hir::IntLitExpr>(
              cast<StringLitExpr>(A)->Value.size(),
              Ctx.getBuiltin(BuiltinType::USize), A->Loc));
        }
    // The thunk of a function that passes a complex number by value (plan
    // §6.7) takes each by reference, and the result by a first argument:
    // `{ let r; thunk(&mut r, ...); r }`.
    if (Target->PassesComplex) {
      for (size_t I = 0; I != Target->Params.size(); ++I)
        if (complexElementOf(Target->Params[I]->Ty))
          Lowered[I] = Ctx.make<hir::AddrOfExpr>(
              Ctx.make<hir::MaterializeExpr>(Lowered[I], Lowered[I]->Loc),
              /*Mut=*/false,
              Ctx.getReference(Target->Params[I]->Ty, /*Mut=*/false),
              Lowered[I]->Loc);
      Type *Ret = Target->Ty->getResult();
      if (complexElementOf(Ret)) {
        hir::Local *R = makeTemp("result", Ret);
        std::vector<hir::Stmt *> Stmts;
        Stmts.push_back(Ctx.make<hir::LetStmt>(R, nullptr, Loc));
        Lowered.insert(Lowered.begin(),
                       Ctx.make<hir::AddrOfExpr>(
                           Ctx.make<hir::LocalExpr>(R, Loc), /*Mut=*/true,
                           Ctx.getReference(Ret, /*Mut=*/true), Loc));
        auto *Call = Ctx.make<hir::CallExpr>(
            function(Target), std::move(Lowered), Ctx.getVoid(), Loc);
        Call->InUnsafe = UnsafeDepth != 0;
        Stmts.push_back(Ctx.make<hir::ExprStmt>(Call, Loc));
        return Ctx.make<hir::BlockValueExpr>(
            Ctx.make<hir::BlockStmt>(std::move(Stmts), Loc),
            Ctx.make<hir::CopyExpr>(Ctx.make<hir::LocalExpr>(R, Loc), Loc),
            Loc);
      }
    }
    auto *Call = Ctx.make<hir::CallExpr>(
        function(Target), std::move(Lowered),
        Ctx.substitute(Target->Ty->getResult(), Map), Loc);
    Call->InUnsafe = UnsafeDepth != 0;
    Call->TypeArgs = TypeArgs;
    return Call;
  }

  /// The C type that is passed as a value of \p T is, for the thunk of a
  /// function the program declares.
  std::string cTypeOf(Type *T) {
    if (Type *E = complexElementOf(T))
      return E == Ctx.getBuiltin(BuiltinType::F32) ? "float _Complex"
                                                   : "double _Complex";
    if (auto *B = dyn_cast<BuiltinType>(T))
      switch (B->getBuiltinKind()) {
      case BuiltinType::I8:
        return "__INT8_TYPE__";
      case BuiltinType::I16:
        return "__INT16_TYPE__";
      case BuiltinType::I32:
        return "__INT32_TYPE__";
      case BuiltinType::I64:
        return "__INT64_TYPE__";
      case BuiltinType::ISize:
        return "__PTRDIFF_TYPE__";
      case BuiltinType::U8:
        return "__UINT8_TYPE__";
      case BuiltinType::U16:
        return "__UINT16_TYPE__";
      case BuiltinType::U32:
        return "__UINT32_TYPE__";
      case BuiltinType::U64:
        return "__UINT64_TYPE__";
      case BuiltinType::USize:
        return "__SIZE_TYPE__";
      case BuiltinType::F32:
        return "float";
      case BuiltinType::F64:
        return "double";
      case BuiltinType::Bool:
        return "_Bool";
      case BuiltinType::Void:
        return "void";
      }
    if (T->isEnum())
      return "int";
    // A pointer, a reference, a function: one address.
    return "void *";
  }

  /// Gives \p F, the function of the C or Fortran function \p FD that
  /// passes a complex number by value, the name and the type of a thunk,
  /// and writes the thunk: Clang knows how the platform passes a complex.
  void makeComplexThunk(const FunctionDecl *FD, hir::Function *F,
                        std::string &Source) {
    std::string Real = F->Symbol, Sym = "__sverd_thunk_0" + Real;
    Type *Ret = FD->Ty->getResult();
    bool RetComplex = complexElementOf(Ret);
    std::vector<Type *> Params;
    std::string CParams, CDecl, CArgs;
    if (RetComplex) {
      Params.push_back(Ctx.getReference(Ret, /*Mut=*/true));
      CParams = cTypeOf(Ret) + " *out";
      F->ParamMayAlias.insert(F->ParamMayAlias.begin(), false);
      F->ParamReplaces.insert(F->ParamReplaces.begin(), false);
    }
    // The lengths of the character arguments of Fortran are among them.
    const std::vector<Type *> &Old = F->Ty->getParams();
    for (size_t I = 0; I != Old.size(); ++I) {
      bool Complex = complexElementOf(Old[I]);
      Params.push_back(Complex ? Ctx.getReference(Old[I], /*Mut=*/false)
                               : Old[I]);
      std::string A = "a" + std::to_string(I), T = cTypeOf(Old[I]);
      CParams +=
          (CParams.empty() ? "" : ", ") + T + (Complex ? " const *" : " ") + A;
      CDecl += (I ? ", " : "") + T;
      CArgs += (I ? ", " : "") + std::string(Complex ? "*" : "") + A;
    }
    bool Void = Ret->isVoid();
    std::string CRet = cTypeOf(Ret);
    Source += CRet + " " + Real + "(" + (CDecl.empty() ? "void" : CDecl) +
              ");\n" + "__attribute__((always_inline)) " +
              (RetComplex ? "void" : CRet) + " " + Sym + "(" +
              (CParams.empty() ? "void" : CParams) + ") { " +
              (RetComplex ? "*out = "
               : Void     ? ""
                          : "return ") +
              Real + "(" + CArgs + "); }\n";
    F->Ty = Ctx.getFunction(std::move(Params), RetComplex ? Ctx.getVoid() : Ret,
                            false);
    F->Symbol = Sym;
  }

  hir::Expr *lowerIndexOperator(const IndexExpr *I) {
    std::vector<const Expr *> Args = {I->Base};
    Args.insert(Args.end(), I->Indices.begin(), I->Indices.end());
    return lowerCallTo(I->OpTarget, Args, I->Loc, I->OpTypeArgs);
  }

  /// `a op= b` on a user type. As for `=`, `b` is evaluated before `a` is
  /// located (D39): ahead in a variable, unless naming `a` evaluates nothing.
  hir::Stmt *lowerOperatorAssign(const AssignExpr *A, SourceLoc Loc) {
    const Expr *LHS = A->LHS;
    while (const auto *P = dyn_cast<ParenExpr>(LHS))
      LHS = P->Sub;
    const Expr *Root = LHS;
    for (;;) {
      if (const auto *P = dyn_cast<ParenExpr>(Root))
        Root = P->Sub;
      else if (const auto *F = dyn_cast<FieldExpr>(Root))
        Root = F->Base;
      else
        break;
    }
    const FunctionDecl *Op = A->OpTarget;
    TypeMap Map = ASTContext::makeTypeMap(Op->Generics, A->OpTypeArgs);
    Type *P0 = Ctx.substitute(Op->Params[0]->Ty, Map);
    Type *P1 = Ctx.substitute(Op->Params[1]->Ty, Map);
    std::vector<hir::Stmt *> Stmts;
    hir::Expr *Second = lowerArg(A->RHS, P1);
    // A literal or a variable that cannot change is the same value later.
    const Expr *R = A->RHS;
    while (const auto *P = dyn_cast<ParenExpr>(R))
      R = P->Sub;
    const auto *RN = dyn_cast<NameExpr>(R);
    bool Fixed = isa<IntLitExpr>(R) || isa<FloatLitExpr>(R) ||
                 isa<BoolLitExpr>(R) || (RN && RN->Var && !RN->Var->Mutable);
    if (!isa<NameExpr>(Root) && !Fixed) {
      hir::Local *Rhs = makeTemp("rhs", Second->Ty);
      Stmts.push_back(Ctx.make<hir::LetStmt>(Rhs, Second, A->RHS->Loc));
      Second = Ctx.make<hir::CopyExpr>(
          Ctx.make<hir::LocalExpr>(Rhs, A->RHS->Loc), A->RHS->Loc);
    }
    auto Finish = [&](hir::Stmt *Last) -> hir::Stmt * {
      Stmts.push_back(Last);
      if (Stmts.size() == 1)
        return Stmts[0];
      return Ctx.make<hir::BlockStmt>(std::move(Stmts), Loc);
    };
    auto MakeCall = [&](hir::Expr *First) {
      auto *Call = Ctx.make<hir::CallExpr>(
          function(Op), std::vector<hir::Expr *>{First, Second},
          Ctx.substitute(Op->Ty->getResult(), Map), Loc);
      Call->InUnsafe = UnsafeDepth != 0;
      Call->TypeArgs = A->OpTypeArgs;
      return Call;
    };
    if (A->OpIsCompound)
      return Finish(Ctx.make<hir::ExprStmt>(MakeCall(lowerArg(LHS, P0)), Loc));
    // `a = a op b`, the place `a` being evaluated once: through a reference
    // unless it is a plain variable.
    std::function<hir::Expr *()> MakePlace;
    if (isa<NameExpr>(LHS)) {
      MakePlace = [this, LHS] { return lowerPlace(LHS); };
    } else {
      Type *RefTy = Ctx.getReference(LHS->Ty, /*Mut=*/true);
      hir::Local *Tmp = makeTemp("lhs", RefTy);
      Stmts.push_back(Ctx.make<hir::LetStmt>(
          Tmp,
          Ctx.make<hir::AddrOfExpr>(lowerPlace(LHS), true, RefTy, LHS->Loc),
          Loc));
      MakePlace = [this, Tmp, LHS]() -> hir::Expr * {
        hir::Expr *Ref = Ctx.make<hir::CopyExpr>(
            Ctx.make<hir::LocalExpr>(Tmp, LHS->Loc), LHS->Loc);
        return Ctx.make<hir::DerefExpr>(Ref, LHS->Ty, LHS->Loc);
      };
    }
    hir::Expr *First =
        isAutoRef(LHS->Ty, P0)
            ? static_cast<hir::Expr *>(Ctx.make<hir::AddrOfExpr>(
                  MakePlace(), cast<ReferenceType>(P0)->isMut(), P0, LHS->Loc))
            : coerce(Ctx.make<hir::CopyExpr>(MakePlace(), LHS->Loc), P0);
    auto *AS = Ctx.make<hir::AssignStmt>(MakePlace(), MakeCall(First), false,
                                         BinaryOp::Add, Loc);
    AS->Reduce = A->Reduce;
    return Finish(AS);
  }

  hir::Expr *coerce(hir::Expr *E, Type *To) {
    if (E->Ty == To)
      return E;
    // A closure without captures holds nothing: the function is its value.
    if (auto *S = dyn_cast<StructType>(E->Ty); S && isa<FunctionType>(To)) {
      auto *A = Ctx.make<hir::FnAddrExpr>(
          Functions.at(S->getDecl()->ClosureOf->Fn), To, E->Loc);
      A->TypeArgs = S->getDecl()->TypeArgs;
      return A;
    }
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

  /// The place of a variable: a local, or in the body of a lambda the
  /// field of the environment that holds a capture.
  hir::Expr *varPlace(const VarDecl *V, SourceLoc Loc) {
    auto It = Captured.find(V);
    if (It == Captured.end())
      return Ctx.make<hir::LocalExpr>(Locals.at(V), Loc);
    auto [Env, Field] = It->second;
    hir::Expr *Ref =
        Ctx.make<hir::CopyExpr>(Ctx.make<hir::LocalExpr>(Env, Loc), Loc);
    Type *Closure = cast<ReferenceType>(Env->Ty)->getPointee();
    return Ctx.make<hir::FieldExpr>(Ctx.make<hir::DerefExpr>(Ref, Closure, Loc),
                                    Field, Loc);
  }

  /// The closure a lambda makes: a struct of its captures.
  hir::Expr *lowerLambda(const LambdaExpr *L) {
    std::vector<hir::Expr *> Fields;
    for (size_t I = 0; I != L->Captures.size(); ++I) {
      const LambdaExpr::Capture &C = L->Captures[I];
      hir::Expr *Place = varPlace(C.Outer, C.Loc);
      if (C.Kind == LambdaExpr::ByCopy)
        Fields.push_back(Ctx.make<hir::CopyExpr>(Place, C.Loc));
      else
        Fields.push_back(
            Ctx.make<hir::AddrOfExpr>(Place, C.Kind == LambdaExpr::ByMutRef,
                                      L->Closure->Fields[I]->Ty, C.Loc));
    }
    return Ctx.make<hir::StructLitExpr>(std::move(Fields), L->Ty, L->Loc);
  }

  /// `f(args)`, `f` being a closure: a direct call of the body of its
  /// lambda, which takes the closure by reference when it has captures.
  hir::Expr *lowerClosureCall(const CallExpr *C) {
    const FunctionDecl *FD = C->Closure->Fn;
    hir::Function *Target = Functions.at(FD);
    std::vector<hir::Expr *> Args;
    if (!C->Closure->Captures.empty())
      Args.push_back(Ctx.make<hir::AddrOfExpr>(
          lowerPlace(C->Callee), false, Target->Ty->getParams()[0], C->Loc));
    for (size_t I = 0; I != C->Args.size(); ++I)
      Args.push_back(lowerArg(C->Args[I], FD->Params[I]->Ty));
    auto *Call =
        Ctx.make<hir::CallExpr>(Target, std::move(Args), C->Ty, C->Loc);
    Call->InUnsafe = UnsafeDepth != 0;
    // The lambda of a generic function, called in the same instance.
    for (const GenericParam &P : FD->Generics)
      Call->TypeArgs.push_back(P.Ty);
    return Call;
  }

  /// One variable of a `reduce`; reduced by an operator of the program,
  /// with what the threads need to each have a part of it.
  hir::ForStmt::Reduction lowerReduction(const ForStmt::Reduction &R,
                                         SourceLoc Loc) {
    BinaryOp Op = R.Op == ReduceOp::Mul ? BinaryOp::Mul : BinaryOp::Add;
    bool Arith = R.Op == ReduceOp::Add || R.Op == ReduceOp::Mul;
    hir::ForStmt::Reduction Out{Locals.at(R.Var), R.Op,
                                Opts.Checks && Arith &&
                                    isCheckedOp(Op, R.Var->Ty)};
    if (!R.Neutral || !R.Combine)
      return Out;
    Type *T = R.Var->Ty;
    auto *Zero = Ctx.make<hir::CallExpr>(function(R.Neutral),
                                         std::vector<hir::Expr *>(), T, Loc);
    Zero->InUnsafe = UnsafeDepth != 0;
    Out.Neutral = Zero;
    Out.Part = makeTemp("part", T);
    TypeMap Map =
        ASTContext::makeTypeMap(R.Combine->Generics, R.CombineTypeArgs);
    std::vector<hir::Expr *> Args;
    hir::Local *Operands[2] = {Out.Var, Out.Part};
    for (size_t I = 0; I != 2; ++I) {
      Type *P = Ctx.substitute(R.Combine->Params[I]->Ty, Map);
      hir::Expr *Place = Ctx.make<hir::LocalExpr>(Operands[I], Loc);
      if (auto *Ref = dyn_cast<ReferenceType>(P))
        Args.push_back(
            Ctx.make<hir::AddrOfExpr>(Place, /*Mut=*/false, Ref, Loc));
      else
        Args.push_back(coerce(Ctx.make<hir::CopyExpr>(Place, Loc), P));
    }
    auto *Call =
        Ctx.make<hir::CallExpr>(function(R.Combine), std::move(Args), T, Loc);
    Call->InUnsafe = UnsafeDepth != 0;
    Call->TypeArgs = R.CombineTypeArgs;
    Out.Combine = Call;
    return Out;
  }

  hir::Expr *lowerPlace(const Expr *E) {
    // A borrowed temporary (D88): the variable made for it ahead of the
    // statement is the place.
    if (E->Spill && Spilled.insert(E).second) {
      hir::Expr *V = lowerValue(E);
      hir::Local *L = makeTemp("temporary", V->Ty);
      Ahead.push_back(Ctx.make<hir::LetStmt>(L, V, E->Loc));
      return Ctx.make<hir::LocalExpr>(L, E->Loc);
    }
    switch (E->getKind()) {
    case Expr::EK_Paren:
      return lowerPlace(cast<ParenExpr>(E)->Sub);
    case Expr::EK_Name:
      // A constant has no address: `N[i]` and `&N` see a temporary.
      if (const ConstDecl *C = cast<NameExpr>(E)->Const)
        return Ctx.make<hir::MaterializeExpr>(
            lowerConst(C->Value, C->Ty, E->Loc), E->Loc);
      if (cast<NameExpr>(E)->ValueParam)
        return Ctx.make<hir::MaterializeExpr>(lowerValue(E), E->Loc);
      return varPlace(cast<NameExpr>(E)->Var, E->Loc);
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
      if (I->isSubview())
        return Ctx.make<hir::MaterializeExpr>(lowerSubview(I), E->Loc);
      if (I->OpTarget) {
        // The element a returned reference points to, or a temporary.
        hir::Expr *Call = lowerIndexOperator(I);
        if (isa<ReferenceType>(Call->Ty))
          return Ctx.make<hir::DerefExpr>(Call, E->Ty, E->Loc);
        return Ctx.make<hir::MaterializeExpr>(Call, E->Loc);
      }
      if (isa<DescriptorType>(stripReferences(I->Base->Ty))) {
        hir::Expr *Base = lowerContainer(I->Base);
        std::vector<hir::Expr *> Indices;
        for (const Expr *Idx : I->Indices)
          Indices.push_back(lowerValue(Idx));
        return Ctx.make<hir::ElementExpr>(Base, std::move(Indices), Opts.Checks,
                                          E->Ty, E->Loc);
      }
      hir::Expr *Base = lowerBasePlace(I->Base);
      hir::Expr *Index = lowerValue(I->Indices[0]);
      // Sema has already checked constant indices, and so does each
      // instance of a generic for an array whose size depends on it.
      if (Opts.Checks && !isa<hir::IntLitExpr>(Index)) {
        auto *AT = cast<ArrayType>(Base->Ty);
        auto *Check = Ctx.make<hir::BoundsCheckExpr>(
            Index, AT->hasKnownSize() ? AT->getSize() : 0, Index->Loc);
        if (!AT->hasKnownSize())
          Check->ExtentValue = AT->getSizeValue();
        Index = Check;
      }
      return Ctx.make<hir::IndexExpr>(Base, Index, E->Ty, E->Loc);
    }
    default:
      // A temporary: `f().x`, `[1, 2, 3][i]`.
      return Ctx.make<hir::MaterializeExpr>(lowerValue(E), E->Loc);
    }
  }

  /// The expressions spilled ahead of the statement being lowered.
  std::set<const Expr *> Spilled;

  /// A choice with a `try` in an operand that is not always evaluated:
  /// made ahead of the statement, into a variable, each operand in its
  /// branch with the tests of its `try`.
  hir::Expr *lowerLazyTry(const Expr *E) {
    SourceLoc Loc = E->Loc;
    hir::Local *Tmp = makeTemp("pick", E->Ty);
    Tmp->Mutable = true;
    auto Branch = [&](const Expr *V) {
      std::vector<hir::Stmt *> Outer;
      std::swap(Outer, Ahead);
      hir::Expr *Value = coerce(lowerValue(V), E->Ty);
      std::vector<hir::Stmt *> Stmts = std::move(Ahead);
      Stmts.push_back(
          Ctx.make<hir::AssignStmt>(Ctx.make<hir::LocalExpr>(Tmp, Loc), Value,
                                    false, BinaryOp::Add, Loc));
      Ahead = std::move(Outer);
      return Ctx.make<hir::BlockStmt>(std::move(Stmts), V->Loc);
    };
    auto Read = [&]() -> hir::Expr * {
      return Ctx.make<hir::CopyExpr>(Ctx.make<hir::LocalExpr>(Tmp, Loc), Loc);
    };
    if (const auto *T = dyn_cast<TernaryExpr>(E)) {
      hir::Expr *Cond = lowerValue(T->Cond);
      Ahead.push_back(Ctx.make<hir::LetStmt>(Tmp, nullptr, Loc));
      hir::BlockStmt *Then = Branch(T->Then);
      hir::BlockStmt *Else = Branch(T->Else);
      Ahead.push_back(Ctx.make<hir::IfStmt>(Cond, Then, Else, Loc));
      return Read();
    }
    const auto *B = cast<BinaryExpr>(E);
    Ahead.push_back(Ctx.make<hir::LetStmt>(Tmp, lowerValue(B->LHS), Loc));
    hir::Expr *Cond = Read();
    if (B->Op == BinaryOp::LogOr)
      Cond = Ctx.make<hir::UnaryExpr>(UnaryOp::Not, Cond, Loc);
    hir::BlockStmt *Then = Branch(B->RHS);
    Ahead.push_back(Ctx.make<hir::IfStmt>(Cond, Then, nullptr, Loc));
    return Read();
  }

  hir::Expr *lowerValue(const Expr *E) {
    SourceLoc Loc = E->Loc;
    // A `try` comes after it: its value is made ahead, in order.
    if (E->Spill && Spilled.insert(E).second) {
      hir::Expr *V = lowerValue(E);
      hir::Local *L = makeTemp("opd", V->Ty);
      Ahead.push_back(Ctx.make<hir::LetStmt>(L, V, Loc));
      return Ctx.make<hir::CopyExpr>(Ctx.make<hir::LocalExpr>(L, Loc), Loc);
    }
    if (E->LazyTry)
      return lowerLazyTry(E);
    // An expression on arrays (D71): the array is made and filled ahead
    // of the statement, and is the value.
    if (E->MakesArray) {
      hir::Local *Made = nullptr;
      // `any(...)` and the like, or an expression that makes an array.
      const auto *Reduce = dyn_cast<CallExpr>(E);
      if (Reduce && (Reduce->Builtin < BuiltinFn::ArrayAny ||
                     Reduce->Builtin > BuiltinFn::ArrayMaxval))
        Reduce = nullptr;
      hir::Stmt *Loop = lowerArrayAssign(E->MakesArray, Loc, &Made, Reduce);
      hir::Expr *Value =
          Ctx.make<hir::CopyExpr>(Ctx.make<hir::LocalExpr>(Made, Loc), Loc);
      // A reduction: its loop is where the call is.
      if (Loop)
        return Ctx.make<hir::BlockValueExpr>(cast<hir::BlockStmt>(Loop), Value,
                                             Loc);
      return Value;
    }
    switch (E->getKind()) {
    case Expr::EK_IntLit:
      return Ctx.make<hir::IntLitExpr>(cast<IntLitExpr>(E)->Value, E->Ty, Loc);
    case Expr::EK_FloatLit: {
      // An `f32` literal is the `f32` nearest to what is written, not to
      // the `f64` nearest to it.
      const auto *F = cast<FloatLitExpr>(E);
      double Value = F->Value;
      if (E->Ty == Ctx.getF32() && !F->Digits.empty())
        Value = std::strtof(F->Digits.str().c_str(), nullptr);
      return Ctx.make<hir::FloatLitExpr>(Value, E->Ty, Loc);
    }
    case Expr::EK_BoolLit:
      return Ctx.make<hir::BoolLitExpr>(cast<BoolLitExpr>(E)->Value, E->Ty,
                                        Loc);
    case Expr::EK_TypeQuery: {
      const auto *Q = cast<TypeQueryExpr>(E);
      bool IsCopy = Q->Q == TypeQueryExpr::IsCopy;
      if (Q->Of->isDependent())
        return Ctx.make<hir::TypeQueryExpr>(IsCopy, Q->Of, E->Ty, Loc);
      if (IsCopy)
        return Ctx.make<hir::BoolLitExpr>(!Q->Of->isMoveOnly(), E->Ty, Loc);
      return Ctx.make<hir::IntLitExpr>(ASTContext::layoutOf(Q->Of).Size, E->Ty,
                                       Loc);
    }
    case Expr::EK_StringLit: {
      llvm::StringRef Text = cast<StringLitExpr>(E)->Value;
      Type *CStr = Ctx.getPointer(Ctx.getU8(), /*Mut=*/false);
      hir::Expr *Chars = Ctx.make<hir::StringLitExpr>(Text, CStr, Loc);
      if (E->Ty == CStr)
        return Chars;
      // A `str` (D82): the view of its bytes, without the zero that ends
      // them, in the struct of the prelude.
      auto *S = cast<StructType>(E->Ty);
      Type *Bytes = S->getDecl()->Fields[0]->Ty;
      hir::Expr *Len =
          Ctx.make<hir::IntLitExpr>(Text.size(), Ctx.getISize(), Loc);
      hir::Expr *View = Ctx.make<hir::ViewFromRawExpr>(
          Chars, std::vector<hir::Expr *>{Len}, /*Checked=*/false, Bytes, Loc);
      return Ctx.make<hir::StructLitExpr>(std::vector<hir::Expr *>{View}, E->Ty,
                                          Loc);
    }
    case Expr::EK_Paren:
      return lowerValue(cast<ParenExpr>(E)->Sub);
    case Expr::EK_Try:
      return lowerTry(cast<TryExpr>(E));
    case Expr::EK_Path:
      if (const ConstDecl *C = cast<PathExpr>(E)->Const)
        return lowerConst(C->Value, C->Ty, Loc);
      if (const FunctionDecl *Fn = cast<PathExpr>(E)->Fn) {
        auto *A = Ctx.make<hir::FnAddrExpr>(function(Fn), E->Ty, Loc);
        A->TypeArgs = cast<PathExpr>(E)->FnTypeArgs;
        return A;
      }
      if (E->Ty->isSum())
        return Ctx.make<hir::EnumMakeExpr>(
            cast<PathExpr>(E)->Variant, std::vector<hir::Expr *>(), E->Ty, Loc);
      return Ctx.make<hir::EnumLitExpr>(cast<PathExpr>(E)->Variant, E->Ty, Loc);
    case Expr::EK_Index:
      if (cast<IndexExpr>(E)->isSubview())
        return lowerSubview(cast<IndexExpr>(E));
      if (const auto *I = cast<IndexExpr>(E);
          I->OpTarget && !isa<ReferenceType>(I->OpTarget->Ty->getResult()))
        return lowerIndexOperator(I);
      [[fallthrough]];
    case Expr::EK_Name:
      if (const auto *N = dyn_cast<NameExpr>(E); N && N->Fn) {
        auto *A = Ctx.make<hir::FnAddrExpr>(function(N->Fn), E->Ty, Loc);
        A->TypeArgs = N->FnTypeArgs;
        return A;
      }
      if (const auto *N = dyn_cast<NameExpr>(E); N && N->Const)
        return lowerConst(N->Const->Value, N->Const->Ty, Loc);
      if (const auto *N = dyn_cast<NameExpr>(E); N && N->ValueParam)
        return Ctx.make<hir::ParamValueExpr>(N->ValueParam, E->Ty, Loc);
      [[fallthrough]];
    case Expr::EK_Deref:
    case Expr::EK_Field:
      return Ctx.make<hir::CopyExpr>(lowerPlace(E), Loc);
    case Expr::EK_Unary: {
      const auto *U = cast<UnaryExpr>(E);
      if (U->OpTarget)
        return lowerCallTo(U->OpTarget, {U->Sub}, Loc, U->OpTypeArgs);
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
      if (B->OpTarget)
        return lowerCallTo(B->OpTarget, {B->LHS, B->RHS}, Loc, B->OpTypeArgs);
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
      auto *Cast = Ctx.make<hir::CastExpr>(Sub, E->Ty, Loc);
      // A float that does not fit in the integer has no value there. In
      // a generic, the instance says which types they are.
      Cast->Checked = Opts.Checks &&
                      (Sub->Ty->isFloat() || Sub->Ty->isDependent()) &&
                      (E->Ty->isInteger() || E->Ty->isDependent());
      return Cast;
    }
    case Expr::EK_AddrOf: {
      const auto *A = cast<AddrOfExpr>(E);
      return Ctx.make<hir::AddrOfExpr>(lowerPlace(A->Sub), A->Mut, E->Ty, Loc);
    }
    case Expr::EK_Call: {
      const auto *C = cast<CallExpr>(E);
      if (C->VariantOf) {
        const EnumDecl::Variant &V = C->VariantOf->Variants[C->Variant];
        std::vector<hir::Expr *> Args;
        for (size_t I = 0; I != C->Args.size(); ++I)
          Args.push_back(coerce(lowerValue(C->Args[I]), V.Payload[I]));
        return Ctx.make<hir::EnumMakeExpr>(C->Variant, std::move(Args), E->Ty,
                                           Loc);
      }
      if (C->Builtin >= BuiltinFn::ArrayNew)
        return lowerDescriptorCall(C);
      if (C->Closure)
        return lowerClosureCall(C);
      if (const FunctionType *FT = C->CallableSig) {
        // Through a `where F: fn(...)` constraint: the callee stays in
        // place, as a closure does.
        std::vector<hir::Expr *> Args;
        for (size_t I = 0; I != C->Args.size(); ++I)
          Args.push_back(lowerArg(C->Args[I], FT->getParams()[I]));
        auto *Call = Ctx.make<hir::CallValueExpr>(lowerBasePlace(C->Callee),
                                                  std::move(Args), E->Ty, Loc);
        Call->InUnsafe = UnsafeDepth != 0;
        return Call;
      }
      if (C->IsIndirect) {
        hir::Expr *Callee = lowerValue(C->Callee);
        const auto *FT = cast<FunctionType>(Callee->Ty);
        std::vector<hir::Expr *> Args;
        for (size_t I = 0; I != C->Args.size(); ++I)
          Args.push_back(lowerArg(C->Args[I], FT->getParams()[I]));
        auto *Call = Ctx.make<hir::CallIndirectExpr>(Callee, std::move(Args),
                                                     E->Ty, Loc);
        Call->InUnsafe = UnsafeDepth != 0;
        return Call;
      }
      if (C->Builtin == BuiltinFn::Clone) {
        hir::Expr *Place =
            Ctx.make<hir::DerefExpr>(lowerValue(C->Args[0]), E->Ty, Loc);
        if (isa<HeapArrayType>(E->Ty))
          return Ctx.make<hir::ArrayCloneExpr>(Place, Loc);
        return Ctx.make<hir::CopyExpr>(Place, Loc);
      }
      if (C->Builtin == BuiltinFn::Math) {
        std::vector<hir::Expr *> Args;
        for (const Expr *A : C->Args)
          Args.push_back(lowerValue(A));
        {
          auto *Mx =
              Ctx.make<hir::MathExpr>(C->Math, std::move(Args), E->Ty, Loc);
          Mx->Checked = Opts.Checks && C->Math == MathFn::Abs;
          return Mx;
        }
      }
      if (C->Builtin == BuiltinFn::Panic) {
        if (Cur && Loc.isPrelude())
          Cur->PanicsAtCaller = true;
        return makePanic(coerce(lowerValue(C->Args[0]), stringType()),
                         C->Callee->Loc);
      }
      return lowerCallTo(
          C->Target, std::vector<const Expr *>(C->Args.begin(), C->Args.end()),
          Loc, C->TypeArgs);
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
    case Expr::EK_Lambda:
      return lowerLambda(cast<LambdaExpr>(E));
    case Expr::EK_StructLit: {
      const auto *L = cast<StructLitExpr>(E);
      std::vector<hir::Expr *> Fields(L->Struct->Fields.size());
      // The values are computed in the order the literal gives them.
      std::vector<unsigned> Order;
      for (const auto &Init : L->Fields) {
        const FieldDecl *FD = L->Struct->findField(Init.Name);
        Fields[FD->Index] = coerce(lowerValue(Init.Value), FD->Ty);
        Order.push_back(FD->Index);
      }
      auto *Lit = Ctx.make<hir::StructLitExpr>(std::move(Fields), E->Ty, Loc);
      if (!std::is_sorted(Order.begin(), Order.end()))
        Lit->Order = std::move(Order);
      return Lit;
    }
    case Expr::EK_Assign:
      break; // Sema gives assignments the type void: never a value
    case Expr::EK_Range:
      break; // only an index of a sub-view, lowered with it
    }
    llvm_unreachable("expression cannot be lowered as a value");
  }

  /// The dynamic guard of the aliasing contract: one check per pair of
  /// reference parameters that the contract says are disjoint.
  void addAliasChecks(SourceLoc Loc) {
    std::vector<hir::Stmt *> Checks;
    auto Checked = [](const hir::Local *P) {
      return (isa<ReferenceType>(P->Ty) || isa<ViewType>(P->Ty)) &&
             !P->MayAlias;
    };
    auto IsMut = [](const hir::Local *P) {
      if (auto *R = dyn_cast<ReferenceType>(P->Ty))
        return R->isMut();
      return cast<ViewType>(P->Ty)->isMut();
    };
    for (size_t I = 0; I != Cur->Params.size(); ++I)
      for (size_t J = I + 1; J != Cur->Params.size(); ++J) {
        hir::Local *A = Cur->Params[I], *B = Cur->Params[J];
        if (Checked(A) && Checked(B) && (IsMut(A) || IsMut(B)))
          Checks.push_back(Ctx.make<hir::AliasCheckStmt>(A, B, Loc));
      }
    Cur->Body->Stmts.insert(Cur->Body->Stmts.begin(), Checks.begin(),
                            Checks.end());
  }

  Type *stringType() { return Ctx.getPointer(Ctx.getU8(), /*Mut=*/false); }

  hir::Expr *makePanic(hir::Expr *Message, SourceLoc Loc) {
    return Ctx.make<hir::PanicExpr>(Message, Ctx.getVoid(), Loc);
  }

  /// An array assignment (plan §3.6, D19) becomes a nest of loops over the
  /// extents of the left-hand side, whose body computes one element: the
  /// operations of the right-hand side are fused in it. The operands are
  /// evaluated once, ahead of the nest: views for the arrays, values for
  /// the rest. Sema chose the order of the visit, or a temporary.
  /// With \p Made, the left-hand side is a new array, which takes the
  /// extents of the first array of the right-hand side: the statements
  /// go ahead of the current one, and \p Made is that array.
  /// With \p Reduce too, `any`, `all` or `count` (D72), no array is made:
  /// \p Made is the variable the nest reduces the values into.
  hir::Stmt *lowerArrayAssign(const AssignExpr *A, SourceLoc Loc,
                              hir::Local **Made = nullptr,
                              const CallExpr *Reduce = nullptr) {
    auto *LD = cast<DescriptorType>(A->LHS->Ty);
    Type *Elem = LD->getElement();
    unsigned Rank = LD->getRank();
    // In a generic over the rank, one loop stands for the nest and one
    // dimension for all: each instance has its own (hir::ForStmt::NestRank).
    Type *RankParam = LD->getRankParam();
    Type *RankTy = Ctx.rankValue(LD);
    Type *ISize = Ctx.getISize();
    std::vector<hir::Stmt *> Stmts;
    auto Read = [&](hir::Local *L) -> hir::Expr * {
      return Ctx.make<hir::CopyExpr>(Ctx.make<hir::LocalExpr>(L, Loc), Loc);
    };
    auto Int = [&](int64_t V) -> hir::Expr * {
      return Ctx.make<hir::IntLitExpr>(V, ISize, Loc);
    };
    auto Extent = [&](hir::Local *V, unsigned D) -> hir::Expr * {
      return Ctx.make<hir::ExtentExpr>(Read(V), Int(D), ISize, Loc);
    };

    auto EachDim = [&](hir::Local *V) -> hir::Expr * {
      auto *X = Ctx.make<hir::ExtentExpr>(Read(V), Int(0), ISize, Loc);
      X->NestDim = true;
      return X;
    };
    Type *DstTy =
        isa<ViewType>(A->LHS->Ty)
            ? A->LHS->Ty
            : Ctx.getViewOf(Elem, /*Mut=*/true, RankTy, ViewLayout::ColMajor);
    hir::Local *Dst = makeTemp("dst", DstTy);
    // The operands, in the order of the source: the right-hand side is
    // evaluated before the left-hand side is located (D39).
    std::map<const Expr *, hir::Local *> Operands;
    std::vector<hir::Local *> Arrays;
    std::function<void(const Expr *)> Collect = [&](const Expr *E) {
      if (!E->Elementwise) {
        switch (E->getKind()) {
        case Expr::EK_Paren:
          return Collect(cast<ParenExpr>(E)->Sub);
        case Expr::EK_Unary:
          return Collect(cast<UnaryExpr>(E)->Sub);
        case Expr::EK_Binary:
          Collect(cast<BinaryExpr>(E)->LHS);
          return Collect(cast<BinaryExpr>(E)->RHS);
        case Expr::EK_Ternary:
          if (!cast<TernaryExpr>(E)->PerElement)
            break;
          Collect(cast<TernaryExpr>(E)->Cond);
          Collect(cast<TernaryExpr>(E)->Then);
          return Collect(cast<TernaryExpr>(E)->Else);
        case Expr::EK_Call:
          if (cast<CallExpr>(E)->Builtin == BuiltinFn::Math ||
              cast<CallExpr>(E)->PerElement) {
            for (const Expr *Arg : cast<CallExpr>(E)->Args)
              Collect(Arg);
            return;
          }
          break;
        case Expr::EK_IntLit:
        case Expr::EK_FloatLit:
          return;
        default:
          break;
        }
        hir::Local *L = makeTemp("val", E->Ty);
        Stmts.push_back(Ctx.make<hir::LetStmt>(L, lowerValue(E), E->Loc));
        Operands[E] = L;
        return;
      }
      Type *Ty = stripReferences(E->Ty);
      if (!isa<ViewType>(Ty))
        Ty = Ctx.getViewOf(cast<DescriptorType>(Ty)->getElement(),
                           /*Mut=*/false, RankTy, ViewLayout::ColMajor);
      hir::Local *L = makeTemp("src", Ty);
      Stmts.push_back(Ctx.make<hir::LetStmt>(L, lowerView(E, Ty), E->Loc));
      Operands[E] = L;
      Arrays.push_back(L);
    };
    Collect(A->RHS);
    // In a `where` (D75), the mask: one more array that is read.
    hir::Local *Mask = nullptr;
    if (A->Mask) {
      Type *Ty = stripReferences(A->Mask->Ty);
      if (!isa<ViewType>(Ty))
        Ty = Ctx.getViewOf(Ctx.getBool(), /*Mut=*/false, RankTy,
                           ViewLayout::ColMajor);
      Mask = makeTemp("mask", Ty);
      Stmts.push_back(
          Ctx.make<hir::LetStmt>(Mask, lowerView(A->Mask, Ty), A->Mask->Loc));
      Arrays.push_back(Mask);
    }
    if (!Made)
      Stmts.push_back(
          Ctx.make<hir::LetStmt>(Dst, lowerView(A->LHS, DstTy), Loc));
    // What a node of the right-hand side gives for an element.
    auto TypeOf = [&](const Expr *E) -> Type * {
      return Made && !Reduce && E == A->RHS ? Elem : E->Ty;
    };
    hir::Local *Acc = nullptr, *Seen = nullptr;
    if (Reduce) {
      // The extents are those of the first array, and nothing is written
      // but the variable.
      Dst = Arrays[0];
      BuiltinFn Fn = Reduce->Builtin;
      Type *T = Reduce->Ty;
      Acc = makeTemp(Fn == BuiltinFn::ArrayCount ? "count"
                     : T->isBool()               ? "mask"
                                                 : "acc",
                     T);
      Acc->Mutable = true;
      // What the value is for no element: the neutral element, as for a
      // `reduce` (plan §3.13).
      hir::Expr *Init;
      bool Low = Fn == BuiltinFn::ArrayMaxval;
      if (Reduce->SumZero) {
        auto *Zero = Ctx.make<hir::CallExpr>(
            function(Reduce->SumZero), std::vector<hir::Expr *>(), T, Loc);
        Zero->InUnsafe = UnsafeDepth != 0;
        Init = Zero;
      } else if (T->isBool()) {
        Init = Ctx.make<hir::BoolLitExpr>(Fn == BuiltinFn::ArrayAll, T, Loc);
      } else if (T->isFloat()) {
        double Inf = std::numeric_limits<double>::infinity();
        Init = Ctx.make<hir::FloatLitExpr>(Fn == BuiltinFn::ArrayProduct  ? 1.0
                                           : Fn == BuiltinFn::ArrayMinval ? Inf
                                           : Low                          ? -Inf
                                                                          : 0.0,
                                           T, Loc);
      } else {
        unsigned Bits = cast<BuiltinType>(T)->getBitWidth();
        llvm::APInt Edge = T->isSignedInteger()
                               ? (Low ? llvm::APInt::getSignedMinValue(Bits)
                                      : llvm::APInt::getSignedMaxValue(Bits))
                               : (Low ? llvm::APInt::getMinValue(Bits)
                                      : llvm::APInt::getMaxValue(Bits));
        Init = Ctx.make<hir::IntLitExpr>(Fn == BuiltinFn::ArrayProduct ? 1
                                         : Fn == BuiltinFn::ArrayMinval ||
                                                 Fn == BuiltinFn::ArrayMaxval
                                             ? Edge.getZExtValue()
                                             : 0,
                                         T, Loc);
      }
      // `minval` and `maxval` by `operator<` start from the first
      // element met: nothing stands for no element.
      if (Reduce->SumOp && !Reduce->SumZero) {
        Init = nullptr;
        Seen = makeTemp("seen", Ctx.getBool());
        Seen->Mutable = true;
        Stmts.push_back(Ctx.make<hir::LetStmt>(
            Seen, Ctx.make<hir::BoolLitExpr>(false, Ctx.getBool(), Loc), Loc));
      }
      Stmts.push_back(Ctx.make<hir::LetStmt>(Acc, Init, Loc));
      *Made = Acc;
    } else if (Made) {
      hir::Local *New = makeTemp("array", A->LHS->Ty);
      New->Mutable = true;
      std::vector<hir::Expr *> Extents;
      for (unsigned D = 0; D != Rank; ++D)
        Extents.push_back(Extent(Arrays[0], D));
      if (RankParam)
        Extents.push_back(EachDim(Arrays[0]));
      Stmts.push_back(Ctx.make<hir::LetStmt>(
          New, Ctx.make<hir::ArrayNewExpr>(std::move(Extents), New->Ty, Loc),
          Loc));
      Stmts.push_back(Ctx.make<hir::LetStmt>(
          Dst,
          Ctx.make<hir::ViewOfExpr>(Ctx.make<hir::LocalExpr>(New, Loc), DstTy,
                                    Loc),
          Loc));
      *Made = New;
    }

    auto DifferentExtents = [&](hir::Expr *Differ) -> hir::Stmt * {
      hir::Expr *Message = Ctx.make<hir::StringLitExpr>(
          "the arrays of an assignment have different extents", stringType(),
          Loc);
      hir::Stmt *Panic = Ctx.make<hir::ExprStmt>(makePanic(Message, Loc), Loc);
      return Ctx.make<hir::IfStmt>(
          Differ,
          Ctx.make<hir::BlockStmt>(std::vector<hir::Stmt *>{Panic}, Loc),
          nullptr, Loc);
    };
    if (Opts.Checks && RankParam && !Arrays.empty()) {
      std::vector<hir::Stmt *> Each;
      for (hir::Local *Src : Arrays)
        if (Src != Dst)
          Each.push_back(DifferentExtents(Ctx.make<hir::BinaryExpr>(
              BinaryOp::Ne, EachDim(Src), EachDim(Dst), Ctx.getBool(), Loc)));
      auto *Block = Ctx.make<hir::BlockStmt>(std::move(Each), Loc);
      Block->PerDim = RankParam;
      Stmts.push_back(Block);
    }
    if (Opts.Checks)
      for (hir::Local *Src : Arrays)
        for (unsigned D = 0; D != Rank && Src != Dst; ++D) {
          hir::Expr *Differ = Ctx.make<hir::BinaryExpr>(
              BinaryOp::Ne, Extent(Src, D), Extent(Dst, D), Ctx.getBool(), Loc);
          hir::Expr *Message = Ctx.make<hir::StringLitExpr>(
              "the arrays of an assignment have different extents",
              stringType(), Loc);
          hir::Stmt *Panic =
              Ctx.make<hir::ExprStmt>(makePanic(Message, Loc), Loc);
          Stmts.push_back(Ctx.make<hir::IfStmt>(
              Differ,
              Ctx.make<hir::BlockStmt>(std::vector<hir::Stmt *>{Panic}, Loc),
              nullptr, Loc));
        }

    // One nest: `Target[i...] = Value(i...)`, the first index innermost.
    using Indices = std::vector<hir::Local *>;
    auto Element = [&](hir::Expr *Base, const Indices &Idx) -> hir::Expr * {
      std::vector<hir::Expr *> Is;
      for (hir::Local *I : Idx)
        Is.push_back(Read(I));
      auto *El = Ctx.make<hir::ElementExpr>(
          Base, std::move(Is), /*Checked=*/false,
          cast<DescriptorType>(Base->Ty)->getElement(), Loc);
      El->NestIndices = RankParam != nullptr;
      return El;
    };
    // What one iteration does, its statements put in order in `Pre`.
    std::vector<hir::Stmt *> Pre;
    auto Nest = [&](llvm::function_ref<hir::Stmt *(const Indices &)> Each,
                    int BackwardDim) {
      Indices Idx;
      for (unsigned D = 0; D != Rank; ++D)
        Idx.push_back(makeTemp("i", ISize));
      if (RankParam)
        Idx.push_back(makeTemp("i", ISize));
      Pre.clear();
      hir::Stmt *Body = Each(Idx);
      if (!Pre.empty()) {
        Pre.push_back(Body);
        Body = Ctx.make<hir::BlockStmt>(std::move(Pre), Loc);
        Pre.clear();
      }
      // Nothing is computed nor written for an element the mask leaves out.
      if (Mask) {
        hir::Expr *On = Ctx.make<hir::CopyExpr>(Element(Read(Mask), Idx), Loc);
        if (A->MaskNot)
          On = Ctx.make<hir::UnaryExpr>(UnaryOp::Not, On, Loc);
        Body = Ctx.make<hir::IfStmt>(
            On, Ctx.make<hir::BlockStmt>(std::vector<hir::Stmt *>{Body}, Loc),
            nullptr, Loc);
      }
      if (RankParam) {
        auto *Block =
            Ctx.make<hir::BlockStmt>(std::vector<hir::Stmt *>{Body}, Loc);
        auto *Loop =
            Ctx.make<hir::ForStmt>(Idx[0], Int(0), EachDim(Dst), Int(1),
                                   /*Inclusive=*/false, Block, Loc);
        Loop->NestRank = RankParam;
        Body = Loop;
      }
      for (unsigned D = 0; D != Rank; ++D) {
        auto *Block =
            Ctx.make<hir::BlockStmt>(std::vector<hir::Stmt *>{Body}, Loc);
        if (int(D) == BackwardDim) {
          hir::Expr *Last = Ctx.make<hir::BinaryExpr>(
              BinaryOp::Sub, Extent(Dst, D), Int(1), ISize, Loc);
          Body = Ctx.make<hir::ForStmt>(Idx[D], Last, Int(0), Int(-1),
                                        /*Inclusive=*/true, Block, Loc);
        } else {
          Body = Ctx.make<hir::ForStmt>(Idx[D], Int(0), Extent(Dst, D), Int(1),
                                        /*Inclusive=*/false, Block, Loc);
        }
      }
      Stmts.push_back(Body);
    };

    // An operator of the program. When one in the assignment takes a
    // reference, each operand that is itself computed goes to a variable
    // first, in the order of the source: a reference needs one.
    bool Holds = false;
    {
      auto TakesRef = [](const FunctionDecl *F) {
        if (F)
          for (const VarDecl *P : F->Params)
            if (isa<ReferenceType>(P->Ty))
              return true;
        return false;
      };
      std::function<void(const Expr *)> Scan = [&](const Expr *E) {
        if (E->Elementwise)
          return;
        if (const auto *P = dyn_cast<ParenExpr>(E))
          return Scan(P->Sub);
        if (const auto *U = dyn_cast<UnaryExpr>(E)) {
          Holds |= TakesRef(U->OpTarget);
          return Scan(U->Sub);
        }
        if (const auto *B = dyn_cast<BinaryExpr>(E)) {
          Holds |= TakesRef(B->OpTarget);
          Scan(B->LHS);
          return Scan(B->RHS);
        }
        if (const auto *T = dyn_cast<TernaryExpr>(E)) {
          if (!T->PerElement)
            return;
          Scan(T->Cond);
          Scan(T->Then);
          return Scan(T->Else);
        }
        if (const auto *C = dyn_cast<CallExpr>(E))
          if (C->Builtin == BuiltinFn::Math || C->PerElement)
            for (const Expr *Arg : C->Args)
              Scan(Arg);
      };
      Scan(A->RHS);
      if (Reduce)
        Holds |= TakesRef(Reduce->SumOp);
      Holds |= A->HasOp && TakesRef(A->OpTarget);
    }
    auto Held = [&](hir::Expr *V, bool ForRef = false) -> hir::Expr * {
      if (isa<hir::CopyExpr>(V) ||
          (!ForRef &&
           (!Holds || isa<hir::IntLitExpr>(V) || isa<hir::FloatLitExpr>(V))))
        return V;
      hir::Local *L = makeTemp("opd", V->Ty);
      Pre.push_back(Ctx.make<hir::LetStmt>(L, V, V->Loc));
      return Read(L);
    };
    auto Call = [&](const FunctionDecl *Op, const std::vector<Type *> &TypeArgs,
                    std::vector<hir::Expr *> Args,
                    SourceLoc CallLoc) -> hir::Expr * {
      TypeMap Map = ASTContext::makeTypeMap(Op->Generics, TypeArgs);
      for (size_t I = 0; I != Args.size(); ++I) {
        Type *P = Ctx.substitute(Op->Params[I]->Ty, Map);
        auto *R = dyn_cast<ReferenceType>(P);
        Args[I] = Held(Args[I], R && !isa<ReferenceType>(Args[I]->Ty));
        if (R && !isa<ReferenceType>(Args[I]->Ty))
          Args[I] = Ctx.make<hir::AddrOfExpr>(
              cast<hir::CopyExpr>(Args[I])->Place, R->isMut(), P, CallLoc);
        else
          Args[I] = coerce(Args[I], P);
      }
      auto *C = Ctx.make<hir::CallExpr>(
          function(Op), std::move(Args),
          Ctx.substitute(Op->Ty->getResult(), Map), CallLoc);
      C->InUnsafe = UnsafeDepth != 0;
      C->TypeArgs = TypeArgs;
      return C;
    };
    std::function<hir::Expr *(const Expr *, const Indices &)> Value;
    // An operand that is not always evaluated, a branch of `?:` or the
    // right of `&&` and `||`: the variables its operators need are made
    // only when it is.
    auto Lazy = [&](const Expr *E, const Indices &Idx) -> hir::Expr * {
      if (!Holds)
        return Value(E, Idx);
      std::vector<hir::Stmt *> Outer;
      std::swap(Outer, Pre);
      hir::Expr *V = Value(E, Idx);
      std::swap(Outer, Pre);
      if (Outer.empty())
        return V;
      hir::Local *L = makeTemp("opd", V->Ty);
      Outer.push_back(Ctx.make<hir::LetStmt>(L, V, V->Loc));
      return Ctx.make<hir::BlockValueExpr>(
          Ctx.make<hir::BlockStmt>(std::move(Outer), V->Loc), Read(L), V->Loc);
    };
    Value = [&](const Expr *E, const Indices &Idx) -> hir::Expr * {
      if (auto It = Operands.find(E); It != Operands.end()) {
        if (!E->Elementwise)
          return Read(It->second);
        return Ctx.make<hir::CopyExpr>(Element(Read(It->second), Idx), Loc);
      }
      switch (E->getKind()) {
      case Expr::EK_Paren:
        return Value(cast<ParenExpr>(E)->Sub, Idx);
      case Expr::EK_Unary: {
        const auto *U = cast<UnaryExpr>(E);
        hir::Expr *Sub = Value(U->Sub, Idx);
        if (U->OpTarget)
          return Call(U->OpTarget, U->OpTypeArgs, {Sub}, E->Loc);
        auto *N = Ctx.make<hir::UnaryExpr>(U->Op, Sub, E->Loc);
        N->Checked =
            Opts.Checks && U->Op == UnaryOp::Neg && Sub->Ty->isSignedInteger();
        return N;
      }
      case Expr::EK_Binary: {
        const auto *B = cast<BinaryExpr>(E);
        hir::Expr *L = Value(B->LHS, Idx);
        if (B->OpTarget) {
          L = Held(L);
          return Call(B->OpTarget, B->OpTypeArgs, {L, Value(B->RHS, Idx)},
                      E->Loc);
        }
        L = Held(L);
        hir::Expr *R =
            isLogical(B->Op) ? Lazy(B->RHS, Idx) : Value(B->RHS, Idx);
        auto *N = Ctx.make<hir::BinaryExpr>(B->Op, L, R, TypeOf(E), E->Loc);
        N->Checked = Opts.Checks && isCheckedOp(B->Op, L->Ty);
        return N;
      }
      case Expr::EK_Ternary: {
        // For each element, the branch chosen and no other.
        const auto *T = cast<TernaryExpr>(E);
        hir::Expr *Cond = Held(Value(T->Cond, Idx));
        hir::Expr *Then = coerce(Lazy(T->Then, Idx), TypeOf(E));
        return Ctx.make<hir::SelectExpr>(
            Cond, Then, coerce(Lazy(T->Else, Idx), TypeOf(E)), E->Loc);
      }
      case Expr::EK_Call: {
        const auto *C = cast<CallExpr>(E);
        std::vector<hir::Expr *> Args;
        for (const Expr *Arg : C->Args)
          Args.push_back(Held(Value(Arg, Idx)));
        // An `[[elemental]]` function of the program (D74).
        if (C->PerElement)
          return Call(C->Target, C->TypeArgs, std::move(Args), E->Loc);
        {
          Type *Ty = TypeOf(E);
          auto *Mx =
              Ctx.make<hir::MathExpr>(C->Math, std::move(Args), Ty, E->Loc);
          Mx->Checked = Opts.Checks && C->Math == MathFn::Abs;
          return Mx;
        }
      }
      default:
        // A literal.
        return lowerValue(E);
      }
    };
    auto DstElement = [&](const Indices &Idx) {
      return Element(Read(Dst), Idx);
    };
    // The statement that gives `Target` its value: `V`, or with `op=`
    // what the operator makes of the element of the left-hand side.
    auto Store = [&](hir::Expr *Target, hir::Expr *V, bool WithOp,
                     const Indices &Idx) -> hir::Stmt * {
      if (WithOp && A->OpTarget && A->OpIsCompound)
        return Ctx.make<hir::ExprStmt>(
            Call(A->OpTarget, A->OpTypeArgs,
                 {Ctx.make<hir::CopyExpr>(DstElement(Idx), Loc), V}, Loc),
            Loc);
      if (WithOp && A->OpTarget) {
        V = Call(A->OpTarget, A->OpTypeArgs,
                 {Ctx.make<hir::CopyExpr>(DstElement(Idx), Loc), V}, Loc);
      } else if (WithOp) {
        auto *N = Ctx.make<hir::BinaryExpr>(
            A->Op, Ctx.make<hir::CopyExpr>(DstElement(Idx), Loc), V, Elem, Loc);
        N->Checked = Opts.Checks && isCheckedOp(A->Op, Elem);
        V = N;
      }
      return Ctx.make<hir::AssignStmt>(Target, V, false, BinaryOp::Add, Loc);
    };
    bool Compound = A->HasOp && A->OpTarget && A->OpIsCompound;

    if (Reduce) {
      Nest(
          [&](const Indices &Idx) -> hir::Stmt * {
            hir::Expr *V = Value(A->RHS, Idx);
            hir::Expr *Old = Read(Acc);
            hir::Expr *New;
            BuiltinFn Fn = Reduce->Builtin;
            Type *T = Acc->Ty;
            // By the operator of the type, in the order of the elements.
            // `if !seen { acc = e; seen = true; } else if e < acc { acc = e; }`
            if (Seen) {
              hir::Local *El = makeTemp("elem", T);
              Pre.push_back(Ctx.make<hir::LetStmt>(El, V, Loc));
              std::vector<hir::Stmt *> Outer;
              std::swap(Outer, Pre);
              auto Take = [&]() -> hir::Stmt * {
                return Ctx.make<hir::AssignStmt>(
                    Ctx.make<hir::LocalExpr>(Acc, Loc), Read(El), false,
                    BinaryOp::Add, Loc);
              };
              bool Min = Fn == BuiltinFn::ArrayMinval;
              hir::Expr *Less =
                  Call(Reduce->SumOp, Reduce->SumOpTypeArgs,
                       Min ? std::vector<hir::Expr *>{Read(El), Old}
                           : std::vector<hir::Expr *>{Old, Read(El)},
                       Loc);
              std::vector<hir::Stmt *> Else;
              std::swap(Else, Pre);
              std::swap(Outer, Pre);
              Else.push_back(Ctx.make<hir::IfStmt>(
                  Less,
                  Ctx.make<hir::BlockStmt>(std::vector<hir::Stmt *>{Take()},
                                           Loc),
                  nullptr, Loc));
              return Ctx.make<hir::IfStmt>(
                  Read(Seen), Ctx.make<hir::BlockStmt>(std::move(Else), Loc),
                  Ctx.make<hir::BlockStmt>(
                      std::vector<hir::Stmt *>{
                          Take(), Ctx.make<hir::AssignStmt>(
                                      Ctx.make<hir::LocalExpr>(Seen, Loc),
                                      Ctx.make<hir::BoolLitExpr>(
                                          true, Ctx.getBool(), Loc),
                                      false, BinaryOp::Add, Loc)},
                      Loc),
                  Loc);
            }
            // In an instance where it is the addition of the language, a
            // reduction like the others.
            if (Reduce->SumOp) {
              auto *AS = Ctx.make<hir::AssignStmt>(
                  Ctx.make<hir::LocalExpr>(Acc, Loc),
                  Call(Reduce->SumOp, Reduce->SumOpTypeArgs, {Old, V}, Loc),
                  false, BinaryOp::Add, Loc);
              AS->Reduce = true;
              return AS;
            }
            // The order of the elements is not told: a reduction.
            if (Fn == BuiltinFn::ArraySum || Fn == BuiltinFn::ArrayProduct) {
              BinaryOp Op =
                  Fn == BuiltinFn::ArraySum ? BinaryOp::Add : BinaryOp::Mul;
              auto *AS = Ctx.make<hir::AssignStmt>(
                  Ctx.make<hir::LocalExpr>(Acc, Loc), V, true, Op, Loc);
              AS->Checked = Opts.Checks && isCheckedOp(Op, T);
              AS->Reduce = true;
              return AS;
            }
            if (Fn == BuiltinFn::ArrayMinval || Fn == BuiltinFn::ArrayMaxval) {
              auto *AS = Ctx.make<hir::AssignStmt>(
                  Ctx.make<hir::LocalExpr>(Acc, Loc),
                  Ctx.make<hir::MathExpr>(
                      Fn == BuiltinFn::ArrayMinval ? MathFn::Min : MathFn::Max,
                      std::vector<hir::Expr *>{Old, V}, T, Loc),
                  false, BinaryOp::Add, Loc);
              AS->Reduce = true;
              return AS;
            }
            if (Reduce->Builtin == BuiltinFn::ArrayCount)
              New = Ctx.make<hir::BinaryExpr>(
                  BinaryOp::Add, Old,
                  Ctx.make<hir::SelectExpr>(V, Int(1), Int(0), Loc), ISize,
                  Loc);
            else
              New = Ctx.make<hir::BinaryExpr>(
                  Reduce->Builtin == BuiltinFn::ArrayAny ? BinaryOp::BitOr
                                                         : BinaryOp::BitAnd,
                  Old, V, Ctx.getBool(), Loc);
            return Ctx.make<hir::AssignStmt>(Ctx.make<hir::LocalExpr>(Acc, Loc),
                                             New, false, BinaryOp::Add, Loc);
          },
          -1);
    } else if (A->Array == AssignExpr::AK_Temporary) {
      // The right-hand side whole, then the copy. `operator op=` is what
      // writes the left-hand side: it takes the values one by one.
      hir::Local *Tmp = makeTemp("tmp", Ctx.getHeapArrayOf(Elem, RankTy));
      Tmp->Mutable = true;
      std::vector<hir::Expr *> Extents;
      for (unsigned D = 0; D != Rank; ++D)
        Extents.push_back(Extent(Dst, D));
      if (RankParam)
        Extents.push_back(EachDim(Dst));
      Stmts.push_back(Ctx.make<hir::LetStmt>(
          Tmp, Ctx.make<hir::ArrayNewExpr>(std::move(Extents), Tmp->Ty, Loc),
          Loc));
      auto TmpElement = [&](const Indices &Idx) {
        return Element(Ctx.make<hir::LocalExpr>(Tmp, Loc), Idx);
      };
      Nest(
          [&](const Indices &Idx) {
            hir::Expr *V = Value(A->RHS, Idx);
            return Store(TmpElement(Idx), V, A->HasOp && !Compound, Idx);
          },
          -1);
      Nest(
          [&](const Indices &Idx) {
            return Store(DstElement(Idx),
                         Ctx.make<hir::CopyExpr>(TmpElement(Idx), Loc),
                         Compound, Idx);
          },
          -1);
    } else {
      Nest(
          [&](const Indices &Idx) {
            hir::Expr *V = Value(A->RHS, Idx);
            return Store(DstElement(Idx), V, A->HasOp, Idx);
          },
          A->Array == AssignExpr::AK_Backward ? int(A->ArrayDim) : -1);
    }
    if (Seen && Opts.Checks) {
      hir::Expr *Message = Ctx.make<hir::StringLitExpr>(
          Reduce->Builtin == BuiltinFn::ArrayMinval
              ? "'minval' of an array that has no element"
              : "'maxval' of an array that has no element",
          stringType(), Loc);
      Stmts.push_back(Ctx.make<hir::IfStmt>(
          Ctx.make<hir::UnaryExpr>(UnaryOp::Not, Read(Seen), Loc),
          Ctx.make<hir::BlockStmt>(
              std::vector<hir::Stmt *>{
                  Ctx.make<hir::ExprStmt>(makePanic(Message, Loc), Loc)},
              Loc),
          nullptr, Loc));
    }
    if (Made && !Reduce) {
      Ahead.insert(Ahead.end(), Stmts.begin(), Stmts.end());
      return nullptr;
    }
    return Ctx.make<hir::BlockStmt>(std::move(Stmts), Loc);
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
    // What the statement around this block still waits to put ahead of
    // itself is not for this block.
    std::vector<hir::Stmt *> Outer;
    std::swap(Outer, Ahead);
    UnsafeDepth += B->IsUnsafe;
    for (const Stmt *S : B->Stmts)
      lowerInto(Stmts, S);
    UnsafeDepth -= B->IsUnsafe;
    std::swap(Outer, Ahead);
    return Ctx.make<hir::BlockStmt>(std::move(Stmts), B->Loc);
  }

  /// Lowers \p S at the end of \p Stmts, after the tests of its `try`.
  void lowerInto(std::vector<hir::Stmt *> &Stmts, const Stmt *S) {
    hir::Stmt *H = lowerStmt(S);
    Stmts.insert(Stmts.end(), Ahead.begin(), Ahead.end());
    Ahead.clear();
    Stmts.push_back(H);
  }

  /// `try e` (plan §3.12): ahead of the statement, `e` goes to a temporary
  /// whose tag is tested, and the function returns when it is the `None`
  /// or the `Err`. The returns are ordinary ones: the elaboration gives
  /// them the pending destructions. The value is then what the temporary
  /// carries.
  hir::Expr *lowerTry(const TryExpr *T) {
    SourceLoc Loc = T->Loc;
    Type *U = T->Sub->Ty;
    unsigned Ok = T->OkVariant, Fail = 1 - Ok;
    const EnumDecl *D = T->Enum;
    for (const Expr *B : T->Before)
      if (!Spilled.count(B))
        llvm::report_fatal_error("sverdc: internal error: an expression "
                                 "before a 'try' was not evaluated ahead of "
                                 "it; please report it");
    hir::Expr *Init = lowerValue(T->Sub);
    hir::Local *Tmp = makeTemp("try", U);
    Ahead.push_back(Ctx.make<hir::LetStmt>(Tmp, Init, Loc));
    auto Value = [&](unsigned Variant, std::vector<hir::Stmt *> &Stmts,
                     llvm::StringRef Name) -> hir::Expr * {
      Type *PT = D->Variants[Variant].Payload[0];
      if (!PT->isMoveOnly())
        return Ctx.make<hir::CopyExpr>(
            Ctx.make<hir::EnumPayloadExpr>(Ctx.make<hir::LocalExpr>(Tmp, Loc),
                                           Variant, 0, PT, Loc),
            Loc);
      hir::Local *L = makeTemp(Name, PT);
      Stmts.push_back(Ctx.make<hir::EnumUnpackStmt>(
          Tmp, Variant, std::vector<hir::Local *>{L}, Loc));
      return Ctx.make<hir::CopyExpr>(Ctx.make<hir::LocalExpr>(L, Loc), Loc);
    };
    std::vector<hir::Stmt *> Then;
    std::vector<hir::Expr *> Args;
    if (!D->Variants[Fail].Payload.empty())
      Args.push_back(Value(Fail, Then, "err"));
    Then.push_back(Ctx.make<hir::ReturnStmt>(
        Ctx.make<hir::EnumMakeExpr>(Fail, std::move(Args), T->RetTy, Loc),
        Loc));
    hir::Expr *Cond = Ctx.make<hir::BinaryExpr>(
        BinaryOp::Eq,
        Ctx.make<hir::EnumTagExpr>(Ctx.make<hir::LocalExpr>(Tmp, Loc),
                                   Ctx.getU8(), Loc),
        Ctx.make<hir::IntLitExpr>(Fail, Ctx.getU8(), Loc), Ctx.getBool(), Loc);
    Ahead.push_back(Ctx.make<hir::IfStmt>(
        Cond, Ctx.make<hir::BlockStmt>(std::move(Then), Loc), nullptr, Loc));
    return Value(Ok, Ahead, "ok");
  }

  /// `for x in v`: a nest over the extents of a view of `v`, the first
  /// index innermost, whose body starts by copying the element (D68). In a
  /// generic over the rank, one loop stands for the nest.
  /// For each loop being lowered, the variable a `break` sets to leave
  /// the nest of a loop over elements, or null.
  std::vector<hir::Local *> BreakStops;

  hir::Stmt *lowerElementsFor(const ForStmt *F) {
    const ForStmt::Iter &It = F->Iters[0];
    SourceLoc Loc = F->Loc;
    auto *D = cast<DescriptorType>(stripReferences(It.Lo->Ty));
    Type *Elem = D->getElement();
    Type *ISize = Ctx.getISize();
    Type *RankParam = D->getRankParam();
    Type *SrcTy = isa<ViewType>(It.Lo->Ty)
                      ? It.Lo->Ty
                      : Ctx.getViewOf(Elem, /*Mut=*/false, Ctx.rankValue(D),
                                      ViewLayout::ColMajor);
    hir::Local *Src = makeTemp("src", SrcTy);
    std::vector<hir::Stmt *> Stmts;
    Stmts.push_back(Ctx.make<hir::LetStmt>(Src, lowerView(It.Lo, SrcTy), Loc));
    auto Read = [&](hir::Local *L) -> hir::Expr * {
      return Ctx.make<hir::CopyExpr>(Ctx.make<hir::LocalExpr>(L, Loc), Loc);
    };
    auto Int = [&](int64_t V) -> hir::Expr * {
      return Ctx.make<hir::IntLitExpr>(V, ISize, Loc);
    };
    unsigned Loops = RankParam ? 1 : D->getRank();
    std::vector<hir::Local *> Idx;
    std::vector<hir::Expr *> Is;
    for (unsigned I = 0; I != Loops; ++I) {
      Idx.push_back(makeTemp("i", ISize));
      Is.push_back(Read(Idx.back()));
    }
    auto *El = Ctx.make<hir::ElementExpr>(Read(Src), std::move(Is),
                                          /*Checked=*/false, Elem, Loc);
    El->NestIndices = RankParam != nullptr;
    hir::Local *Var = makeLocal(It.Var);
    // A `break` leaves every loop of the nest: it sets a variable that
    // the loops around the innermost read.
    hir::Local *Stop = nullptr;
    if (F->BreaksOut && (RankParam || Loops > 1)) {
      Stop = makeTemp("stop", Ctx.getBool());
      Stop->Mutable = true;
      Stmts.push_back(Ctx.make<hir::LetStmt>(
          Stop, Ctx.make<hir::BoolLitExpr>(false, Ctx.getBool(), Loc), Loc));
    }
    BreakStops.push_back(Stop);
    hir::BlockStmt *User = lowerBlock(F->Body);
    BreakStops.pop_back();
    hir::BlockStmt *Body = Ctx.make<hir::BlockStmt>(
        std::vector<hir::Stmt *>{
            Ctx.make<hir::LetStmt>(Var, Ctx.make<hir::CopyExpr>(El, Loc), Loc),
            User},
        Loc);
    hir::Stmt *Loop = nullptr;
    for (unsigned I = 0; I != Loops; ++I) {
      auto *Hi = Ctx.make<hir::ExtentExpr>(Read(Src), Int(I), ISize, Loc);
      Hi->NestDim = RankParam != nullptr;
      auto *For = Ctx.make<hir::ForStmt>(Idx[I], Int(0), Hi, Int(1),
                                         /*Inclusive=*/false, Body, Loc);
      For->NestRank = RankParam;
      For->Parallel = F->IsParallel;
      For->HasReduce = F->HasReduce;
      // The variables of a `reduce` are those of the outermost loop.
      if (I + 1 == Loops)
        for (const ForStmt::Reduction &R : F->Reductions)
          For->Reductions.push_back(lowerReduction(R, Loc));
      Loop = For;
      For->NestStop = RankParam ? Stop : nullptr;
      std::vector<hir::Stmt *> Around{Loop};
      if (Stop && !RankParam)
        Around.push_back(Ctx.make<hir::IfStmt>(
            Read(Stop),
            Ctx.make<hir::BlockStmt>(
                std::vector<hir::Stmt *>{Ctx.make<hir::BreakStmt>(Loc)}, Loc),
            nullptr, Loc));
      Body = Ctx.make<hir::BlockStmt>(std::move(Around), Loc);
    }
    Stmts.push_back(Loop);
    return Ctx.make<hir::BlockStmt>(std::move(Stmts), Loc);
  }

  hir::Stmt *lowerFor(const ForStmt *F, size_t Index) {
    const ForStmt::Iter &It = F->Iters[Index];
    if (It.Elements)
      return lowerElementsFor(F);
    hir::Expr *Lo = lowerValue(It.Lo);
    hir::Expr *Hi = lowerValue(It.Hi);
    hir::Expr *Step =
        It.Step ? lowerValue(It.Step)
                : Ctx.make<hir::IntLitExpr>(1, Ctx.getISize(), It.Var->Loc);
    hir::Local *Var = makeLocal(It.Var);
    hir::BlockStmt *Body;
    if (Index + 1 == F->Iters.size()) {
      BreakStops.push_back(nullptr);
      Body = lowerBlock(F->Body);
      BreakStops.pop_back();
    } else
      Body = Ctx.make<hir::BlockStmt>(
          std::vector<hir::Stmt *>{lowerFor(F, Index + 1)}, F->Loc);
    auto *For =
        Ctx.make<hir::ForStmt>(Var, Lo, Hi, Step, It.Inclusive, Body, F->Loc);
    For->CheckStep = Opts.Checks && !isa<hir::IntLitExpr>(Step);
    // Three literals are in range, but for `0..=isize::MAX`.
    auto *HiLit = dyn_cast<hir::IntLitExpr>(Hi);
    For->CheckRange =
        Opts.Checks &&
        !(isa<hir::IntLitExpr>(Lo) && HiLit && isa<hir::IntLitExpr>(Step) &&
          !(It.Inclusive && HiLit->Value == uint64_t(INT64_MAX)));
    For->Parallel = F->IsParallel;
    For->HasReduce = F->HasReduce;
    if (Index == 0)
      for (const ForStmt::Reduction &R : F->Reductions)
        For->Reductions.push_back(lowerReduction(R, F->Loc));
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
      // `p.write(v);`: an assignment that destroys nothing. The value is
      // made first, as for any assignment (D39).
      if (const auto *C = dyn_cast<CallExpr>(E);
          C && C->Builtin == BuiltinFn::PtrWrite) {
        hir::Expr *V = lowerValue(C->Args[0]);
        hir::Expr *P = lowerValue(cast<FieldExpr>(C->Callee)->Base);
        auto *A = Ctx.make<hir::AssignStmt>(
            Ctx.make<hir::DerefExpr>(P, C->Args[0]->Ty, Loc), V, false,
            BinaryOp::Add, Loc);
        A->Raw = true;
        return A;
      }
      if (const auto *A = dyn_cast<AssignExpr>(E)) {
        if (A->Array != AssignExpr::AK_None)
          return lowerArrayAssign(A, Loc);
        if (A->OpTarget)
          return lowerOperatorAssign(A, Loc);
        // The value first (D39): what it puts ahead of the statement
        // comes before what the place puts there.
        hir::Expr *Value = lowerValue(A->RHS);
        hir::Expr *Place = lowerPlace(A->LHS);
        Value = coerce(Value, Place->Ty);
        auto *AS =
            Ctx.make<hir::AssignStmt>(Place, Value, A->HasOp, A->Op, Loc);
        AS->Checked = Opts.Checks && A->HasOp && isCheckedOp(A->Op, Place->Ty);
        AS->Reduce = A->Reduce;
        return AS;
      }
      if (const auto *C = dyn_cast<CallExpr>(E)) {
        if (C->Builtin == BuiltinFn::Assert)
          return lowerAssert(C);
        // `std::drop(x)`: bind the value in a scope that ends at once.
        if (C->Builtin == BuiltinFn::Drop) {
          hir::Expr *Value = lowerValue(C->Args[0]);
          hir::Stmt *Let = Ctx.make<hir::LetStmt>(
              makeTemp("dropped", Value->Ty), Value, Loc);
          return Ctx.make<hir::BlockStmt>(std::vector<hir::Stmt *>{Let}, Loc);
        }
      }
      return Ctx.make<hir::ExprStmt>(lowerValue(E), Loc);
    }
    case Stmt::SK_Return: {
      const Expr *V = cast<ReturnStmt>(S)->Value;
      return Ctx.make<hir::ReturnStmt>(
          V ? coerce(lowerValue(V), Cur->Ty->getResult()) : nullptr, Loc);
    }
    case Stmt::SK_Break:
      if (!BreakStops.empty() && BreakStops.back())
        return Ctx.make<hir::BlockStmt>(
            std::vector<hir::Stmt *>{
                Ctx.make<hir::AssignStmt>(
                    Ctx.make<hir::LocalExpr>(BreakStops.back(), Loc),
                    Ctx.make<hir::BoolLitExpr>(true, Ctx.getBool(), Loc), false,
                    BinaryOp::Add, Loc),
                Ctx.make<hir::BreakStmt>(Loc)},
            Loc);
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
        else {
          // The `try` of an `else if` are tested in the `else`.
          std::vector<hir::Stmt *> Outer, Stmts;
          std::swap(Outer, Ahead);
          lowerInto(Stmts, I->Else);
          std::swap(Outer, Ahead);
          Else = Ctx.make<hir::BlockStmt>(std::move(Stmts), I->Else->Loc);
        }
      }
      return Ctx.make<hir::IfStmt>(Cond, Then, Else, Loc);
    }
    case Stmt::SK_Where: {
      // Each assignment carries the mask: one nest each, in order.
      const auto *W = cast<WhereStmt>(S);
      std::vector<hir::Stmt *> Stmts{lowerBlock(W->Then)};
      if (W->Else)
        Stmts.push_back(lowerBlock(W->Else));
      return Ctx.make<hir::BlockStmt>(std::move(Stmts), Loc);
    }
    case Stmt::SK_While: {
      const auto *W = cast<WhileStmt>(S);
      hir::Expr *Cond = lowerValue(W->Cond);
      // What a `try` of the condition puts ahead is made at each turn:
      // `while true { tests; if !cond { break; } body }`.
      std::vector<hir::Stmt *> Tests = std::move(Ahead);
      Ahead.clear();
      BreakStops.push_back(nullptr);
      hir::BlockStmt *Body = lowerBlock(W->Body);
      BreakStops.pop_back();
      if (Tests.empty())
        return Ctx.make<hir::WhileStmt>(Cond, Body, Loc);
      Tests.push_back(Ctx.make<hir::IfStmt>(
          Ctx.make<hir::UnaryExpr>(UnaryOp::Not, Cond, Loc),
          Ctx.make<hir::BlockStmt>(
              std::vector<hir::Stmt *>{Ctx.make<hir::BreakStmt>(Loc)}, Loc),
          nullptr, Loc));
      Tests.push_back(Body);
      return Ctx.make<hir::WhileStmt>(
          Ctx.make<hir::BoolLitExpr>(true, Ctx.getBool(), Loc),
          Ctx.make<hir::BlockStmt>(std::move(Tests), Loc), Loc);
    }
    case Stmt::SK_For:
      // Over an iterator (D84), the loop is the `while` the parser made.
      if (cast<ForStmt>(S)->OverIterator)
        return lowerStmt(cast<ForStmt>(S)->AsIterator);
      return lowerFor(cast<ForStmt>(S), 0);
    case Stmt::SK_Match:
      return lowerMatch(cast<MatchStmt>(S));
    }
    llvm_unreachable("unknown statement");
  }

  /// Whether \p E names a variable or a field reached from one: reading it
  /// again has no effect and gives the same place.
  static bool isPath(const Expr *E) {
    while (true) {
      if (const auto *P = dyn_cast<ParenExpr>(E))
        E = P->Sub;
      else if (const auto *F = dyn_cast<FieldExpr>(E))
        E = F->Base;
      else
        return isa<NameExpr>(E);
    }
  }

  /// `match` becomes a chain of tests on a temporary (plan §3.12): the
  /// value itself, or a reference to the subject when it is matched in
  /// place. Sema checked that an arm always fits, so the last one needs no
  /// test.
  hir::Stmt *lowerMatch(const MatchStmt *M) {
    using Arm = MatchStmt::Arm;
    SourceLoc Loc = M->Loc;
    Type *U = M->MatchedTy;
    bool Sum = U->isSum();
    bool ByRef = M->Mode != MatchStmt::ByValue;
    // An enum with payloads that is not consumed is read where it is: a
    // variable or a field of one directly, so that what its values refer
    // to stays known; any other place through a reference, to evaluate it
    // once. A Copy enum can as well be copied.
    bool Direct = Sum && !M->Consumes && !ByRef && M->SubjectIsPlace &&
                  isPath(M->Subject);
    bool InPlace = Sum && !M->Consumes && !Direct &&
                   (ByRef || (M->SubjectIsPlace && U->isMoveOnly()));
    hir::Local *Tmp = nullptr;
    hir::Expr *Init = nullptr;
    if (Direct) {
    } else if (InPlace) {
      Type *RefTy = ByRef ? M->Subject->Ty : Ctx.getReference(U, false);
      Init = ByRef ? lowerValue(M->Subject)
                   : Ctx.make<hir::AddrOfExpr>(lowerPlace(M->Subject), false,
                                               RefTy, Loc);
      Tmp = makeTemp("match", RefTy);
    } else {
      Init = lowerValue(M->Subject);
      if (ByRef)
        Init = Ctx.make<hir::CopyExpr>(Ctx.make<hir::DerefExpr>(Init, U, Loc),
                                       Loc);
      Tmp = makeTemp("match", U);
    }
    auto Subject = [&]() -> hir::Expr * {
      if (Direct)
        return lowerPlace(M->Subject);
      hir::Expr *L = Ctx.make<hir::LocalExpr>(Tmp, Loc);
      if (!InPlace)
        return L;
      return Ctx.make<hir::DerefExpr>(Ctx.make<hir::CopyExpr>(L, Loc), U, Loc);
    };
    auto Test = [&](const Arm &A) -> hir::Expr * {
      hir::Expr *L, *R;
      if (Sum) {
        L = Ctx.make<hir::EnumTagExpr>(Subject(), Ctx.getU8(), A.Loc);
        R = Ctx.make<hir::IntLitExpr>(A.Index, Ctx.getU8(), A.Loc);
      } else {
        L = Ctx.make<hir::CopyExpr>(Subject(), A.Loc);
        R = A.K == Arm::Variant
                ? static_cast<hir::Expr *>(
                      Ctx.make<hir::EnumLitExpr>(A.Index, U, A.Loc))
                : coerce(lowerValue(A.Lit), U);
      }
      return Ctx.make<hir::BinaryExpr>(BinaryOp::Eq, L, R, Ctx.getBool(),
                                       A.Loc);
    };
    auto Body = [&](const Arm &A) -> hir::BlockStmt * {
      std::vector<hir::Stmt *> Stmts;
      bool Named = llvm::any_of(
          A.Bindings, [](const MatchStmt::Binding &B) { return B.Var; });
      if (Named && M->Consumes) {
        std::vector<hir::Local *> Binds;
        for (const MatchStmt::Binding &B : A.Bindings)
          Binds.push_back(B.Var ? makeLocal(B.Var) : nullptr);
        Stmts.push_back(Ctx.make<hir::EnumUnpackStmt>(Tmp, A.Index,
                                                      std::move(Binds), A.Loc));
      } else if (Named) {
        const EnumDecl::Variant &V =
            cast<EnumType>(U)->getDecl()->Variants[A.Index];
        for (size_t I = 0; I != A.Bindings.size(); ++I) {
          const VarDecl *Var = A.Bindings[I].Var;
          if (!Var)
            continue;
          hir::Expr *P = Ctx.make<hir::EnumPayloadExpr>(Subject(), A.Index, I,
                                                        V.Payload[I], Var->Loc);
          hir::Expr *Value =
              Var->Ty == V.Payload[I]
                  ? static_cast<hir::Expr *>(
                        Ctx.make<hir::CopyExpr>(P, Var->Loc))
                  : Ctx.make<hir::AddrOfExpr>(P, M->Mode == MatchStmt::ByMutRef,
                                              Var->Ty, Var->Loc);
          Stmts.push_back(
              Ctx.make<hir::LetStmt>(makeLocal(Var), Value, Var->Loc));
        }
      }
      if (Stmts.empty())
        return lowerBlock(A.Body);
      Stmts.push_back(lowerBlock(A.Body));
      return Ctx.make<hir::BlockStmt>(std::move(Stmts), A.Loc);
    };
    hir::BlockStmt *Chain = nullptr;
    for (size_t I = M->Arms.size(); I-- != 0;) {
      const Arm &A = M->Arms[I];
      hir::BlockStmt *B = Body(A);
      if (!Chain) {
        Chain = B;
        continue;
      }
      auto *If = Ctx.make<hir::IfStmt>(Test(A), B, Chain, A.Loc);
      if (A.Refines) {
        If->OnParam = M->OnParam;
        If->Value = A.Number;
      }
      Chain = Ctx.make<hir::BlockStmt>(std::vector<hir::Stmt *>{If}, A.Loc);
    }
    std::vector<hir::Stmt *> Stmts;
    if (Tmp)
      Stmts.push_back(Ctx.make<hir::LetStmt>(Tmp, Init, Loc));
    // With one arm nothing tests the subject: it is read all the same, so
    // that a `match` on a value that was moved is refused.
    if (Direct && M->Arms.size() == 1)
      Stmts.push_back(Ctx.make<hir::ExprStmt>(
          Ctx.make<hir::EnumTagExpr>(Subject(), Ctx.getU8(), Loc), Loc));
    if (Chain)
      Stmts.push_back(Chain);
    return Ctx.make<hir::BlockStmt>(std::move(Stmts), Loc);
  }

public:
  Lowering(ASTContext &Ctx, const LowerOptions &Opts) : Ctx(Ctx), Opts(Opts) {}

  // Lowering on demand, for constant evaluation.

  void setOnDemand() { OnDemand = true; }

  hir::Function *functionOf(const FunctionDecl *FD) { return function(FD); }
  bool hasPending() const { return !Pending.empty(); }
  /// The functions declared so far.
  std::vector<hir::Function *> declared() const {
    std::vector<hir::Function *> All;
    for (const auto &[FD, F] : Functions)
      All.push_back(F);
    return All;
  }

  hir::Function *lowerConstExpr(const Expr *E) {
    auto *F = Ctx.make<hir::Function>();
    F->Name = "<constant>";
    F->Ty = Ctx.getFunction({}, E->Ty, /*Variadic=*/false);
    F->Loc = E->Loc;
    Cur = F;
    hir::Stmt *Ret = Ctx.make<hir::ReturnStmt>(lowerValue(E), E->Loc);
    F->Body = Ctx.make<hir::BlockStmt>(std::vector<hir::Stmt *>{Ret}, E->Loc);
    Cur = nullptr;
    return F;
  }

  const FunctionDecl *popPending() {
    if (Pending.empty())
      return nullptr;
    const FunctionDecl *FD = Pending.back();
    Pending.pop_back();
    return FD;
  }

  void pushPending(const FunctionDecl *FD) { Pending.push_back(FD); }

  void lowerBody(const FunctionDecl *FD) {
    Cur = Functions.at(FD);
    for (const VarDecl *P : FD->Params)
      Cur->Params.push_back(makeLocal(P));
    Cur->Body = lowerBlock(FD->Body);
    Cur = nullptr;
  }

  const FunctionDecl *declOf(const hir::Function *F) const {
    auto It = Decls.find(F);
    return It == Decls.end() ? nullptr : It->second;
  }

  hir::Module run(const TranslationUnit &TU) {
    hir::Module M;
    M.Name = TU.ModuleName;
    M.Separate = Opts.Separate;
    M.Checks = Opts.Checks;
    // What a concept requires of a type parameter: called in generic
    // bodies, never emitted.
    for (const FunctionDecl *FD : TU.Slots) {
      auto *F = Ctx.make<hir::Function>();
      F->Name = FD->Name;
      F->Ty = FD->Ty;
      F->Loc = FD->Loc;
      F->Symbol =
          (FD->SlotConcept->Name + "<" + FD->SlotSelf->str() + ">::" + FD->Name)
              .str();
      F->SlotConcept = FD->SlotConcept;
      F->SlotIndex = FD->SlotIndex;
      F->SlotSelf = FD->SlotSelf;
      Functions[FD] = F;
    }
    for (const FunctionDecl *FD : TU.Functions) {
      // A C function may be declared several times; keep one.
      hir::Function *Existing = nullptr;
      if (FD->IsExternC && !FD->Body)
        for (auto &[Decl, Fn] : Functions)
          if (Decl->IsExternC && Decl->Name == FD->Name &&
              Decl->IsFortran == FD->IsFortran)
            Existing = Fn;
      if (Existing) {
        Functions[FD] = Existing;
        M.Decls[FD] = Existing;
        continue;
      }
      auto *F = Ctx.make<hir::Function>();
      F->Name = FD->Name;
      F->Ty = FD->Ty;
      F->Loc = FD->Loc;
      F->IsExternC = FD->IsExternC;
      if (FD->IsFortran && !FD->Ty->isError()) {
        // One `usize` for each character argument, at the end.
        std::vector<Type *> Params = FD->Ty->getParams();
        for (const VarDecl *P : FD->Params)
          if (P->Ty == Ctx.getPointer(Ctx.getU8(), false)) {
            Params.push_back(Ctx.getBuiltin(BuiltinType::USize));
            F->ParamMayAlias.push_back(false);
            F->ParamReplaces.push_back(false);
          }
        F->Ty = Ctx.getFunction(std::move(Params), FD->Ty->getResult(), false);
      }
      F->Inline = FD->Inline;
      F->IsCold = FD->IsCold;
      F->IsPure = FD->IsPure;
      for (const VarDecl *P : FD->Params) {
        F->ParamMayAlias.push_back(P->MayAlias);
        F->ParamReplaces.push_back(P->Replaces);
      }
      for (const GenericParam &P : FD->Generics)
        F->TypeParams.push_back(P.Ty);
      bool IsMain = FD->Name == "main" && !FD->IsExternC && !FD->ImplOf;
      F->PreludeWitness =
          FD->Loc.isPrelude() && FD->ConceptImpl && !FD->isGeneric();
      F->PreludeFn = FD->Loc.isPrelude() && !FD->ConceptImpl;
      if (!FD->ExportName.empty())
        F->Symbol = FD->ExportName.str();
      else if (FD->IsFortran)
        // The name gfortran and flang give an external procedure.
        F->Symbol = FD->Name.lower() + "_";
      else if (FD->IsExternC || IsMain)
        F->Symbol = FD->Name.str();
      else
        F->Symbol = mangle(FD->Module ? FD->Module->Name : TU.ModuleName, FD);
      F->Link = FD->IsPub || IsMain || !FD->Body || FD->Exported
                    ? hir::Linkage::External
                    : hir::Linkage::Internal;
      // The body an interface gives is that of a function of another
      // object: here to be inlined.
      if (FD->Body && FD->Module && FD->Module->IsInterface)
        F->Link = hir::Linkage::Available;
      // Written again by every compilation that imports the header.
      if (FD->IsCWrapper)
        F->Link = hir::Linkage::LinkOnce;
      // A function of the prelude is in every object that uses it.
      if (FD->Loc.isPrelude() && FD->Body && !IsMain)
        F->Link = hir::Linkage::LinkOnce;
      if (FD->PassesComplex && !FD->Ty->isError())
        makeComplexThunk(FD, F, M.ExternThunks);
      // What the compilation of its module found it to do.
      if (FD->IsImported && FD->FxText.size() == 5) {
        llvm::StringRef Fx = FD->FxText;
        F->Fx.Known = true;
        F->Fx.Panics = Fx[0] == '1';
        F->Fx.Writes = Fx[1] == '1';
        F->Fx.Unknown = Fx[2] == '1';
        F->Fx.Reads = Fx[3] == '0'   ? hir::Effects::None
                      : Fx[3] == '1' ? hir::Effects::Args
                                     : hir::Effects::Any;
        F->Fx.Returns = Fx[4] == '1';
      }
      Functions[FD] = F;
      M.Decls[FD] = F;
      M.Functions.push_back(F);
      if (FD->IsDestructor) {
        const StructDecl *S =
            cast<StructType>(
                cast<ReferenceType>(FD->Params[0]->Ty)->getPointee())
                ->getDecl();
        if (S->Drop == FD)
          M.Destructors[S] = F;
        else if (S->GenericOf && S->GenericOf->Drop == FD)
          M.GenericDestructors[S->GenericOf] = F;
      }
    }
    // `extern "C" { fn x(); }` next to a function exported as `x`: the
    // same function.
    for (const FunctionDecl *FD : TU.Functions) {
      if (!FD->IsExternC || FD->Body)
        continue;
      for (const FunctionDecl *Def : TU.Functions)
        if (Def->Body && Def->ExportName == FD->Name && Def->Ty == FD->Ty &&
            !Def->isGeneric() && Functions.at(FD) != Functions.at(Def)) {
          llvm::erase(M.Functions, Functions.at(FD));
          for (auto &[Decl, Fn] : Functions)
            if (Decl != FD && Fn == Functions.at(FD))
              Fn = Functions.at(Def);
          Functions[FD] = Functions.at(Def);
          M.Decls[FD] = Functions.at(Def);
          break;
        }
    }
    // The body of a lambda is an internal function. With captures, its
    // first parameter is a reference to the closure.
    unsigned NumLambdas = 0;
    for (const FunctionDecl *FD : TU.Lambdas) {
      auto *F = Ctx.make<hir::Function>();
      const LambdaExpr *L = FD->Lambda;
      F->IsPure = FD->IsPure;
      F->Name = FD->Name;
      F->Loc = FD->Loc;
      F->Ty = FD->Ty;
      for (const GenericParam &P : FD->Generics)
        F->TypeParams.push_back(P.Ty);
      if (!L->Captures.empty()) {
        std::vector<Type *> Params = {
            Ctx.getReference(L->Closure->Ty, /*Mut=*/false)};
        Params.insert(Params.end(), FD->Ty->getParams().begin(),
                      FD->Ty->getParams().end());
        F->Ty = Ctx.getFunction(std::move(Params), FD->Ty->getResult(), false);
        F->EnvOnlyBorrows = true;
        for (const FieldDecl *Field : L->Closure->Fields)
          F->EnvOnlyBorrows &=
              Field->Ty->isReference() || isa<ViewType>(Field->Ty);
      }
      F->Symbol =
          mangle(TU.ModuleName, FD) + ".L" + std::to_string(NumLambdas++);
      F->Link = hir::Linkage::Internal;
      Functions[FD] = F;
      M.Functions.push_back(F);
      M.ClosureFns[L->Closure] = F;
    }
    std::vector<const FunctionDecl *> Bodies(TU.Functions.begin(),
                                             TU.Functions.end());
    Bodies.insert(Bodies.end(), TU.Lambdas.begin(), TU.Lambdas.end());
    for (const FunctionDecl *FD : Bodies) {
      if (!FD->Body)
        continue;
      Cur = Functions.at(FD);
      if (const LambdaExpr *L = FD->Lambda; L && !L->Captures.empty()) {
        hir::Local *Env = makeTemp("env", Cur->Ty->getParams()[0]);
        Env->IsParam = true;
        Cur->Params.push_back(Env);
        for (size_t I = 0; I != L->Captures.size(); ++I)
          Captured[L->Captures[I].Inner] = {Env, L->Closure->Fields[I]};
      }
      for (const VarDecl *P : FD->Params)
        Cur->Params.push_back(makeLocal(P));
      Cur->Body = lowerBlock(FD->Body);
      if (Opts.CheckAlias)
        addAliasChecks(FD->Loc);
    }
    return M;
  }
};

} // namespace

struct ConstLowering::Impl {
  Lowering L;
  /// Functions met while their body was being checked: to lower later.
  std::vector<const FunctionDecl *> Deferred;
  ConstInstances Instances;
  Impl(ASTContext &Ctx, const LowerOptions &Opts)
      : L(Ctx, Opts), Instances(Ctx, [this](const FunctionDecl *FD) {
          return L.functionOf(FD);
        }) {
    L.setOnDemand();
  }
};

ConstLowering::ConstLowering(ASTContext &Ctx)
    : I(std::make_unique<Impl>(Ctx, LowerOptions())) {}
ConstLowering::~ConstLowering() = default;

hir::Function *ConstLowering::expression(const Expr *E) {
  for (const FunctionDecl *FD : I->Deferred)
    I->L.pushPending(FD);
  I->Deferred.clear();
  return I->L.lowerConstExpr(E);
}
const FunctionDecl *ConstLowering::nextPending() { return I->L.popPending(); }
void ConstLowering::lowerBody(const FunctionDecl *F) { I->L.lowerBody(F); }
void ConstLowering::defer(const FunctionDecl *F) { I->Deferred.push_back(F); }
const FunctionDecl *ConstLowering::declOf(const hir::Function *F) const {
  return I->L.declOf(I->Instances.genericOf(F));
}
bool ConstLowering::instantiate(hir::Function *F, DiagnosticEngine &Diags) {
  I->Instances.bind(*F, Diags);
  for (hir::Function *D : I->L.declared())
    I->Instances.bind(*D, Diags);
  I->Instances.instantiate(Diags);
  return I->L.hasPending();
}

bool sverd::isCheckedOp(BinaryOp Op, const Type *T) {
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

hir::Module sverd::lowerToHIR(const TranslationUnit &TU, ASTContext &Ctx,
                              const LowerOptions &Options) {
  return Lowering(Ctx, Options).run(TU);
}
