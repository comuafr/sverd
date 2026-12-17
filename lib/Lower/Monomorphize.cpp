#include "sverd/Lower/Monomorphize.h"
#include "sverd/Lower/ASTToHIR.h"
#include "llvm/Support/SaveAndRestore.h"
#include <functional>
#include <map>
#include <set>

using namespace sverd;
using llvm::cast;
using llvm::dyn_cast;
using llvm::isa;

namespace {

/// Whether \p T, written out, has more than \p Budget parts. A type is a
/// DAG: `Pair<T, T>` nested forty times is forty nodes and 2^40 names.
bool largerThan(const Type *T, unsigned &Budget) {
  if (Budget == 0)
    return true;
  --Budget;
  if (const auto *P = dyn_cast<PointerType>(T))
    return largerThan(P->getPointee(), Budget);
  if (const auto *R = dyn_cast<ReferenceType>(T))
    return largerThan(R->getPointee(), Budget);
  if (const auto *A = dyn_cast<ArrayType>(T))
    return largerThan(A->getElement(), Budget);
  if (const auto *D = dyn_cast<DescriptorType>(T))
    return largerThan(D->getElement(), Budget);
  if (const auto *S = dyn_cast<StructType>(T)) {
    for (const Type *A : S->getDecl()->TypeArgs)
      if (largerThan(A, Budget))
        return true;
  } else if (const auto *E = dyn_cast<EnumType>(T)) {
    for (const Type *A : E->getDecl()->TypeArgs)
      if (largerThan(A, Budget))
        return true;
  } else if (const auto *F = dyn_cast<FunctionType>(T)) {
    for (const Type *P : F->getParams())
      if (largerThan(P, Budget))
        return true;
    return largerThan(F->getResult(), Budget);
  }
  return false;
}

/// Gives the instance of a generic function for type arguments.
using Resolver = std::function<hir::Function *(
    hir::Function *, const std::vector<Type *> &, SourceLoc)>;

/// Copies the body of a function, each type parameter replaced by the type
/// it stands for.
class Cloner {
  ASTContext &Ctx;
  const TypeMap *Map;
  const hir::Module &M;
  /// Null to leave the calls of generic functions as they are.
  const Resolver &Resolve;
  std::map<const hir::Local *, hir::Local *> Locals;
  /// A generic over the rank (D68): the dimension being made, the
  /// variables of the nest that stands for each loop over every
  /// dimension, and the locals these nests add to the function.
  int NestDim = -1;
  std::map<const hir::Local *, std::vector<hir::Local *>> NestVars;
  std::vector<hir::Local *> Extra;
  unsigned NextId = 0;
  std::set<const Type *> Validated;

  /// A type the substitution made is one the language has (a view of
  /// references is not): the first that is not is kept for the caller.
  Type *ty(Type *T, SourceLoc Loc) {
    Type *R = Ctx.substitute(T, *Map);
    if (R != T && Invalid.empty() && Validated.insert(R).second) {
      Invalid = Ctx.findInvalidType(R);
      InvalidLoc = Loc;
    }
    return R;
  }

  /// Where what is cloned is said to be: where it was written, or the call
  /// when a function of the library is made in place there.
  SourceLoc AtLoc;
  SourceLoc at(SourceLoc Loc) const { return AtLoc.isValid() ? AtLoc : Loc; }

  /// The argument of a `[[fused]]` parameter of a function that is made in
  /// place (D100), and where it was written: for which types, in which
  /// dimension, at which place.
  struct Fusion {
    const hir::FusedCallExpr::Arg *Arg;
    hir::Local *Shape; // cloned
    const TypeMap *Map;
    int NestDim;
    SourceLoc PanicLoc, AtLoc;
  };
  std::map<const hir::Local *, Fusion> Fusions;
  unsigned FuseDepth = 0;

  const Fusion *fusionOf(const hir::Expr *E) const {
    const auto *C = dyn_cast<hir::CopyExpr>(E);
    const auto *L = C ? dyn_cast<hir::LocalExpr>(C->Place) : nullptr;
    auto It = L ? Fusions.find(L->L) : Fusions.end();
    return It == Fusions.end() ? nullptr : &It->second;
  }

  /// A variable of its own for each copy of what is made in place.
  hir::Local *fresh(const hir::Local *L) {
    auto *N = Ctx.make<hir::Local>(*L);
    N->Ty = Ctx.substitute(L->Ty, *Map);
    N->Id = NextId++;
    N->IsParam = false;
    Extra.push_back(N);
    return Locals[L] = N;
  }

  hir::Local *temp(llvm::StringRef Name, Type *Ty) {
    hir::Local L{};
    L.Name = Name;
    L.Ty = Ty;
    auto *N = Ctx.make<hir::Local>(L);
    N->Id = NextId++;
    Extra.push_back(N);
    return N;
  }

  hir::Expr *read(hir::Local *L, SourceLoc Loc) {
    return Ctx.make<hir::CopyExpr>(Ctx.make<hir::LocalExpr>(L, Loc), Loc);
  }

  /// The element \p El of the argument \p From: computed here.
  hir::Expr *element(const hir::ElementExpr *El, Fusion From) {
    SourceLoc Loc = at(El->Loc);
    const hir::FusedCallExpr::Arg &Arg = *From.Arg;
    std::vector<hir::Stmt *> Stmts;
    // The indices, each in a variable.
    std::vector<hir::Local *> Index;
    auto NestIt = NestVars.end();
    if (El->NestIndices)
      if (const auto *C = dyn_cast<hir::CopyExpr>(El->Indices[0]))
        NestIt = NestVars.find(cast<hir::LocalExpr>(C->Place)->L);
    if (NestIt != NestVars.end()) {
      Index = NestIt->second;
    } else {
      for (size_t D = 0; D != El->Indices.size(); ++D) {
        hir::Expr *I = expr(El->Indices[D]);
        const auto *C = dyn_cast<hir::CopyExpr>(I);
        const auto *L = C ? dyn_cast<hir::LocalExpr>(C->Place) : nullptr;
        if (L) {
          Index.push_back(L->L);
        } else {
          Index.push_back(temp("i", I->Ty));
          Stmts.push_back(Ctx.make<hir::LetStmt>(Index.back(), I, Loc));
        }
        if (!El->Checked)
          continue;
        Type *Bool = Ctx.getBool(), *ISize = Ctx.getISize();
        auto Int = [&](int64_t V) {
          return Ctx.make<hir::IntLitExpr>(V, ISize, Loc);
        };
        auto *Out = Ctx.make<hir::BinaryExpr>(
            BinaryOp::LogOr,
            Ctx.make<hir::BinaryExpr>(BinaryOp::Lt, read(Index.back(), Loc),
                                      Int(0), Bool, Loc),
            Ctx.make<hir::BinaryExpr>(
                BinaryOp::Ge, read(Index.back(), Loc),
                Ctx.make<hir::ExtentExpr>(read(From.Shape, Loc), Int(D), ISize,
                                          Loc),
                Bool, Loc),
            Bool, Loc);
        auto *Message = Ctx.make<hir::StringLitExpr>(
            "index out of bounds", Ctx.getPointer(Ctx.getU8(), false), Loc);
        auto *Panic = Ctx.make<hir::PanicExpr>(
            Message, Ctx.getVoid(), PanicLoc.isValid() ? PanicLoc : Loc);
        Stmts.push_back(Ctx.make<hir::IfStmt>(
            Out,
            Ctx.make<hir::BlockStmt>(
                std::vector<hir::Stmt *>{Ctx.make<hir::ExprStmt>(Panic, Loc)},
                Loc),
            nullptr, Loc));
      }
    }
    // Where the argument was written.
    llvm::SaveAndRestore SavedMap(Map, From.Map);
    llvm::SaveAndRestore SavedDim(NestDim, From.NestDim);
    llvm::SaveAndRestore SavedPanic(PanicLoc, From.PanicLoc);
    llvm::SaveAndRestore SavedAt(AtLoc, From.AtLoc);
    if (Arg.Index.size() == Index.size()) {
      for (size_t D = 0; D != Index.size(); ++D)
        Locals[Arg.Index[D]] = Index[D];
      NestVars.erase(Arg.Index.back());
    } else {
      assert(Arg.Index.size() == 1 && "the ranks differ");
      Locals[Arg.Index[0]] = Index[0];
    }
    if (NestIt != NestVars.end() || Arg.Index.size() != Index.size())
      NestVars[Arg.Index.back()] = Index;
    for (const hir::Local *L : Arg.Own)
      fresh(L);
    for (const hir::Stmt *S : Arg.Pre)
      Stmts.push_back(stmt(S));
    hir::Expr *V = expr(Arg.Value);
    if (Stmts.empty())
      return V;
    hir::Local *R = temp("elem", V->Ty);
    Stmts.push_back(Ctx.make<hir::LetStmt>(R, V, Loc));
    return Ctx.make<hir::BlockValueExpr>(
        Ctx.make<hir::BlockStmt>(std::move(Stmts), Loc), read(R, Loc), Loc);
  }

