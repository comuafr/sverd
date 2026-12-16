//===- Complete.cpp - What can be written at the cursor -------------------===//
//
// The completion of an editor (plan §9, M9). The file is analysed with a
// name of its own at the cursor, ASTContext::CompletionName: where the
// analysis looks that name up, it lists here what it could have found. The
// errors of the file are nobody's concern: what is not known is not listed.
//
//===----------------------------------------------------------------------===//
#include "sverd/Sema/Sema.h"
#include "llvm/ADT/StringExtras.h"
#include "llvm/ADT/StringSwitch.h"

using namespace sverd;
using llvm::cast;
using llvm::dyn_cast;
using llvm::isa;
using llvm::StringRef;
using llvm::Twine;

static Type *withoutReferences(Type *T) {
  while (auto *R = dyn_cast<ReferenceType>(T))
    T = R->getPointee();
  return T;
}

/// The generic struct or enum \p T is an instance of.
static const void *genericOrigin(const Type *T) {
  if (const auto *S = dyn_cast<StructType>(T))
    return S->getDecl()->origin()->isGeneric() ? S->getDecl()->origin()
                                               : nullptr;
  if (const auto *E = dyn_cast<EnumType>(T))
    return E->getDecl()->origin()->isGeneric() ? E->getDecl()->origin()
                                               : nullptr;
  return nullptr;
}

/// What the library keeps for itself, though the language lets it be named.
static bool isInternal(StringRef Name, SourceLoc Loc) {
  return Name.starts_with("__") || Name.starts_with("sverd_") ||
         (Loc.isPrelude() &&
          (Name.starts_with("fmt_") || Name.starts_with("float_") ||
           Name == "format_spec" || Name == "print_bytes" ||
           Name == "is_space_byte" || Name == "parse_signed" ||
           Name == "parse_unsigned" || Name == "parse_digits" ||
           Name == "utf8_error_at"));
}

static std::string generics(const std::vector<GenericParam> &Params,
                            size_t From = 0) {
  std::string S;
  for (size_t I = From; I < Params.size(); ++I)
    S += (S.empty() ? "<" : ", ") + Params[I].Name.str() +
         (Params[I].isValue() ? ": isize" : "");
  return S.empty() ? S : S + ">";
}

/// `fn scale<T>(v: View<mut T, 1>, by: T)`.
static std::string signature(const FunctionDecl *F) {
  std::string S = "fn " + F->Name.str() + generics(F->Generics) + "(";
  for (size_t I = 0; I != F->Params.size(); ++I) {
    const VarDecl *P = F->Params[I];
    S += (I ? ", " : "") + P->Name.str() + ": " +
         (P->Ty ? P->Ty->str() : std::string("?"));
  }
  if (F->IsVariadic)
    S += F->Params.empty() ? "..." : ", ...";
  S += ")";
  if (Type *R = F->Ty ? F->Ty->getResult() : nullptr; R && !R->isVoid())
    S += " -> " + R->str();
  return S;
}

/// What can be written for a value of type \p T, when they are few.
static std::vector<std::string> valuesOf(Type *T) {
  if (T && T->isBool())
    return {"true", "false"};
  std::vector<std::string> Values;
  if (auto *E = llvm::dyn_cast_or_null<EnumType>(T))
    for (const EnumDecl::Variant &V : E->getDecl()->Variants)
      Values.push_back((E->getDecl()->origin()->Name + "::" + V.Name).str());
  return Values;
}

void Sema::addSignature(const FunctionDecl *F, unsigned Rank, bool Method) {
  sverd::Signature S;
  S.Label = "fn " + F->Name.str() + "(";
  // The receiver is written before the name.
  for (size_t I = Method; I < F->Params.size(); ++I) {
    const VarDecl *P = F->Params[I];
    std::string T = P->Ty ? P->Ty->str() : "?";
    S.Params.push_back({P->Name.str() + ": " + T, T, valuesOf(P->Ty)});
    S.Label += (I > Method ? ", " : "") + S.Params.back().Text;
  }
  if (F->IsVariadic)
    S.Label += S.Params.empty() ? "..." : ", ...";
  S.Label += ")";
  if (Type *R = F->Ty ? F->Ty->getResult() : nullptr; R && !R->isVoid())
    S.Label += " -> " + R->str();
  for (const GenericParam &G : F->Generics)
    S.Generics.push_back(G.Name.str());
  // Those of a concept, in the body of a generic, are met twice.
  for (const sverd::Signature &Other : Signatures)
    if (Other.Label == S.Label)
      return;
  S.Variadic = F->IsVariadic;
  S.Loc = F->Loc;
  S.Rank = Rank;
  Signatures.push_back(std::move(S));
}

/// Of what the language has: `fn pow(x, y)`.
void Sema::addSignature(StringRef Label) {
  size_t Open = Label.find('('), Close = Label.find(')');
  if (Open == StringRef::npos || Close == StringRef::npos)
    return;
  sverd::Signature S;
  S.Label = Label.str();
  llvm::SmallVector<StringRef> Params;
  Label.slice(Open + 1, Close).split(Params, ", ", -1, /*KeepEmpty=*/false);
  for (StringRef P : Params) {
    S.Params.push_back({P.str(), P.split(": ").second.str(), {}});
    S.Variadic |= P.ends_with("...");
  }
  S.Doc = languageDoc(Ctx.SignaturesOf).str();
  Signatures.push_back(std::move(S));
}

