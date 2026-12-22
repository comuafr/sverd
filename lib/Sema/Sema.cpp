//===- Sema.cpp - Semantic analysis ---------------------------------------===//
//
// The entry point of the semantic analysis (`Sema::check`), integer
// constants, the checks of a function, and the names of modules and of
// the prelude.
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

//===----------------------------------------------------------------------===//
// Constant expressions
//===----------------------------------------------------------------------===//

std::optional<int64_t> Sema::evalConstInt(const Expr *E) {
  E = ignoreParens(E);
  if (const auto *N = dyn_cast<NameExpr>(E)) {
    const ConstDecl *C = N->Const;
    if (!C || C->State != ConstDecl::Evaluated || !C->Ty->isInteger() ||
        (!C->Ty->isSignedInteger() &&
         C->Value.Int > static_cast<uint64_t>(INT64_MAX)))
      return std::nullopt;
    return static_cast<int64_t>(C->Value.Int);
  }
  if (const auto *I = dyn_cast<IntLitExpr>(E)) {
    if (I->Value > static_cast<uint64_t>(INT64_MAX))
      return std::nullopt;
    return static_cast<int64_t>(I->Value);
  }
  if (const auto *U = dyn_cast<UnaryExpr>(E)) {
    auto V = evalConstInt(U->Sub);
    if (!V || U->Op != UnaryOp::Neg)
      return std::nullopt;
    return -*V;
  }
  if (const auto *B = dyn_cast<BinaryExpr>(E)) {
    auto L = evalConstInt(B->LHS), R = evalConstInt(B->RHS);
    if (!L || !R)
      return std::nullopt;
    int64_t Result;
    switch (B->Op) {
    case BinaryOp::Add:
      if (__builtin_add_overflow(*L, *R, &Result))
        return std::nullopt;
      return Result;
    case BinaryOp::Sub:
      if (__builtin_sub_overflow(*L, *R, &Result))
        return std::nullopt;
      return Result;
    case BinaryOp::Mul:
      if (__builtin_mul_overflow(*L, *R, &Result))
        return std::nullopt;
      return Result;
    case BinaryOp::Div:
      if (*R == 0 || (*L == INT64_MIN && *R == -1))
        return std::nullopt;
      return *L / *R;
    case BinaryOp::Rem:
      if (*R == 0 || (*L == INT64_MIN && *R == -1))
        return std::nullopt;
      return *L % *R;
    default:
      return std::nullopt;
    }
  }
  return std::nullopt;
}

namespace {}

//===----------------------------------------------------------------------===//
// Declarations
//===----------------------------------------------------------------------===//

void Sema::checkFunction(FunctionDecl *F) {
  if (!F->Body || F->BodyState != FunctionDecl::Unchecked)
    return;
  ModuleScope InModule(*this, F->Module);
  if (F->Unsupported) {
    // Its signature has no types to check the body against.
    F->BodyState = FunctionDecl::Checked;
    F->BodyHasErrors = true;
    return;
  }
  F->BodyState = FunctionDecl::Checking;
  preparePredicates(F);
  auto SavedTypeScope = std::move(TypeScope);
  enterGenerics(F->Generics);
  unsigned ErrorsBefore = Diags.getNumErrors();
  bool SavedErrorType = SawErrorType;
  SawErrorType = false;
  CurFn = F;
  LoopDepth = 0;
  UnsafeDepth = 0;
  if (F->IsConst) {
    for (VarDecl *P : F->Params)
      if (!P->Ty->isError() && !isConstType(P->Ty))
        Diags.error(P->Loc, "a parameter of type " + quote(P->Ty) +
                                " is not supported in a const fn");
    Type *Ret = F->Ty->getResult();
    if (!Ret->isError() && !Ret->isVoid() && !isConstType(Ret))
      Diags.error(F->Loc, "a result of type " + quote(Ret) +
                              " is not supported in a const fn");
  }
  Scopes.emplace_back();
  for (VarDecl *P : F->Params)
    Scopes.back().emplace(P->Name, P);
  checkBlock(F->Body);
  Scopes.pop_back();
  if (!F->Ty->getResult()->isVoid() && !F->Ty->getResult()->isError() &&
      !alwaysReturns(F->Body))
    Diags.error(F->Loc, "function '" + F->Name +
                            "' does not return a value on all paths");
  CurFn = nullptr;
  TypeScope = std::move(SavedTypeScope);
  // An error in the signature was reported with the declaration.
  F->BodyHasErrors = Diags.getNumErrors() != ErrorsBefore || SawErrorType ||
                     F->Ty->getResult()->isError();
  SawErrorType |= SavedErrorType;
  for (Type *P : F->Ty->getParams())
    F->BodyHasErrors |= P->isError();
  F->BodyState = FunctionDecl::Checked;
}

