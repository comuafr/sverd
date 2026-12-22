//===- SemaDecl.cpp - Declarations ----------------------------------------===//
//
// Declarations: enums, structs, operators, destructors, functions;
// variables and the locality of `parallel for`.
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

void Sema::declareEnums(TranslationUnit &TU) {
  for (EnumDecl *E : TU.Enums) {
    ModuleScope InModule(*this, E->Module);
    if (Ctx.lookupBuiltin(E->Name) || E->Name == "Array" || E->Name == "View") {
      Diags.error(E->Loc, "'" + E->Name + "' is a builtin type");
      continue;
    }
    auto [It, Inserted] = Enums.emplace(E->Name, E);
    if (!Inserted) {
      Diags.error(E->Loc, "redefinition of enum '" + E->Name + "'");
      if (It->second->Loc.isPrelude())
        Diags.note(E->Loc, "'" + E->Name +
                               "' is an enum of the language: 'Option<T>' "
                               "and 'Result<T, E>' are declared in every unit");
      else
        Diags.note(It->second->Loc, "previous definition is here");
      continue;
    }
    E->Ty = Ctx.make<EnumType>(E, E->hasPayload());
    if (!E->isGeneric() && !E->Where.empty())
      Diags.error(E->Where[0].Loc, "a 'where' clause needs generic parameters");
    if (E->isGeneric()) {
      declareGenerics(E->Generics, E->Unsupported);
      // The generic is its own instance for its own parameters.
      for (const GenericParam &P : E->Generics)
        E->TypeArgs.push_back(P.Ty);
      // The `Option` of the prelude (plan §3.12).
      E->IsOption = E->Loc.isPrelude() && E->Name == "Option";
    }
    if (E->Variants.empty())
      Diags.error(E->Loc, "enum '" + E->Name + "' has no variant");
    // The tag of an enum with payloads is one byte.
    bool Payloads = false;
    for (const auto &V : E->Variants)
      Payloads |= !V.PayloadReprs.empty();
    if (Payloads && E->Variants.size() > 256)
      Diags.error(E->Variants[256].Loc,
                  "an enum whose variants carry values with more than 256 "
                  "variants is not supported yet");
    std::set<llvm::StringRef> Seen;
    for (const auto &V : E->Variants)
      if (!Seen.insert(V.Name).second)
        Diags.error(V.Loc, "duplicate variant '" + V.Name + "'");
  }
}