StringRef sverd::languageDoc(StringRef Name) {
  return llvm::StringSwitch<StringRef>(Name)
      .Case("len", "The number of elements, over all the dimensions.")
      .Case("extent", "The number of elements along the dimension `d`, counted "
                      "from 0.\n- `d`: The dimension, from 0.")
      .Case("stride", "How many elements apart two neighbours along the "
                      "dimension `d` are in memory, as the `lda` of a "
                      "matrix.\n- `d`: The dimension, from 0.")
      .Case("as_ptr",
            "A pointer to the first element, for a function of C or Fortran.")
      .Case("as_mut_ptr", "A pointer to the first element, to write through, "
                          "for a function of C or Fortran.")
      .Case("view", "The whole array as a view, which reads it without a copy.")
      .Case("view_mut", "The whole array as a view that can write it.")
      .Case("clone", "An array of its own, with a copy of each element.")
      .Case("split_at",
            "Two views that share nothing: `left`, the first `k` indices of "
            "the last dimension, and `right`, the others. `split_at(k, d)` "
            "cuts along the dimension `d`.\n- `k`: How many indices the left "
            "part has.")
      .Case("offset", "The pointer `n` elements further; `unsafe`.\n- `n`: How "
                      "many elements to move by; it may be negative.")
      .Case("read",
            "The value pointed to, read without taking it away; `unsafe`.")
      .Case("write", "`v` written there, without destroying what was; "
                     "`unsafe`.\n- `v`: The value, moved there.")
      .Case("new", "An array of zeros with these extents, one per dimension: "
                   "`Array::<f64, 2>::new(nx, ny)`.\n- `extents...`: The "
                   "number of elements along each dimension.")
      .Case("like", "An array of zeros with the extents of `v`, an array or a "
                    "view of the same rank.\n- `v`: The array or the view "
                    "whose extents it has.")
      .Case("from_raw", "A view of the memory at `p`, with these extents. "
                        "`unsafe`: nothing says what the memory is.\n- `p`: "
                        "The first element.\n- `extents...`: The number of "
                        "elements along each dimension.")
      .Case("from_raw_strides",
            "A view of the memory at `p`, with these extents, then the strides "
            "its layout keeps (the `lda` of a matrix). `unsafe`.\n- `p`: The "
            "first element.\n- `extents...`: The number of elements along each "
            "dimension.\n- `strides...`: The strides the layout keeps, in "
            "elements.")
      .Case("from_raw_like", "A view of the memory at `p`, with the extents of "
                             "`v`. `unsafe`.\n- `p`: The first element.\n- "
                             "`v`: The array or the view whose extents it has.")
      .Case("drop", "Destroys `x` now instead of at the end of its block.\n- "
                    "`x`: The value, which is consumed.")
      .Case("sqrt",
            "The square root.\n- `x`: A number; NaN when it is negative.")
      .Case("exp", "`e` to the power `x`.\n- `x`: The exponent.")
      .Case("log",
            "The natural logarithm.\n- `x`: A number; NaN when it is negative.")
      .Case("sin", "The sine; `x` in radians.\n- `x`: An angle in radians.")
      .Case("cos", "The cosine; `x` in radians.\n- `x`: An angle in radians.")
      .Case("tan", "The tangent; `x` in radians.\n- `x`: An angle in radians.")
      .Case("floor",
            "The greatest whole number not above `x`.\n- `x`: A number.")
      .Case("ceil", "The least whole number not below `x`.\n- `x`: A number.")
      .Case("pow",
            "`x` to the power `y`.\n- `x`: The base.\n- `y`: The exponent.")
      .Case("hypot", "`sqrt(x * x + y * y)`, without overflow on the way.\n- "
                     "`x`: One side.\n- `y`: The other.")
      .Case("fma", "`x * y + z`, rounded once.\n- `x`: A factor.\n- `y`: The "
                   "other.\n- `z`: What is added to the product.")
      .Case("abs", "The absolute value.\n- `x`: A number.")
      .Case("min", "The smaller of the two.\n- `x`: A number; the other is "
                   "returned when it is NaN.\n- `y`: The same.")
      .Case("max", "The greater of the two.\n- `x`: A number; the other is "
                   "returned when it is NaN.\n- `y`: The same.")
      .Case("sum", "The sum of the elements of an array or of an expression of "
                   "arrays, without a temporary: `sum(a * b)`. The order is "
                   "not said; 0 when there is no element.\n- `array`: An "
                   "array, a view, or an expression of them.")
      .Case("product",
            "The product of the elements of an array or of an expression of "
            "arrays. The order is not said; 1 when there is no element.\n- "
            "`array`: An array, a view, or an expression of them.")
      .Case("minval", "The smallest element of an array or of an expression of "
                      "arrays. A NaN is ignored.\n- `array`: An array, a view, "
                      "or an expression of them.")
      .Case("maxval", "The greatest element of an array or of an expression of "
                      "arrays: `maxval(abs(a))`. A NaN is ignored.\n- `array`: "
                      "An array, a view, or an expression of them.")
      .Case("any",
            "Whether an element of a mask is true: `any(a > 1.0)`.\n- `array`: "
            "A mask: an array of `bool`, or a condition on arrays.")
      .Case("all",
            "Whether every element of a mask is true: `all(a == b)`.\n- "
            "`array`: A mask: an array of `bool`, or a condition on arrays.")
      .Case("count",
            "How many elements of a mask are true: `count(a > 1.0)`.\n- "
            "`array`: A mask: an array of `bool`, or a condition on arrays.")
      .Case("panic", "Stops the program with this message and the place of the "
                     "call.\n- `message`: The text that is written.")
      .Case("assert",
            "Stops the program when the condition is false. "
            "`-fno-assert` removes it.\n- `condition`: What must be true.")
      .Case("sizeof",
            "The size of a value of the type, in bytes.\n- `T`: The type.")
      .Case("is_copy", "Whether the values of the type are copied, not moved.")
      .Case("Array", "An array on the heap: elements of type `T`, `R` "
                     "dimensions, the first varying fastest. It is moved, not "
                     "copied, and frees its memory.")
      .Case("View",
            "Elements that belong to another, read through `View<T, R>` or "
            "written through `View<mut T, R>`. A third argument, `Strided`, is "
            "for those that are not contiguous.")
      .Case("Strided",
            "The elements along the first dimension need not be contiguous.")
      .Case("ColMajor", "The first dimension is contiguous and varies fastest, "
                        "as in Fortran: the default.")
      .Case("Copy", "A type whose values are copied, not moved.")
      .Case("isize", "A signed integer of the size of a pointer: that of "
                     "indices and extents.")
      .Case("usize", "An unsigned integer of the size of a pointer.")
      .Case("try", "The value of a `Result` or an `Option`, or the function "
                   "returns its error, or `None`.")
      .Case("parallel", "`parallel for`: the iterations may run in any order, "
                        "or together; `-fthreads` shares them between threads.")
      .Case("reduce", "`reduce(+: s) for ...`: each iteration adds to `s`, in "
                      "an order that is not said, so that the loop vectorises. "
                      "Also `*`, `min`, `max`, `&`, `|`, `^`, `&&`, `||`.")
      .Case("unsafe", "A block that may call C, follow pointers, and do what "
                      "the compiler cannot check.")
      .Case("where",
            "`where m { x = ...; } else { ... }`: assignments of arrays, for "
            "the elements whose mask is true, then for the others.")
      .Case("inline", "The function is always inlined.")
      .Case("noinline", "The function is never inlined.")
      .Case("cold",
            "The function is seldom called, as one that reports an error.")
      .Case("pure", "The function has no effect: it writes only its own "
                    "variables and calls only pure functions. Checked.")
      .Case("elemental", "A pure function of values, which is also called on "
                         "arrays, element by element.")
      .Case("may_alias", "The parameter may overlap the others.")
      .Case("replaces",
            "The function may replace or move what the parameter refers to: "
            "what was borrowed from it before the call is dead after.")
      .Case("export_name",
            "`export_name(\"symbol\")`: the name the linker sees.")
      .Default("");
}