void Sema::swapNames(NameSet &NS) {
  std::swap(Structs, NS.Structs);
  std::swap(Enums, NS.Enums);
  std::swap(Concepts, NS.Concepts);
  std::swap(Consts, NS.Consts);
  std::swap(Functions, NS.Functions);
}

const ModuleInfo *Sema::importedModule(llvm::StringRef Name) {
  if (TypeScope.count(Name) || lookupNamedType(Name))
    return nullptr;
  if (MultiModule && CurModule)
    for (const ModuleInfo::Import &I : CurModule->Imports)
      if (I.Name == Name)
        return I.Module;
  // The library, unless the program has something of that name (D104).
  return Name == "std" ? &StdModule : nullptr;
}

void Sema::seedStd(TranslationUnit &TU) {
  StdModule.Name = "std";
  NameSet &NS = ModuleNames[&StdModule];
  for (StructDecl *S : TU.Structs)
    if (S->Loc.isPrelude())
      NS.Structs.emplace(S->Name, S);
  for (EnumDecl *E : TU.Enums)
    if (E->Loc.isPrelude())
      NS.Enums.emplace(E->Name, E);
  for (ConceptDecl *C : TU.Concepts)
    if (C->Loc.isPrelude())
      NS.Concepts.emplace(C->Name, C);
  for (ConstDecl *C : TU.Consts)
    if (C->Loc.isPrelude())
      NS.Consts.emplace(C->Name, C);
}

void Sema::seedStdFunctions() {
  NameSet &NS = ModuleNames[&StdModule];
  auto Add =
      [&](const std::map<llvm::StringRef, std::vector<FunctionDecl *>> &Fns) {
        for (const auto &[Name, Named] : Fns)
          for (FunctionDecl *F : Named)
            // The destructors are not called: `std::drop` is the one of
            // StdOnly.
            if (F->Loc.isPrelude() && !F->SlotConcept && Name != "drop" &&
                !llvm::is_contained(NS.Functions[Name], F))
              NS.Functions[Name].push_back(F);
      };
  Add(Functions);
  for (const auto &[M, Names] : ModuleNames)
    if (M != &StdModule)
      Add(Names.Functions);
  for (FunctionDecl *F : StdOnly)
    NS.Functions[F->Name].push_back(F);
  for (auto It = NS.Functions.begin(); It != NS.Functions.end();)
    It = It->second.empty() ? NS.Functions.erase(It) : std::next(It);
}

std::vector<FunctionDecl *> Sema::exportedFunctions(const ModuleInfo *M,
                                                    llvm::StringRef Name) {
  std::vector<FunctionDecl *> Result;
  auto It = ModuleNames[M].Functions.find(Name);
  if (It != ModuleNames[M].Functions.end())
    for (FunctionDecl *F : It->second)
      if (exportedBy(M, F))
        Result.push_back(F);
  return Result;
}

const ModuleInfo *Sema::homeOf(const Type *T) {
  if (const auto *S = dyn_cast<StructType>(T))
    return S->getDecl()->origin()->Module;
  if (const auto *E = dyn_cast<EnumType>(T))
    return E->getDecl()->origin()->Module;
  return nullptr;
}

/// `Plain` of the prelude (D85): the types whose every pattern of bits is
/// a value, which the library reads from bytes. Only the prelude says
/// which they are; a program that could would read a `bool` from a file.
bool Sema::isSealed(const ConceptDecl *C) const {
  return C->Loc.isPrelude() &&
         (C->Name == "Plain" || C->Name == "Float" || C->Name == "Extremes");
}

bool Sema::mayWitness(const ModuleInfo *M, const Type *X,
                      const ConceptDecl *C) const {
  return !MultiModule || !M || M == homeOf(X) || M == C->Module;
}

Type *Sema::argumentHint(Type *P) {
  if (!P->isDependent())
    return P;
  if (auto *A = dyn_cast<ArrayType>(P); A && !A->getElement()->isDependent())
    return P;
  return nullptr;
}