  /// The call of a function with `[[fused]]` parameters, made in place.
  hir::Expr *fuse(const hir::FusedCallExpr *C) {
    SourceLoc Loc = at(C->Loc);
    const hir::Function *G = C->Callee;
    std::vector<hir::Stmt *> Stmts;
    auto Done = [&](hir::Expr *V) {
      hir::Local *R = temp("result", V->Ty);
      Stmts.push_back(Ctx.make<hir::LetStmt>(R, V, Loc));
      return Ctx.make<hir::BlockValueExpr>(
          Ctx.make<hir::BlockStmt>(std::move(Stmts), Loc), read(R, Loc), Loc);
    };
    Type *Ty = ty(C->Ty, Loc);
    // Its body has errors, which were said, or it never ends.
    bool Endless = FuseDepth == 64;
    if (Endless && Invalid.empty()) {
      Invalid = "the calls of '" + G->Name.str() +
                "' made in place do not end: each makes another";
      InvalidLoc = Loc;
    }
    if (!G->Body || Endless) {
      hir::Local *R = temp("result", Ty);
      Stmts.push_back(Ctx.make<hir::LetStmt>(R, nullptr, Loc));
      return Ctx.make<hir::BlockValueExpr>(
          Ctx.make<hir::BlockStmt>(std::move(Stmts), Loc), read(R, Loc), Loc);
    }
    TypeMap Args;
    for (size_t I = 0; I != C->TypeArgs.size(); ++I)
      Args[G->TypeParams[I]] = ty(C->TypeArgs[I], Loc);
    // The arguments, in order, where the call is written.
    std::vector<hir::Expr *> Values;
    std::vector<Fusion> From;
    for (const hir::FusedCallExpr::Arg &A : C->Args) {
      Values.push_back(nullptr);
      From.push_back({&A, nullptr, Map, NestDim, PanicLoc, AtLoc});
      if (A.Plain) {
        hir::Expr *V = expr(A.Plain);
        hir::Local *L = temp("arg", V->Ty);
        Stmts.push_back(Ctx.make<hir::LetStmt>(L, V, Loc));
        Values.back() = read(L, Loc);
        continue;
      }
      for (const hir::Stmt *S : A.Setup)
        Stmts.push_back(stmt(S));
      From.back().Shape = Locals.at(A.Shape);
    }
    llvm::SaveAndRestore<const TypeMap *> SavedMap(Map, &Args);
    llvm::SaveAndRestore SavedDim(NestDim, -1);
    llvm::SaveAndRestore SavedPanic(PanicLoc);
    llvm::SaveAndRestore SavedAt(AtLoc);
    llvm::SaveAndRestore Deeper(FuseDepth, FuseDepth + 1);
    // In the library, the place is that of the call.
    if (G->PreludeFn)
      AtLoc = PanicLoc = PanicLoc.isValid() ? PanicLoc : Loc;
    for (const hir::Local *L : G->Locals)
      fresh(L);
    for (size_t I = 0; I != C->Args.size(); ++I) {
      const hir::Local *P = G->Params[I];
      if (Values[I]) {
        Stmts.push_back(Ctx.make<hir::LetStmt>(Locals.at(P), Values[I], Loc));
        continue;
      }
      Locals[P] = From[I].Shape;
      Fusions[P] = From[I];
    }
    // Sema has the only `return` at the end.
    const std::vector<hir::Stmt *> &Body = G->Body->Stmts;
    for (size_t I = 0; I + 1 < Body.size(); ++I)
      Stmts.push_back(stmt(Body[I]));
    return Done(expr(cast<hir::ReturnStmt>(Body.back())->Value));
  }

  std::vector<hir::Expr *> exprs(const std::vector<hir::Expr *> &List) {
    std::vector<hir::Expr *> Out;
    for (const hir::Expr *E : List)
      Out.push_back(E ? expr(E) : nullptr);
    return Out;
  }

  hir::Expr *opt(const hir::Expr *E) { return E ? expr(E) : nullptr; }

  /// The call of a requirement of a concept, once the type is known: the
  /// call of its witness, or the operator of the language (plan §3.9).
  /// Null while the type is still a parameter.
  hir::Expr *witnessCall(const hir::CallExpr *C) {
    SourceLoc Loc = at(C->Loc);
    const hir::Function *Slot = C->Callee;
    Type *Self = ty(Slot->SlotSelf, Loc);
    if (Self->isDependent() || Self->isError())
      return nullptr;
    // `Mul<V>` of the generic is `Mul<Vec>` here.
    const std::vector<Witness> *Ws =
        Ctx.witnessesOf(Ctx.substituteConcept(Slot->SlotConcept, *Map), Self);
    assert(Ws && "the constraint was checked");
    const Witness &W = (*Ws)[Slot->SlotIndex];
    std::vector<hir::Expr *> Args = exprs(C->Args);
    Type *Ty = ty(C->Ty, Loc);
    if (W.Fn) {
      // A function of a generic impl: its instance for this type.
      hir::Function *Callee = DeclFor ? (*DeclFor)(W.Fn) : M.Decls.at(W.Fn);
      Callee->Used = true;
      // In a constant expression, what a type gives a concept is called
      // like any function: it is a `const fn` or the call is refused.
      if (NotConst && !W.Fn->IsConst && !NotConst->first)
        *NotConst = {W.Fn, Loc};
      // The arguments of the impl, then those of a generic requirement.
      std::vector<Type *> TypeArgs = W.TypeArgs;
      for (Type *A : C->TypeArgs)
        TypeArgs.push_back(ty(A, Loc));
      if (Resolve && !TypeArgs.empty()) {
        Callee = Resolve(Callee, TypeArgs, Loc);
        TypeArgs.clear();
      }
      calls(Callee);
      auto *N = Ctx.make<hir::CallExpr>(Callee, std::move(Args), Ty, Loc);
      N->InUnsafe = C->InUnsafe;
      N->TypeArgs = std::move(TypeArgs);
      return N;
    }
    if (W.K != Witness::Operator) {
      // `clone` of a type that has none of its own: a copy, or a new array.
      hir::Expr *Place = Ctx.make<hir::DerefExpr>(Args[0], Ty, Loc);
      if (W.K == Witness::ArrayClone)
        return Ctx.make<hir::ArrayCloneExpr>(Place, Loc);
      return Ctx.make<hir::CopyExpr>(Place, Loc);
    }
    llvm::StringRef Op = Slot->Name.drop_front(strlen("operator"));
    if (Args.size() == 1) {
      UnaryOp U = Op == "-"   ? UnaryOp::Neg
                  : Op == "!" ? UnaryOp::Not
                              : UnaryOp::BitNot;
      auto *N = Ctx.make<hir::UnaryExpr>(U, Args[0], Loc);
      N->Checked = M.Checks && U == UnaryOp::Neg && Ty->isSignedInteger();
      return N;
    }
    BinaryOp B = BinaryOp::Mul;
    while (Op != getSpelling(B))
      B = BinaryOp(int(B) + 1);
    auto *N = Ctx.make<hir::BinaryExpr>(B, Args[0], Args[1], Ty, Loc);
    N->Checked = M.Checks && isCheckedOp(B, Args[0]->Ty);
    return N;
  }