void Sema::offer(Completion::Kind K, StringRef Name, const Twine &Detail,
                 SourceLoc Loc, unsigned Rank) {
  if (Name.empty() || Name == "_" || Ctx.isCompletion(Name) ||
      isInternal(Name, Loc))
    return;
  if (!Loc.isValid() && Name == Ctx.SignaturesOf &&
      (K == Completion::Function || K == Completion::Method))
    addSignature(Detail.str());
  for (Completion &C : Completions)
    if (C.Name == Name) {
      // A name nearer masks the others; functions are overloads.
      bool Fns = K == Completion::Function || K == Completion::Method;
      if (Fns && C.K == K && C.Detail != Detail.str())
        C.Overloads.push_back(Loc);
      return;
    }
  Completions.push_back({K, Name.str(), Detail.str(), Loc, Rank});
  // What is of the language has no declaration to take a comment from.
  if (!Loc.isValid() && K != Completion::TypeParameter &&
      K != Completion::Module)
    Completions.back().Doc = languageDoc(Name).str();
}

unsigned Sema::rankOf(const ModuleInfo *M, SourceLoc Loc) const {
  if (Loc.isPrelude())
    return 3;
  return M == CurModule || !MultiModule ? 1 : 2;
}

void Sema::offerFunction(const FunctionDecl *F, unsigned Rank, bool Method) {
  if (!F->Ty || F->Unsupported || F->IsOperator || F->IsDestructor ||
      F->Name.starts_with("operator"))
    return;
  if (F->Name == Ctx.SignaturesOf)
    addSignature(F, Rank, Method);
  offer(Method ? Completion::Method : Completion::Function, F->Name,
        signature(F), F->Loc, Rank);
}

bool Sema::holdsCursor(const FunctionDecl *F) const {
  return F->Body && F->BodyBegin.isValid() && F->End.isValid() &&
         F->BodyBegin.Offset <= Ctx.CompletionLoc.Offset &&
         Ctx.CompletionLoc.Offset < F->End.Offset;
}

void Sema::offerVariants(const EnumDecl *D, bool Qualified) {
  for (const EnumDecl::Variant &V : D->Variants) {
    std::string Detail = D->Ty ? D->Ty->str() : D->Name.str();
    if (!V.Payload.empty()) {
      Detail += " (";
      for (size_t I = 0; I != V.Payload.size(); ++I)
        Detail += (I ? ", " : "") + (V.Payload[I] ? V.Payload[I]->str() : "?");
      Detail += ")";
    }
    std::string Name =
        Qualified ? (D->origin()->Name + "::" + V.Name).str() : V.Name.str();
    if (V.Name == Ctx.SignaturesOf && !V.Payload.empty()) {
      sverd::Signature S;
      S.Label = V.Name.str() + "(";
      for (Type *T : V.Payload) {
        std::string Text = T ? T->str() : "?";
        S.Label += (S.Params.empty() ? "" : ", ") + Text;
        S.Params.push_back({Text, Text, valuesOf(T)});
      }
      S.Label += ") -> " + (D->Ty ? D->Ty->str() : D->Name.str());
      for (const GenericParam &G : D->origin()->Generics)
        S.Generics.push_back(G.Name.str());
      S.Loc = V.Loc;
      Signatures.push_back(std::move(S));
    }
    offer(Completion::Variant, Name, Detail, V.Loc, 0);
  }
}

/// The types that have a name here; with \p Values, where a value is
/// expected: those are written before `::` or `{`.
void Sema::offerTypes(bool Values) {
  for (const auto &[Name, TP] : TypeScope)
    if (Values || !TP->isValueParam())
      offer(TP->isValueParam() ? Completion::Constant
                               : Completion::TypeParameter,
            Name, TP->isValueParam() ? "isize" : "", SourceLoc(), 0);
  for (const auto &[Name, S] : Structs)
    offer(Completion::Struct, Name, "struct " + Name + generics(S->Generics),
          S->Loc, rankOf(S->Module, S->Loc));
  for (const auto &[Name, E] : Enums)
    offer(Completion::Enum, Name, "enum " + Name + generics(E->Generics),
          E->Loc, rankOf(E->Module, E->Loc));
  for (const char *Name : {"i8", "i16", "i32", "i64", "isize", "u8", "u16",
                           "u32", "u64", "usize", "f32", "f64", "bool", "void"})
    if (Type *T = Ctx.lookupBuiltin(Name); T && !(Values && T->isVoid()))
      offer(Completion::Type, Name, "", SourceLoc(), 3);
  offer(Completion::Type, "Array", "Array<T, R>", SourceLoc(), 3);
  offer(Completion::Type, "View", "View<T, R>", SourceLoc(), 3);
  if (MultiModule && CurModule)
    for (const ModuleInfo::Import &I : CurModule->Imports)
      if (I.Module && !I.IsC)
        offer(Completion::Module, I.Name, "module", SourceLoc(), 2);
}