void Sema::noteCSkipped(SourceLoc Loc, llvm::StringRef Name) {
  if (auto It = Unit->CSkipped.find(Name.str()); It != Unit->CSkipped.end())
    Diags.note(Loc, "an imported C header declares '" + Name + "', but " +
                        It->second + ", which is not supported yet");
}

/// Where the program has functions of the name, those of the library that
/// the arguments cannot be for are left out: the call is then resolved,
/// and an error said, as if the program had the name to itself. An
/// argument tells its type when it is a variable, behind `&` or not, or a
/// literal; \p Recv is the type of the receiver of `x.f(...)`.
void Sema::prunePrelude(std::vector<FunctionDecl *> &Candidates,
                        llvm::ArrayRef<Expr *> Args, Type *Recv, bool Always) {
  auto OfLibrary = [](const FunctionDecl *F) {
    return F->Loc.isPrelude() && !F->SlotConcept;
  };
  if (!llvm::all_of(Candidates, OfLibrary))
    llvm::erase_if(Candidates, [&](const FunctionDecl *F) {
      return OfLibrary(F) && F->fuses();
    });
  if (llvm::none_of(Candidates, OfLibrary))
    return;
  // Among functions of the library alone, only what names another type of
  // the library than the first argument has goes (`push` of a `Heap` for a
  // `List`): the error is then about the one function that was meant.
  bool Nominal = !Always && llvm::all_of(Candidates, OfLibrary);
  auto Peek = [&](auto &&Self, const Expr *A) -> Type * {
    A = ignoreParens(A);
    if (A->Ty)
      return A->Ty;
    if (const auto *R = dyn_cast<AddrOfExpr>(A))
      return Self(Self, R->Sub);
    if (const auto *N = dyn_cast<NameExpr>(A))
      if (VarDecl *V = lookupVar(N->Name))
        return V->Ty;
    return nullptr;
  };
  // Whether a value of type \p A may be given for a parameter \p P: the
  // same type, or the same generic, kind for kind.
  auto Fits = [&](auto &&Self, Type *P, Type *A) -> bool {
    P = stripReferences(P);
    A = stripReferences(A);
    if (P == A || isa<TypeParamType>(P) || A->isError())
      return true;
    // A parameter of the function around is no type of the library.
    if (isa<TypeParamType>(A) || isa<AssocType>(A))
      return false;
    if (P->getKind() != A->getKind())
      return false;
    const std::vector<Type *> *PArgs = nullptr, *AArgs = nullptr;
    if (const void *G = ASTContext::instanceOf(P, PArgs))
      return G == ASTContext::instanceOf(A, AArgs);
    if (isa<StructType>(P) || isa<EnumType>(P) || isa<BuiltinType>(P))
      return false;
    return true;
  };
  size_t Offset = Recv ? 1 : 0;
  // `Option::None`, `Shape::Circle(x)`: the enum of a variant, whose type
  // is not known yet.
  auto VariantOf = [&](const Expr *A) -> const EnumDecl * {
    A = ignoreParens(A);
    if (const auto *C = dyn_cast<CallExpr>(A))
      A = ignoreParens(C->Callee);
    const auto *Path = dyn_cast<PathExpr>(A);
    if (!Path || Path->QualRepr || TypeScope.count(Path->Qualifier))
      return nullptr;
    auto It = Enums.find(Path->Qualifier);
    return It != Enums.end() && It->second->findVariant(Path->Name) >= 0
               ? It->second
               : nullptr;
  };
  if (Nominal) {
    Type *First = Recv ? Recv : Args.empty() ? nullptr : Peek(Peek, Args[0]);
    First = First ? stripReferences(First) : nullptr;
    if (!First || !(isa<StructType>(First) || isa<EnumType>(First)))
      return;
    std::vector<FunctionDecl *> Kept = Candidates;
    llvm::erase_if(Kept, [&](const FunctionDecl *F) {
      if (!F->Ty || F->Params.empty())
        return false;
      Type *P = stripReferences(F->Params[0]->Ty);
      return (isa<StructType>(P) || isa<EnumType>(P)) && !Fits(Fits, P, First);
    });
    if (!Kept.empty())
      Candidates = std::move(Kept);
    return;
  }
  llvm::erase_if(Candidates, [&](const FunctionDecl *F) {
    if (!OfLibrary(F) || !F->Ty)
      return false;
    if (F->Params.size() != Args.size() + Offset)
      return true;
    if (Recv && !Fits(Fits, F->Params[0]->Ty, Recv))
      return true;
    for (size_t I = 0; I != Args.size(); ++I) {
      Type *P = F->Params[I + Offset]->Ty;
      if (LitClass C = literalClass(Args[I]); C != LitClass::None) {
        if (!isa<TypeParamType>(stripReferences(P)) && !literalFits(C, P))
          return true;
        continue;
      }
      if (Type *A = Peek(Peek, Args[I]); A && !Fits(Fits, P, A))
        return true;
      if (const EnumDecl *E = VariantOf(Args[I])) {
        Type *S = stripReferences(P);
        const auto *ET = dyn_cast<EnumType>(S);
        if (!isa<TypeParamType>(S) &&
            !(ET && (ET->getDecl() == E || ET->getDecl()->GenericOf == E)))
          return true;
      }
    }
    return false;
  });
}

