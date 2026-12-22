//===- SemaConst.cpp - Constants ------------------------------------------===//
//
// Compile-time evaluation (plan §3.10) and the predicates of `where`
// clauses.
//
//===----------------------------------------------------------------------===//

#include "SemaInternal.h"
#include "llvm/Support/SaveAndRestore.h"
#include <cmath>
#include <set>

using namespace sverd;
using llvm::cast;
using llvm::cast_or_null;
using llvm::dyn_cast;
using llvm::dyn_cast_or_null;
using llvm::isa;
using llvm::Twine;

Sema::Sema(ASTContext &Ctx, DiagnosticEngine &Diags)
    : Ctx(Ctx), Diags(Diags), ConstLower(new ConstLowering(Ctx)) {}
Sema::~Sema() { Ctx.FindWitnesses = nullptr; }

struct Sema::FreshContext {
  Sema &S;
  std::vector<std::map<llvm::StringRef, VarDecl *>> Scopes;
  std::vector<std::vector<std::map<llvm::StringRef, VarDecl *>>> Hidden;
  std::map<llvm::StringRef, TypeParamType *> TypeScope;
  FunctionDecl *CurFn;
  unsigned LoopDepth, UnsafeDepth, ConstExprDepth;
  bool ConstTypeReported, SawErrorType;
  std::vector<ParallelFrame> ParallelFrames;
  std::vector<std::pair<unsigned, const char *>> WholeLoops;

  explicit FreshContext(Sema &S)
      : S(S), Scopes(std::move(S.Scopes)), Hidden(std::move(S.Hidden)),
        TypeScope(std::move(S.TypeScope)), CurFn(S.CurFn),
        LoopDepth(S.LoopDepth), UnsafeDepth(S.UnsafeDepth),
        ConstExprDepth(S.ConstExprDepth),
        ConstTypeReported(S.ConstTypeReported), SawErrorType(S.SawErrorType),
        ParallelFrames(std::move(S.ParallelFrames)),
        WholeLoops(std::move(S.WholeLoops)) {
    S.ParallelFrames.clear();
    S.WholeLoops.clear();
    S.Scopes.clear();
    S.Hidden.clear();
    S.TypeScope.clear();
    S.CurFn = nullptr;
    S.LoopDepth = S.UnsafeDepth = S.ConstExprDepth = 0;
    S.ConstTypeReported = false;
  }
  ~FreshContext() {
    S.Scopes = std::move(Scopes);
    S.Hidden = std::move(Hidden);
    S.TypeScope = std::move(TypeScope);
    S.CurFn = CurFn;
    S.LoopDepth = LoopDepth;
    S.UnsafeDepth = UnsafeDepth;
    S.ConstExprDepth = ConstExprDepth;
    S.ConstTypeReported = ConstTypeReported;
    S.SawErrorType = SawErrorType;
    S.ParallelFrames = std::move(ParallelFrames);
    S.WholeLoops = std::move(WholeLoops);
  }
};

void Sema::declareConsts(TranslationUnit &TU) {
  for (ConstDecl *C : TU.Consts) {
    ModuleScope InModule(*this, C->Module);
    auto [It, Inserted] = Consts.emplace(C->Name, C);
    if (!Inserted) {
      Diags.error(C->Loc, "redefinition of constant '" + C->Name + "'");
      Diags.note(It->second->Loc, "previous definition is here");
      C->State = ConstDecl::Failed;
      C->Ty = Ctx.getError();
    }
  }
}

/// The types whose values exist at compile time: integers, floats, bools,
/// enums, and the arrays and structs made of them (plan §3.10).
bool Sema::isConstType(const Type *T) const {
  if (const auto *B = dyn_cast<BuiltinType>(T))
    return !B->isVoid();
  if (T->isEnum())
    return true;
  // In a generic `const fn`: what the parameter stands for is a type of
  // a constant expression, which the call checked.
  if (isa<TypeParamType>(T) || isa<AssocType>(T))
    return true;
  if (const auto *A = dyn_cast<ArrayType>(T))
    return isConstType(A->getElement());
  if (const auto *S = dyn_cast<StructType>(T)) {
    if (T->isMoveOnly())
      return false;
    for (const FieldDecl *F : S->getDecl()->Fields)
      if (!F->Ty || !isConstType(F->Ty))
        return false;
    return true;
  }
  return false;
}