void Sema::offerVariables() {
  for (auto It = Scopes.rbegin(); It != Scopes.rend(); ++It)
    for (const auto &[Name, V] : *It) {
      size_t Before = Completions.size();
      offer(Completion::Variable, Name, V->Ty ? V->Ty->str() : "", V->Loc, 0);
      if (Completions.size() == Before)
        continue;
      Completions.back().Mutable = V->Mutable;
      // A value that is called.
      Type *T = V->Ty ? withoutReferences(V->Ty) : nullptr;
      if (auto *C = llvm::dyn_cast_or_null<StructType>(T);
          C && C->getDecl()->ClosureOf && Name == Ctx.SignaturesOf) {
        addSignature(C->getDecl()->ClosureOf->Fn, 0, /*Method=*/false);
        if (!Signatures.empty())
          Signatures.back().Label.replace(0, strlen("fn lambda"), Name.str());
      } else if (auto *TP = llvm::dyn_cast_or_null<TypeParamType>(T);
                 auto *F = TP ? Env.callable(TP)
                              : llvm::dyn_cast_or_null<FunctionType>(T)) {
        if (Name != Ctx.SignaturesOf)
          continue;
        sverd::Signature S;
        S.Label = Name.str() + "(";
        for (Type *P : F->getParams()) {
          S.Label += (S.Params.empty() ? "" : ", ") + P->str();
          S.Params.push_back({P->str(), P->str(), valuesOf(P)});
        }
        S.Label += ") -> " + F->getResult()->str();
        S.Loc = V->Loc;
        Signatures.push_back(std::move(S));
      }
    }
}

//===----------------------------------------------------------------------===//
// What a name is
//===----------------------------------------------------------------------===//

void Sema::note(Completion C) {
  if (!Ctx.Indexing) {
    Use = std::move(C);
    return;
  }
  // What the parser made, such as the `next` of a loop, has the place of
  // something else.
  const SourceManager &SM = Diags.getSourceManager();
  StringRef Text = SM.getTextFrom(Ctx.Asked);
  if (!Text.consume_front(C.Name) ||
      (!Text.empty() && (llvm::isAlnum(Text[0]) || Text[0] == '_')))
    return;
  Uses.push_back({Ctx.Asked, C.K,
                  SM.getTextFrom(Ctx.Asked).take_front(C.Name.size()), C.Loc,
                  C.Fixed, C.K == Completion::Variable ? UseVar : nullptr});
}

void Sema::noteConcept(const ConceptDecl *C) {
  note(Completion{Completion::Concept, C->Name.str(),
                  "concept " + C->Name.str() + generics(C->Generics), C->Loc});
}

void Sema::noteTypeParam(const GenericParam &P) {
  note(Completion{Completion::TypeParameter, P.Name.str(),
                  P.Name.str() + (P.isValue() ? ": isize" : ""), P.Loc});
}

void Sema::noteAssoc(const ConceptDecl *C, unsigned Index) {
  const ConceptDecl::Associated &A = C->AssocTypes[Index];
  note(Completion{Completion::Type, A.Name.str(),
                  "type " + A.Name.str() + " of " + C->Name.str(), A.Loc});
}

void Sema::noteFunction(const FunctionDecl *F) {
  Completion C{Completion::Function, F->Name.str(), signature(F), F->Loc};
  C.Fixed =
      F->IsExternC || F->IsDestructor || (F->Name == "main" && !F->ImplOf);
  note(std::move(C));
}

void Sema::noteVariable(const VarDecl *V) {
  // Its type may not be known yet: findDeclared() says it.
  UseVar = V;
  note(Completion{Completion::Variable, V->Name.str(), "", V->Loc});
}

void Sema::noteVariant(const EnumDecl *D, const EnumDecl::Variant &V) {
  std::string Detail = (D->origin()->Name + "::" + V.Name).str();
  for (size_t I = 0; I != V.Payload.size(); ++I)
    Detail += (I ? ", " : "(") + (V.Payload[I] ? V.Payload[I]->str() : "?") +
              (I + 1 == V.Payload.size() ? ")" : "");
  note(Completion{Completion::Variant, V.Name.str(), Detail, V.Loc});
}

void Sema::noteModule(const ModuleInfo *M, StringRef Name) {
  note(Completion{Completion::Module, Name.str(), "module " + Name.str()});
}

/// `struct Point { x: f64, y: f64 }`.
static std::string shown(const StructDecl *S) {
  std::string T = "struct " + S->Name.str() + generics(S->Generics);
  if (S->Loc.isPrelude() || S->Fields.empty())
    return T;
  T += " {\n";
  for (const FieldDecl *F : S->Fields)
    T += "    " + F->Name.str() + ": " + (F->Ty ? F->Ty->str() : "?") + ",\n";
  return T + "}";
}

static std::string shown(const EnumDecl *E) {
  std::string T = "enum " + E->Name.str() + generics(E->Generics) + " { ";
  for (size_t I = 0; I != E->Variants.size(); ++I)
    T += (I ? ", " : "") + E->Variants[I].Name.str();
  return T + " }";
}

void Sema::noteType(const Type *T) {
  if (const auto *S = dyn_cast<StructType>(T))
    note(Completion{Completion::Struct, S->getDecl()->Name.str(),
                    shown(S->getDecl()), S->getDecl()->origin()->Loc});
  else if (const auto *E = dyn_cast<EnumType>(T))
    note(Completion{Completion::Enum, E->getDecl()->Name.str(),
                    shown(E->getDecl()), E->getDecl()->origin()->Loc});
  else if (!T->isError())
    note(Completion{Completion::Type, T->str(), T->str()});
}

