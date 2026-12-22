//===- SemaCall.cpp - Calls -----------------------------------------------===//
//
// Calls: arguments, the visible functions, overload resolution and the
// dispatch of a call to what it names (plan §3.7).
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

/// Checks the arguments of a call to \p F, the only candidate, and reports
/// mismatches.
bool Sema::checkArgs(CallExpr *E, FunctionDecl *F) {
  size_t NumParams = F->Params.size();
  if (E->Args.size() < NumParams ||
      (E->Args.size() > NumParams && !F->IsVariadic)) {
    Diags.error(E->Loc,
                "function '" + F->Name + "' expects " + Twine(NumParams) +
                    (F->IsVariadic ? " or more" : "") +
                    (NumParams == 1 && !F->IsVariadic ? " argument, "
                                                      : " arguments, ") +
                    Twine(E->Args.size()) + " given");
    Diags.note(F->Loc, "declared here");
    for (Expr *A : E->Args)
      check(A, nullptr);
    return false;
  }
  bool Ok = true;
  for (size_t I = 0; I != E->Args.size(); ++I) {
    if (I < NumParams) {
      Ok &= expectArg(E->Args[I], F->Params[I]->Ty);
      continue;
    }
    // Variadic part: C default promotions are not applied implicitly. A
    // string literal is the `char *` of C there.
    auto Literal = [](auto &&Self, const Expr *A) -> bool {
      A = ignoreParens(A);
      if (const auto *T = dyn_cast<TernaryExpr>(A))
        return Self(Self, T->Then) && Self(Self, T->Else);
      return isa<StringLitExpr>(A);
    };
    Type *T = check(E->Args[I], Literal(Literal, E->Args[I])
                                    ? Ctx.getPointer(Ctx.getU8(), false)
                                    : nullptr);
    auto *B = dyn_cast<BuiltinType>(T);
    bool Passable =
        T->isError() || T->isPointer() || T->isReference() ||
        (B && B->getBitWidth() >= 32 && B != Ctx.getBuiltin(BuiltinType::F32));
    if (!Passable) {
      Diags.error(E->Args[I]->Loc, "cannot pass " + quote(T) +
                                       " to a variadic function; cast it "
                                       "to a 32-bit or 64-bit type");
      Ok = false;
    }
  }
  return Ok;
}

std::vector<FunctionDecl *> Sema::visibleFunctions(llvm::StringRef Name) const {
  std::vector<FunctionDecl *> Result;
  auto Free = Functions.find(Name);
  if (Free != Functions.end())
    Result = Free->second;
  auto InImpl = Methods.find(Name);
  if (InImpl != Methods.end())
    Result.insert(Result.end(), InImpl->second.begin(), InImpl->second.end());
  dropHidden(Result);
  // What the concepts of the type parameters in scope require.
  std::vector<FunctionDecl *> Required = slotsNamed(Name, nullptr, false);
  Result.insert(Result.end(), Required.begin(), Required.end());
  return Result;
}

/// Operands of an operator are borrowed implicitly: with
/// `fn operator+(a: &M, b: &M)`, `x + y` passes `&x` and `&y`. A `&mut`
/// parameter needs a mutable place; a `&` one also takes a temporary.
bool Sema::canAutoRef(const Expr *Arg, Type *Param) const {
  auto *R = dyn_cast<ReferenceType>(Param);
  if (!R || R->getPointee() != Arg->Ty)
    return false;
  return !R->isMut() || Arg == ElementPlace ||
         classifyPlace(Arg) == PlaceKind::Mutable;
}