void Sema::requireConstCallee(SourceLoc Loc, const FunctionDecl *Target) {
  if (!inConst() || Target->IsConst)
    return;
  // What a concept requires is a `const fn` when the concept says so, and
  // then so is the witness of every type (D65).
  if (Target->SlotConcept) {
    const FunctionDecl *R =
        Target->SlotConcept->Requirements[Target->SlotIndex];
    Diags.error(Loc, "cannot call '" + Target->Name + "' in " + constContext() +
                         ": '" + Target->SlotConcept->Name +
                         "' does not require it as a 'const fn'");
    if (R->Loc.isValid())
      Diags.note(R->Loc, "the requirement is here");
    return;
  }
  Diags.error(Loc, "cannot call '" + Target->Name + "' in " + constContext() +
                       ": it is not a 'const fn'");
  Diags.note(Target->Loc, "declared here");
}

/// While the declarations are made, `sizeof(T)` or `is_copy<T>` in the
/// type of a field or of a parameter needs the layout of \p T: the fields
/// of its structs are resolved now, whatever the order of the file, and
/// whether each is move-only is told from its destructor and its fields.
/// False, an error being reported, when a type needs its own layout.
bool Sema::layoutKnown(Type *T, SourceLoc Loc) {
  if (auto *A = dyn_cast<ArrayType>(T))
    return layoutKnown(A->getElement(), Loc);
  TypeDecl *D = nullptr;
  if (auto *ST = dyn_cast<StructType>(T))
    D = ST->getDecl();
  else if (auto *ET = dyn_cast<EnumType>(T))
    D = ET->getDecl();
  if (!D)
    return true;
  auto *S = D->IsEnum ? nullptr : static_cast<StructDecl *>(D);
  auto *E = D->IsEnum ? static_cast<EnumDecl *>(D) : nullptr;
  TypeDecl *G = S ? static_cast<TypeDecl *>(S->GenericOf)
                  : static_cast<TypeDecl *>(E->GenericOf);
  TypeDecl *Own = G ? G : D;
  if (Own->Lay == TypeDecl::LayResolving) {
    Diags.error(Loc, Twine("the layout of ") + Own->kind() + " '" + Own->Name +
                         "' depends on itself");
    return false;
  }
  if (Own->LateFields || Own->Unsupported) {
    Diags.error(Loc, Twine("the layout of ") + Own->kind() + " '" + Own->Name +
                         "' in a declaration is not supported yet: a field "
                         "of an associated type is known later");
    return false;
  }
  if (Own->Lay == TypeDecl::LayPending) {
    FreshContext Fresh(*this);
    llvm::SaveAndRestore SavedFn(DeclFn, static_cast<FunctionDecl *>(nullptr));
    llvm::SaveAndRestore SavedIn(DeclStruct, static_cast<TypeDecl *>(nullptr));
    if (Own->IsEnum)
      resolvePayloads(static_cast<EnumDecl *>(Own));
    else
      resolveFields(static_cast<StructDecl *>(Own));
  }
  // An instance gets its fields from those of its generic.
  if (G) {
    if (S)
      S->GenericOf->FieldsResolved = true;
    else
      E->GenericOf->PayloadsResolved = true;
    Ctx.completeInstances();
  }
  bool MoveOnly = false;
  if (S) {
    for (FieldDecl *F : S->Fields) {
      if (!F->Ty || !layoutKnown(F->Ty, Loc))
        return false;
      MoveOnly |= F->Ty->isMoveOnly();
    }
    // The destructor, by how it is written when the functions are not
    // declared yet: `fn drop(x: &mut S)` in the module of the struct.
    const StructDecl *O = S->origin();
    MoveOnly |= O->Drop != nullptr;
    for (const FunctionDecl *F : Unit->Functions) {
      if (F->Name != "drop" || F->ImplOf || F->Params.size() != 1 ||
          F->Module != O->Module)
        continue;
      const TypeRepr *R = F->Params[0]->TyRepr;
      MoveOnly |= R && R->K == TypeRepr::Reference && R->Inner &&
                  (R->Inner->K == TypeRepr::Named ||
                   R->Inner->K == TypeRepr::Instance) &&
                  R->Inner->Name == O->Name;
    }
    S->IsMoveOnly |= MoveOnly;
  } else {
    for (const EnumDecl::Variant &V : E->Variants)
      for (Type *P : V.Payload) {
        if (!layoutKnown(P, Loc))
          return false;
        MoveOnly |= P->isMoveOnly();
      }
    E->IsMoveOnly |= MoveOnly;
  }
  return true;
}