void Sema::declareStructs(TranslationUnit &TU) {
  for (StructDecl *S : TU.Structs) {
    ModuleScope InModule(*this, S->Module);
    if (S->Loc.isPrelude() && S->Name == "str" && !S->isGeneric())
      StrDecl = S;
    if (Ctx.lookupBuiltin(S->Name) || S->Name == "Array" || S->Name == "View") {
      Diags.error(S->Loc, "'" + S->Name + "' is a builtin type");
      continue;
    }
    auto EnumIt = Enums.find(S->Name);
    if (EnumIt != Enums.end()) {
      Diags.error(S->Loc, "'" + S->Name + "' is already defined as an enum");
      if (EnumIt->second->Loc.isPrelude())
        Diags.note(S->Loc, "'" + S->Name +
                               "' is an enum of the language: 'Option<T>' "
                               "and 'Result<T, E>' are declared in every unit");
      else
        Diags.note(EnumIt->second->Loc, "previous definition is here");
      continue;
    }
    auto [It, Inserted] = Structs.emplace(S->Name, S);
    // A struct of the program masks the one of the library of that name
    // (`List`, `Unit`), which the library goes on using; `str` and
    // `String` are those of literals, and stay.
    if (!Inserted && It->second->Loc.isPrelude() && !S->Loc.isPrelude() &&
        S->Name != "str" && S->Name != "String") {
      if (!MultiModule) {
        Structs[maskedName(S->Name)] = It->second;
        MaskedPrelude.insert(S->Name);
      }
      It->second = S;
      Inserted = true;
    }
    if (!Inserted) {
      Diags.error(S->Loc, "redefinition of struct '" + S->Name + "'");
      Diags.note(It->second->Loc, "previous definition is here");
      continue;
    }
    S->Ty = Ctx.make<StructType>(S);
    if (S == StrDecl)
      StrTy = S->Ty;
    if (!S->isGeneric()) {
      if (!S->Where.empty())
        Diags.error(S->Where[0].Loc,
                    "a 'where' clause needs generic parameters");
      continue;
    }
    declareGenerics(S->Generics, S->Unsupported);
    // The generic is its own instance for its own parameters.
    for (const GenericParam &P : S->Generics)
      S->TypeArgs.push_back(P.Ty);
  }
  // A field of an associated type (`r: T::Real`) waits for the `where`
  // clause that gives the parameter its concept (declareStructWheres).
  for (StructDecl *S : TU.Structs) {
    if (!S->Where.empty() && S->isGeneric())
      for (FieldDecl *F : S->Fields)
        S->LateFields |= namesAssoc(F->TyRepr, S->Generics);
    if (!S->LateFields && S->Lay == TypeDecl::LayPending)
      resolveFields(S);
  }
  // What the variants of the enums carry.
  for (EnumDecl *E : TU.Enums) {
    if (!E->Where.empty() && E->isGeneric())
      for (EnumDecl::Variant &V : E->Variants)
        for (TypeRepr *R : V.PayloadReprs)
          E->LateFields |= namesAssoc(R, E->Generics);
    if (!E->LateFields && E->Lay == TypeDecl::LayPending)
      resolvePayloads(E);
  }
  for (EnumDecl *E : TU.Enums)
    E->PayloadsResolved = !E->LateFields;
  // The instances met on the way waited for the fields of their generic.
  for (StructDecl *S : TU.Structs)
    S->FieldsResolved = !S->LateFields;
  Ctx.completeInstances();

  // A struct or an enum cannot contain itself by value.
  enum State { Unvisited, InProgress, Done };
  std::map<const void *, State> States;
  std::vector<EnumDecl *> Broken, Stack;
  std::vector<StructDecl *> BrokenStructs, StructStack;
  auto Visit = [&](auto &&Self, StructDecl *S, EnumDecl *E) -> void {
    const void *Key = S ? static_cast<const void *>(S) : E;
    State &St = States[Key];
    if (St == Done)
      return;
    if (St == InProgress) {
      if (S)
        Diags.error(S->Loc, "struct '" + S->Name + "' contains itself");
      else
        Diags.error(E->Loc, "enum '" + E->Name + "' contains itself");
      Broken.insert(Broken.end(), Stack.begin(), Stack.end());
      BrokenStructs.insert(BrokenStructs.end(), StructStack.begin(),
                           StructStack.end());
      return;
    }
    St = InProgress;
    auto Inner = [&](Type *T) {
      while (auto *A = dyn_cast_or_null<ArrayType>(T))
        T = A->getElement();
      if (auto *ST = dyn_cast_or_null<StructType>(T))
        Self(Self, ST->getDecl(), nullptr);
      else if (auto *ET = dyn_cast_or_null<EnumType>(T))
        Self(Self, nullptr, ET->getDecl());
    };
    if (S) {
      StructStack.push_back(S);
      for (FieldDecl *F : S->Fields)
        Inner(F->Ty);
      StructStack.pop_back();
    } else {
      Stack.push_back(E);
      for (const EnumDecl::Variant &V : E->Variants)
        for (Type *P : V.Payload)
          Inner(P);
      Stack.pop_back();
    }
    States[Key] = Done;
  };
  for (StructDecl *S : TU.Structs)
    if (S->Ty)
      Visit(Visit, S, nullptr);
  for (EnumDecl *E : TU.Enums)
    if (E->Ty)
      Visit(Visit, nullptr, E);
  // What walks the types must end.
  for (EnumDecl *E : Broken)
    for (EnumDecl::Variant &V : E->Variants)
      V.Payload.assign(V.Payload.size(), Ctx.getError());
  for (StructDecl *S : BrokenStructs)
    for (FieldDecl *F : S->Fields)
      F->Ty = Ctx.getError();
}

Type *Sema::lookupNamedType(llvm::StringRef Name) const {
  if (Type *B = Ctx.lookupBuiltin(Name))
    return B;
  auto S = Structs.find(Name);
  if (S != Structs.end())
    return S->second->Ty;
  auto E = Enums.find(Name);
  if (E != Enums.end())
    return E->second->Ty;
  return nullptr;
}

