//===- SemaBuiltins.cpp - Functions of the language -----------------------===//
//
// Calls of what the language provides: math functions, function values,
// indirect calls, array creation, methods of descriptors, `clone`.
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

/// A literal takes its type from its context.
static bool isNumericLiteral(const Expr *E) {
  if (const auto *U = dyn_cast<UnaryExpr>(E))
    if (U->Op == UnaryOp::Neg)
      E = U->Sub;
  return isa<IntLitExpr>(E) || isa<FloatLitExpr>(E);
}

/// Whether \p T is a type parameter that stands for a number of the
/// language, which `min` and `max` then take.
bool Sema::isNumberParam(Type *T) {
  auto It = PreludeConcepts.find("Extremes");
  std::string Why;
  SourceLoc WhyLoc;
  return (isa<TypeParamType>(T) || isa<AssocType>(T)) &&
         It != PreludeConcepts.end() && satisfies(T, It->second, Why, WhyLoc);
}

/// A function of `math`: every argument has the type of the result. That
/// type is the one of the first argument that is not a literal, else the
/// expected one, else the default of the first literal.
Type *Sema::checkMath(CallExpr *E, MathFn Fn, Type *Hint) {
  E->Builtin = BuiltinFn::Math;
  E->Math = Fn;
  llvm::StringRef Name = Fn.getName();
  // Only the functions IEEE 754 rounds exactly: the others would give at
  // compile time the result of the libm of the compiler.
  if (inConst() && !Fn.isConst())
    Diags.error(E->Loc,
                "'" + Name + "' is not supported yet in " + constContext());
  if (E->Args.size() != Fn.getArity()) {
    Diags.error(E->Loc, "'" + Name + "' expects " + Twine(Fn.getArity()) +
                            " argument" + (Fn.getArity() == 1 ? "" : "s") +
                            ", " + Twine(E->Args.size()) + " given");
    for (Expr *A : E->Args)
      check(A, nullptr);
    return Ctx.getError();
  }
  Type *T = nullptr;
  Expr *From = nullptr;
  for (Expr *A : E->Args)
    if (!isNumericLiteral(A)) {
      From = A;
      T = check(A, nullptr);
      break;
    }
  if (!T) {
    From = E->Args[0];
    T = check(From, Hint && Hint->isNumeric() ? Hint : nullptr);
  }
  bool OK = true;
  if (T->isError()) {
    OK = false;
  } else {
    bool IntOK = Fn == MathFn::Min || Fn == MathFn::Max ||
                 (Fn == MathFn::Abs && T->isSignedInteger());
    if (!T->isFloat() && !(T->isInteger() && IntOK) &&
        !((Fn == MathFn::Min || Fn == MathFn::Max) && isNumberParam(T))) {
      const char *Wanted = Fn == MathFn::Min || Fn == MathFn::Max ? "a numeric"
                           : Fn == MathFn::Abs
                               ? "a floating-point or signed integer"
                               : "a floating-point";
      Diags.error(From->Loc, "'" + Name + "' expects " + Wanted +
                                 " argument, got " + quote(T));
      OK = false;
    }
  }
  for (Expr *A : E->Args)
    if (A != From) {
      if (OK)
        OK &= expectType(A, T);
      else
        check(A, nullptr);
    }
  return OK ? T : Ctx.getError();
}