/// Makes sure \p C has its type and its value; false if it cannot, an
/// error being reported, here or before. \p Use is where it is needed.
bool Sema::constValue(ConstDecl *C, SourceLoc Use) {
  switch (C->State) {
  case ConstDecl::Evaluated:
    return true;
  case ConstDecl::Failed:
    return false;
  case ConstDecl::Evaluating:
    Diags.error(Use,
                "the value of constant '" + C->Name + "' depends on itself");
    return false;
  case ConstDecl::Unevaluated:
    break;
  }
  if (!DeclsDone && !isSimpleConstExpr(C->Init)) {
    Diags.error(Use, "using constant '" + C->Name +
                         "' in the type of a field or of a parameter is not "
                         "supported yet: its value is not made of literals, "
                         "constants and operators only");
    Diags.note(C->Loc, "declared here");
    return false;
  }
  // The initializer sees the constants and the functions, not the locals
  // of the function that happens to need it first.
  if (ConstDepth >= 1000) {
    Diags.error(Use, "the constants depend on each other too deeply for the "
                     "compiler: declare '" +
                         C->Name + "' after what it uses");
    return false;
  }
  llvm::SaveAndRestore Deeper(ConstDepth, ConstDepth + 1);
  FreshContext Fresh(*this);
  ModuleScope InModule(*this, C->Module);
  C->State = ConstDecl::Evaluating;
  C->Ty = resolveType(C->TyRepr);
  if (!C->Ty->isError() && !isConstType(C->Ty)) {
    Diags.error(C->TyRepr->Loc,
                "a constant of type " + quote(C->Ty) + " is not supported");
    C->Ty = Ctx.getError();
  }
  std::optional<ConstValue> V;
  if (!C->Ty->isError())
    V = evalConst(C->Init, C->Ty);
  if (V)
    C->Value = std::move(*V);
  C->State = V ? ConstDecl::Evaluated : ConstDecl::Failed;
  return V.has_value();
}

/// The value of the constant expression \p E, of type \p Ty; nullopt if
/// it has none, an error being reported, here or before.
std::optional<ConstValue> Sema::evalConst(Expr *E, Type *Ty) {
  if (!DeclsDone && !isSimpleConstExpr(E)) {
    Diags.error(E->Loc, "in the type of a field or of a parameter, a "
                        "constant expression that is not made of literals, "
                        "constants and operators only is not supported yet");
    SawErrorType = true;
    return std::nullopt;
  }
  bool SavedErrorType = SawErrorType;
  llvm::SaveAndRestore Early(EarlyConst, !DeclsDone);
  hir::Function *F = lowerConstExpr(E, Ty);
  std::optional<ConstValue> V;
  if (F)
    V = runConst(F, E->Loc, nullptr);
  // Until a value comes out, whatever needs it is in error too.
  SawErrorType = !V || SavedErrorType;
  return V;
}

/// Checks the constant expression \p E against \p Ty and lowers it, with
/// the `const fn` it calls; null if it has errors, reported here or before.
hir::Function *Sema::lowerConstExpr(Expr *E, Type *Ty) {
  unsigned ErrorsBefore = Diags.getNumErrors();
  bool SavedReported = ConstTypeReported, SavedErrorType = SawErrorType;
  ConstTypeReported = SawErrorType = false;
  ++ConstExprDepth;
  bool Ok = expectType(E, Ty);
  --ConstExprDepth;
  Ok &= !SawErrorType && Diags.getNumErrors() == ErrorsBefore;
  ConstTypeReported = SavedReported;
  SawErrorType |= SavedErrorType;
  if (!Ok) {
    SawErrorType = true;
    return nullptr;
  }

  hir::Function *F = ConstLower->expression(E);
  // The instances of the generic functions it calls may need functions of
  // their own: what a type gives a concept.
  do {
    while (const FunctionDecl *Pending = ConstLower->nextPending()) {
      auto *FD = const_cast<FunctionDecl *>(Pending);
      if (FD->BodyState == FunctionDecl::Unchecked) {
        FreshContext Fresh(*this);
        checkFunction(FD);
      }
      if (FD->BodyState == FunctionDecl::Checking)
        ConstLower->defer(FD);
      else if (!FD->BodyHasErrors)
        ConstLower->lowerBody(FD);
    }
    unsigned Before = Diags.getNumErrors();
    bool More = ConstLower->instantiate(F, Diags);
    if (Diags.getNumErrors() != Before)
      Diags.note(E->Loc, "needed by this constant expression");
    if (!More)
      break;
  } while (true);
  if (Diags.getNumErrors() != ErrorsBefore) {
    SawErrorType = true;
    return nullptr;
  }
  return F;
}

/// The value \p F computes, \p Values being those of the value parameters
/// it mentions; nullopt if it has none, an error being reported, here or
/// before.
std::optional<ConstValue> Sema::runConst(hir::Function *F, SourceLoc Loc,
                                         const TypeMap *Values) {
  const hir::Function *Blocked = nullptr;
  std::optional<ConstValue> V = hir::evaluate(*F, Diags, Blocked, Values, &Ctx);
  if (Blocked) {
    // With errors in its body, enough is said already.
    const FunctionDecl *FD = ConstLower->declOf(Blocked);
    if (FD->BodyState == FunctionDecl::Checking) {
      Diags.error(Loc, "this constant expression calls '" + FD->Name +
                           "', whose body is still being checked: the "
                           "body depends on it");
      Diags.note(FD->Loc, "declared here");
    }
    return std::nullopt;
  }
  return V;
}