void Sema::checkOperatorDecl(FunctionDecl *F) {
  // The operands alone say what the parameters of a generic operator are
  // (D64): each one is in the type of an operand.
  if (F->isGeneric() && !F->ConceptImpl && !F->Unsupported)
    for (size_t G = F->NumImplGenerics; G != F->Generics.size(); ++G) {
      const GenericParam &P = F->Generics[G];
      if (!P.Ty)
        continue;
      TypeMap Probe;
      Probe[P.Ty] =
          P.isValue() ? static_cast<Type *>(Ctx.getConstInt(0)) : Ctx.getBool();
      if (llvm::none_of(F->Params, [&](const VarDecl *V) {
            return V->Ty && Ctx.substitute(V->Ty, Probe) != V->Ty;
          })) {
        Diags.error(P.Loc, "the parameter '" + P.Name +
                               "' of the operator is in the type of none of "
                               "its operands: nothing would tell what it is");
        F->Unsupported = true;
      }
    }
  llvm::StringRef Op = F->Name.drop_front(strlen("operator"));
  size_t N = F->Params.size();
  bool IsCompound = Op.size() >= 2 && Op.ends_with("=") && Op != "==" &&
                    Op != "!=" && Op != "<=" && Op != ">=";
  bool ArityOk = Op == "[]"                 ? N >= 2
                 : Op == "-"                ? (N == 1 || N == 2)
                 : (Op == "!" || Op == "~") ? N == 1
                                            : N == 2;
  if (!ArityOk) {
    Diags.error(F->Loc, "'" + F->Name + "' has a wrong number of parameters");
    return;
  }
  bool AnyUser = false, AnyError = false;
  for (VarDecl *P : F->Params) {
    AnyUser |= isUserOperand(P->Ty);
    AnyError |= P->Ty->isError();
  }
  if (AnyError)
    return;
  if (!AnyUser)
    Diags.error(F->Loc, "'" + F->Name +
                            "' needs a parameter of a struct, enum or array "
                            "type");
  if (IsCompound) {
    auto *R = dyn_cast<ReferenceType>(F->Params[0]->Ty);
    if (!R || !R->isMut())
      Diags.error(F->Params[0]->Loc, "the first parameter of '" + F->Name +
                                         "' must be a '&mut' reference");
  }
}

/// `fn drop(x: &mut T)` is the destructor of the struct T (plan §3.5).
void Sema::declareDestructor(FunctionDecl *F) {
  StructType *ST = nullptr;
  if (F->Params.size() == 1 && !F->ImplOf && !F->IsExternC &&
      (F->Body || F->IsImported))
    if (auto *R = dyn_cast<ReferenceType>(F->Params[0]->Ty); R && R->isMut())
      ST = dyn_cast<StructType>(R->getPointee());
  bool AnyError = false;
  for (VarDecl *P : F->Params)
    AnyError |= P->Ty->isError();
  if (!ST || !F->Ty->getResult()->isVoid()) {
    if (!AnyError)
      Diags.error(F->Loc, "'drop' is the destructor: it must be declared as "
                          "'fn drop(x: &mut T)' for a struct T");
    return;
  }
  // That of a generic struct is the one of every instance (D63):
  // `fn drop<T>(x: &mut Box<T>)`, with the parameters of the struct in
  // their order and nothing more.
  StructDecl *Of = ST->getDecl();
  if (Of->GenericOf || F->isGeneric()) {
    StructDecl *G = Of->GenericOf;
    bool Every = G && F->Generics.size() == Of->TypeArgs.size();
    for (size_t I = 0; Every && I != F->Generics.size(); ++I)
      Every = F->Generics[I].Ty && Of->TypeArgs[I] == F->Generics[I].Ty;
    if (!Every) {
      std::string Params;
      if (G)
        for (const GenericParam &P : G->Generics)
          Params += (Params.empty() ? "" : ", ") + P.Name.str();
      Diags.error(F->Loc, "a destructor for " + quote(ST) +
                              (G ? ", an instance of a generic struct,"
                                 : ", with parameters of its own,") +
                              " is not supported yet" +
                              (G ? ": the destructor of a generic struct is "
                                   "that of every instance, 'fn drop<...>(x: "
                                   "&mut " +
                                       G->Name.str() + "<" + Params + ">)'"
                                 : ""));
      return;
    }
    // Its `where` clause asks nothing that the struct does not: every
    // instance has the destructor.
    // A condition is compared with those of the struct once every
    // declaration is known (checkDestructorWheres).
    for (const WherePredicate &W : F->Where)
      if (W.Bound && W.Bound->K == TypeRepr::Function) {
        Diags.error(W.Loc, "a 'fn(...)' constraint on the destructor of a "
                           "generic struct is not supported yet");
        return;
      }
    for (size_t I = 0; I != F->Generics.size(); ++I) {
      const TypeParamType *Own = F->Generics[I].Ty, *Its = G->Generics[I].Ty;
      std::vector<ConceptDecl *> Has;
      bool Copy = Its->isCopy();
      for (const ConstraintEnv::Bound &B : Env.concepts(Its))
        conceptClosure(B.Concept, Has, Copy);
      std::string More;
      for (const ConstraintEnv::Bound &B : Env.concepts(Own))
        if (!llvm::is_contained(Has, B.Concept))
          More = B.Concept->Name.str();
      if (More.empty() && Own->isCopy() && !Copy)
        More = "Copy";
      if (!More.empty()) {
        Diags.error(F->Loc, "the destructor of '" + G->Name + "' asks '" +
                                F->Generics[I].Name + ": " + More +
                                "', which the struct does not: every "
                                "instance must have the destructor");
        Diags.note(G->Loc, "the struct is declared here");
        return;
      }
    }
    Of = G;
  }
  if (MultiModule && F->Module != Of->Module) {
    Diags.error(F->Loc, "the destructor of " + quote(ST) +
                            " belongs in the module that declares the struct");
    return;
  }
  F->IsDestructor = true;
  if (!Of->Drop)
    Of->Drop = F; // a second one is reported as a redefinition
}