/// A function named where a value is expected: a pointer to it (plan
/// §3.8). Among overloads, the expected type chooses.
Type *Sema::checkFunctionValue(SourceLoc Loc, llvm::StringRef Name,
                               llvm::ArrayRef<FunctionDecl *> Candidates,
                               Type *Hint, FunctionDecl *&Chosen,
                               const std::vector<TypeRepr *> &Written,
                               std::vector<Type *> &TypeArgs, Type *QualTy) {
  // The functions of the program first: those of the library of the same
  // name are not what the name says there.
  std::vector<FunctionDecl *> Own;
  for (FunctionDecl *C : Candidates)
    if (!C->Loc.isPrelude() || C->SlotConcept)
      Own.push_back(C);
  if (!Own.empty() && Own.size() != Candidates.size())
    Candidates = Own;
  FunctionDecl *F = nullptr;
  if (Candidates.size() == 1) {
    F = Candidates[0];
  } else {
    for (FunctionDecl *C : Candidates)
      if (C->Ty == Hint)
        F = C;
    if (!F) {
      Diags.error(Loc, "'" + Name +
                           "' is overloaded: the context must say "
                           "which function is meant, as in "
                           "'let f: fn(...) -> ... = " +
                           Name + ";'");
      for (FunctionDecl *C : Candidates)
        Diags.note(C->Loc, "candidate: " + C->Ty->str());
      return Ctx.getError();
    }
  }
  if (F->Ty->isError())
    return Ctx.getError();
  if (!F->isGeneric() && !Written.empty()) {
    Diags.error(Loc, "'" + Name +
                         "' is not a generic function: it takes no type "
                         "arguments");
    return Ctx.getError();
  }
  Type *Ty = F->Ty;
  if (F->isGeneric()) {
    // One of its instances: the type arguments are written, `id::<i32>`,
    // or come from the function type the context expects.
    std::vector<Type *> Explicit;
    bool Ok = true;
    for (const TypeRepr *R : Written) {
      Explicit.push_back(resolveGenericArg(R));
      Ok &= !Explicit.back()->isError();
    }
    if (!Ok)
      return Ctx.getError();
    auto *Use = Ctx.make<CallExpr>(Loc, nullptr, std::vector<Expr *>());
    std::vector<Type *> Bound;
    if (!deduce(Use, Name, F, QualTy, Explicit,
                dyn_cast_or_null<FunctionType>(Hint), /*Diagnose=*/true, Bound,
                /*AsValue=*/true))
      return Ctx.getError();
    Ty = Ctx.substitute(F->Ty, ASTContext::makeTypeMap(F->Generics, Bound));
    TypeArgs = std::move(Bound);
  }
  if (F->IsVariadic) {
    Diags.error(Loc, "using the variadic function '" + Name +
                         "' as a value is not supported yet");
    return Ctx.getError();
  }
  if (F->IsDestructor) {
    Diags.error(Loc, "a destructor cannot be used as a value");
    return Ctx.getError();
  }
  // Calling it through the pointer would escape the check of the call.
  if (F->IsFortran) {
    Diags.error(Loc, "using the Fortran procedure '" + Name +
                         "' as a value is not supported yet");
    return Ctx.getError();
  }
  // The function of that name and type is a thunk away.
  if (F->PassesComplex) {
    Diags.error(Loc, "using the function '" + Name +
                         "', which passes a complex number by value to C, as "
                         "a value is not supported yet");
    return Ctx.getError();
  }
  if ((F->IsExternC && !F->Body && !F->IsImported) || F->IsCWrapper)
    requireUnsafe(Loc, "using the extern function '" + Name + "' as a value");
  Chosen = F;
  return Ty;
}