/// Checks the conditions of the `where` clause of \p F, once: each is a
/// `bool` constant expression on its value parameters (plan §3.9).
void Sema::preparePredicates(FunctionDecl *F) {
  if (F->PredicatesDone || !F->isGeneric() || F->Unsupported)
    return;
  F->PredicatesDone = true;
  FreshContext Fresh(*this);
  ModuleScope InModule(*this, F->Module);
  prepareWhere(F->Generics, F->Where);
}

void Sema::preparePredicates(ConceptImplDecl *I) {
  if (I->PredicatesDone || !I->isGeneric())
    return;
  I->PredicatesDone = true;
  FreshContext Fresh(*this);
  ModuleScope InModule(*this, I->Module);
  prepareWhere(I->Generics, I->Where);
}

void Sema::preparePredicates(TypeDecl *S) {
  if (S->PredicatesDone || !S->isGeneric() || S->Unsupported)
    return;
  S->PredicatesDone = true;
  FreshContext Fresh(*this);
  ModuleScope InModule(*this, S->Module);
  prepareWhere(S->Generics, S->Where);
}

void Sema::prepareWhere(const std::vector<GenericParam> &Generics,
                        std::vector<WherePredicate> &Where) {
  enterGenerics(Generics);
  for (WherePredicate &W : Where) {
    if (!W.Cond)
      continue;
    // What the plan has and the compiler has not yet.
    llvm::StringRef Later;
    auto Scan = [&](auto &&Self, const Expr *E) -> void {
      if (const auto *N = dyn_cast<NameExpr>(E)) {
        if (Later.empty() && TypeScope.count(N->Name) &&
            !TypeScope[N->Name]->isValueParam())
          Later = N->Name;
      } else if (isa<TypeQueryExpr>(E)) {
        W.OnTypes = true;
      } else if (const auto *P = dyn_cast<ParenExpr>(E)) {
        Self(Self, P->Sub);
      } else if (const auto *U = dyn_cast<UnaryExpr>(E)) {
        Self(Self, U->Sub);
      } else if (const auto *B = dyn_cast<BinaryExpr>(E)) {
        Self(Self, B->LHS);
        Self(Self, B->RHS);
      } else if (const auto *C = dyn_cast<CallExpr>(E)) {
        // `size::<T>() > 4`: a generic `const fn` asks of the type too.
        if (const auto *N = dyn_cast<NameExpr>(C->Callee))
          W.OnTypes |= !N->TypeArgs.empty();
        else if (const auto *P = dyn_cast<PathExpr>(C->Callee))
          W.OnTypes |= !P->TypeArgs.empty() || P->QualRepr;
        else
          Self(Self, C->Callee);
        for (const Expr *A : C->Args)
          Self(Self, A);
      }
    };
    Scan(Scan, W.Cond);
    if (!Later.empty()) {
      Diags.error(W.Loc, "the type '" + Later +
                             "' is not a value: a condition asks of a type "
                             "with 'sizeof(" +
                             Later + ")' or 'is_copy<" + Later + ">'");
      continue;
    }
    W.CondFn = lowerConstExpr(W.Cond, Ctx.getBool());
  }
  TypeScope.clear();
}