void Sema::noteTypeName(StringRef Name, SourceLoc Loc) {
  if (const ModuleInfo *M = importedModule(Name))
    return noteModule(M, Name);
  if (auto It = TypeScope.find(Name); It != TypeScope.end()) {
    std::string Detail = Name.str();
    if (It->second->isValueParam())
      Detail += ": isize";
    for (const ConstraintEnv::Bound &B : Env.concepts(It->second))
      Detail += (Detail == Name ? ": " : " + ") + B.Concept->str();
    note(Completion{Completion::TypeParameter, Name.str(), Detail,
                    It->second->Loc});
  } else if (auto S = Structs.find(nameAt(Name, Loc)); S != Structs.end())
    note(Completion{Completion::Struct, Name.str(), shown(S->second),
                    S->second->Loc});
  else if (auto E = Enums.find(Name); E != Enums.end())
    note(Completion{Completion::Enum, Name.str(), shown(E->second),
                    E->second->Loc});
  else if (Ctx.lookupBuiltin(Name) || Name == "Array" || Name == "View")
    note(Completion{Completion::Type, Name.str(), Name.str()});
  if (Use && !Use->Loc.isValid())
    Use->Doc = languageDoc(Name).str();
}

void Sema::noteUse(const Expr *E) {
  auto Const = [&](const ConstDecl *C) {
    note(Completion{Completion::Constant, C->Name.str(),
                    "const " + C->Name.str() + ": " +
                        (C->Ty ? C->Ty->str() : "?"),
                    C->Loc});
  };
  if (const auto *N = dyn_cast<NameExpr>(E)) {
    if (!Ctx.isQueried(N->Loc))
      return;
    if (N->Var)
      noteVariable(N->Var);
    else if (N->Fn)
      noteFunction(N->Fn);
    else if (N->Const)
      Const(N->Const);
    else if (N->ValueParam)
      noteTypeName(N->Name, N->Loc);
  } else if (const auto *P = dyn_cast<PathExpr>(E)) {
    if (Ctx.isQueried(P->Loc))
      noteTypeName(P->Qualifier, P->Loc);
    if (!Ctx.isQueried(P->NameLoc))
      return;
    if (P->Enum)
      noteVariant(P->Enum, P->Enum->Variants[P->Variant]);
    else if (P->Fn)
      noteFunction(P->Fn);
    else if (P->Const)
      Const(P->Const);
  } else if (const auto *F = dyn_cast<FieldExpr>(E)) {
    if (Ctx.isQueried(F->NameLoc) && F->Field)
      note(Completion{Completion::Field, F->Name.str(),
                      F->Name.str() + ": " + E->Ty->str(), F->Field->Loc});
  } else if (const auto *L = dyn_cast<StructLitExpr>(E)) {
    if (Ctx.isQueried(L->Loc))
      noteTypeName(L->Qualifier.empty() ? L->Name : L->Qualifier, L->Loc);
    if (L->Struct)
      for (const StructLitExpr::FieldInit &I : L->Fields)
        for (const FieldDecl *F : L->Struct->Fields)
          if (Ctx.isQueried(I.Loc) && F->Name == I.Name)
            note(Completion{Completion::Field, F->Name.str(),
                            F->Name.str() + ": " + (F->Ty ? F->Ty->str() : "?"),
                            F->Loc});
  } else if (const auto *Lam = dyn_cast<LambdaExpr>(E)) {
    for (const LambdaExpr::Capture &C : Lam->Captures)
      if (Ctx.isQueried(C.Loc))
        if (const VarDecl *V = lookupVar(C.Name)) {
          noteVariable(V);
          if (Ctx.Indexing && C.Inner)
            SameName.push_back({C.Inner->Loc, V->Loc});
        }
  }
}

void Sema::findDeclared() {
  auto Params = [&](const std::vector<GenericParam> &Of) {
    for (const GenericParam &P : Of)
      if (Ctx.isQueried(P.Loc))
        noteTypeParam(P);
  };
  auto Named = [&](const std::vector<GenericParam> &Of, StringRef Name,
                   SourceLoc At) {
    for (const GenericParam &P : Of)
      if (P.Name == Name && Ctx.isQueried(At))
        noteTypeParam(P);
  };
  auto Where = [&](const std::vector<GenericParam> &Of,
                   const std::vector<WherePredicate> &Preds) {
    for (const WherePredicate &W : Preds)
      if (!W.Cond)
        Named(Of, W.Param, W.Loc);
  };
  auto Function = [&](const FunctionDecl *F) {
    if (Ctx.isQueried(F->Loc) && F->Name != "lambda")
      noteFunction(F);
    Params(F->Generics);
    Where(F->Generics, F->Where);
    for (const VarDecl *P : F->Params)
      if (Ctx.isQueried(P->Loc))
        noteVariable(P);
  };
  if (!Use) {
    for (const FunctionDecl *F : Unit->Functions)
      Function(F);
    for (const FunctionDecl *F : Unit->Lambdas)
      Function(F);
    for (const ConceptDecl *C : Unit->Concepts) {
      if (Ctx.isQueried(C->Loc))
        noteConcept(C);
      Params(C->Generics);
      for (const ConceptDecl::Required &R : C->Requires) {
        if (R.Concept && Ctx.isQueried(R.Loc))
          noteConcept(R.Concept);
        for (const TypeRepr *A : R.Args)
          if (A->K == TypeRepr::Named)
            Named(C->Generics, A->Name, A->Loc);
      }
      for (size_t I = 0; I != C->AssocTypes.size(); ++I) {
        if (Ctx.isQueried(C->AssocTypes[I].Loc))
          noteAssoc(C, I);
        for (const ConceptDecl::Associated::Bound &B : C->AssocTypes[I].Bounds)
          if (B.Concept && Ctx.isQueried(B.Loc))
            noteConcept(B.Concept);
      }
      for (const FunctionDecl *F : C->Requirements)
        Function(F);
    }
    for (const ConceptImplDecl *I : Unit->ConceptImpls) {
      Params(I->Generics);
      Where(I->Generics, I->Where);
      if (I->Concept && Ctx.isQueried(I->ConceptRepr->Loc))
        noteConcept(I->Concept);
      if (I->Concept)
        for (const ConceptImplDecl::Associated &A : I->AssocTypes)
          for (size_t K = 0; K != I->Concept->AssocTypes.size(); ++K)
            if (I->Concept->AssocTypes[K].Name == A.Name &&
                Ctx.isQueried(A.Loc))
              noteAssoc(I->Concept, K);
      if (Ctx.Indexing && I->Concept)
        for (size_t K = 0; K != I->Given.size(); ++K)
          if (I->Given[K])
            SameName.push_back(
                {I->Given[K]->Loc, I->Concept->Requirements[K]->Loc});
    }
    if (Ctx.Indexing)
      for (const ModuleInfo *M : Unit->Modules)
        for (const ModuleInfo::Import &I : M->Imports)
          if (!I.IsC && Ctx.isQueried(I.Loc))
            noteModule(I.Module, I.Name);
    for (const ConstDecl *C : Unit->Consts)
      if (Ctx.isQueried(C->Loc))
        note(Completion{Completion::Constant, C->Name.str(),
                        "const " + C->Name.str() + ": " +
                            (C->Ty ? C->Ty->str() : "?"),
                        C->Loc});
    for (const StructDecl *S : Unit->Structs) {
      if (Ctx.isQueried(S->Loc))
        note(Completion{Completion::Struct, S->Name.str(), shown(S), S->Loc});
      Params(S->Generics);
      Where(S->Generics, S->Where);
      for (const FieldDecl *F : S->Fields)
        if (Ctx.isQueried(F->Loc))
          note(Completion{Completion::Field, F->Name.str(),
                          F->Name.str() + ": " + (F->Ty ? F->Ty->str() : "?"),
                          F->Loc});
    }
    for (const EnumDecl *E : Unit->Enums) {
      if (Ctx.isQueried(E->Loc))
        note(Completion{Completion::Enum, E->Name.str(), shown(E), E->Loc});
      Params(E->Generics);
      Where(E->Generics, E->Where);
      for (const EnumDecl::Variant &V : E->Variants)
        if (Ctx.isQueried(V.Loc))
          noteVariant(E, V);
    }
  }
  if (Use && Use->K == Completion::Variable && UseVar && UseVar->Ty)
    Use->Detail = UseVar->Name.str() + ": " + UseVar->Ty->str();
}