/// `f(args)` where `f` is a value of a function type.
Type *Sema::checkIndirectCall(CallExpr *E, Type *CalleeTy) {
  // Through references, as for a callable type parameter: `f(x)` with
  // `f: &closure` or `f: &fn(...)` is `(*f)(x)`.
  while (auto *RT = dyn_cast<ReferenceType>(CalleeTy)) {
    Type *To = RT->getPointee();
    auto *ST = dyn_cast<StructType>(To);
    if (!isa<FunctionType>(To) && !isa<ReferenceType>(To) &&
        !(ST && ST->getDecl()->ClosureOf))
      break;
    auto *D = Ctx.make<DerefExpr>(E->Callee->Loc, E->Callee);
    D->Ty = To;
    E->Callee = D;
    CalleeTy = To;
  }
  auto *FT = dyn_cast<FunctionType>(CalleeTy);
  // A closure is called directly: its type tells which lambda made it.
  LambdaExpr *Closure = nullptr;
  if (auto *S = dyn_cast<StructType>(CalleeTy))
    if ((Closure = S->getDecl()->ClosureOf))
      FT = Closure->Fn->Ty;
  // A type parameter is called as its constraint says (plan §3.8), also
  // through references: `f: &F` is how a callable is lent.
  auto *TP = dyn_cast<TypeParamType>(stripReferences(CalleeTy));
  if (TP)
    FT = Env.callable(TP);
  if (!FT) {
    if (!CalleeTy->isError())
      Diags.error(E->Loc,
                  "a value of type " + quote(CalleeTy) + " cannot be called");
    if (TP)
      Diags.note(E->Loc, "a type parameter is callable with a constraint "
                         "such as 'where " +
                             TP->getName() + ": fn(...) -> ...'");
    for (Expr *A : E->Args)
      check(A, nullptr);
    return Ctx.getError();
  }
  E->IsIndirect = !Closure && !TP;
  E->CallableSig = TP ? FT : nullptr;
  E->Closure = Closure;
  size_t NumParams = FT->getParams().size();
  if (E->Args.size() != NumParams) {
    Diags.error(E->Loc, "a " + quote(FT) + " expects " + Twine(NumParams) +
                            (NumParams == 1 ? " argument, " : " arguments, ") +
                            Twine(E->Args.size()) + " given");
    for (Expr *A : E->Args)
      check(A, nullptr);
    return Ctx.getError();
  }
  for (size_t I = 0; I != NumParams; ++I)
    expectArg(E->Args[I], FT->getParams()[I]);
  return FT->getResult();
}

/// Whether \p Path is a function that the library gives to `Array<T, R>`:
/// `Array::<f64, 2>::like` (D101).
bool Sema::ofLibraryArray(const PathExpr *Path) {
  Type *T = resolveType(Path->QualRepr);
  return isa<HeapArrayType>(T) &&
         GenericImplFunctions.count({genericOf(T), Path->Name});
}