/// The conditions in the `where` clause of the destructor of a generic
/// struct are conditions of the struct: every instance has the destructor
/// (plan §3.5, D63).
void Sema::checkDestructorWheres(TranslationUnit &TU) {
  for (FunctionDecl *F : TU.Functions) {
    if (!F->IsDestructor || !F->isGeneric() || F->Unsupported ||
        llvm::none_of(F->Where, [](const WherePredicate &W) { return W.Cond; }))
      continue;
    auto *G = const_cast<StructDecl *>(
        cast<StructType>(cast<ReferenceType>(F->Params[0]->Ty)->getPointee())
            ->getDecl()
            ->origin());
    ModuleScope InModule(*this, F->Module);
    preparePredicates(F);
    preparePredicates(G);
    // The parameters of the struct stand for those of the destructor.
    TypeMap Map;
    for (size_t I = 0; I != G->Generics.size(); ++I)
      Map[G->Generics[I].Ty] = F->Generics[I].Ty;
    for (const WherePredicate &W : F->Where) {
      if (!W.Cond || !W.CondFn)
        continue;
      bool Stated = false;
      for (const WherePredicate &Its : G->Where)
        Stated |=
            Its.Cond && Its.CondFn && samePredicate(Its.Cond, W.Cond, Map);
      if (Stated)
        continue;
      Diags.error(W.Loc, "the destructor of '" + G->Name +
                             "' asks a condition that the struct does not: "
                             "every instance must have the destructor");
      Diags.note(G->Loc, "the struct is declared here");
    }
  }
}

const void *Sema::genericOf(const Type *T) {
  if (const auto *S = dyn_cast<StructType>(T))
    return S->getDecl()->origin()->isGeneric() ? S->getDecl()->origin()
                                               : nullptr;
  if (const auto *E = dyn_cast<EnumType>(T))
    return E->getDecl()->origin()->isGeneric() ? E->getDecl()->origin()
                                               : nullptr;
  // `Array<T, R>`, whose functions are in the library (D101).
  static const char OfArray = 0;
  if (isa<HeapArrayType>(T))
    return &OfArray;
  return nullptr;
}

void Sema::computeMoveOnly(TranslationUnit &TU) {
  for (StructDecl *S : TU.Structs)
    S->IsMoveOnly = S->Drop != nullptr;
  // A struct is move-only as soon as one of its fields is.
  std::vector<StructDecl *> All = TU.Structs;
  All.insert(All.end(), Ctx.structInstances().begin(),
             Ctx.structInstances().end());
  // The destructor of a generic struct is that of each instance.
  for (StructDecl *S : All)
    if (S->GenericOf && S->GenericOf->Drop)
      S->IsMoveOnly = true;
  for (bool Changed = true; Changed;) {
    Changed = false;
    for (StructDecl *S : All) {
      if (S->IsMoveOnly)
        continue;
      for (FieldDecl *F : S->Fields)
        if (F->Ty && F->Ty->isMoveOnly()) {
          S->IsMoveOnly = Changed = true;
          break;
        }
    }
    // And an enum as soon as one of its variants carries such a value.
    std::vector<EnumDecl *> AllEnums = TU.Enums;
    AllEnums.insert(AllEnums.end(), Ctx.enumInstances().begin(),
                    Ctx.enumInstances().end());
    for (EnumDecl *E : AllEnums) {
      if (E->IsMoveOnly)
        continue;
      for (const EnumDecl::Variant &V : E->Variants)
        for (Type *P : V.Payload)
          if (P->isMoveOnly())
            E->IsMoveOnly = Changed = true;
    }
  }
}