void Sema::completeDropped(const ModuleInfo *M) {
  if (!Completions.empty() || Ctx.CompletionAt < ASTContext::CP_Type)
    return;
  ModuleScope InModule(*this, M);
  if (Ctx.CompletionAt == ASTContext::CP_Concept)
    return completeConcept();
  for (StringRef Name : Ctx.CompletionParams)
    offer(Completion::TypeParameter, Name, "", SourceLoc(), 0);
  if (Ctx.CompletionAt != ASTContext::CP_Param)
    completeType();
}

void Sema::completeType() {
  if (!llvm::all_of(Completions, [](const Completion &C) {
        return C.K == Completion::TypeParameter;
      }))
    return;
  // `impl Numeric<Cx> for Cx`.
  if (Ctx.CompletionAt == ASTContext::CP_Impl)
    for (const auto &[Name, C] : Concepts)
      offer(Completion::Concept, Name,
            "concept " + Name + generics(C->Generics), C->Loc,
            rankOf(C->Module, C->Loc));
  offerTypes(/*Values=*/false);
  for (const char *Name : {"fn", "mut"})
    offer(Completion::Keyword, Name, "", SourceLoc(), 4);
}

void Sema::completeConcept() {
  if (!Completions.empty())
    return;
  for (const auto &[Name, C] : Concepts)
    offer(Completion::Concept, Name, "concept " + Name + generics(C->Generics),
          C->Loc, rankOf(C->Module, C->Loc));
  offer(Completion::Concept, "Copy", "concept Copy<T>", SourceLoc(), 3);
  offer(Completion::Keyword, "fn", "", SourceLoc(), 4);
}

void Sema::completeName(Type *Hint, bool IsStmt) {
  if (!Completions.empty())
    return;
  // The variants of the enum that is expected.
  if (auto *E = llvm::dyn_cast_or_null<EnumType>(Hint))
    offerVariants(E->getDecl(), /*Qualified=*/true);
  offerVariables();
  std::set<const FunctionDecl *> Offered;
  for (const auto &[Name, TP] : TypeScope)
    for (const FunctionDecl *S : Env.slots(TP)) {
      const FunctionDecl *R = S->SlotConcept->Requirements[S->SlotIndex];
      if (R->TakesSelf && Offered.insert(R).second)
        offerFunction(S, 1);
    }
  // Called on a type that has them, `solve(a, b)`.
  for (const auto &[Name, C] : Concepts)
    for (const FunctionDecl *R : C->Requirements)
      if (R->TakesSelf && !Offered.count(R))
        offerFunction(R, rankOf(C->Module, C->Loc));
  for (const auto &[Name, C] : Consts)
    offer(Completion::Constant, Name, C->Ty ? C->Ty->str() : "", C->Loc,
          rankOf(C->Module, C->Loc));
  for (const auto &[Name, Fns] : Functions)
    for (const FunctionDecl *F : Fns)
      if (F->Name != "main" || F->IsExternC)
        offerFunction(F, rankOf(F->Module, F->Loc));
  offerTypes(/*Values=*/true);
  for (MathFn Fn = MathFn::Sqrt;; Fn = MathFn(unsigned(Fn) + 1)) {
    static const char *const Args[] = {"", "x", "x, y", "x, y, z"};
    offer(Completion::Function, getMathFnName(Fn),
          Twine("fn ") + getMathFnName(Fn) + "(" + Args[getMathFnArity(Fn)] +
              ")",
          SourceLoc(), 3);
    if (Fn == MathFn::Max)
      break;
  }
  for (const char *Name :
       {"sum", "product", "minval", "maxval", "any", "all", "count"})
    offer(Completion::Function, Name, Twine("fn ") + Name + "(array)",
          SourceLoc(), 3);
  offer(Completion::Function, "panic", "fn panic(message)", SourceLoc(), 3);
  offer(Completion::Function, "assert", "fn assert(condition: bool)",
        SourceLoc(), 3);
  offer(Completion::Function, "sizeof", "sizeof(T) -> isize", SourceLoc(), 3);
  offer(Completion::Function, "is_copy", "is_copy<T> -> bool", SourceLoc(), 3);
  for (const char *Name : {"true", "false", "try"})
    offer(Completion::Keyword, Name, "", SourceLoc(), 4);
  if (IsStmt)
    for (const char *Name :
         {"let", "if", "for", "while", "match", "return", "break", "continue",
          "parallel", "reduce", "unsafe", "where"})
      offer(Completion::Keyword, Name, "", SourceLoc(), 4);
}