  /// A call through a `where F: fn(...)` constraint, once the type of the
  /// callee is known (plan §3.8).
  hir::Expr *callValue(const hir::CallValueExpr *C) {
    SourceLoc Loc = at(C->Loc);
    hir::Expr *Callee = expr(C->Callee);
    std::vector<hir::Expr *> Args = exprs(C->Args);
    Type *Ty = ty(C->Ty, Loc);
    if (auto *S = dyn_cast<StructType>(Callee->Ty)) {
      // A closure: the direct call of the body of its lambda, which takes
      // the closure by reference when there are captures.
      const LambdaExpr *L = S->getDecl()->ClosureOf;
      assert(L && "the constraint was checked at the call");
      if (!L->Captures.empty())
        Args.insert(Args.begin(),
                    Ctx.make<hir::AddrOfExpr>(
                        Callee, /*Mut=*/false,
                        Ctx.getReference(Callee->Ty, false), Loc));
      // The lambda of a generic function: the body of this instance.
      const StructDecl *D = S->getDecl();
      hir::Function *Body = M.ClosureFns.at(D->GenericOf ? D->GenericOf : D);
      std::vector<Type *> TypeArgs = D->TypeArgs;
      if (Resolve && !TypeArgs.empty()) {
        Body = Resolve(Body, TypeArgs, Loc);
        TypeArgs.clear();
      }
      auto *Call = Ctx.make<hir::CallExpr>(Body, std::move(Args), Ty, Loc);
      Call->InUnsafe = C->InUnsafe;
      Call->TypeArgs = std::move(TypeArgs);
      return Call;
    }
    if (isa<FunctionType>(Callee->Ty)) {
      auto *Call = Ctx.make<hir::CallIndirectExpr>(
          Ctx.make<hir::CopyExpr>(Callee, Loc), std::move(Args), Ty, Loc);
      Call->InUnsafe = C->InUnsafe;
      return Call;
    }
    auto *Call = Ctx.make<hir::CallValueExpr>(Callee, std::move(Args), Ty, Loc);
    Call->InUnsafe = C->InUnsafe;
    return Call;
  }