void Sema::declareFunctions(TranslationUnit &TU) {
  struct ResetDeclFn {
    Sema &S;
    ~ResetDeclFn() { S.DeclFn = nullptr; }
  } Reset{*this};
  for (FunctionDecl *F : TU.Functions) {
    ModuleScope InModule(*this, F->Module);
    DeclFn = F;
    declareGenerics(F->Generics, F->Unsupported);
    enterGenerics(F->Generics);
    if (F->isGeneric()) {
      const char *What = F->IsExternC ? "an extern \"C\" function"
                         : F->Name == "main" && !F->ImplOf ? "'main'"
                                                           : nullptr;
      if (What)
        Diags.error(F->Loc, Twine(What) + " cannot be generic");
      if (!F->ExportName.empty())
        Diags.error(F->Loc, "a generic function has no symbol to name: "
                            "'export_name' does not apply");
      F->Unsupported |= What != nullptr;
    }
    if (!F->isGeneric() && !F->Where.empty())
      Diags.error(F->Where[0].Loc, "a 'where' clause needs generic parameters");
    for (WherePredicate &W : F->Where) {
      // A condition on the value parameters: checked once every function
      // is declared, for it may call one (preparePredicates).
      if (W.Cond || !F->isGeneric())
        continue;
      GenericParam *GP = nullptr;
      for (GenericParam &P : F->Generics)
        if (P.Name == W.Param)
          GP = &P;
      if (!GP || GP->isValue()) {
        Diags.error(W.Loc, "'" + W.Param + "' is not a type parameter of '" +
                               F->Name + "'");
        continue;
      }
      // `Copy` is the one concept there is before concepts are declared
      // (plan §3.5).
      if (W.Bound->K == TypeRepr::Named && W.Bound->Name == "Copy" &&
          !lookupNamedType("Copy")) {
        if (GP->Ty->isCopy())
          Diags.error(W.Loc,
                      "'" + W.Param + "' already has the 'Copy' constraint");
        GP->Ty->setCopy();
        GP->CopyLoc = W.Loc;
        continue;
      }
      if (W.Bound->K == TypeRepr::Named || W.Bound->K == TypeRepr::Instance) {
        ConceptDecl *Named = conceptNamed(W.Bound, 0, false);
        if (!Named) {
          F->Unsupported = true;
          continue;
        }
        if (Named->Unsupported) {
          F->Unsupported = true;
          continue;
        }
        bool Again = false;
        for (const ConstraintEnv::Bound &B : Env.concepts(GP->Ty))
          Again |= B.Concept == Named;
        if (Again) {
          Diags.error(W.Loc, "'" + W.Param + "' already has the '" +
                                 W.Bound->Name + "' constraint");
          continue;
        }
        bindConcept(*GP, Named, W.Loc);
        continue;
      }
      if (W.Bound->K != TypeRepr::Function) {
        Diags.error(W.Bound->Loc, "a constraint is a concept, 'Copy' or "
                                  "'fn(...)'");
        F->Unsupported = true;
        continue;
      }
      if (F->Unsupported)
        continue;
      Type *Bound = resolveType(W.Bound);
      if (Bound->isError())
        continue;
      if (Env.callable(GP->Ty)) {
        Diags.error(W.Loc, "'" + W.Param + "' already has a 'fn' constraint");
        continue;
      }
      Env.setCallable(GP->Ty, cast<FunctionType>(Bound));
      GP->ConstraintLoc = W.Loc;
    }
    if (F->ImplOf) {
      F->ImplTy = F->Unsupported ? Ctx.getError() : resolveType(F->ImplOf);
      auto *ST = dyn_cast<StructType>(F->ImplTy);
      if (F->ConceptImpl) {
        // Any type can be given what a concept requires.
      } else if (!F->ImplTy->isError() && !isa<BuiltinType>(F->ImplTy) && !ST &&
                 !isa<EnumType>(F->ImplTy) &&
                 !(isa<HeapArrayType>(F->ImplTy) && F->Loc.isPrelude())) {
        Diags.error(F->ImplOf->Loc,
                    "an impl of " + quote(F->ImplTy) + " is not supported yet");
        F->ImplTy = Ctx.getError();
      } else if (F->NumImplGenerics && !F->ImplTy->isError() &&
                 !genericOf(F->ImplTy)) {
        Diags.error(F->ImplOf->Loc,
                    "a generic impl of " + quote(F->ImplTy) +
                        ", which is not a generic struct or enum, is "
                        "not supported yet");
        F->ImplTy = Ctx.getError();
      }
      // `impl<T> Num<T>`: a value of the struct exists only where its
      // `where` clause holds, so its functions have what the clause gives.
      ST = dyn_cast<StructType>(F->ImplTy);
      auto *ImplEnum = dyn_cast<EnumType>(F->ImplTy);
      const TypeDecl *G =
          ST         ? static_cast<const TypeDecl *>(ST->getDecl()->origin())
          : ImplEnum ? ImplEnum->getDecl()->origin()
                     : nullptr;
      const std::vector<Type *> *ImplArgs = ST ? &ST->getDecl()->TypeArgs
                                            : ImplEnum
                                                ? &ImplEnum->getDecl()->TypeArgs
                                                : nullptr;
      if (G && G->isGeneric() && !G->Unsupported)
        for (const WherePredicate &W : G->Where) {
          if (W.Cond)
            continue;
          for (size_t I = 0; I != G->Generics.size(); ++I) {
            if (G->Generics[I].Name != W.Param || G->Generics[I].isValue())
              continue;
            GenericParam *Mine = nullptr;
            for (GenericParam &P : F->Generics)
              if (P.Ty && P.Ty == (*ImplArgs)[I])
                Mine = &P;
            if (!Mine)
              continue;
            if (G->Generics[I].Ty->isCopy() && !Mine->Ty->isCopy()) {
              Mine->Ty->setCopy();
              Mine->CopyLoc = W.Loc;
            }
            if (FunctionType *Sig = Env.callable(G->Generics[I].Ty);
                Sig && !Env.callable(Mine->Ty)) {
              Env.setCallable(
                  Mine->Ty,
                  cast<FunctionType>(Ctx.substitute(
                      Sig, ASTContext::makeTypeMap(G->Generics, *ImplArgs))));
              Mine->ConstraintLoc = W.Loc;
            }
            for (const ConstraintEnv::Bound &B :
                 Env.concepts(G->Generics[I].Ty)) {
              bool Has = false;
              for (const ConstraintEnv::Bound &Mb : Env.concepts(Mine->Ty))
                Has |= Mb.Concept == B.Concept;
              if (!Has)
                bindConcept(*Mine, B.Concept, W.Loc);
            }
          }
        }
    }
    std::vector<Type *> Params;
    std::set<llvm::StringRef> Seen;
    for (VarDecl *P : F->Params) {
      P->Ty = F->Unsupported ? Ctx.getError() : resolveType(P->TyRepr);
      Params.push_back(P->Ty);
      if (!Seen.insert(P->Name).second)
        Diags.error(P->Loc, "duplicate parameter '" + P->Name + "'");
      if (P->MayAlias && !P->Ty->isReference() && !isa<ViewType>(P->Ty) &&
          !P->Ty->isError())
        Diags.error(P->Loc,
                    "'may_alias' applies to a reference or view parameter");
      if (auto *RT = dyn_cast<ReferenceType>(P->Ty);
          P->Replaces && !(RT && RT->isMut()) && !P->Ty->isError())
        Diags.error(P->Loc, "'replaces' applies to a '&mut' parameter");
      // A complex number goes through a thunk (plan §6.7).
      if (F->IsExternC && !F->IsFortran && !F->Body && !F->IsVariadic &&
          complexElementOf(P->Ty))
        F->PassesComplex = true;
      else if (F->IsExternC && !F->IsFortran && P->Ty->isAggregate())
        Diags.error(P->Loc, "passing " + quote(P->Ty) +
                                " by value to C is not supported yet");
      // Fortran takes every argument by reference (plan §3.15).
      if (F->IsFortran && !P->Ty->isError()) {
        if (!P->Ty->isReference() && !P->Ty->isPointer())
          Diags.error(P->Loc, "a procedure of Fortran takes its arguments by "
                              "reference: '" +
                                  P->Name + "' is a '&" + P->Ty->str() +
                                  "', or a pointer for an array");
        else if (P->Ty == Ctx.getPointer(Ctx.getU8(), /*Mut=*/true))
          Diags.error(P->Loc, "a character argument that Fortran writes, a "
                              "'*mut u8', is not supported yet");
      }
      // A function pointer follows the Sverd convention, which is that of
      // C only as long as no aggregate is passed by value.
      if (auto *FT = dyn_cast<FunctionType>(P->Ty); FT && F->IsExternC) {
        bool Agg = FT->getResult()->isAggregate();
        for (Type *T : FT->getParams())
          Agg |= T->isAggregate();
        if (Agg)
          Diags.error(P->Loc, "passing to C a " + quote(P->Ty) +
                                  ", which takes or returns an aggregate by "
                                  "value, is not supported yet");
      }
    }
    Type *Ret = F->Unsupported ? Ctx.getError()
                : F->RetRepr   ? resolveType(F->RetRepr, /*AllowVoid=*/true)
                               : Ctx.getVoid();
    TypeScope.clear();
    if (F->IsExternC && !F->Body && !F->IsVariadic && complexElementOf(Ret))
      F->PassesComplex = true;
    else if (F->IsExternC && !F->IsFortran && Ret->isAggregate())
      Diags.error(F->Loc, "returning " + quote(Ret) +
                              " by value from C is not supported yet");
    if (F->IsFortran && F->IsVariadic)
      Diags.error(F->Loc, "a procedure of Fortran is not variadic");
    if (F->IsFortran && !Ret->isError() && !Ret->isVoid() &&
        !Ret->isNumeric() && !complexElementOf(Ret))
      Diags.error(F->Loc, "a procedure of Fortran that returns " + quote(Ret) +
                              " is not supported yet; a subroutine returns "
                              "nothing, a function an integer, a float or a "
                              "complex number");
    F->Ty = Ctx.getFunction(std::move(Params), Ret, F->IsVariadic);
    // `[[elemental]]` (D74): values in, a value out, one element at a time.
    if (F->IsElemental) {
      auto Scalar = [](Type *T) {
        return T->isError() ||
               (!T->isVoid() && !T->isMoveOnly() && !T->isReference() &&
                !isa<DescriptorType>(T) && !isa<PointerType>(T));
      };
      if (F->ImplOf && !F->ConceptImpl)
        ElementalInImpls.insert(F->Name);
      if (F->IsExternC || F->IsVariadic || (!F->Body && !F->IsImported))
        Diags.error(F->Loc, "'[[elemental]]' applies to a function of the "
                            "program, with a body");
      else if (F->Params.empty() || !Scalar(Ret) ||
               llvm::any_of(F->Params,
                            [&](const VarDecl *P) { return !Scalar(P->Ty); }))
        Diags.error(F->Loc,
                    "an '[[elemental]]' function takes values that are "
                    "copied, one at least, and returns one: no reference, "
                    "pointer, array or view");
    }

    checkFusedDecl(F);

    if (F->Name == "main" && !F->IsExternC && !F->ImplOf &&
        (!F->Params.empty() || Ret != Ctx.getBuiltin(BuiltinType::I32)))
      Diags.error(F->Loc, "'main' must be declared as 'fn main() -> i32'");
    // A function of `impl Concept<X> for X` is called through the concept
    // only: it is no candidate of a call, and its signature is that of a
    // requirement (declareConceptImpls).
    if (F->ConceptImpl)
      continue;
    if (F->IsOperator && !F->Unsupported)
      checkOperatorDecl(F);
    if (F->Name == "drop" && !F->Unsupported) {
      if (F->Loc.isPrelude() && F->Ty && !F->Params.empty() &&
          isa<TypeParamType>(F->Params[0]->Ty)) {
        StdOnly.push_back(F);
        continue;
      }
      declareDestructor(F);
    }

    const void *ImplGeneric =
        F->ImplTy && !F->ImplTy->isError() ? genericOf(F->ImplTy) : nullptr;
    std::vector<FunctionDecl *> &Set =
        F->NumImplGenerics && ImplGeneric
            ? GenericImplFunctions[{ImplGeneric, F->Name}]
        : F->ImplOf ? ImplFunctions[{F->ImplTy, F->Name}]
                    : Functions[F->Name];
    bool Repeated = false;
    for (FunctionDecl *Other : Set) {
      bool BothC = F->IsExternC && Other->IsExternC;
      // Two generics are the same when they are up to the names of their
      // parameters.
      bool Identical = !F->Unsupported && !Other->Unsupported &&
                       F->Generics.size() == Other->Generics.size();
      // A value parameter is not a type parameter.
      for (size_t I = 0; Identical && I != F->Generics.size(); ++I)
        Identical = F->Generics[I].isValue() == Other->Generics[I].isValue();
      if (Identical) {
        std::vector<Type *> Mine, Theirs;
        for (const GenericParam &P : F->Generics)
          Mine.push_back(P.Ty);
        TypeMap Map = ASTContext::makeTypeMap(Other->Generics, Mine);
        for (Type *P : Other->Ty->getParams())
          Theirs.push_back(Ctx.substitute(P, Map));
        Identical = llvm::ArrayRef<Type *>(Theirs) == F->Ty->getParams() &&
                    (!F->ImplTy || !Other->ImplTy ||
                     Ctx.substitute(Other->ImplTy, Map) == F->ImplTy);
        // Two functions with different constraints are two overloads
        // (plan §3.7); a condition is opaque, a call tells them apart or
        // is ambiguous.
        auto HasCond = [](const WherePredicate &W) {
          return W.Cond != nullptr;
        };
        if (Identical && (llvm::any_of(F->Where, HasCond) ||
                          llvm::any_of(Other->Where, HasCond)))
          Identical = false;
        if (Identical)
          Identical = constraintFacts(F, Mine) == constraintFacts(Other, Mine);
      }
      if (BothC && F->Ty == Other->Ty && !F->Body && !Other->Body &&
          !F->IsImported && !Other->IsImported) {
        Repeated = true; // the same declaration again: one candidate
        break;
      }
      // A C function may have the name of a function of the library
      // (`remove`, `truncate`): the arguments tell them apart.
      bool OfPrelude = F->Loc.isPrelude() != Other->Loc.isPrelude();
      if (Identical || ((F->IsExternC || Other->IsExternC) && !OfPrelude) ||
          (F->Name == "main" && !F->ImplOf)) {
        Diags.error(F->Loc, Identical
                                ? "redefinition of function '" + F->Name + "'"
                                : "function '" + F->Name +
                                      "' with C linkage cannot be overloaded");
        Diags.note(Other->Loc, "previous declaration is here");
        break;
      }
    }
    // One C function has one signature, whichever module declares it.
    if (F->IsExternC && !F->Body && !F->Ty->isError()) {
      auto [Prev, New] = ExternDecls.emplace(F->Name, F);
      if (!New && Prev->second->Ty != F->Ty &&
          Prev->second->Module != F->Module) {
        Diags.error(F->Loc,
                    "the C function '" + F->Name +
                        "' is declared with another signature in "
                        "the module '" +
                        (Prev->second->Module ? Prev->second->Module->Name
                                              : "prelude") +
                        "'");
        Diags.note(Prev->second->Loc, "the other declaration is here");
      }
    }
    if (F->Name == "_")
      Diags.error(F->Loc, "'_' is not a name: it stands for what a pattern "
                          "of 'match' leaves aside");
    // One C symbol has one definition.
    if (!F->ImplOf && !F->isGeneric() && (F->Body || F->IsImported) &&
        (F->IsExternC || !F->ExportName.empty())) {
      llvm::StringRef Symbol = F->ExportName.empty() ? F->Name : F->ExportName;
      auto [Prev, New] = ExportedSymbols.emplace(Symbol, F);
      if (Symbol == "main" && F->Name != "main") {
        Diags.error(F->Loc, "'main' is the symbol of the program's entry: "
                            "another function cannot be exported under it");
      } else if (!New) {
        Diags.error(F->Loc, "the C symbol '" + Symbol +
                                "' is defined twice in the program");
        Diags.note(Prev->second->Loc, "the other definition is here");
      }
    }
    if (Repeated)
      continue;
    Set.push_back(F);
    if (F->ImplOf)
      Methods[F->Name].push_back(F);
  }
}