/// `Array::<T, R>::new(n0, ...)`: one extent per dimension, or an array of
/// them.
Type *Sema::checkArrayNew(CallExpr *E, PathExpr *Path) {
  Type *T = resolveType(Path->QualRepr);
  auto *V = dyn_cast<ViewType>(T);
  // `View::<T, R>::from_raw(p, n0, ...)`: the view of memory that the
  // program vouches for, as that of a C caller (plan §3.6).
  // `from_raw_strides(p, n0, ..., s1, ...)` also gives the strides the
  // layout keeps: the `lda` of a block of a matrix of Fortran.
  bool WithStrides = V && Path->Name == "from_raw_strides";
  bool FromRaw = V && (Path->Name == "from_raw" || WithStrides);
  Type *PtrTy = nullptr;
  // The extents, in one array of them (D101): `new(extents(v))`, the only
  // way when the rank is a parameter.
  bool InArray = false;
  auto *Made = dyn_cast<DescriptorType>(T);
  for (size_t I = 0; I != E->Args.size(); ++I) {
    if (!FromRaw && Path->Name != "new") {
      check(E->Args[I], nullptr);
      continue;
    }
    if (FromRaw && I == 0) {
      PtrTy = check(E->Args[0], nullptr);
      continue;
    }
    if (Made && !WithStrides && E->Args.size() == (FromRaw ? 2 : 1)) {
      Type *Rank = Ctx.rankValue(Made);
      Type *All = Ctx.getArrayOfSize(Ctx.getISize(), Rank);
      bool One = !Made->getRankParam() && Made->getRank() == 1;
      Type *Got = check(E->Args[I], One ? Ctx.getISize() : All);
      if (Got->isError())
        return Got;
      if (isa<ArrayType>(Got)) {
        if (Got != All) {
          mismatch(E->Args[I], All, Got);
          return Ctx.getError();
        }
        InArray = true;
      } else if (!isCoercible(Got, Ctx.getISize())) {
        mismatch(E->Args[I], Ctx.getISize(), Got);
      }
      continue;
    }
    expectType(E->Args[I], Ctx.getISize());
  }
  if (T->isError())
    return T;
  if (FromRaw) {
    requireUnsafe(E->Loc, "making a view from a raw pointer");
    if (inConst()) {
      Diags.error(E->Loc,
                  "'" + Path->Name + "' is not supported in " + constContext());
      return Ctx.getError();
    }
    if (V->getRankParam() && !InArray) {
      Diags.error(E->Loc, "'" + Path->Name + "' of " + quote(T) +
                              ", whose rank is a generic parameter, cannot "
                              "list its extents: 'from_raw(p, extents(v))' "
                              "takes those of an array or a view of that "
                              "rank");
      return Ctx.getError();
    }
    unsigned NumStrides = !WithStrides     ? 0
                          : V->isStrided() ? V->getRank()
                                           : V->getRank() - 1;
    if (!InArray && E->Args.size() != 1 + V->getRank() + NumStrides) {
      Diags.error(
          E->Loc,
          "'" + Path->Name + "' of " + quote(T) + " expects a pointer and " +
              Twine(V->getRank()) +
              (V->getRank() == 1 ? " extent" : " extents") +
              (!WithStrides ? ", "
               : NumStrides == 1
                   ? ", then 1 stride, "
                   : ", then " + Twine(NumStrides) + " strides, ") +
              Twine(E->Args.size()) +
              (E->Args.size() == 1 ? " argument given" : " arguments given"));
      return Ctx.getError();
    }
    if (PtrTy->isError())
      return PtrTy;
    auto *P = dyn_cast<PointerType>(PtrTy);
    if (!P || P->getPointee() != V->getElement() ||
        (V->isMut() && !P->isMut())) {
      Diags.error(E->Args[0]->Loc,
                  "expected " +
                      quote(Ctx.getPointer(V->getElement(), V->isMut())) +
                      ", found " + quote(PtrTy));
      return Ctx.getError();
    }
    for (size_t I = 1; I != E->Args.size(); ++I)
      if (auto C = evalConstInt(E->Args[I]); C && *C < 0)
        Diags.error(E->Args[I]->Loc,
                    Twine(I <= V->getRank() ? "extent " : "stride ") +
                        Twine(*C) + " is negative");
    E->Builtin =
        WithStrides ? BuiltinFn::ViewFromRawStrides : BuiltinFn::ViewFromRaw;
    return T;
  }
  auto *A = dyn_cast<HeapArrayType>(T);
  if (!A || Path->Name != "new") {
    Diags.error(Path->NameLoc,
                "no function '" + Path->Name + "' in " + quote(T) +
                    (A   ? "; an array is created by 'new' or by 'like'"
                     : V ? "; a view is made from an array, or from a raw "
                           "pointer by 'from_raw' or 'from_raw_strides'"
                         : "; a view is made from an array"));
    return Ctx.getError();
  }
  if (InArray) {
    E->Builtin = BuiltinFn::ArrayNew;
    return T;
  }
  if (A->getRankParam()) {
    Diags.error(E->Loc, "'new' of " + quote(T) +
                            ", whose rank is a generic parameter, cannot "
                            "list its extents: 'like(v)' takes those of an "
                            "array or a view of that rank");
    return Ctx.getError();
  }
  if (E->Args.size() != A->getRank()) {
    Diags.error(E->Loc, "'new' of " + quote(T) + " expects " +
                            Twine(A->getRank()) +
                            (A->getRank() == 1 ? " extent, " : " extents, ") +
                            Twine(E->Args.size()) + " given");
    return Ctx.getError();
  }
  for (Expr *Arg : E->Args)
    if (auto C = evalConstInt(Arg); C && *C < 0)
      Diags.error(Arg->Loc, "extent " + Twine(*C) + " is negative");
  E->Builtin = BuiltinFn::ArrayNew;
  return T;
}