  hir::Expr *expr(const hir::Expr *E) {
    SourceLoc Loc = at(E->Loc);
    switch (E->getKind()) {
    case hir::Expr::EK_Local:
      return Ctx.make<hir::LocalExpr>(Locals.at(cast<hir::LocalExpr>(E)->L),
                                      Loc);
    case hir::Expr::EK_Field: {
      // The same field, in the instance the struct has become.
      const auto *F = cast<hir::FieldExpr>(E);
      hir::Expr *Base = expr(F->Base);
      const StructDecl *D = cast<StructType>(Base->Ty)->getDecl();
      return Ctx.make<hir::FieldExpr>(Base, D->Fields[F->Field->Index], Loc);
    }
    case hir::Expr::EK_Index: {
      const auto *I = cast<hir::IndexExpr>(E);
      hir::Expr *Base = expr(I->Base), *Index = expr(I->Index);
      // An index or a size that was a parameter: Sema could not tell,
      // this instance can.
      auto *AT = dyn_cast<ArrayType>(Base->Ty);
      auto *Check = dyn_cast<hir::BoundsCheckExpr>(Index);
      auto *Lit = dyn_cast<hir::IntLitExpr>(Check ? Check->Index : Index);
      if (AT && Lit && AT->hasKnownSize() && Lit->Value >= AT->getSize() &&
          Invalid.empty()) {
        Invalid = "index " + std::to_string(static_cast<int64_t>(Lit->Value)) +
                  " is out of bounds for '" + AT->str() + "'";
        InvalidLoc = Index->Loc;
      }
      return Ctx.make<hir::IndexExpr>(Base, Index, ty(E->Ty, Loc), Loc);
    }
    case hir::Expr::EK_FusedCall:
      return fuse(cast<hir::FusedCallExpr>(E));
    case hir::Expr::EK_Element: {
      const auto *El = cast<hir::ElementExpr>(E);
      if (const Fusion *F = fusionOf(El->Base))
        return Ctx.make<hir::MaterializeExpr>(element(El, *F), Loc);
      // The indices of the nest made for this rank.
      if (El->NestIndices) {
        const hir::Expr *I = El->Indices[0];
        if (const auto *C = dyn_cast<hir::CopyExpr>(I))
          I = C->Place;
        if (auto It = NestVars.find(cast<hir::LocalExpr>(I)->L);
            It != NestVars.end()) {
          std::vector<hir::Expr *> Is;
          for (hir::Local *L : It->second)
            Is.push_back(
                Ctx.make<hir::CopyExpr>(Ctx.make<hir::LocalExpr>(L, Loc), Loc));
          return Ctx.make<hir::ElementExpr>(expr(El->Base), std::move(Is),
                                            El->Checked, ty(E->Ty, Loc), Loc);
        }
      }
      auto *N = Ctx.make<hir::ElementExpr>(expr(El->Base), exprs(El->Indices),
                                           El->Checked, ty(E->Ty, Loc), Loc);
      N->NestIndices = El->NestIndices;
      return N;
    }
    case hir::Expr::EK_Deref:
      return Ctx.make<hir::DerefExpr>(expr(cast<hir::DerefExpr>(E)->Ref),
                                      ty(E->Ty, Loc), Loc);
    case hir::Expr::EK_EnumPayload: {
      const auto *P = cast<hir::EnumPayloadExpr>(E);
      return Ctx.make<hir::EnumPayloadExpr>(expr(P->Base), P->Variant, P->Index,
                                            ty(E->Ty, Loc), Loc);
    }
    case hir::Expr::EK_Materialize:
      return Ctx.make<hir::MaterializeExpr>(
          expr(cast<hir::MaterializeExpr>(E)->Value), Loc);
    case hir::Expr::EK_IntLit:
      return Ctx.make<hir::IntLitExpr>(cast<hir::IntLitExpr>(E)->Value,
                                       ty(E->Ty, Loc), Loc);
    case hir::Expr::EK_ParamValue: {
      // The number the parameter stands for; in the copy of a generic, or
      // for a parameter given as another's, still itself.
      auto *P = cast<hir::ParamValueExpr>(E)->Param;
      Type *V = Ctx.substitute(P, *Map);
      if (auto *C = dyn_cast<ConstIntType>(V)) {
        if (E->Ty->isBool())
          return Ctx.make<hir::BoolLitExpr>(C->getValue() != 0, E->Ty, Loc);
        return Ctx.make<hir::IntLitExpr>(C->getValue(), E->Ty, Loc);
      }
      assert(isa<TypeParamType>(V) && "a value parameter without a value");
      return Ctx.make<hir::ParamValueExpr>(cast<TypeParamType>(V), E->Ty, Loc);
    }
    case hir::Expr::EK_TypeQuery: {
      // A literal once the type is known.
      const auto *Q = cast<hir::TypeQueryExpr>(E);
      Type *Of = ty(Q->Of, Loc);
      if (Of->isDependent() || Of->isError())
        return Ctx.make<hir::TypeQueryExpr>(Q->IsCopy, Of, E->Ty, Loc);
      if (Q->IsCopy)
        return Ctx.make<hir::BoolLitExpr>(!Of->isMoveOnly(), E->Ty, Loc);
      return Ctx.make<hir::IntLitExpr>(ASTContext::layoutOf(Of).Size, E->Ty,
                                       Loc);
    }
    case hir::Expr::EK_FloatLit:
      return Ctx.make<hir::FloatLitExpr>(cast<hir::FloatLitExpr>(E)->Value,
                                         ty(E->Ty, Loc), Loc);
    case hir::Expr::EK_BoolLit:
      return Ctx.make<hir::BoolLitExpr>(cast<hir::BoolLitExpr>(E)->Value,
                                        ty(E->Ty, Loc), Loc);
    case hir::Expr::EK_StringLit:
      return Ctx.make<hir::StringLitExpr>(cast<hir::StringLitExpr>(E)->Value,
                                          ty(E->Ty, Loc), Loc);
    case hir::Expr::EK_Copy:
      // Whether it moves follows from the type it now has.
      {
        if (const auto *El =
                dyn_cast<hir::ElementExpr>(cast<hir::CopyExpr>(E)->Place))
          if (const Fusion *F = fusionOf(El->Base))
            return element(El, *F);
        auto *N =
            Ctx.make<hir::CopyExpr>(expr(cast<hir::CopyExpr>(E)->Place), Loc);
        N->Raw = cast<hir::CopyExpr>(E)->Raw;
        return N;
      }
    case hir::Expr::EK_AddrOf: {
      const auto *A = cast<hir::AddrOfExpr>(E);
      return Ctx.make<hir::AddrOfExpr>(expr(A->Place), A->Mut, ty(E->Ty, Loc),
                                       Loc);
    }
    case hir::Expr::EK_Unary: {
      const auto *U = cast<hir::UnaryExpr>(E);
      auto *N = Ctx.make<hir::UnaryExpr>(U->Op, expr(U->Sub), Loc);
      N->Checked = U->Checked;
      return N;
    }
    case hir::Expr::EK_Binary: {
      const auto *B = cast<hir::BinaryExpr>(E);
      auto *N = Ctx.make<hir::BinaryExpr>(B->Op, expr(B->LHS), expr(B->RHS),
                                          ty(E->Ty, Loc), Loc);
      N->Checked = B->Checked;
      return N;
    }
    case hir::Expr::EK_Cast: {
      auto *N = Ctx.make<hir::CastExpr>(expr(cast<hir::CastExpr>(E)->Sub),
                                        ty(E->Ty, Loc), Loc);
      N->Checked = cast<hir::CastExpr>(E)->Checked;
      return N;
    }
    case hir::Expr::EK_Coerce:
      return Ctx.make<hir::CoerceExpr>(expr(cast<hir::CoerceExpr>(E)->Sub),
                                       ty(E->Ty, Loc), Loc);
    case hir::Expr::EK_Call: {
      const auto *C = cast<hir::CallExpr>(E);
      std::vector<Type *> TypeArgs;
      for (Type *A : C->TypeArgs)
        TypeArgs.push_back(ty(A, Loc));
      hir::Function *Callee = C->Callee;
      if (Callee->SlotConcept)
        if (hir::Expr *W = witnessCall(C))
          return W;
      if (Resolve && !TypeArgs.empty()) {
        Callee = Resolve(Callee, TypeArgs, Loc);
        TypeArgs.clear();
      } else if (Resolve && Callee->PanicsAtCaller && Callee->PreludeFn &&
                 Callee->Body && Callee->TypeParams.empty() &&
                 !Loc.isPrelude()) {
        // A function of the library that panics, generic or not, has a
        // copy per call of the program, whose panic is at the call.
        Callee = Resolve(Callee, {}, Loc);
      }
      calls(Callee);
      auto *N =
          Ctx.make<hir::CallExpr>(Callee, exprs(C->Args), ty(E->Ty, Loc), Loc);
      N->InUnsafe = C->InUnsafe;
      N->TypeArgs = std::move(TypeArgs);
      return N;
    }
    case hir::Expr::EK_CallIndirect: {
      const auto *C = cast<hir::CallIndirectExpr>(E);
      auto *N = Ctx.make<hir::CallIndirectExpr>(expr(C->Callee), exprs(C->Args),
                                                ty(E->Ty, Loc), Loc);
      N->InUnsafe = C->InUnsafe;
      return N;
    }
    case hir::Expr::EK_CallValue:
      return callValue(cast<hir::CallValueExpr>(E));
    case hir::Expr::EK_FnAddr: {
      const auto *A = cast<hir::FnAddrExpr>(E);
      std::vector<Type *> TypeArgs;
      for (Type *T : A->TypeArgs)
        TypeArgs.push_back(ty(T, Loc));
      hir::Function *Fn = A->Fn;
      if (Resolve && !TypeArgs.empty()) {
        Fn = Resolve(Fn, TypeArgs, Loc);
        TypeArgs.clear();
      }
      calls(Fn);
      auto *N = Ctx.make<hir::FnAddrExpr>(Fn, ty(E->Ty, Loc), Loc);
      N->TypeArgs = std::move(TypeArgs);
      return N;
    }
    case hir::Expr::EK_BlockValue: {
      const auto *BV = cast<hir::BlockValueExpr>(E);
      hir::BlockStmt *Body = block(BV->Body);
      return Ctx.make<hir::BlockValueExpr>(Body, expr(BV->Value), Loc);
    }
    case hir::Expr::EK_Select: {
      const auto *S = cast<hir::SelectExpr>(E);
      return Ctx.make<hir::SelectExpr>(expr(S->Cond), expr(S->Then),
                                       expr(S->Else), Loc);
    }
    case hir::Expr::EK_ArrayLit:
      return Ctx.make<hir::ArrayLitExpr>(
          exprs(cast<hir::ArrayLitExpr>(E)->Elements), ty(E->Ty, Loc), Loc);
    case hir::Expr::EK_ArrayRepeat:
      return Ctx.make<hir::ArrayRepeatExpr>(
          expr(cast<hir::ArrayRepeatExpr>(E)->Value), ty(E->Ty, Loc), Loc);
    case hir::Expr::EK_StructLit: {
      auto *N = Ctx.make<hir::StructLitExpr>(
          exprs(cast<hir::StructLitExpr>(E)->Fields), ty(E->Ty, Loc), Loc);
      N->Order = cast<hir::StructLitExpr>(E)->Order;
      return N;
    }
    case hir::Expr::EK_EnumLit:
      return Ctx.make<hir::EnumLitExpr>(cast<hir::EnumLitExpr>(E)->Variant,
                                        ty(E->Ty, Loc), Loc);
    case hir::Expr::EK_EnumTag:
      return Ctx.make<hir::EnumTagExpr>(expr(cast<hir::EnumTagExpr>(E)->Place),
                                        E->Ty, Loc);
    case hir::Expr::EK_EnumMake:
      return Ctx.make<hir::EnumMakeExpr>(
          cast<hir::EnumMakeExpr>(E)->Variant,
          exprs(cast<hir::EnumMakeExpr>(E)->Args), ty(E->Ty, Loc), Loc);
    case hir::Expr::EK_BoundsCheck: {
      const auto *B = cast<hir::BoundsCheckExpr>(E);
      auto *N = Ctx.make<hir::BoundsCheckExpr>(expr(B->Index), B->Extent, Loc);
      if (B->ExtentValue) {
        // A size that is not a number yet, or never will be: the type of
        // the array says why.
        auto *C = dyn_cast<ConstIntType>(Ctx.substitute(B->ExtentValue, *Map));
        if (C && C->getValue() >= 0)
          N->Extent = C->getValue();
        else
          N->ExtentValue = Ctx.substitute(B->ExtentValue, *Map);
      }
      return N;
    }
    case hir::Expr::EK_Panic:
      return Ctx.make<hir::PanicExpr>(expr(cast<hir::PanicExpr>(E)->Message),
                                      ty(E->Ty, Loc),
                                      PanicLoc.isValid() ? PanicLoc : Loc);
    case hir::Expr::EK_Math: {
      const auto *Mx = cast<hir::MathExpr>(E);
      auto *New =
          Ctx.make<hir::MathExpr>(Mx->Fn, exprs(Mx->Args), ty(E->Ty, Loc), Loc);
      New->Checked = Mx->Checked;
      return New;
    }
    case hir::Expr::EK_ArrayClone:
      return Ctx.make<hir::ArrayCloneExpr>(
          expr(cast<hir::ArrayCloneExpr>(E)->Array), Loc);
    case hir::Expr::EK_ArrayNew: {
      // In a generic over the rank, one extent marked stands for those
      // of every dimension.
      const auto *New = cast<hir::ArrayNewExpr>(E);
      Type *Ty = ty(E->Ty, Loc);
      const auto *X = New->Extents.size() == 1
                          ? dyn_cast<hir::ExtentExpr>(New->Extents[0])
                          : nullptr;
      auto *D = dyn_cast<DescriptorType>(Ty);
      if (X && X->NestDim && D && !D->getRankParam()) {
        std::vector<hir::Expr *> Extents;
        int Saved = NestDim;
        for (NestDim = 0; NestDim < int(D->getRank()); ++NestDim)
          Extents.push_back(expr(X));
        NestDim = Saved;
        return Ctx.make<hir::ArrayNewExpr>(std::move(Extents), Ty, Loc);
      }
      return Ctx.make<hir::ArrayNewExpr>(exprs(New->Extents), Ty, Loc);
    }
    case hir::Expr::EK_ViewOf:
      return Ctx.make<hir::ViewOfExpr>(expr(cast<hir::ViewOfExpr>(E)->Array),
                                       ty(E->Ty, Loc), Loc);
    case hir::Expr::EK_ViewFromRaw: {
      // As for a new array: one extent marked stands for every dimension.
      const auto *Raw = cast<hir::ViewFromRawExpr>(E);
      Type *Ty = ty(E->Ty, Loc);
      const auto *X = Raw->Extents.size() == 1
                          ? dyn_cast<hir::ExtentExpr>(Raw->Extents[0])
                          : nullptr;
      auto *D = dyn_cast<DescriptorType>(Ty);
      if (X && X->NestDim && D && !D->getRankParam()) {
        hir::Expr *Ptr = expr(Raw->Ptr);
        std::vector<hir::Expr *> Extents;
        int Saved = NestDim;
        for (NestDim = 0; NestDim < int(D->getRank()); ++NestDim)
          Extents.push_back(expr(X));
        NestDim = Saved;
        return Ctx.make<hir::ViewFromRawExpr>(Ptr, std::move(Extents),
                                              Raw->Checked, Ty, Loc);
      }
      hir::Expr *Ptr = expr(Raw->Ptr);
      auto *New = Ctx.make<hir::ViewFromRawExpr>(Ptr, exprs(Raw->Extents),
                                                 Raw->Checked, Ty, Loc);
      New->Strides = exprs(Raw->Strides);
      return New;
    }
    case hir::Expr::EK_Subview: {
      const auto *S = cast<hir::SubviewExpr>(E);
      std::vector<hir::SubviewExpr::Dim> Dims;
      for (const auto &D : S->Dims)
        Dims.push_back({D.IsRange, opt(D.Lo), opt(D.Hi), D.Loc});
      return Ctx.make<hir::SubviewExpr>(expr(S->Base), std::move(Dims),
                                        S->Checked, ty(E->Ty, Loc), Loc);
    }
    case hir::Expr::EK_Split: {
      const auto *S = cast<hir::SplitExpr>(E);
      Type *Ty = ty(E->Ty, Loc);
      auto *ST = dyn_cast<StructType>(Ty);
      const ViewType *Half = ST ? ST->getDecl()->SplitOf : nullptr;
      // The rank is known in this instance: its last dimension, or the
      // one that was written, which it may not have.
      bool Known = Half && !Half->getRankParam();
      unsigned Dim = S->LastDim && Known ? Half->getRank() - 1 : S->Dim;
      if (Known && Dim >= Half->getRank() && Invalid.empty()) {
        Invalid = "dimension " + std::to_string(Dim) +
                  " is out of bounds for '" + Half->str() + "'";
        InvalidLoc = Loc;
      }
      auto *N = Ctx.make<hir::SplitExpr>(expr(S->Base), expr(S->At), Dim,
                                         S->Checked, Ty, Loc);
      N->LastDim = S->LastDim && !Known;
      return N;
    }
    case hir::Expr::EK_Extent: {
      const auto *X = cast<hir::ExtentExpr>(E);
      if (X->NestDim && NestDim >= 0) {
        auto *Copy = Ctx.make<hir::ExtentExpr>(
            expr(X->Base), Ctx.make<hir::IntLitExpr>(NestDim, X->Dim->Ty, Loc),
            ty(E->Ty, Loc), Loc);
        Copy->What = X->What;
        return Copy;
      }
      auto *Copy = Ctx.make<hir::ExtentExpr>(expr(X->Base), opt(X->Dim),
                                             ty(E->Ty, Loc), Loc);
      Copy->What = X->What;
      Copy->NestDim = X->NestDim;
      return Copy;
    }
    }
    llvm_unreachable("unknown HIR expression");
  }