void Sema::checkParallelWrite(const Expr *E, bool IsAssignment) {
  if (ParallelFrames.empty())
    return;
  // The elements of an array or of a view are what the loop writes.
  const VarDecl *V = nullptr;
  for (E = ignoreParens(E); !V; E = ignoreParens(E)) {
    if (auto *I = dyn_cast<IndexExpr>(E)) {
      // Through a reference too: `a[i] = x` with `a: &mut Array<f64, 1>`.
      if (I->OpTarget || !I->Base->Ty ||
          isa<DescriptorType>(stripReferences(I->Base->Ty)))
        return;
      E = I->Base;
    } else if (auto *F = dyn_cast<FieldExpr>(E)) {
      E = F->Base;
    } else if (auto *D = dyn_cast<DerefExpr>(E)) {
      E = D->Sub;
    } else if (auto *N = dyn_cast<NameExpr>(E)) {
      if (!N->Var)
        return;
      V = N->Var;
    } else {
      return;
    }
  }
  for (auto It = ParallelFrames.rbegin(); It != ParallelFrames.rend(); ++It) {
    if (It->Locals.count(V))
      return;
    if (It->Reductions.count(V))
      continue;
    // Its use was reported already.
    if (lendsWrites(V->Ty))
      return;
    Diags.error(E->Loc,
                Twine(IsAssignment ? "cannot write to '" : "cannot borrow '") +
                    V->Name + (IsAssignment ? "'" : "' as '&mut'") +
                    " in a 'parallel for': it is declared outside "
                    "the loop, whose iterations may run in any "
                    "order");
    return;
  }
}

void Sema::declareVar(VarDecl *V) {
  if (Ctx.isQueried(V->Loc))
    noteVariable(V);
  if (V->Name == "_") {
    Diags.error(V->Loc, "'_' is not a name: it stands for what a pattern of "
                        "'match' leaves aside");
    return;
  }
  if (!ParallelFrames.empty())
    ParallelFrames.back().Locals.insert(V);
  auto [It, Inserted] = Scopes.back().emplace(V->Name, V);
  if (!Inserted) {
    Diags.error(V->Loc, "redeclaration of '" + V->Name + "' in the same scope");
    Diags.note(It->second->Loc, "previous declaration is here");
  }
}

VarDecl *Sema::lookupVar(llvm::StringRef Name) const {
  for (auto It = Scopes.rbegin(), E = Scopes.rend(); It != E; ++It) {
    auto Found = It->find(Name);
    if (Found != It->end())
      return Found->second;
  }
  return nullptr;
}