/// Whether `recv.f(...)` can be a call of \p F: what the first parameter
/// takes (Sema::borrowsReceiver), and what the `where` clause says of it.
bool Sema::takesReceiver(FunctionDecl *F, Expr *Recv) {
  if (F->Params.empty() || !F->Ty || F->Unsupported || !F->Params[0]->Ty ||
      F->Params[0]->Ty->isError())
    return false;
  Type *T = Recv->Ty;
  auto Takes = [&](Type *P) {
    if (!F->isGeneric() || !P->isDependent()) {
      bool NeedsMut = false;
      return isCoercible(T, P) || canViewArg(Recv, P, NeedsMut) || NeedsMut;
    }
    Deduction D;
    for (const GenericParam &G : F->Generics)
      D.Params.push_back(G.Ty);
    D.Bound.assign(D.Params.size(), nullptr);
    if (!unify(P, T, D))
      return false;
    for (size_t I = 0; I != D.Params.size(); ++I) {
      Type *X = D.Bound[I];
      if (!X || X->isValue())
        continue;
      if (D.Params[I]->isCopy() && X->isMoveOnly())
        return false;
      if (Env.callable(D.Params[I]) && !isa<FunctionType>(X) &&
          !isa<TypeParamType>(X) &&
          !(isa<StructType>(X) && cast<StructType>(X)->getDecl()->ClosureOf))
        return false;
      for (const ConstraintEnv::Bound &B : Env.concepts(D.Params[I])) {
        std::string Why;
        SourceLoc WhyLoc;
        // Of several parameters, the others are not known yet.
        if (B.Concept->TypeArgs.empty() &&
            !satisfies(X, B.Concept, Why, WhyLoc))
          return false;
      }
    }
    return true;
  };
  Type *P = F->Params[0]->Ty;
  if (Takes(P))
    return true;
  auto *R = dyn_cast<ReferenceType>(P);
  return R && !isa<ReferenceType>(T) && Takes(R->getPointee());
}

void Sema::completeMember(Expr *Base) {
  if (!Completions.empty() || !Base->Ty || Base->Ty->isError())
    return;
  Type *T = withoutReferences(Base->Ty);
  auto Builtin = [&](const char *Name, const Twine &Detail) {
    offer(Completion::Method, Name, Detail, SourceLoc(), 1);
  };
  if (auto *S = dyn_cast<StructType>(T))
    for (const FieldDecl *F : S->getDecl()->Fields)
      if (!fieldHidden(S->getDecl(), F, Ctx.CompletionLoc))
        offer(Completion::Field, F->Name, F->Ty ? F->Ty->str() : "", F->Loc, 0);
  if (auto *D = dyn_cast<DescriptorType>(T)) {
    std::string E = D->getElement()->str(), R = Ctx.rankValue(D)->str();
    Builtin("len", "fn len() -> isize");
    Builtin("extent", "fn extent(d: isize) -> isize");
    Builtin("stride", "fn stride(d: isize) -> isize");
    Builtin("as_ptr", "fn as_ptr() -> *" + E);
    if (auto *V = dyn_cast<ViewType>(T); !V || V->isMut())
      Builtin("as_mut_ptr", "fn as_mut_ptr() -> *mut " + E);
    if (isa<HeapArrayType>(T)) {
      Builtin("view", "fn view() -> View<" + E + ", " + R + ">");
      Builtin("view_mut", "fn view_mut() -> View<mut " + E + ", " + R + ">");
      Builtin("clone", "fn clone() -> " + T->str());
    }
    Builtin("split_at", "fn split_at(k: isize) -> Split");
  }
  if (auto *P = dyn_cast<PointerType>(T); P && !P->getPointee()->isVoid()) {
    std::string E = P->getPointee()->str();
    Builtin("offset", "fn offset(n: isize) -> " + P->str());
    Builtin("read", "fn read() -> " + E);
    if (P->isMut())
      Builtin("write", "fn write(v: " + E + ")");
  }
  // The functions whose first parameter takes it, as in a call.
  std::vector<FunctionDecl *> Fns;
  for (const auto &[Name, L] : Functions)
    Fns.insert(Fns.end(), L.begin(), L.end());
  for (const auto &[Name, L] : Methods)
    Fns.insert(Fns.end(), L.begin(), L.end());
  dropHidden(Fns);
  for (FunctionDecl *F : Fns)
    if (takesReceiver(F, Base)) {
      // Said last: what takes a value of any type, and what belongs to
      // another type (`File::open`, whose first parameter is a `str`).
      Type *P = withoutReferences(F->Params[0]->Ty);
      Type *Of = F->ImplTy;
      bool Far =
          isa<TypeParamType>(P) ||
          (Of && Of != T &&
           !(genericOrigin(Of) && genericOrigin(Of) == genericOrigin(T)));
      offerFunction(F, Far ? 4 : rankOf(F->Module, F->Loc), /*Method=*/true);
    }
  for (const auto &[Name, TP] : TypeScope)
    for (const FunctionDecl *S : Env.slots(TP))
      if (!S->Params.empty() && S->Params[0]->Ty &&
          withoutReferences(S->Params[0]->Ty) == T)
        offerFunction(S, 1, /*Method=*/true);
  // What the concepts it satisfies require of it.
  std::set<std::pair<StringRef, size_t>> Asked;
  for (const ConceptDecl *C : Unit->Concepts)
    for (const FunctionDecl *R : C->Requirements)
      if (R->TakesSelf && !isInternal(R->Name, SourceLoc()) &&
          !R->Name.starts_with("operator") &&
          Asked.insert({R->Name, R->Params.size()}).second)
        for (const FunctionDecl *S : receiverRequirements(
                 T, R->Name, R->Params.size(), Ctx.CompletionLoc))
          offerFunction(S, 2, /*Method=*/true);
}