bool Sema::temporaryArray(Expr *Base, bool &Held) {
  Held = false;
  if (!Base->Ty || !isa<HeapArrayType>(Base->Ty) ||
      classifyPlace(Base) != PlaceKind::NotPlace)
    return false;
  if (TryList && HeldList && CurFn && !inConst()) {
    // `make().c.view()`: the whole value is kept, and its field read.
    Expr *Root = ignoreParens(Base);
    while (auto *F = dyn_cast<FieldExpr>(Root))
      Root = ignoreParens(F->Base);
    Held = true;
    Root->HeldTemp = true;
    HeldList->push_back(Root);
  }
  return true;
}

/// `len`, `extent`, `view`, `view_mut` and `split_at` of an array or a
/// view; the receiver is used in place, not moved.
Type *Sema::checkDescriptorMethod(CallExpr *E, FieldExpr *Callee,
                                  DescriptorType *D) {
  llvm::StringRef Name = Callee->Name;
  unsigned Expected =
      Name == "extent" || Name == "split_at" || Name == "stride" ? 1 : 0;
  // `x.split_at(k, d)` cuts along dimension `d`.
  if (Name == "split_at" && E->Args.size() == 2)
    Expected = 2;
  if (E->Args.size() != Expected) {
    Diags.error(E->Loc, "'" + Name + "' expects " + Twine(Expected) +
                            (Expected == 1 ? " argument, " : " arguments, ") +
                            Twine(E->Args.size()) + " given");
    for (Expr *A : E->Args)
      check(A, nullptr);
    return Ctx.getError();
  }
  auto *V = dyn_cast<ViewType>(D);
  // A temporary array is read in place from a variable made for it (D88);
  // what would write to it, or leave a pointer into it, is refused.
  bool Held = false;
  bool Temporary = temporaryArray(Callee->Base, Held);
  if (Held &&
      (Name == "len" || Name == "extent" || Name == "stride" || Name == "view"))
    Temporary = false;
  if (Name == "len") {
    E->Builtin = BuiltinFn::Len;
    return Ctx.getISize();
  }
  if (Name == "extent" || Name == "stride") {
    // `stride(d)`: how many elements apart two neighbours along `d` are;
    // for the second dimension of a matrix, the `lda` of BLAS (plan §3.15).
    E->Builtin = Name == "extent" ? BuiltinFn::Extent : BuiltinFn::Stride;
    expectType(E->Args[0], Ctx.getISize());
    // With a rank that is a parameter, each instance has its own bound.
    if (auto C = evalConstInt(E->Args[0]);
        C && (*C < 0 || (!D->getRankParam() && *C >= int64_t(D->getRank()))))
      Diags.error(E->Args[0]->Loc, "dimension " + Twine(*C) +
                                       " is out of bounds for " + quote(D));
    return Ctx.getISize();
  }
  if (Name == "split_at") {
    expectType(E->Args[0], Ctx.getISize());
    if (auto C = evalConstInt(E->Args[0]); C && *C < 0)
      Diags.error(E->Args[0]->Loc, "position " + Twine(*C) + " is negative");
    E->SplitDim = D->getRank() - 1;
    if (E->Args.size() == 2) {
      // The type of the halves depends on it: a constant.
      expectType(E->Args[1], Ctx.getISize());
      auto Dim = evalConstInt(E->Args[1]);
      if (!Dim) {
        if (!E->Args[1]->Ty->isError())
          Diags.error(E->Args[1]->Loc,
                      "the dimension 'split_at' cuts must be a constant");
        return Ctx.getError();
      }
      // With a rank that is a parameter, each instance has its own bound.
      if (*Dim < 0 || (!D->getRankParam() && *Dim >= int64_t(D->getRank()))) {
        Diags.error(E->Args[1]->Loc, "dimension " + Twine(*Dim) +
                                         " is out of bounds for " + quote(D));
        return Ctx.getError();
      }
      E->SplitDim = unsigned(*Dim);
    }
  }
  if (Temporary) {
    Diags.error(E->Loc, Name.starts_with("as_")
                            ? "cannot take a pointer into a temporary array"
                            : "cannot take a view of a temporary array");
    return Ctx.getError();
  }
  if (Name == "split_at") {
    // The two halves are writable when the elements of the receiver are,
    // as for a sub-view. A cut along the last dimension keeps the layout;
    // along another, the halves have gaps (`Strided`).
    E->Builtin = BuiltinFn::SplitAt;
    bool Mut = V ? V->isMut() : isMutableContainer(Callee->Base);
    // The last dimension of each instance, or one that may not be it.
    if (D->getRankParam()) {
      E->SplitLast = E->Args.size() == 1;
      return Ctx.getSplit(
          cast<ViewType>(Ctx.getViewOf(D->getElement(), Mut, Ctx.rankValue(D),
                                       !E->SplitLast ? ViewLayout::Strided
                                       : V           ? V->getLayout()
                                                     : ViewLayout::ColMajor)));
    }
    ViewLayout Layout = E->SplitDim + 1 != D->getRank() ? ViewLayout::Strided
                        : V                             ? V->getLayout()
                                                        : ViewLayout::ColMajor;
    return Ctx.getSplit(
        Ctx.getView(D->getElement(), Mut, D->getRank(), Layout));
  }
  // The address of the first element, for C and Fortran: nothing follows
  // what is done through it.
  if (Name == "as_ptr") {
    E->Builtin = BuiltinFn::AsPtr;
    return Ctx.getPointer(D->getElement(), /*Mut=*/false);
  }
  if (Name == "view") {
    E->Builtin = BuiltinFn::View;
    return Ctx.getViewOf(D->getElement(), false, Ctx.rankValue(D),
                         V ? V->getLayout() : ViewLayout::ColMajor);
  }
  bool Ptr = Name == "as_mut_ptr";
  E->Builtin = Ptr ? BuiltinFn::AsMutPtr : BuiltinFn::ViewMut;
  if (V && !V->isMut()) {
    Diags.error(E->Loc, Twine("cannot make a mutable ") +
                            (Ptr ? "pointer" : "view") + " from a " + quote(V));
    return Ctx.getError();
  }
  if (!V && !isMutableContainer(Callee->Base)) {
    if (isa<ReferenceType>(Callee->Base->Ty))
      Diags.error(E->Loc, Twine("cannot make a mutable ") +
                              (Ptr ? "pointer" : "view") +
                              " through a '&' reference; it needs '&mut'");
    else
      requireMutablePlace(Callee->Base, /*IsAssignment=*/false);
    return Ctx.getError();
  }
  if (Ptr)
    return Ctx.getPointer(D->getElement(), /*Mut=*/true);
  return Ctx.getViewOf(D->getElement(), true, Ctx.rankValue(D),
                       V ? V->getLayout() : ViewLayout::ColMajor);
}