  hir::BlockStmt *block(const hir::BlockStmt *B) {
    if (!B)
      return nullptr;
    std::vector<hir::Stmt *> Stmts;
    // Once per dimension, now that the rank is known.
    if (B->PerDim) {
      Type *Rank = Ctx.substitute(B->PerDim, *Map);
      if (const auto *N = dyn_cast<ConstIntType>(Rank)) {
        int Saved = NestDim;
        for (NestDim = 0; NestDim < N->getValue(); ++NestDim)
          for (const hir::Stmt *S : B->Stmts)
            Stmts.push_back(stmt(S));
        NestDim = Saved;
        return Ctx.make<hir::BlockStmt>(std::move(Stmts), at(B->Loc));
      }
      for (const hir::Stmt *S : B->Stmts)
        Stmts.push_back(stmt(S));
      auto *Same = Ctx.make<hir::BlockStmt>(std::move(Stmts), at(B->Loc));
      Same->PerDim = Rank;
      return Same;
    }
    for (const hir::Stmt *S : B->Stmts)
      Stmts.push_back(stmt(S));
    return Ctx.make<hir::BlockStmt>(std::move(Stmts), at(B->Loc));
  }

  /// The nest of loops a loop over every dimension is for this rank: the
  /// first dimension innermost, as an array assignment visits its elements.
  hir::Stmt *nest(const hir::ForStmt *F, int64_t Rank) {
    SourceLoc Loc = at(F->Loc);
    std::vector<hir::Local *> Vars = {Locals.at(F->Var)};
    for (int64_t D = 1; D < Rank; ++D) {
      auto *L = Ctx.make<hir::Local>(*Vars[0]);
      L->Id = NextId++;
      Extra.push_back(L);
      Vars.push_back(L);
    }
    NestVars[F->Var] = Vars;
    hir::BlockStmt *Body = block(F->Body);
    hir::Stmt *Loop = nullptr;
    int Saved = NestDim;
    for (NestDim = 0; NestDim < Rank; ++NestDim) {
      auto *N = Ctx.make<hir::ForStmt>(Vars[NestDim], expr(F->Lo), expr(F->Hi),
                                       expr(F->Step), F->Inclusive, Body, Loc);
      N->Parallel = F->Parallel;
      N->HasReduce = F->HasReduce;
      // The variables of a `reduce` are those of the outermost loop.
      if (NestDim + 1 == Rank)
        for (const hir::ForStmt::Reduction &R : F->Reductions)
          N->Reductions.push_back(reduction(R));
      Loop = N;
      std::vector<hir::Stmt *> Around{Loop};
      if (F->NestStop)
        Around.push_back(Ctx.make<hir::IfStmt>(
            Ctx.make<hir::CopyExpr>(
                Ctx.make<hir::LocalExpr>(Locals.at(F->NestStop), Loc), Loc),
            Ctx.make<hir::BlockStmt>(
                std::vector<hir::Stmt *>{Ctx.make<hir::BreakStmt>(Loc)}, Loc),
            nullptr, Loc));
      Body = Ctx.make<hir::BlockStmt>(std::move(Around), Loc);
    }
    NestDim = Saved;
    return Loop;
  }