/// Whether `x.f(...)` passes `&x` or `&mut x` (plan §3.7, D62): the
/// receiver \p Recv is a place, no function among \p Candidates takes it
/// as it is, and one takes a reference to it. \p Mut when all those that
/// do want a `&mut`.
bool Sema::borrowsReceiver(const Expr *Recv,
                           llvm::ArrayRef<FunctionDecl *> Candidates,
                           size_t NumArgs, bool &Mut) {
  Type *T = Recv->Ty;
  if (!T || T->isError() || isa<ReferenceType>(T))
    return false;
  // A temporary is lent too (D88), but only to read: what is written to
  // it would be lost.
  bool IsTemp = classifyPlace(Recv) == PlaceKind::NotPlace;
  if (IsTemp) {
    auto *N = dyn_cast<NameExpr>(ignoreParens(Recv));
    if ((N && N->Const) || T->isVoid() || !TryList || !TempList)
      return false;
  }
  bool Shared = false, Unique = false;
  for (FunctionDecl *F : Candidates) {
    if (F->Params.size() != NumArgs || F->IsVariadic || !F->Params[0]->Ty)
      continue;
    auto Takes = [&](Type *P) {
      // A type that names no parameter of the function is compared as it
      // is: `fn f<A>(x: &P, a: A)` takes a `&P`, not a `P`.
      if (!F->isGeneric() || !P->isDependent()) {
        bool NeedsMut;
        return isCoercible(T, P) || canViewArg(Recv, P, NeedsMut);
      }
      Deduction D;
      for (const GenericParam &G : F->Generics)
        D.Params.push_back(G.Ty);
      D.Bound.assign(D.Params.size(), nullptr);
      return unify(P, T, D);
    };
    Type *P = F->Params[0]->Ty;
    if (Takes(P))
      return false;
    if (auto *R = dyn_cast<ReferenceType>(P); R && Takes(R->getPointee()))
      (R->isMut() ? Unique : Shared) = true;
  }
  Mut = !Shared;
  if (IsTemp)
    return Shared;
  return Shared || Unique;
}

/// Picks the candidate that \p Args call. With no implicit numeric
/// conversion, a candidate is viable when each argument has exactly the
/// parameter type (or coerces by dropping `mut`). Only unsuffixed literals
/// are flexible; a candidate that takes them at their default type is
/// preferred. Returns null, after a diagnostic if \p Diagnose is set or the
/// call is ambiguous.
FunctionDecl *Sema::resolveOverload(SourceLoc Loc, llvm::StringRef Name,
                                    llvm::ArrayRef<FunctionDecl *> Candidates,
                                    std::vector<Expr *> &Args, bool AutoRef,
                                    bool Diagnose) {
  std::vector<LitClass> Classes;
  bool AnyError = false;
  for (Expr *A : Args) {
    Classes.push_back(literalClass(A));
    if (Classes.back() == LitClass::None) {
      if (!A->Ty)
        check(A, nullptr);
      AnyError |= A->Ty->isError();
    }
  }
  auto CheckLiterals = [&] {
    for (size_t I = 0; I != Args.size(); ++I)
      if (Classes[I] != LitClass::None)
        check(Args[I], nullptr);
  };
  if (AnyError) {
    CheckLiterals();
    return nullptr;
  }

  FunctionDecl *Best = nullptr;
  unsigned BestCost = ~0u;
  bool Ambiguous = false;
  for (FunctionDecl *F : Candidates) {
    if (F->Params.size() != Args.size() || F->IsVariadic)
      continue;
    unsigned Cost = 0;
    bool Viable = true;
    for (size_t I = 0; I != Args.size() && Viable; ++I) {
      Type *P = F->Params[I]->Ty;
      if (Classes[I] == LitClass::Int) {
        Viable = P->isInteger();
        Cost += P != Ctx.getISize();
      } else if (Classes[I] == LitClass::Float) {
        Viable = P->isFloat();
        Cost += P != Ctx.getF64();
      } else if (Classes[I] == LitClass::Str) {
        Viable = literalFits(LitClass::Str, P);
        Cost += P != StrTy;
      } else if (isCoercible(Args[I]->Ty, P)) {
        // One for a dropped `mut`, one for a layout that is forgotten: the
        // overload that keeps more of the argument wins.
        auto *FV = dyn_cast<ViewType>(Args[I]->Ty);
        auto *TV = dyn_cast<ViewType>(P);
        if (FV && TV)
          Cost += (FV->isMut() != TV->isMut()) +
                  (FV->getLayout() != TV->getLayout());
        else
          Cost += Args[I]->Ty != P;
      } else if (bool NeedsMut; canViewArg(Args[I], P, NeedsMut)) {
        Cost += 1;
      } else {
        // Between `&mut T` and `&T` overloads, a mutable place takes the
        // first, as a `&mut` argument would.
        Viable = AutoRef && canAutoRef(Args[I], P);
        Cost += cast_or_null<ReferenceType>(Viable ? P : nullptr) &&
                        cast<ReferenceType>(P)->isMut()
                    ? 1
                    : 2;
      }
    }
    if (!Viable)
      continue;
    if (Cost < BestCost) {
      Best = F;
      BestCost = Cost;
      Ambiguous = false;
    } else if (Cost == BestCost) {
      Ambiguous = true;
    }
  }
  if (!Best && !Diagnose)
    return nullptr;
  if (!Best || Ambiguous) {
    CheckLiterals();
    std::string Types;
    for (size_t I = 0; I != Args.size(); ++I)
      Types += (I ? ", " : "") + Args[I]->Ty->str();
    Diags.error(Loc, Twine(Best ? "ambiguous call to '" : "no overload of '") +
                         Name + (Best ? "' with" : "' accepts") +
                         " arguments (" + Types + ")");
    for (FunctionDecl *F : Candidates)
      Diags.note(F->Loc, "candidate: " + F->Ty->str());
    return nullptr;
  }
  for (size_t I = 0; I != Args.size(); ++I)
    if (Classes[I] != LitClass::None)
      check(Args[I], Best->Params[I]->Ty);
  return Best;
}