/// Whether the condition \p Theirs of a callee, its parameters standing
/// for what \p Map says, is the condition \p Ours of the generic being
/// checked: the same operators and functions on the same values.
bool Sema::samePredicate(const Expr *Theirs, const Expr *Ours,
                         const TypeMap &Map, const TypeMap *OursMap) {
  Theirs = ignoreParens(Theirs);
  Ours = ignoreParens(Ours);
  if (Theirs->Ty && Theirs->Ty->isInteger() && !isa<CallExpr>(Theirs))
    if (Type *A = symbolicValue(Theirs)) {
      Type *B = symbolicValue(Ours);
      if (B && OursMap)
        B = Ctx.substitute(B, *OursMap);
      return B && Ctx.substitute(A, Map) == B;
    }
  if (Theirs->getKind() != Ours->getKind())
    return false;
  if (const auto *B = dyn_cast<BinaryExpr>(Theirs)) {
    const auto *O = cast<BinaryExpr>(Ours);
    return B->Op == O->Op && !B->OpTarget && !O->OpTarget &&
           samePredicate(B->LHS, O->LHS, Map, OursMap) &&
           samePredicate(B->RHS, O->RHS, Map, OursMap);
  }
  if (const auto *U = dyn_cast<UnaryExpr>(Theirs)) {
    const auto *O = cast<UnaryExpr>(Ours);
    return U->Op == O->Op && !U->OpTarget && !O->OpTarget &&
           samePredicate(U->Sub, O->Sub, Map, OursMap);
  }
  if (const auto *L = dyn_cast<BoolLitExpr>(Theirs))
    return L->Value == cast<BoolLitExpr>(Ours)->Value;
  if (const auto *Q = dyn_cast<TypeQueryExpr>(Theirs)) {
    const auto *O = cast<TypeQueryExpr>(Ours);
    if (Q->Q != O->Q || !Q->Of || !O->Of)
      return false;
    return Ctx.substitute(Q->Of, Map) ==
           (OursMap ? Ctx.substitute(O->Of, *OursMap) : O->Of);
  }
  if (const auto *C = dyn_cast<CallExpr>(Theirs)) {
    const auto *O = cast<CallExpr>(Ours);
    if (!C->Target || C->Target != O->Target ||
        C->TypeArgs.size() != O->TypeArgs.size() ||
        C->Args.size() != O->Args.size())
      return false;
    // The same generic function for the same types.
    for (size_t I = 0; I != C->TypeArgs.size(); ++I)
      if (Ctx.substitute(C->TypeArgs[I], Map) !=
          (OursMap ? Ctx.substitute(O->TypeArgs[I], *OursMap) : O->TypeArgs[I]))
        return false;
    for (size_t I = 0; I != C->Args.size(); ++I)
      if (!samePredicate(C->Args[I], O->Args[I], Map, OursMap))
        return false;
    return true;
  }
  return false;
}

/// Whether the condition \p Theirs, its parameters standing for what
/// \p Map says, is one of those known here: of the `where` clause of the
/// function around, of the struct whose impl it belongs to, or of the
/// struct being declared.
bool Sema::predicateStated(const Expr *Theirs, const TypeMap &Map) {
  FunctionDecl *Fn = CurFn ? CurFn : DeclFn;
  if (Fn) {
    preparePredicates(Fn);
    for (const WherePredicate &Mine : Fn->Where)
      if (Mine.Cond && Mine.CondFn && samePredicate(Theirs, Mine.Cond, Map))
        return true;
    // A value of the struct exists only where its conditions hold: in a
    // function of its impl, and in its destructor.
    Type *Of = Fn->ImplTy;
    if (Fn->IsDestructor && !Fn->Params.empty() && Fn->Params[0]->Ty)
      if (auto *R = dyn_cast<ReferenceType>(Fn->Params[0]->Ty))
        Of = R->getPointee();
    if (auto *ST = dyn_cast_or_null<StructType>(Of)) {
      const StructDecl *Inst = ST->getDecl();
      auto *G = const_cast<StructDecl *>(Inst->origin());
      if (G->isGeneric() && !G->Where.empty()) {
        preparePredicates(G);
        TypeMap Mine;
        for (size_t I = 0; I != G->Generics.size(); ++I)
          Mine[G->Generics[I].Ty] = Inst->TypeArgs[I];
        for (const WherePredicate &W : G->Where)
          if (W.Cond && W.CondFn && samePredicate(Theirs, W.Cond, Map, &Mine))
            return true;
      }
    }
  }
  if (DeclStruct && !CurFn) {
    preparePredicates(DeclStruct);
    for (const WherePredicate &W : DeclStruct->Where)
      if (W.Cond && W.CondFn && samePredicate(Theirs, W.Cond, Map))
        return true;
  }
  return false;
}

ConceptDecl *Sema::findConcept(llvm::StringRef Name, SourceLoc From) {
  if (From.isPrelude())
    if (auto It = PreludeConcepts.find(Name); It != PreludeConcepts.end())
      return It->second;
  auto It = Concepts.find(Name);
  return It == Concepts.end() ? nullptr : It->second;
}