  hir::Stmt *stmt(const hir::Stmt *S) {
    SourceLoc Loc = at(S->Loc);
    switch (S->getKind()) {
    case hir::Stmt::SK_Block:
      return block(cast<hir::BlockStmt>(S));
    case hir::Stmt::SK_Let: {
      const auto *L = cast<hir::LetStmt>(S);
      // Another name of a `[[fused]]` parameter, made by the lowering.
      if (const Fusion *F = L->Init ? fusionOf(L->Init) : nullptr) {
        Locals[L->L] = F->Shape;
        Fusions[L->L] = *F;
        return Ctx.make<hir::BlockStmt>(std::vector<hir::Stmt *>{}, Loc);
      }
      return Ctx.make<hir::LetStmt>(Locals.at(L->L), opt(L->Init), Loc);
    }
    case hir::Stmt::SK_Assign: {
      const auto *A = cast<hir::AssignStmt>(S);
      auto *N = Ctx.make<hir::AssignStmt>(expr(A->Place), expr(A->Value),
                                          A->HasOp, A->Op, Loc);
      N->Checked = A->Checked;
      N->DropOld = A->DropOld;
      N->Raw = A->Raw;
      N->Reduce = A->Reduce;
      return N;
    }
    case hir::Stmt::SK_Expr:
      return Ctx.make<hir::ExprStmt>(expr(cast<hir::ExprStmt>(S)->E), Loc);
    case hir::Stmt::SK_If: {
      const auto *I = cast<hir::IfStmt>(S);
      // The arm of a `match` on a value parameter: the one of the value,
      // the others not even looked at.
      Type *On = I->OnParam ? Ctx.substitute(I->OnParam, *Map) : nullptr;
      if (const auto *V = llvm::dyn_cast_or_null<ConstIntType>(On)) {
        if (V->getValue() == I->Value)
          return block(I->Then);
        if (I->Else)
          return block(I->Else);
        return Ctx.make<hir::BlockStmt>(std::vector<hir::Stmt *>{}, Loc);
      }
      auto *If = Ctx.make<hir::IfStmt>(expr(I->Cond), block(I->Then),
                                       block(I->Else), Loc);
      If->OnParam = llvm::dyn_cast_or_null<TypeParamType>(On);
      If->Value = I->Value;
      return If;
    }
    case hir::Stmt::SK_While: {
      const auto *W = cast<hir::WhileStmt>(S);
      return Ctx.make<hir::WhileStmt>(expr(W->Cond), block(W->Body), Loc);
    }
    case hir::Stmt::SK_For: {
      const auto *F = cast<hir::ForStmt>(S);
      Type *NestRank =
          F->NestRank ? Ctx.substitute(F->NestRank, *Map) : nullptr;
      if (const auto *R = llvm::dyn_cast_or_null<ConstIntType>(NestRank))
        return nest(F, R->getValue());
      auto *N = Ctx.make<hir::ForStmt>(Locals.at(F->Var), expr(F->Lo),
                                       expr(F->Hi), expr(F->Step), F->Inclusive,
                                       block(F->Body), Loc);
      N->CheckStep = F->CheckStep;
      N->CheckRange = F->CheckRange;
      N->Parallel = F->Parallel;
      N->HasReduce = F->HasReduce;
      N->NestRank = NestRank;
      N->NestStop = F->NestStop ? Locals.at(F->NestStop) : nullptr;
      for (const hir::ForStmt::Reduction &R : F->Reductions)
        N->Reductions.push_back(reduction(R));
      return N;
    }
    case hir::Stmt::SK_Break:
      return Ctx.make<hir::BreakStmt>(Loc);
    case hir::Stmt::SK_Continue:
      return Ctx.make<hir::ContinueStmt>(Loc);
    case hir::Stmt::SK_Return:
      return Ctx.make<hir::ReturnStmt>(opt(cast<hir::ReturnStmt>(S)->Value),
                                       Loc);
    case hir::Stmt::SK_EnumUnpack: {
      const auto *U = cast<hir::EnumUnpackStmt>(S);
      std::vector<hir::Local *> Binds;
      for (hir::Local *L : U->Binds)
        Binds.push_back(L ? Locals.at(L) : nullptr);
      return Ctx.make<hir::EnumUnpackStmt>(Locals.at(U->Src), U->Variant,
                                           std::move(Binds), Loc);
    }
    case hir::Stmt::SK_Drop: {
      const auto *D = cast<hir::DropStmt>(S);
      return Ctx.make<hir::DropStmt>(Locals.at(D->L), D->IfLive, Loc);
    }
    case hir::Stmt::SK_AliasCheck: {
      const auto *A = cast<hir::AliasCheckStmt>(S);
      return Ctx.make<hir::AliasCheckStmt>(Locals.at(A->A), Locals.at(A->B),
                                           Loc);
    }
    }
    llvm_unreachable("unknown HIR statement");
  }

public:
  /// Where the panics of this instance are said to be: the call, for a
  /// function of the prelude.
  SourceLoc PanicLoc;
  /// Set when the substitution made a type the language has not.
  std::string Invalid;
  SourceLoc InvalidLoc;

  /// For constant evaluation (plan §3.10): the function of a declaration,
  /// made when first asked for, and the first witness met that is not a
  /// `const fn`, with the call that needs it.
  const std::function<hir::Function *(const FunctionDecl *)> *DeclFor = nullptr;
  std::pair<const FunctionDecl *, SourceLoc> *NotConst = nullptr;

  Cloner(ASTContext &Ctx, const TypeMap &Map, const hir::Module &M,
         const Resolver &Resolve)
      : Ctx(Ctx), Map(&Map), M(M), Resolve(Resolve) {}

  /// Gives \p To the locals and the body of \p From, which may be \p To
  /// itself.
  hir::ForStmt::Reduction reduction(const hir::ForStmt::Reduction &R) {
    hir::ForStmt::Reduction N{Locals.at(R.Var), R.Op, R.Checked};
    if (R.Neutral) {
      N.Neutral = expr(R.Neutral);
      N.Part = Locals.at(R.Part);
      N.Combine = expr(R.Combine);
    }
    return N;
  }

  /// The function being written, and what it calls of the prelude.
  hir::Function *Into = nullptr;
  void calls(hir::Function *Callee) {
    if (Into && Callee && (Callee->PreludeFn || Callee->PreludeWitness))
      Into->PreludeCalls.push_back(Callee);
  }