Type *Sema::checkCall(CallExpr *E, Type *Hint) {
  Expr *Callee = ignoreParens(E->Callee);
  auto CheckArgsOnly = [&] {
    for (Expr *A : E->Args)
      check(A, nullptr);
    return Ctx.getError();
  };

  // The hole of an interpolated string (D83): a place is written through
  // a reference, so that a `String` named there is not moved; another
  // value is given to the function that takes it.
  if (E->FmtHole && E->Args.size() == 4) {
    E->FmtHole = false;
    Expr *V = E->Args[1];
    Type *T = check(V, nullptr);
    if (T->isError() || T->isVoid()) {
      if (T->isVoid())
        Diags.error(V->Loc, "the hole of an interpolated string needs a "
                            "value: this expression has none");
      check(E->Args[0], nullptr);
      return Ctx.getError();
    }
    if (Type *U = stripReferences(T); FormatConcept && U != StrTy) {
      std::string Why;
      SourceLoc WhyLoc;
      if (!satisfies(U, FormatConcept, Why, WhyLoc)) {
        Diags.error(V->Loc, "a value of type " + quote(U) +
                                " cannot be written in a string: the type "
                                "has no 'impl Format<" +
                                U->str() + "> for " + U->str() + "'");
        check(E->Args[0], nullptr);
        return Ctx.getError();
      }
    }
    // The format of a type of the language is known here: a letter and a
    // number of digits. That of another type is its `fmt`'s to read.
    if (auto *Spec = dyn_cast<StringLitExpr>(E->Args[3])) {
      Type *U = stripReferences(T);
      llvm::StringRef Letters;
      bool Known = true;
      if (U->isInteger())
        Letters = "DdXxBb";
      else if (U->isFloat())
        Letters = "FfEeGg";
      else if (U != StrTy && !U->isBool() &&
               !(isa<StructType>(U) &&
                 cast<StructType>(U)->getDecl()->Name == "String" &&
                 cast<StructType>(U)->getDecl()->Loc.isPrelude()))
        Known = false;
      llvm::StringRef F = Spec->Value;
      if (Known && !F.empty() &&
          (!Letters.contains(F[0]) || F.size() > 3 ||
           !llvm::all_of(F.drop_front(),
                         [](char C) { return C >= '0' && C <= '9'; }))) {
        Diags.error(
            V->Loc,
            "unknown format '" + F + "' for a value of type " + quote(U) +
                (U->isInteger()
                     ? ": an integer takes 'D', 'X', 'x' or 'B', and "
                       "a least number of digits, as in '{n:X8}'"
                 : U->isFloat() ? ": a float takes 'F', 'E', 'e', 'G' or "
                                  "'g', and a number of digits, as in "
                                  "'{x:F3}'"
                                : ": this type takes none"));
        check(E->Args[0], nullptr);
        return Ctx.getError();
      }
    }
    if (!isa<ReferenceType>(T)) {
      if (classifyPlace(V) != PlaceKind::NotPlace)
        E->Args[1] = Ctx.make<AddrOfExpr>(V->Loc, /*Mut=*/false, V);
      else if (auto *N = dyn_cast<NameExpr>(Callee))
        N->Name = "__fmt_val";
    }
  }

  std::vector<FunctionDecl *> Candidates;
  llvm::StringRef Name;
  // The type that qualifies the callee with its arguments, `S::<i32>::f`,
  // and the type arguments of the function, `f::<i32>`.
  Type *QualTy = nullptr;
  const std::vector<TypeRepr *> *TypeArgs = nullptr;
  // `(x.f)(y)` calls the field `f`, a function value; `x.f(y)` is always
  // `f(x, y)`.
  if (isa<ParenExpr>(E->Callee) && isa<FieldExpr>(Callee) && !E->IsMethodCall)
    return checkIndirectCall(E, check(E->Callee, nullptr));
  if (auto *Field = dyn_cast<FieldExpr>(Callee)) {
    // `x.f(y)` is `f(x, y)` (plan §3.7). The functions of impl blocks are
    // candidates too, whatever their type.
    // An expression can be checked twice (first for its type, then against
    // an expected one): the receiver moves to the arguments only once.
    if (Field->Name == "len" || Field->Name == "extent")
      FusedRead = ignoreParens(Field->Base);
    Type *BaseTy =
        E->IsMethodCall ? Field->Base->Ty : check(Field->Base, nullptr);
    if (BaseTy->isError())
      return CheckArgsOnly();
    Name = Field->Name;
    if (Ctx.isCompletion(Name)) {
      completeMember(Field->Base);
      return CheckArgsOnly();
    }
    if (auto *D = dyn_cast<DescriptorType>(stripReferences(BaseTy));
        D && !E->IsMethodCall &&
        (Name == "len" || Name == "extent" || Name == "view" ||
         Name == "view_mut" || Name == "split_at" || Name == "stride" ||
         Name == "as_ptr" || Name == "as_mut_ptr"))
      return checkDescriptorMethod(E, Field, D);
    // `p.offset(n)`: the pointer `n` elements further (or before), as in
    // C. Nothing is checked: the result must stay in the same object.
    if (auto *P = dyn_cast<PointerType>(BaseTy);
        P && !E->IsMethodCall && Name == "offset") {
      requireUnsafe(E->Loc, "the offset of a raw pointer");
      if (E->Args.size() != 1) {
        Diags.error(E->Loc, "'offset' expects 1 argument, " +
                                Twine(E->Args.size()) + " given");
        return CheckArgsOnly();
      }
      Type *N = check(E->Args[0], Ctx.getISize());
      if (N->isError())
        return Ctx.getError();
      if (N != Ctx.getISize()) {
        mismatch(E->Args[0], Ctx.getISize(), N);
        return Ctx.getError();
      }
      if (P->getPointee()->isVoid() || isa<FunctionType>(P->getPointee())) {
        Diags.error(E->Loc, "a " + quote(BaseTy) +
                                " has no element size: 'offset' does not "
                                "apply");
        return Ctx.getError();
      }
      E->Builtin = BuiltinFn::PtrOffset;
      return BaseTy;
    }
    // `p.read()` and `p.write(v)` (D80): the value at a raw pointer moved
    // out, or stored where there is none. What a container is made of: the
    // program answers for which memory holds a value.
    if (auto *P = dyn_cast<PointerType>(BaseTy);
        P && !E->IsMethodCall && (Name == "read" || Name == "write")) {
      bool Write = Name == "write";
      requireUnsafe(E->Loc, Write ? "writing through a raw pointer"
                                  : "reading through a raw pointer");
      if (E->Args.size() != (Write ? 1u : 0u)) {
        Diags.error(E->Loc,
                    "'" + Name + "' expects " +
                        Twine(Write ? "1 argument, " : "no argument, ") +
                        Twine(E->Args.size()) + " given");
        return CheckArgsOnly();
      }
      Type *Pointee = P->getPointee();
      if (Pointee->isVoid() || isa<FunctionType>(Pointee)) {
        Diags.error(E->Loc, "a " + quote(BaseTy) + " has no value: '" + Name +
                                "' does not apply");
        return CheckArgsOnly();
      }
      if (!Write) {
        E->Builtin = BuiltinFn::PtrRead;
        return Pointee;
      }
      if (!P->isMut()) {
        Diags.error(E->Loc, "cannot write through a " + quote(BaseTy) +
                                ": it is not a '*mut'");
        return CheckArgsOnly();
      }
      Type *V = check(E->Args[0], Pointee);
      if (V->isError())
        return Ctx.getError();
      if (V != Pointee) {
        mismatch(E->Args[0], Pointee, V);
        return Ctx.getError();
      }
      if (StmtExpr != E) {
        Diags.error(E->Loc, "'write' through a raw pointer is a statement: "
                            "it has no value");
        return Ctx.getError();
      }
      E->Builtin = BuiltinFn::PtrWrite;
      return Ctx.getVoid();
    }
    Candidates = visibleFunctions(Name);
    // Checked again, the call has its receiver among its arguments.
    prunePrelude(Candidates, E->Args, E->IsMethodCall ? nullptr : BaseTy);
    // Or what a concept requires of the type of the receiver, which
    // satisfies it through an impl (D66); a function of the program with
    // this very signature passes first.
    if (!E->IsMethodCall)
      for (FunctionDecl *S : receiverRequirements(stripReferences(BaseTy), Name,
                                                  E->Args.size() + 1, E->Loc))
        if (llvm::none_of(Candidates, [&](const FunctionDecl *F) {
              return F == S || (!F->isGeneric() && F->Ty == S->Ty);
            }))
          Candidates.push_back(S);
    if (Candidates.empty()) {
      Diags.error(Field->Loc,
                  "no function '" + Name + "' to call on a " + quote(BaseTy));
      if (auto *S = dyn_cast<StructType>(stripReferences(BaseTy)))
        if (FieldDecl *FD = S->getDecl()->findField(Name);
            FD && isa<FunctionType>(FD->Ty))
          Diags.note(Field->Loc, "to call the field '" + Name +
                                     "', put it in parentheses: '(x." + Name +
                                     ")(...)'");
      return CheckArgsOnly();
    }
    if (!E->IsMethodCall) {
      Expr *Recv = Field->Base;
      if (bool Mut;
          borrowsReceiver(Recv, Candidates, E->Args.size() + 1, Mut)) {
        Recv = Ctx.make<AddrOfExpr>(Recv->Loc, Mut, Recv);
      }
      E->Args.insert(E->Args.begin(), Recv);
    }
    E->IsMethodCall = true;
  } else if (auto *Path = dyn_cast<PathExpr>(Callee);
             Path && (Ctx.isCompletion(Path->Name) ||
                      Ctx.isCompletion(Path->Qualifier))) {
    completePath(Path);
    return CheckArgsOnly();
  } else if (auto *Path = dyn_cast<PathExpr>(Callee);
             Path && Path->QualRepr && Path->QualRepr->K == TypeRepr::Generic &&
             !ofLibraryArray(Path)) {
    return checkArrayNew(E, Path);
  } else if (auto *Path = dyn_cast<PathExpr>(Callee);
             Path && !Path->QualRepr && TypeScope.count(Path->Qualifier) &&
             !TypeScope[Path->Qualifier]->isValueParam()) {
    // `T::zero()`: a function a concept of `T` requires of the type
    // itself.
    Name = Ctx.intern((Path->Qualifier + "::" + Path->Name).str());
    Candidates = slotsNamed(Path->Name, TypeScope[Path->Qualifier],
                            /*Associated=*/true);
    if (Candidates.empty()) {
      Diags.error(Path->NameLoc, "no function '" + Path->Name +
                                     "' among what the concepts of '" +
                                     Path->Qualifier + "' require of the type");
      return CheckArgsOnly();
    }
    TypeArgs = &Path->TypeArgs;
  } else if (auto *Path = dyn_cast<PathExpr>(Callee);
             Path && Path->QualRepr && Path->QualRepr->K == TypeRepr::Assoc &&
             TypeScope.count(Path->QualRepr->Name) &&
             !TypeScope[Path->QualRepr->Name]->isValueParam()) {
    // `T::Real::zero()`: a function the concepts of the associated type
    // require of the type itself.
    Type *T = resolveType(Path->QualRepr);
    if (T->isError())
      return CheckArgsOnly();
    std::string Spelt =
        assocBase(Path->QualRepr) + "::" + Path->QualRepr->Member.str();
    Name = Ctx.intern(Spelt + "::" + Path->Name.str());
    if (auto *AT = dyn_cast<AssocType>(T))
      Candidates =
          slotsNamed(Path->Name, AT->getRoot(), /*Associated=*/true, T);
    if (Candidates.empty()) {
      Diags.error(Path->NameLoc, "no function '" + Path->Name +
                                     "' among what the concepts of '" + Spelt +
                                     "' require of the type");
      return CheckArgsOnly();
    }
    TypeArgs = &Path->TypeArgs;
  } else if (auto *Path = dyn_cast<PathExpr>(Callee);
             Path && Enums.count(Path->Qualifier) &&
             !TypeScope.count(Path->Qualifier) &&
             Enums[Path->Qualifier]->findVariant(Path->Name) >= 0) {
    return checkVariant(E, Path, Hint);
  } else if (auto *Path = dyn_cast<PathExpr>(Callee);
             Path && !Path->QualRepr && importedModule(Path->Qualifier)) {
    // `geom::norm(p)`: a function the module exports (plan §3.14).
    const ModuleInfo *M = importedModule(Path->Qualifier);
    Name = Ctx.intern((Path->Qualifier + "::" + Path->Name).str());
    Candidates = exportedFunctions(M, Path->Name);
    // Or what a concept of the module requires of the type of an
    // argument (D66).
    if (Candidates.empty()) {
      bool Failed = false;
      Candidates = requirementsFor(E, Path->Name, Failed, /*All=*/true, M);
      if (Failed)
        return CheckArgsOnly();
      if (!Path->TypeArgs.empty())
        llvm::erase_if(Candidates,
                       [](const FunctionDecl *S) { return !S->isGeneric(); });
    }
    // `std::sqrt(x)`: a function of the language, whatever the program
    // declares under that name.
    if (Candidates.empty() && M == &StdModule)
      if (auto Fn = Ctx.getMathFn(Path->Name))
        return checkMath(E, *Fn, Hint);
    if (Candidates.empty()) {
      Diags.error(Path->NameLoc, "the module '" + M->Name +
                                     "' exports no function '" + Path->Name +
                                     "'");
      return CheckArgsOnly();
    }
    TypeArgs = &Path->TypeArgs;
  } else if (auto *Path = dyn_cast<PathExpr>(Callee)) {
    Type *T = Path->QualRepr ? resolveType(Path->QualRepr)
                             : lookupNamedType(Path->Qualifier);
    if (T && T->isError())
      return CheckArgsOnly();
    if (!T) {
      Diags.error(Path->Loc, "unknown type '" + Path->Qualifier + "'");
      return CheckArgsOnly();
    }
    Name = Ctx.intern((Path->Qualifier + "::" + Path->Name).str());
    if (auto It = ImplFunctions.find({T, Path->Name});
        It != ImplFunctions.end())
      Candidates = It->second;
    // The functions of `impl<T> S<...>` blocks. With `S::<i32>::f`, the
    // type gives the parameters of the block; with `S::f`, the arguments
    // of the call do.
    if (const void *G = genericOf(T))
      if (auto It = GenericImplFunctions.find({G, Path->Name});
          It != GenericImplFunctions.end())
        Candidates.insert(Candidates.end(), It->second.begin(),
                          It->second.end());
    dropHidden(Candidates);
    // Else what a concept the type satisfies requires of it (D66).
    if (Candidates.empty() && Path->TypeArgs.empty())
      Candidates = associatedFor(T, Path->Name, Path->Loc);
    if (auto *ET = dyn_cast<EnumType>(T);
        ET && Candidates.empty() && Path->QualRepr &&
        ET->getDecl()->findVariant(Path->Name) >= 0) {
      Diags.error(Path->Loc, "a variant named through its module is not "
                             "supported yet: write '" +
                                 Path->QualRepr->Member + "::" + Path->Name +
                                 "'");
      return CheckArgsOnly();
    }
    if (Candidates.empty()) {
      Diags.error(Path->NameLoc,
                  Twine(isa<EnumType>(T) ? "no variant '" : "no function '") +
                      Path->Name +
                      (isa<EnumType>(T) ? "' in enum '" : "' in an impl of '") +
                      (Path->QualRepr && Path->QualRepr->K == TypeRepr::Assoc
                           ? T->str()
                           : Path->Qualifier.str()) +
                      "'");
      return CheckArgsOnly();
    }
    if (Path->QualRepr)
      QualTy = T;
    TypeArgs = &Path->TypeArgs;
  } else if (auto *N = dyn_cast<NameExpr>(Callee)) {
    Name = N->Name;
    TypeArgs = &N->TypeArgs;
    if (Ctx.isCompletion(Name)) {
      completeName(nullptr, StmtExpr == E);
      return CheckArgsOnly();
    }
    if (lookupVar(Name))
      return checkIndirectCall(E, check(Callee, nullptr));
    if (Name == "clone" && E->Args.size() == 1 && N->TypeArgs.empty())
      if (Type *T = checkBuiltinClone(E))
        return T;
    auto It = Functions.find(Name);
    // A function that a concept of a type parameter in scope requires.
    std::vector<FunctionDecl *> Required = slotsNamed(Name, nullptr, false);
    // One of an associated type: that of an argument may be an associated
    // type further on (`re(re(x))`), whose slots are made when it appears.
    if (llvm::any_of(Required, [](const FunctionDecl *S) {
          return isa<AssocType>(S->SlotSelf);
        })) {
      bool Any = false;
      for (Expr *A : E->Args)
        if (!A->Ty && literalClass(A) == LitClass::None) {
          check(A, nullptr);
          Any = true;
        }
      if (Any) {
        PreChecked = E;
        Required = slotsNamed(Name, nullptr, false);
      }
    }
    // Or of the type of an argument, which satisfies the concept (D66).
    if (N->TypeArgs.empty()) {
      bool Failed = false;
      std::vector<FunctionDecl *> OfTypes = requirementsFor(E, Name, Failed);
      if (Failed)
        return CheckArgsOnly();
      // A function of the program with this very signature passes first.
      if (It != Functions.end())
        llvm::erase_if(OfTypes, [&](const FunctionDecl *S) {
          return llvm::any_of(It->second, [&](const FunctionDecl *F) {
            return !F->isGeneric() && F->Ty == S->Ty;
          });
        });
      Required.insert(Required.end(), OfTypes.begin(), OfTypes.end());
    }
    // The functions of the library on an expression on arrays, `sum`...: one
    // of the program with that name, or a requirement, hides them.
    auto OfLibrary = [](const FunctionDecl *F) {
      return F->Loc.isPrelude() && F->fuses();
    };
    if (It != Functions.end() && Required.empty() &&
        llvm::all_of(It->second, OfLibrary))
      return resolveCall(E, Name, It->second, nullptr, N->TypeArgs, Hint);
    if (It != Functions.end() && llvm::all_of(It->second, OfLibrary))
      It = Functions.end();
    if (It == Functions.end() && !Required.empty()) {
      static const std::vector<TypeRepr *> NoArgs;
      return resolveCall(E, Name, Required, nullptr, NoArgs, Hint);
    }
    // In the library `sqrt` is that of the language, whatever function of
    // that name the program declares.
    if (It == Functions.end() || E->Loc.isPrelude())
      if (auto Fn = Ctx.getMathFn(Name))
        return checkMath(E, *Fn, Hint);
    if (It == Functions.end() && (Name == "panic" || Name == "assert")) {
      // Compiler builtins (plan §3.12), unless the program defines the name.
      bool IsPanic = Name == "panic";
      E->Builtin = IsPanic ? BuiltinFn::Panic : BuiltinFn::Assert;
      if (E->Args.size() != 1) {
        Diags.error(E->Loc, "'" + Name + "' expects 1 argument, " +
                                Twine(E->Args.size()) + " given");
        CheckArgsOnly();
      } else if (auto *Msg = dyn_cast<StringLitExpr>(ignoreParens(E->Args[0]));
                 IsPanic && Msg && inConst()) {
        // The one place where a `const fn` has a string.
        E->Args[0]->Ty = Msg->Ty = Ctx.getPointer(Ctx.getU8(), false);
      } else {
        expectType(E->Args[0], IsPanic ? Ctx.getPointer(Ctx.getU8(), false)
                                       : Ctx.getBool());
      }
      return Ctx.getVoid();
    }
    // The name is only that of functions of the library, and none is for
    // these arguments: it is looked for as if they were not there.
    bool NoneFits = false;
    if (It != Functions.end()) {
      std::vector<FunctionDecl *> Fitting = It->second;
      prunePrelude(Fitting, E->Args, nullptr, /*Always=*/true);
      NoneFits = Fitting.empty();
    }
    // No function has the name: every argument may tell the type whose
    // concept requires it, none having a type to expect.
    if (It == Functions.end() || NoneFits) {
      bool Failed = false;
      std::vector<FunctionDecl *> OfTypes =
          requirementsFor(E, Name, Failed, /*All=*/true);
      if (Failed)
        return CheckArgsOnly();
      // `fold::<i32>(&p, 7)`: the parameters of a generic requirement.
      if (!N->TypeArgs.empty())
        llvm::erase_if(OfTypes,
                       [](const FunctionDecl *S) { return !S->isGeneric(); });
      if (!OfTypes.empty())
        return resolveCall(E, Name, OfTypes, nullptr, N->TypeArgs, Hint);
    }
    if (NoneFits && Name == "clone" && Required.empty()) {
      Diags.error(N->Loc, "no 'clone' for these arguments: 'clone(&x)' "
                          "copies a value that is copied or an 'Array'; "
                          "another type needs its 'fn clone(x: &T) -> T'");
      return CheckArgsOnly();
    }
    if (It == Functions.end()) {
      if (Methods.count(Name))
        Diags.error(N->Loc, "function '" + Name +
                                "' belongs to an impl block; call it as "
                                "'Type::" +
                                Name + "(...)' or 'x." + Name + "(...)'");
      else if (Name == "clone")
        Diags.error(N->Loc, "no 'clone' for these arguments: 'clone(&x)' "
                            "copies a value that is copied or an 'Array'; "
                            "another type needs its 'fn clone(x: &T) -> T'");
      else {
        Diags.error(N->Loc, "use of undeclared function '" + Name + "'");
        noteCSkipped(N->Loc, Name);
      }
      return CheckArgsOnly();
    }
    Candidates = It->second;
    Candidates.insert(Candidates.end(), Required.begin(), Required.end());
  } else {
    return checkIndirectCall(E, check(E->Callee, nullptr));
  }

  // `std::f(x)` asks for the library: its functions all stay, and the error
  // is about them.
  auto *StdPath = dyn_cast<PathExpr>(Callee);
  if (!(StdPath && !StdPath->QualRepr && !E->IsMethodCall &&
        importedModule(StdPath->Qualifier) == &StdModule))
    prunePrelude(Candidates, E->Args, nullptr);
  static const std::vector<TypeRepr *> None;
  return resolveCall(E, Name, Candidates, QualTy, TypeArgs ? *TypeArgs : None,
                     Hint);
}