/// What the module \p M gives to who imports it.
void Sema::completeExport(const ModuleInfo *M, bool Values) {
  if (!Completions.empty())
    return;
  auto &Names = ModuleNames[M];
  for (const auto &[Name, S] : Names.Structs)
    if (S->Module == M && S->IsPub)
      offer(Completion::Struct, Name, "struct " + Name + generics(S->Generics),
            S->Loc, 1);
  for (const auto &[Name, E] : Names.Enums)
    if (E->Module == M && E->IsPub)
      offer(Completion::Enum, Name, "enum " + Name + generics(E->Generics),
            E->Loc, 1);
  if (!Values)
    return;
  for (const auto &[Name, C] : Names.Consts)
    if (C->Module == M && C->IsPub)
      offer(Completion::Constant, Name, C->Ty ? C->Ty->str() : "", C->Loc, 0);
  for (const auto &[Name, Fns] : Names.Functions)
    for (const FunctionDecl *F : Fns)
      if (F->Module == M && F->IsPub)
        offerFunction(F, 0);
  // `linalg::dot(x, y)`: what its concepts require.
  for (const ConceptDecl *C : Unit->Concepts)
    if (C->Module == M && C->IsPub)
      for (const FunctionDecl *R : C->Requirements)
        if (R->TakesSelf)
          offerFunction(R, 0);
}

void Sema::completePath(const PathExpr *P) {
  if (!Completions.empty())
    return;
  if (Ctx.isCompletion(P->Qualifier))
    return completeName(nullptr, /*IsStmt=*/false);
  // `T::zero()`, `T::Real::zero()`.
  auto It = TypeScope.find(P->Qualifier);
  if (It != TypeScope.end() && !It->second->isValueParam()) {
    const Type *Self = P->QualRepr ? resolveType(P->QualRepr) : It->second;
    for (const FunctionDecl *S : Env.slots(It->second))
      if (S->SlotSelf == Self &&
          !S->SlotConcept->Requirements[S->SlotIndex]->TakesSelf)
        offerFunction(S, 0);
    return;
  }
  if (P->QualRepr && P->QualRepr->K == TypeRepr::Generic) {
    Type *T = resolveType(P->QualRepr);
    auto Make = [&](const char *Name, const char *Args) {
      offer(Completion::Function, Name,
            Twine("fn ") + Name + "(" + Args + ") -> " + T->str(), SourceLoc(),
            0);
    };
    if (isa<HeapArrayType>(T)) {
      Make("new", "extents...");
      Make("like", "v");
    } else if (isa<ViewType>(T)) {
      Make("from_raw", "p, extents...");
      Make("from_raw_strides", "p, extents..., strides...");
      Make("from_raw_like", "p, v");
    }
    return;
  }
  if (!P->QualRepr)
    if (const ModuleInfo *M = importedModule(P->Qualifier))
      return completeExport(M, /*Values=*/true);
  if (P->Qualifier == "std")
    offer(Completion::Function, "drop", "fn drop(x)", SourceLoc(), 0);
  // The type: of a generic, every instance has the functions of its impl.
  Type *T = P->QualRepr ? resolveType(P->QualRepr) : nullptr;
  if (auto E = Enums.find(P->Qualifier); E != Enums.end())
    offerVariants(E->second, /*Qualified=*/false);
  if (!T)
    T = lookupNamedType(P->Qualifier);
  if (!T || T->isError())
    return;
  std::vector<FunctionDecl *> Fns;
  for (const auto &[Key, L] : ImplFunctions)
    if (Key.first == T)
      Fns.insert(Fns.end(), L.begin(), L.end());
  if (const void *G = genericOrigin(T))
    for (const auto &[Key, L] : GenericImplFunctions)
      if (Key.first == G)
        Fns.insert(Fns.end(), L.begin(), L.end());
  dropHidden(Fns);
  // ImplFunctions is ordered by address: two runs say the same.
  llvm::sort(Fns, [](const FunctionDecl *A, const FunctionDecl *B) {
    return A->Loc.Offset < B->Loc.Offset;
  });
  for (const FunctionDecl *F : Fns)
    offerFunction(F, 1);
  if (T->isDependent())
    return;
  std::set<StringRef> Asked;
  for (const ConceptDecl *C : Unit->Concepts)
    for (const FunctionDecl *R : C->Requirements)
      if (!R->TakesSelf && Asked.insert(R->Name).second)
        for (const FunctionDecl *S :
             associatedFor(T, R->Name, Ctx.CompletionLoc))
          offerFunction(S, 2);
}

/// `T::` where a type is expected: the types of a module, or those that
/// the concepts of a parameter declare.
void Sema::completeAssoc(const TypeRepr *T) {
  if (!Completions.empty())
    return;
  if (!T->Inner)
    if (const ModuleInfo *M = importedModule(T->Name))
      return completeExport(M, /*Values=*/false);
  auto It = TypeScope.find(T->Name);
  if (T->Inner || It == TypeScope.end() || It->second->isValueParam())
    return;
  std::vector<ConceptDecl *> All;
  bool Ignored = false;
  for (const ConstraintEnv::Bound &B : Env.concepts(It->second))
    conceptClosure(B.Concept, All, Ignored, It->second);
  for (const ConceptDecl *C : All)
    for (const ConceptDecl::Associated &A : C->AssocTypes)
      offer(Completion::Type, A.Name, "type of " + C->str(), A.Loc, 0);
}

/// `Point { x: 1.0, `: the fields that are not given yet.
void Sema::completeField(const StructDecl *S, const StructLitExpr *L) {
  if (!Completions.empty() ||
      llvm::none_of(L->Fields, [&](const StructLitExpr::FieldInit &F) {
        return Ctx.isCompletion(F.Name);
      }))
    return;
  for (const FieldDecl *F : S->Fields)
    if (!fieldHidden(S, F, Ctx.CompletionLoc) &&
        llvm::none_of(L->Fields, [&](const StructLitExpr::FieldInit &G) {
          return G.Name == F->Name;
        }))
      offer(Completion::Field, F->Name, F->Ty ? F->Ty->str() : "", F->Loc, 0);
}