llvm::StringRef Sema::maskedName(llvm::StringRef Name) {
  return Ctx.intern(("<prelude>::" + Name).str());
}

llvm::StringRef Sema::nameAt(llvm::StringRef Name, SourceLoc At) {
  return At.isPrelude() && MaskedPrelude.count(Name) ? maskedName(Name) : Name;
}

Type *Sema::literalDefault(LitClass C) {
  return C == LitClass::Int     ? Ctx.getISize()
         : C == LitClass::Float ? Ctx.getF64()
         : StrTy                ? StrTy
                                : Ctx.getPointer(Ctx.getU8(), false);
}

bool Sema::literalFits(LitClass C, Type *T) {
  if (C == LitClass::Int)
    return T->isInteger();
  if (C == LitClass::Float)
    return T->isFloat();
  return T == StrTy || T == Ctx.getPointer(Ctx.getU8(), false);
}

bool Sema::fieldHidden(const StructDecl *S, const FieldDecl *F,
                       SourceLoc At) const {
  const ModuleInfo *Home = S->origin()->Module;
  // What a struct of the prelude keeps to itself (`str`, `String`): the
  // program reads it through its functions only.
  if (S->origin()->Loc.isPrelude())
    return !F->IsPub && !At.isPrelude();
  return MultiModule && CurModule && Home && Home != CurModule && !F->IsPub;
}

void Sema::dropHidden(std::vector<FunctionDecl *> &Fns) const {
  if (!MultiModule || !CurModule)
    return;
  llvm::erase_if(Fns, [&](const FunctionDecl *F) {
    return F->Module && F->Module != CurModule && !F->IsPub && !F->SlotConcept;
  });
}

void Sema::enterModule(const ModuleInfo *M) {
  if (!MultiModule || M == CurModule)
    return;
  swapNames(ModuleNames[CurModule]);
  swapNames(ModuleNames[M]);
  CurModule = M;
}

/// Before anything is declared: each module sees the types, the concepts
/// and the constants of the prelude, and the `pub` ones of the modules it
/// imports.
void Sema::seedImportedNames(TranslationUnit &TU) {
  for (const ModuleInfo *M : TU.Modules) {
    NameSet &NS = ModuleNames[M];
    auto Sees = [&](const ModuleInfo *Owner, bool IsPub) {
      return !Owner || (Owner != M && IsPub && M->imports(Owner));
    };
    auto Clash = [&](const ModuleInfo *A, const ModuleInfo *B,
                     llvm::StringRef Name) {
      if (!A || !B || A == B)
        return;
      for (const ModuleInfo::Import &I : M->Imports)
        if (I.Module == B)
          Diags.error(I.Loc, "'" + Name + "' is exported by '" + A->Name +
                                 "' and by '" + B->Name +
                                 "', both imported here");
    };
    for (StructDecl *S : TU.Structs)
      if (Sees(S->Module, S->IsPub))
        if (auto [It, New] = NS.Structs.emplace(S->Name, S); !New) {
          // The struct of a module comes before that of the library.
          if (It->second->Loc.isPrelude() && S->Name != "str" &&
              S->Name != "String")
            It->second = S;
          else
            Clash(It->second->Module, S->Module, S->Name);
        }
    for (EnumDecl *E : TU.Enums)
      if (Sees(E->Module, E->IsPub))
        if (auto [It, New] = NS.Enums.emplace(E->Name, E); !New)
          Clash(It->second->Module, E->Module, E->Name);
    for (ConceptDecl *C : TU.Concepts)
      if (Sees(C->Module, C->IsPub))
        if (auto [It, New] = NS.Concepts.emplace(C->Name, C); !New) {
          // The concept of a module comes before that of the prelude.
          if (It->second->Loc.isPrelude())
            It->second = C;
          else
            Clash(It->second->Module, C->Module, C->Name);
        }
    for (ConstDecl *C : TU.Consts)
      if (Sees(C->Module, C->IsPub))
        if (auto [It, New] = NS.Consts.emplace(C->Name, C); !New)
          Clash(It->second->Module, C->Module, C->Name);
  }
}