/// The concept a constraint or an impl names: `Numeric`, or `Mul<V>` for
/// a concept of several parameters, the first being the type constrained
/// (D67). \p First is the number of arguments written before the others
/// (`impl Mul<Mat, Vec>`: one). Null when it is none, said unless \p Quiet.
ConceptDecl *Sema::conceptNamed(const TypeRepr *R, size_t First, bool Quiet) {
  if (Ctx.isCompletion(R->Name))
    completeConcept();
  if (Ctx.isQueried(R->Loc))
    if (const ConceptDecl *C = findConcept(R->Name, R->Loc))
      noteConcept(C);
  auto Error = [&](SourceLoc Loc, const Twine &Msg) {
    if (!Quiet)
      Diags.error(Loc, Msg);
  };
  ConceptDecl *Named = findConcept(R->Name, R->Loc);
  if (!Named) {
    Error(R->Loc, "unknown concept '" + R->Name + "'");
    return nullptr;
  }
  if (Named->Unsupported || Named->Generics.empty())
    return Named;
  size_t Given = R->Args.size() < First ? 0 : R->Args.size() - First;
  size_t Asked = Named->Generics.size() - 1;
  if (Given != Asked) {
    std::string Shape = Named->Name.str() + "<";
    for (size_t I = 1; I != Named->Generics.size(); ++I)
      Shape += (I > 1 ? ", " : "") + Named->Generics[I].Name.str();
    Error(R->Loc, Asked ? "the concept '" + Named->Name + "' takes " +
                              Twine(Asked) +
                              (Asked == 1 ? " argument" : " arguments") +
                              " with the type it constrains: '" + Shape + ">'"
                        : "the concept '" + Named->Name +
                              "' takes no argument: it constrains one type");
    return nullptr;
  }
  if (!Asked)
    return Named;
  if (!Named->Declared) {
    Diags.error(R->Loc, "a concept of several parameters in the declaration "
                        "of a concept is not supported yet");
    return nullptr;
  }
  std::vector<Type *> Args;
  for (size_t I = 0; I != Asked; ++I) {
    const GenericParam &P = Named->Generics[I + 1];
    Type *A = resolveGenericArg(R->Args[First + I]);
    if (A->isError())
      return nullptr;
    if (A->isValue() && P.isValue() &&
        !checkArgKind(R->Args[First + I]->Loc, P, A, !Quiet))
      return nullptr;
    if (A->isValue() != P.isValue()) {
      Error(R->Args[First + I]->Loc,
            "'" + P.Name + "' of '" + Named->Name + "' is a " +
                (P.isValue() ? "value" : "type") + ", and this is a " +
                (A->isValue() ? "value" : "type"));
      return nullptr;
    }
    Args.push_back(A);
  }
  return Ctx.getConceptInstance(Named, std::move(Args));
}

/// Whether \p X satisfies \p C once the arguments of the concept are
/// those \p Map gives: `M: Mul<V>` asked of the types of a call.
bool Sema::satisfies(Type *X, ConceptDecl *C, const TypeMap &Map,
                     std::string &Why, SourceLoc &WhyLoc) {
  return satisfies(X, Ctx.substituteConcept(C, Map), Why, WhyLoc);
}

/// The constraints of a `where` clause that is not that of a function (of
/// a struct, of the impl of a concept): what each gives to its parameter
/// (plan §3.9). The conditions are left alone.
void Sema::bindWhere(std::vector<GenericParam> &Generics,
                     std::vector<WherePredicate> &Where, llvm::StringRef Owner,
                     const char *What, bool Quiet) {
  bool OnType =
      llvm::StringRef(What) == "a struct" || llvm::StringRef(What) == "an enum";
  auto Error = [&](SourceLoc Loc, const Twine &Msg) {
    if (!Quiet)
      Diags.error(Loc, Msg);
  };
  for (WherePredicate &W : Where) {
    if (W.Cond)
      continue;
    GenericParam *GP = nullptr;
    for (GenericParam &P : Generics)
      if (P.Name == W.Param)
        GP = &P;
    if (!GP || GP->isValue()) {
      Error(W.Loc, "'" + W.Param + "' is not a type parameter of " + Owner);
      continue;
    }
    if (W.Bound->K == TypeRepr::Named && W.Bound->Name == "Copy" &&
        !lookupNamedType("Copy")) {
      if (GP->Ty->isCopy())
        Error(W.Loc, "'" + W.Param + "' already has the 'Copy' constraint");
      GP->Ty->setCopy();
      GP->CopyLoc = W.Loc;
      continue;
    }
    if (W.Bound->K != TypeRepr::Named && W.Bound->K != TypeRepr::Instance) {
      if (W.Bound->K == TypeRepr::Function && OnType) {
        // `struct Op<F> where F: fn(f64) -> f64`: checked at each instance,
        // and how a value of the type is called in the `impl` of the type.
        Type *Bound = resolveType(W.Bound);
        if (Bound->isError())
          continue;
        if (Env.callable(GP->Ty)) {
          Error(W.Loc, "'" + W.Param + "' already has a 'fn' constraint");
          continue;
        }
        Env.setCallable(GP->Ty, cast<FunctionType>(Bound));
        GP->ConstraintLoc = W.Loc;
      } else if (W.Bound->K == TypeRepr::Function)
        Diags.error(W.Bound->Loc, Twine("a 'fn' constraint on ") + What +
                                      " is not supported yet");
      else
        Error(W.Bound->Loc, "a constraint is a concept, 'Copy' or 'fn(...)'");
      continue;
    }
    ConceptDecl *Named = conceptNamed(W.Bound, 0, Quiet);
    if (!Named)
      continue;
    if (Named->Unsupported)
      continue;
    bool Again = false;
    for (const ConstraintEnv::Bound &B : Env.concepts(GP->Ty))
      Again |= B.Concept == Named;
    if (Again) {
      Error(W.Loc, "'" + W.Param + "' already has the '" + W.Bound->Name +
                       "' constraint");
      continue;
    }
    bindConcept(*GP, Named, W.Loc);
  }
}