/// `clone(&x)` when neither the program nor a concept in scope has a
/// `clone` for the type: a copy of a value that is copied, a new `Array`
/// with the same elements (plan §3.5). Null when the call is not that.
Type *Sema::checkBuiltinClone(CallExpr *E) {
  unsigned Before = Diags.getNumErrors();
  Type *ArgTy = check(E->Args[0], nullptr);
  // An argument with an error is not checked again as that of a function.
  if (ArgTy->isError() || Diags.getNumErrors() != Before)
    return Ctx.getError();
  auto *R = dyn_cast<ReferenceType>(ArgTy);
  if (!R)
    return nullptr;
  Type *X = R->getPointee();
  if (!isa<HeapArrayType>(X) && (X->isMoveOnly() || X->isError()))
    return nullptr;
  auto Takes = [&](const FunctionDecl *F) {
    return F->Ty && F->Ty->getParams().size() == 1 &&
           stripReferences(F->Ty->getParams()[0]) == X;
  };
  if (auto It = Functions.find("clone"); It != Functions.end())
    if (llvm::any_of(It->second, Takes))
      return nullptr;
  if (llvm::any_of(slotsNamed("clone", nullptr, false), Takes))
    return nullptr;
  if (inConst() && isa<HeapArrayType>(X)) {
    Diags.error(E->Loc, Twine("the clone of an array is not supported in ") +
                            constContext());
    return Ctx.getError();
  }
  E->Builtin = BuiltinFn::Clone;
  return X;
}