/// Once the functions are declared: each module sees those of the prelude
/// and the `pub` ones of the modules it imports, as overloads of its own.
void Sema::mergeImportedFunctions(TranslationUnit &TU) {
  const ModuleInfo *Was = CurModule;
  swapNames(ModuleNames[Was]);
  for (const ModuleInfo *M : TU.Modules) {
    NameSet &NS = ModuleNames[M];
    auto Add = [&](const ModuleInfo *From) {
      for (const auto &[Name, Fns] : ModuleNames[From].Functions)
        for (FunctionDecl *F : Fns)
          if (F->Module == From && (!From || F->IsPub)) {
            // A C function that the module declares itself and that a
            // header declares too (`printf`) is one function: one symbol.
            auto &Known = NS.Functions[Name];
            if (F->IsExternC && !F->IsFortran && !F->Body &&
                llvm::any_of(Known, [&](const FunctionDecl *K) {
                  return K->IsExternC && !K->IsFortran && !K->Body &&
                         K->Ty == F->Ty;
                }))
              continue;
            Known.push_back(F);
          }
    };
    Add(nullptr);
    for (const ModuleInfo::Import &I : M->Imports)
      if (I.Module)
        Add(I.Module);
  }
  swapNames(ModuleNames[Was]);
}

bool Sema::check(TranslationUnit &TU) {
  Unit = &TU;
  MultiModule = TU.Modules.size() > 1;
  if (MultiModule)
    seedImportedNames(TU);
  seedStd(TU);
  declareConsts(TU);
  declareEnums(TU);
  declareStructs(TU);
  declareConcepts(TU);
  declareStructWheres(TU);
  declareFunctions(TU);
  if (MultiModule)
    mergeImportedFunctions(TU);
  seedStdFunctions();
  computeMoveOnly(TU);
  MoveOnlyKnown = true;
  declareConceptImpls(TU);
  completeLateFields(TU);
  checkDestructorWheres(TU);
  for (auto [Loc, Elem] : PendingElements)
    checkElementType(Loc, Elem);
  for (auto [Loc, T] : PendingTypes)
    checkTypeValid(Loc, T);
  DeclsDone = true;
  for (PendingInstance &P : PendingInstances) {
    ModuleScope InModule(*this, P.Fn   ? P.Fn->Module
                                : P.In ? P.In->Module
                                       : P.G->Module);
    DeclFn = P.Fn;
    DeclStruct = P.In;
    checkInstanceWhere(P.Loc, P.G, P.Args);
  }
  DeclFn = nullptr;
  DeclStruct = nullptr;
  PendingInstances.clear();
  for (ConstDecl *C : TU.Consts) {
    ModuleScope InModule(*this, C->Module);
    if (lookupNamedType(C->Name))
      Diags.error(C->Loc, "'" + C->Name + "' is already the name of a type");
    else if (auto It = Functions.find(C->Name); It != Functions.end()) {
      Diags.error(C->Loc, "'" + C->Name + "' is already defined as a function");
      Diags.note(It->second[0]->Loc, "previous definition is here");
    }
    constValue(C, C->Loc);
  }
  for (FunctionDecl *F : TU.Functions)
    preparePredicates(F);
  for (StructDecl *S : TU.Structs)
    if (!S->Where.empty())
      preparePredicates(S);
  for (EnumDecl *E : TU.Enums)
    if (!E->Where.empty())
      preparePredicates(E);
  for (FunctionDecl *F : TU.Functions)
    if (Ctx.Indexing ? !F->Loc.isPrelude()
                     : Ctx.CompletionName.empty() || holdsCursor(F))
      checkFunction(F);
  // For the instances of the generics: `Pair<i32>` where the definition
  // only knew that `Pair<U>` has the functions.
  Ctx.FindWitnesses = [this](const ConceptDecl *C, Type *X) {
    std::string Why;
    SourceLoc WhyLoc;
    return satisfies(X, const_cast<ConceptDecl *>(C), Why, WhyLoc);
  };
  return !Diags.hasErrors();
}