void Sema::declareStructWheres(TranslationUnit &TU) {
  for (StructDecl *S : TU.Structs) {
    if (!S->isGeneric() || S->Unsupported || S->Where.empty() ||
        !S->Generics[0].Ty)
      continue;
    ModuleScope InModule(*this, S->Module);
    // `where M: Mul<V>` names the other parameters.
    enterGenerics(S->Generics);
    bindWhere(S->Generics, S->Where, ("'" + S->Name + "'").str(), "a struct",
              false);
    TypeScope.clear();
  }
  for (StructDecl *S : TU.Structs)
    if (S->LateFields)
      resolveFields(S);
  for (EnumDecl *E : TU.Enums) {
    if (!E->isGeneric() || E->Unsupported || E->Where.empty() ||
        !E->Generics[0].Ty)
      continue;
    ModuleScope InModule(*this, E->Module);
    enterGenerics(E->Generics);
    bindWhere(E->Generics, E->Where, ("'" + E->Name + "'").str(), "an enum",
              false);
    TypeScope.clear();
  }
  for (EnumDecl *E : TU.Enums)
    if (E->LateFields)
      resolvePayloads(E);
}

/// The `where` clause of the generic struct \p G for the instance named at
/// \p Loc with \p Args: checked like that of a function at a call. With
/// the parameters of the declaration around for arguments, that
/// declaration must say the same.
bool Sema::checkInstanceWhere(SourceLoc Loc, TypeDecl *G,
                              const std::vector<Type *> &Args) {
  if (G->Where.empty() || G->Unsupported)
    return true;
  if (!DeclsDone) {
    PendingInstances.push_back({Loc, G, Args, DeclFn, DeclStruct});
    return true;
  }
  TypeMap Map;
  bool Known = true, TypesKnown = true;
  std::string Values, Types;
  for (size_t I = 0; I != Args.size(); ++I) {
    if (Args[I]->isError())
      return true;
    Map[G->Generics[I].Ty] = Args[I];
    if (G->Generics[I].isValue()) {
      Known &= isa<ConstIntType>(Args[I]);
      Values += (Values.empty() ? "" : ", ") + G->Generics[I].Name.str() +
                " = " + Args[I]->str();
    } else {
      TypesKnown &= !Args[I]->isDependent();
      Types += (Types.empty() ? "" : ", ") + G->Generics[I].Name.str() + " = " +
               Args[I]->str();
    }
  }
  for (size_t I = 0; I != Args.size(); ++I) {
    const GenericParam &P = G->Generics[I];
    if (P.isValue())
      continue;
    if (P.Ty->isCopy() && Args[I]->isMoveOnly()) {
      Diags.error(Loc, quote(Args[I]) + " does not satisfy '" + P.Name +
                           ": Copy', which " + G->kind() + " '" + G->Name +
                           "' requires");
      Diags.note(P.CopyLoc, "the constraint is here");
      return false;
    }
    if (FunctionType *Wanted = Env.callable(P.Ty)) {
      auto *Sig = cast<FunctionType>(Ctx.substitute(Wanted, Map));
      if (!isCallableAs(Args[I], Sig)) {
        Diags.error(Loc, quote(Args[I]) + " does not satisfy '" + P.Name +
                             ": " + Sig->str() + "', which " + G->kind() +
                             " '" + G->Name + "' requires");
        Diags.note(P.ConstraintLoc, "the constraint is here");
        if (auto *S = dyn_cast<StructType>(Args[I]))
          if (const LambdaExpr *L = S->getDecl()->ClosureOf)
            Diags.note(L->Loc, "the lambda is a " + quote(L->Fn->Ty));
        return false;
      }
    }
    for (const ConstraintEnv::Bound &B : Env.concepts(P.Ty)) {
      std::string Why;
      SourceLoc WhyLoc = Loc;
      if (satisfies(Args[I], B.Concept,
                    ASTContext::makeTypeMap(G->Generics, Args), Why, WhyLoc))
        continue;
      Diags.error(Loc, quote(Args[I]) + " does not satisfy '" + P.Name + ": " +
                           B.Concept->str() + "', which " + G->kind() + " '" +
                           G->Name + "' requires");
      Diags.note(B.Loc, "the constraint is here");
      Diags.note(WhyLoc, Why);
      return false;
    }
  }
  preparePredicates(G);
  for (const WherePredicate &W : G->Where) {
    if (!W.Cond || !W.CondFn)
      continue;
    if (W.OnTypes && Values.find(Types) == std::string::npos)
      Values += (Values.empty() ? "" : ", ") + Types;
    if (Known && (TypesKnown || !W.OnTypes)) {
      auto V = runConst(W.CondFn, Loc, &Map);
      if (V && V->Int)
        continue;
      if (V) {
        Diags.error(
            Loc, Twine("this instance of ") + G->kind() + " '" + G->Name +
                     "' does not satisfy its 'where' clause, with " + Values);
        Diags.note(W.Loc, "the condition that does not hold is here");
      } else {
        Diags.note(Loc, Twine("in the 'where' clause of this instance of ") +
                            G->kind() + " '" + G->Name + "', with " + Values);
      }
      return false;
    }
    if (predicateStated(W.Cond, Map))
      continue;
    Diags.error(Loc, Twine("nothing tells here that the 'where' clause of ") +
                         G->kind() + " '" + G->Name + "' holds, with " +
                         Values +
                         ": the same condition must be in the 'where' "
                         "clause of the declaration around");
    Diags.note(W.Loc, "the condition is here");
    return false;
  }
  return true;
}