  void run(const hir::Function &From, hir::Function &To) {
    Into = &To;
    To.PreludeCalls.clear();
    std::vector<hir::Local *> NewLocals, NewParams;
    for (const hir::Local *L : From.Locals) {
      auto *N = Ctx.make<hir::Local>(*L);
      // The type of a variable is the type of what initializes it, which
      // is validated there, where the error is best reported.
      N->Ty = L->IsParam ? ty(L->Ty, From.Loc) : Ctx.substitute(L->Ty, *Map);
      NewLocals.push_back(N);
      Locals[L] = N;
      NextId = std::max(NextId, L->Id + 1);
    }
    for (const hir::Local *P : From.Params)
      NewParams.push_back(Locals.at(P));
    hir::BlockStmt *Body = block(From.Body);
    // A variable nothing initializes still has a type to validate.
    for (const hir::Local *L : From.Locals)
      if (!L->IsParam)
        ty(L->Ty, From.Loc);
    NewLocals.insert(NewLocals.end(), Extra.begin(), Extra.end());
    To.Locals = std::move(NewLocals);
    To.Params = std::move(NewParams);
    To.Body = Body;
  }
};

} // namespace

bool sverd::monomorphize(hir::Module &M, ASTContext &Ctx,
                         DiagnosticEngine &Diags) {
  std::vector<hir::Function *> Generics, Concrete;
  for (hir::Function *F : M.Functions)
    (F->isGeneric() ? Generics : Concrete).push_back(F);
  if (Generics.empty())
    return true;
  unsigned Before = Diags.getNumErrors();
  const TypeMap Identity;
  const Resolver Keep;

  // The definitions, once and for all: the elaboration of a copy tells
  // what is wrong with the moves and with the references of a generic
  // body, whatever its type parameters stand for.
  {
    hir::Module Scratch;
    Scratch.Name = M.Name;
    Scratch.Destructors = M.Destructors;
    // In a definition, `Box<T>` has the destructor of `Box`.
    for (const StructDecl *S : Ctx.structInstances())
      if (auto It = M.GenericDestructors.find(S->GenericOf);
          It != M.GenericDestructors.end())
        Scratch.Destructors[S] = It->second;
    Scratch.ClosureFns = M.ClosureFns;
    for (hir::Function *G : Generics) {
      if (!G->Body)
        continue;
      auto *Copy = Ctx.make<hir::Function>(*G);
      Cloner(Ctx, Identity, M, Keep).run(*G, *Copy);
      Scratch.Functions.push_back(Copy);
    }
    if (!hir::elaborate(Scratch, Ctx, Diags))
      return false;
  }

  // The instances, each made when a call first needs it.
  struct Instance {
    hir::Function *F, *Generic;
    TypeMap Map;
    unsigned Depth;
    SourceLoc PanicLoc;
  };
  std::map<std::pair<hir::Function *, std::vector<Type *>>, hir::Function *>
      Cache;
  // The instances of a function of the prelude that panics, one by call.
  std::map<std::tuple<hir::Function *, std::vector<Type *>, unsigned>,
           hir::Function *>
      ByCall;
  std::vector<Instance> Work;
  unsigned Depth = 0;
  bool Endless = false;
  const Resolver Resolve = [&](hir::Function *G,
                               const std::vector<Type *> &Args, SourceLoc Loc) {
    bool AtCaller = G->PanicsAtCaller && Loc.isValid() && !Loc.isPrelude();
    hir::Function *&Slot =
        AtCaller ? ByCall[{G, Args, Loc.Offset}] : Cache[{G, Args}];
    if (Slot)
      return Slot;
    auto *F = Ctx.make<hir::Function>(*G);
    Slot = F;
    F->TypeParams.clear();
    F->Params.clear();
    F->Locals.clear();
    F->Body = nullptr;
    // `fn f<T>(x: T) { f(Pair { a: x, b: x }) }` doubles its type at each
    // level: stopped before its name is written.
    unsigned Budget = 4096;
    for (Type *A : Args)
      if (largerThan(A, Budget)) {
        if (!Endless) {
          Diags.error(Loc, "the instantiation of '" + G->Name +
                               "' does not end: each instance needs another");
          Diags.note(G->Loc, "declared here");
        }
        Endless = true;
        return F;
      }
    // With one object per module, each object that needs the instance
    // defines it, under a name that says which types they are.
    bool Unstable = false;
    TypeMap Map;
    std::string Name = G->Name.str();
    F->Symbol += 'I';
    for (size_t I = 0; I != Args.size(); ++I) {
      Map[G->TypeParams[I]] = Args[I];
      Name += (I ? ", " : "<") + Args[I]->str();
      mangleType(Args[I], F->Symbol, M.Separate, &Unstable);
    }
    F->Link = M.Separate && !Unstable ? hir::Linkage::LinkOnce
                                      : hir::Linkage::Internal;
    F->Symbol += 'E';
    if (AtCaller) {
      F->Link = hir::Linkage::Internal;
      F->Symbol += "L" + std::to_string(ByCall.size());
    }
    F->Name = Args.empty() ? G->Name : Ctx.intern(Name + ">");
    F->Ty = cast<FunctionType>(Ctx.substitute(G->Ty, Map));
    // An argument that has no value was reported where it was made: the
    // instance would only say it again.
    for (Type *A : Args)
      if (!Ctx.findInvalidType(A).empty())
        return F;
    // `fn f<T>(x: T) { f::<[2]T>(...) }` needs an instance per level.
    if (Depth >= 64) {
      if (!Endless) {
        Diags.error(Loc, "the instantiation of '" + G->Name +
                             "' does not end: each instance needs another");
        Diags.note(G->Loc, "declared here");
      }
      Endless = true;
      return F;
    }
    Work.push_back(
        {F, G, std::move(Map), Depth + 1, AtCaller ? Loc : SourceLoc()});
    return F;
  };

  for (hir::Function *F : Concrete)
    if (F->Body)
      Cloner(Ctx, Identity, M, Resolve).run(*F, *F);
  // The destructor of a generic struct, for each of its instances: those
  // of the program, then those the instances of functions make.
  size_t Structs = 0;
  auto Destructors = [&] {
    bool Any = false;
    for (; Structs < Ctx.structInstances().size(); ++Structs) {
      const StructDecl *S = Ctx.structInstances()[Structs];
      auto It = M.GenericDestructors.find(S->GenericOf);
      if (It == M.GenericDestructors.end() ||
          llvm::any_of(S->TypeArgs, [&](Type *A) {
            return A->isDependent() || !Ctx.findInvalidType(A).empty();
          }))
        continue;
      Depth = 0;
      M.Destructors[S] = Resolve(It->second, S->TypeArgs, S->Loc);
      Any = true;
    }
    return Any;
  };
  // The lambdas of generic functions: each instance is the body of the
  // closure type of that instance.
  std::map<const hir::Function *, const StructDecl *> Lambdas;
  for (const auto &[Decl, Fn] : M.ClosureFns)
    if (Decl->isGeneric())
      Lambdas[Fn] = Decl;
  for (size_t I = 0; Destructors() || I != Work.size();) {
    for (; I != Work.size(); ++I) {
      Instance Inst = Work[I]; // Work grows meanwhile
      Depth = Inst.Depth;
      // Its body has errors, and the rest of the program is checked.
      if (!Inst.Generic->Body) {
        Concrete.push_back(Inst.F);
        continue;
      }
      if (auto It = Lambdas.find(Inst.Generic); It != Lambdas.end())
        M.ClosureFns[cast<StructType>(Ctx.substitute(It->second->Ty, Inst.Map))
                         ->getDecl()] = Inst.F;
      Cloner C(Ctx, Inst.Map, M, Resolve);
      C.PanicLoc = Inst.PanicLoc;
      C.run(*Inst.Generic, *Inst.F);
      Concrete.push_back(Inst.F);
      if (!C.Invalid.empty()) {
        Diags.error(C.InvalidLoc, C.Invalid);
        Diags.note(Inst.Generic->Loc,
                   "in the instantiation of '" + Inst.F->Name + "'");
      }
    }
  }
  // What the prelude gives the builtin types and no instance called.
  // And the functions of the prelude that nothing kept calls.
  {
    std::vector<hir::Function *> Todo;
    std::set<const hir::Function *> Kept;
    auto Keep = [&](hir::Function *F) {
      if (Kept.insert(F).second)
        Todo.push_back(F);
    };
    for (hir::Function *F : Concrete)
      if (!F->PreludeFn && !F->PreludeWitness)
        Keep(F);
    // A destructor is called by no one: it is kept for the types of the
    // values that the kept functions have.
    std::set<const Type *> Seen;
    auto Holds = [&](auto &&Self, const Type *T) -> void {
      if (!T || !Seen.insert(T).second)
        return;
      if (const auto *P = dyn_cast<PointerType>(T))
        return Self(Self, P->getPointee());
      if (const auto *R = dyn_cast<ReferenceType>(T))
        return Self(Self, R->getPointee());
      if (const auto *A = dyn_cast<ArrayType>(T))
        return Self(Self, A->getElement());
      if (const auto *D = dyn_cast<DescriptorType>(T))
        return Self(Self, D->getElement());
      if (const auto *Fn = dyn_cast<FunctionType>(T)) {
        for (const Type *P : Fn->getParams())
          Self(Self, P);
        return Self(Self, Fn->getResult());
      }
      if (const auto *S = dyn_cast<StructType>(T)) {
        if (auto It = M.Destructors.find(S->getDecl());
            It != M.Destructors.end())
          Keep(It->second);
        for (const FieldDecl *F : S->getDecl()->Fields)
          Self(Self, F->Ty);
        return;
      }
      if (const auto *E = dyn_cast<EnumType>(T))
        for (const EnumDecl::Variant &V : E->getDecl()->Variants)
          for (const Type *P : V.Payload)
            Self(Self, P);
    };
    while (!Todo.empty()) {
      hir::Function *F = Todo.back();
      Todo.pop_back();
      Holds(Holds, F->Ty);
      for (const hir::Local *L : F->Params)
        Holds(Holds, L->Ty);
      for (const hir::Local *L : F->Locals)
        Holds(Holds, L->Ty);
      for (hir::Function *C : F->PreludeCalls)
        Keep(C);
    }
    for (auto It = M.Destructors.begin(); It != M.Destructors.end();)
      It = It->second->PreludeFn && !Kept.count(It->second)
               ? M.Destructors.erase(It)
               : std::next(It);
    llvm::erase_if(Concrete, [&](const hir::Function *F) {
      return (F->PreludeWitness || F->PreludeFn) && !Kept.count(F);
    });
  }
  M.Functions = std::move(Concrete);
  return Diags.getNumErrors() == Before;
}