/// The conditions of the `where` clause of \p F for the call at \p Loc,
/// whose arguments \p D gives. With numbers for the value parameters, each is
/// computed. With the parameters of the generic around, nothing is known
/// of them but its own conditions: one of them must be the same.
bool Sema::checkPredicates(SourceLoc Loc, FunctionDecl *F, const Deduction &D,
                           bool Diagnose) {
  preparePredicates(F);
  TypeMap Map = D.map();
  bool Known = true;
  std::string Values, Types;
  for (size_t I = 0; I != D.Params.size(); ++I)
    if (D.Params[I]->isValueParam()) {
      Known &= isa<ConstIntType>(D.Bound[I]);
      Values += (Values.empty() ? "" : ", ") + D.Params[I]->getName().str() +
                " = " + D.Bound[I]->str();
    }
  bool TypesKnown = true;
  for (size_t I = 0; I != D.Params.size(); ++I)
    if (!D.Params[I]->isValueParam()) {
      TypesKnown &= !D.Bound[I]->isDependent();
      Types += (Types.empty() ? "" : ", ") + D.Params[I]->getName().str() +
               " = " + D.Bound[I]->str();
    }
  for (const WherePredicate &W : F->Where) {
    if (!W.Cond || !W.CondFn)
      continue;
    if (W.OnTypes && Values.find(Types) == std::string::npos)
      Values += (Values.empty() ? "" : ", ") + Types;
    if (Known && (TypesKnown || !W.OnTypes)) {
      auto V = runConst(W.CondFn, Loc, &Map);
      if (V && V->Int)
        continue;
      if (V && Diagnose) {
        Diags.error(Loc, "this call of '" + F->Name +
                             "' does not satisfy its 'where' clause, with " +
                             Values);
        Diags.note(W.Loc, "the condition that does not hold is here");
      } else if (!V) {
        Diags.note(Loc, "in the 'where' clause of this call of '" + F->Name +
                            "', with " + Values);
      }
      return false;
    }
    if (predicateStated(W.Cond, Map))
      continue;
    if (Diagnose) {
      Diags.error(Loc, "nothing tells here that the 'where' clause of '" +
                           F->Name + "' holds, with " + Values +
                           ": the same condition must be in the 'where' "
                           "clause of the function around");
      Diags.note(W.Loc, "the condition is here");
    }
    return false;
  }
  return true;
}

/// The value of \p E, a constant expression of type `isize`: the size of
/// an array, a rank.
std::optional<int64_t> Sema::evalConstISize(Expr *E) {
  // The usual case, without the interpreter.
  if (auto *I = dyn_cast<IntLitExpr>(ignoreParens(E));
      I && I->Suffix.empty() && I->Value <= static_cast<uint64_t>(INT64_MAX)) {
    I->Ty = E->Ty = Ctx.getISize();
    return static_cast<int64_t>(I->Value);
  }
  auto V = evalConst(E, Ctx.getISize());
  if (!V)
    return std::nullopt;
  return static_cast<int64_t>(V->Int);
}