//===----------------------------------------------------------------------===//
// Instances for constant evaluation
//===----------------------------------------------------------------------===//

struct ConstInstances::Impl {
  ASTContext &Ctx;
  std::function<hir::Function *(const FunctionDecl *)> DeclFor;
  hir::Module M; // empty: no check, no lambda
  struct Instance {
    hir::Function *F, *Generic;
    TypeMap Map;
    unsigned Depth;
  };
  std::map<std::pair<hir::Function *, std::vector<Type *>>, hir::Function *>
      Cache;
  std::map<const hir::Function *, const hir::Function *> GenericOf;
  /// The instances whose generic has no body yet.
  std::vector<Instance> Work;
  std::set<const hir::Function *> Bound;
  unsigned Depth = 0;
  bool Endless = false;
  DiagnosticEngine *Diags = nullptr;
  Resolver Resolve;

  Impl(ASTContext &Ctx,
       std::function<hir::Function *(const FunctionDecl *)> DeclFor)
      : Ctx(Ctx), DeclFor(std::move(DeclFor)) {
    Resolve = [this](hir::Function *G, const std::vector<Type *> &Args,
                     SourceLoc Loc) {
      hir::Function *&Slot = Cache[{G, Args}];
      if (Slot)
        return Slot;
      auto *F = this->Ctx.make<hir::Function>(*G);
      Slot = F;
      GenericOf[F] = G;
      F->TypeParams.clear();
      F->Params.clear();
      F->Locals.clear();
      F->Body = nullptr;
      TypeMap Map;
      std::string Name = G->Name.str();
      for (size_t I = 0; I != Args.size(); ++I) {
        Map[G->TypeParams[I]] = Args[I];
        Name += (I ? ", " : "<") + Args[I]->str();
      }
      F->Name = this->Ctx.intern(Name + ">");
      F->Ty = cast<FunctionType>(this->Ctx.substitute(G->Ty, Map));
      unsigned Budget = 4096;
      bool Large = false;
      for (Type *A : Args)
        Large |= largerThan(A, Budget);
      if (Large || Depth >= 64) {
        if (!Endless) {
          Diags->error(Loc, "the instantiation of '" + G->Name +
                                "' does not end: each instance needs another");
          Diags->note(G->Loc, "declared here");
        }
        Endless = true;
        return F;
      }
      Work.push_back({F, G, std::move(Map), Depth + 1});
      return F;
    };
  }

  void clone(const hir::Function &From, hir::Function &To, const TypeMap &Map) {
    Cloner C(Ctx, Map, M, Resolve);
    std::pair<const FunctionDecl *, SourceLoc> NotConst{nullptr, SourceLoc()};
    C.DeclFor = &DeclFor;
    C.NotConst = &NotConst;
    C.run(From, To);
    if (NotConst.first) {
      Diags->error(NotConst.second,
                   "cannot call '" + NotConst.first->Name +
                       "' in a constant expression: it is not a 'const fn'");
      Diags->note(NotConst.first->Loc, "declared here");
      if (&From != &To)
        Diags->note(From.Loc, "in the instantiation of '" + To.Name + "'");
    }
    if (!C.Invalid.empty()) {
      Diags->error(C.InvalidLoc, C.Invalid);
      if (&From != &To)
        Diags->note(From.Loc, "in the instantiation of '" + To.Name + "'");
    }
  }
};

ConstInstances::ConstInstances(
    ASTContext &Ctx,
    std::function<hir::Function *(const FunctionDecl *)> DeclFor)
    : I(std::make_unique<Impl>(Ctx, std::move(DeclFor))) {}
ConstInstances::~ConstInstances() = default;

void ConstInstances::bind(hir::Function &F, DiagnosticEngine &Diags) {
  if (!F.Body || F.isGeneric() || !I->Bound.insert(&F).second)
    return;
  I->Diags = &Diags;
  I->Depth = 0;
  const TypeMap Identity;
  I->clone(F, F, Identity);
}

void ConstInstances::instantiate(DiagnosticEngine &Diags) {
  I->Diags = &Diags;
  // Work grows meanwhile; an instance whose generic has no body yet waits.
  for (bool Any = true; Any;) {
    Any = false;
    std::vector<Impl::Instance> Todo;
    Todo.swap(I->Work);
    for (Impl::Instance &Inst : Todo) {
      if (!Inst.Generic->Body) {
        I->Work.push_back(std::move(Inst));
        continue;
      }
      Any = true;
      I->Depth = Inst.Depth;
      I->Bound.insert(Inst.F);
      I->clone(*Inst.Generic, *Inst.F, Inst.Map);
    }
  }
}

const hir::Function *ConstInstances::genericOf(const hir::Function *F) const {
  auto It = I->GenericOf.find(F);
  return It == I->GenericOf.end() ? F : It->second;
}
