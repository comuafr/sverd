//===- ASTContext.h - Owner of AST nodes and types --------------*- C++ -*-===//
#ifndef SVERD_AST_ASTCONTEXT_H
#define SVERD_AST_ASTCONTEXT_H

#include "sverd/AST/Type.h"
#include "sverd/Basic/SourceManager.h"
#include "llvm/ADT/StringRef.h"
#include <deque>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace sverd {

class Expr;
class Stmt;
class StructDecl;
class ConceptDecl;
class ConceptImplDecl;
class FunctionDecl;
/// The function that satisfies a requirement of a concept for a type
/// (plan §3.9); null for an operator of the language, such as `+` on
/// `f64`.
struct Witness {
  const FunctionDecl *Fn = nullptr;
  /// When Fn is null: an operator of the language, or what `clone` is for
  /// a type whose values are copied and for an `Array` (plan §3.5).
  enum Kind { Operator, Copy, ArrayClone } K = Operator;
  /// When Fn is a function of a generic impl (`impl<T> C<S<T>> for S<T>`):
  /// what its parameters stand for, for this type.
  std::vector<Type *> TypeArgs;
};
/// What each type parameter stands for.
using TypeMap = std::map<const TypeParamType *, Type *>;

struct MathFn;

/// Owns every AST node, HIR node and type of a compilation.
class ASTContext {
  std::map<llvm::StringRef, const FunctionDecl *> MathFns;
  std::vector<std::pair<void *, void (*)(void *)>> Nodes;
  std::deque<std::string> Strings;

  BuiltinType Builtins[BuiltinType::Void + 1];
  ErrorType Error;
  std::map<std::pair<Type *, bool>, PointerType *> Pointers;
  std::map<std::pair<Type *, bool>, ReferenceType *> References;
  std::map<std::pair<Type *, Type *>, ArrayType *> Arrays;
  std::map<int64_t, ConstIntType *> ConstInts;
  std::map<std::pair<int64_t, Type *>, ConstIntType *> TypedConstInts;
  std::map<std::tuple<Type *, const ConceptDecl *, unsigned>, AssocType *>
      Assocs;
  std::map<std::tuple<int, Type *, Type *>, ConstExprType *> ConstExprs;
  std::map<std::pair<Type *, unsigned>, HeapArrayType *> HeapArrays;
  std::map<std::pair<Type *, Type *>, HeapArrayType *> RankedArrays;
  std::map<std::tuple<Type *, bool, Type *, ViewLayout>, ViewType *>
      RankedViews;
  std::map<std::tuple<Type *, bool, unsigned, ViewLayout>, ViewType *> Views;
  std::map<std::tuple<std::vector<Type *>, Type *, bool>, FunctionType *>
      Functions;
  std::map<ViewType *, StructType *> Splits;
  std::map<std::pair<StructDecl *, std::vector<Type *>>, StructDecl *>
      Instances;
  std::vector<StructDecl *> InstanceList;
  /// Instances whose generic had no field types yet when they were made.
  std::vector<StructDecl *> Incomplete;
  unsigned InstanceDepth = 0;
  void completeInstance(StructDecl *D);
  std::map<std::pair<EnumDecl *, std::vector<Type *>>, EnumDecl *>
      EnumInstances;
  std::map<std::pair<ConceptDecl *, std::vector<Type *>>, ConceptDecl *>
      ConceptInstances;
  std::pair<const ConceptDecl *, ConceptDecl *> Rebind = {nullptr, nullptr};
  std::vector<EnumDecl *> EnumInstanceList, IncompleteEnums;
  void completeInstance(EnumDecl *D);

public:
  /// The functions on numbers that the library declares (MathFn).
  void addMathFn(const FunctionDecl *F);
  const std::map<llvm::StringRef, const FunctionDecl *> &getMathFns() const {
    return MathFns;
  }
  /// The function on numbers of this name, if there is one.
  std::optional<MathFn> getMathFn(llvm::StringRef Name) const;

  ASTContext();
  ~ASTContext();
  /// The context of the compilation: one at a time. For the functions on
  /// patterns, which have no context and make a number now and then.
  static ASTContext *Active;
  ASTContext(const ASTContext &) = delete;
  ASTContext &operator=(const ASTContext &) = delete;

  /// Allocates a node that lives as long as the context.
  template <class T, class... Args> T *make(Args &&...A) {
    T *Node = new T(std::forward<Args>(A)...);
    Nodes.emplace_back(Node, [](void *P) { delete static_cast<T *>(P); });
    return Node;
  }

  /// For the completion in an editor: the name that stands at the cursor,
  /// empty in a compilation. The parser keeps what it can of a construct
  /// that has it, and Sema says what could be there.
  llvm::StringRef CompletionName;
  SourceLoc CompletionLoc;
  /// What the parser knows of the cursor, for a construct it gives up: a
  /// declaration starts there, or it wants a type, a concept, what an
  /// `impl` is of, or a generic parameter; and the generic parameters of the
  /// declaration.
  enum CompletionPlace {
    CP_None,
    CP_Item,
    CP_Type,
    CP_Concept,
    CP_Impl,
    CP_Param
  };
  CompletionPlace CompletionAt = CP_None;
  std::vector<llvm::StringRef> CompletionParams;
  /// A name is there already, at CompletionLoc, and the question is what it
  /// is: Sema keeps the answer (Sema::Use).
  bool Querying = false;
  /// Every name is asked (Sema::Uses), but those of the prelude.
  bool Indexing = false;
  /// With Indexing: where each expression and each statement is written.
  struct Span {
    SourceLoc Begin, End;
    Expr *E = nullptr;
    Stmt *S = nullptr;
  };
  std::vector<Span> Spans;
  /// The last one isQueried() was true for.
  mutable SourceLoc Asked;
  bool isQueried(SourceLoc Loc) const {
    if (!Querying || !Loc.isValid() ||
        (Indexing ? Loc.isPrelude() : Loc.Offset != CompletionLoc.Offset))
      return false;
    Asked = Loc;
    return true;
  }
  /// The function whose signatures are asked for, the name at the cursor
  /// being where a call names it.
  llvm::StringRef SignaturesOf;
  /// The program is checked though it has errors of syntax, in an editor:
  /// what is half written is kept, as for the completion.
  bool Recover = false;
  bool keepsHalfWritten() const { return Recover || !CompletionName.empty(); }
  bool isCompletion(llvm::StringRef Name) const {
    return !CompletionName.empty() && Name == CompletionName;
  }

  /// Copies \p S into storage owned by the context.
  llvm::StringRef intern(llvm::StringRef S) {
    Strings.emplace_back(S);
    return Strings.back();
  }

  Type *getBuiltin(BuiltinType::BuiltinKind K) { return &Builtins[K]; }
  Type *getISize() { return getBuiltin(BuiltinType::ISize); }
  Type *getF64() { return getBuiltin(BuiltinType::F64); }
  Type *getF32() { return getBuiltin(BuiltinType::F32); }
  Type *getBool() { return getBuiltin(BuiltinType::Bool); }
  Type *getVoid() { return getBuiltin(BuiltinType::Void); }
  Type *getU8() { return getBuiltin(BuiltinType::U8); }
  Type *getError() { return &Error; }
  /// Builtin type named \p Name, or null.
  Type *lookupBuiltin(llvm::StringRef Name);

  PointerType *getPointer(Type *Pointee, bool Mut);
  ReferenceType *getReference(Type *Pointee, bool Mut);
  HeapArrayType *getHeapArray(Type *Element, unsigned Rank);
  /// The same with a rank that is a value, `2` or the parameter `R`. A
  /// constant that is no rank gives a type findInvalidType refuses.
  Type *getHeapArrayOf(Type *Element, Type *Rank);
  Type *getViewOf(Type *Element, bool Mut, Type *Rank, ViewLayout Layout);
  /// The rank of \p D as a value: a constant, or its parameter.
  Type *rankValue(const DescriptorType *D);
  ViewType *getView(Type *Element, bool Mut, unsigned Rank,
                    ViewLayout Layout = ViewLayout::ColMajor);
  /// `Split<T, R>`: the struct of two views of type \p Half that
  /// `split_at` returns.
  StructType *getSplit(ViewType *Half);
  ArrayType *getArray(Type *Element, uint64_t Size);
  /// The array whose size is the value \p Size, a number or an expression
  /// on value parameters.
  ArrayType *getArrayOfSize(Type *Element, Type *Size);
  /// `Base::Name`, the associated type number \p Index of \p C.
  AssocType *getAssoc(Type *Base, const ConceptDecl *C, unsigned Index,
                      llvm::StringRef Name);
  /// The value \p V, an `isize`.
  ConstIntType *getConstInt(int64_t V);
  /// A value of the type \p Ty, an integer type or `bool`.
  ConstIntType *getConstInt(int64_t V, Type *Ty);
  /// The value of \p Op on the values \p LHS and \p RHS (null for `Neg`):
  /// a number when both are and the operation has a result in `isize`,
  /// else the expression itself.
  Type *getConstExpr(ConstExprType::Op Op, Type *LHS, Type *RHS);
  FunctionType *getFunction(std::vector<Type *> Params, Type *Result,
                            bool Variadic);

  /// The instance of the generic struct \p Generic for \p Args, one type
  /// per parameter: `Pair<i32, f64>` (plan §3.9). With the parameters
  /// themselves as arguments, the generic itself.
  StructDecl *getStructInstance(StructDecl *Generic, std::vector<Type *> Args);
  /// `Mul<_, Vec>`: the concept \p Generic of several parameters with all
  /// but the first given, a concept of one parameter. \p Args may be made
  /// with type parameters.
  ConceptDecl *getConceptInstance(ConceptDecl *Generic,
                                  std::vector<Type *> Args);
  /// The concept \p C with the arguments \p Map gives its own: `Mul<V>`
  /// is `Mul<Vec>` in an instance where `V` is `Vec`.
  ConceptDecl *substituteConcept(const ConceptDecl *C, const TypeMap &Map);
  /// The key of the generic impls of \p C: the concept it is made from.
  static const ConceptDecl *conceptKey(const ConceptDecl *C);
  /// Whether the generic impl \p I is one of \p C for \p X, \p Map then
  /// giving what its parameters stand for.
  static bool matchImpl(const ConceptImplDecl *I, const ConceptDecl *C, Type *X,
                        TypeMap &Map);
  /// Every instance made so far.
  const std::vector<StructDecl *> &structInstances() const {
    return InstanceList;
  }
  /// The same for a generic enum: `Option<f64>`.
  EnumDecl *getEnumInstance(EnumDecl *Generic, std::vector<Type *> Args);
  const std::vector<EnumDecl *> &enumInstances() const {
    return EnumInstanceList;
  }
  /// Gives their fields to the instances made before their generic had
  /// its own.
  void completeInstances();
  /// \p T with each type parameter in \p Map replaced by its type.
  Type *substitute(Type *T, const TypeMap &Map);
  /// The map from the parameters of \p Params to \p Args.
  template <class ParamList>
  static TypeMap makeTypeMap(const ParamList &Params,
                             const std::vector<Type *> &Args) {
    TypeMap Map;
    for (size_t I = 0; I != Params.size() && I != Args.size(); ++I)
      if (Params[I].Ty && Args[I])
        Map[Params[I].Ty] = Args[I];
    return Map;
  }
  /// The witnesses of each concept for each type known to satisfy it, one
  /// per requirement. A couple has one set in the whole program (plan
  /// §3.9, coherence): Sema fills it, monomorphisation reads it.
  std::map<std::pair<const ConceptDecl *, const Type *>, std::vector<Witness>>
      Witnesses;
  /// Finds the witnesses of a type no impl covers, as Sema does at a call:
  /// for the instances of a generic that only knew `Pair<U>` or `[2]U`.
  /// Set by Sema once the program is checked.
  std::function<bool(const ConceptDecl *, Type *)> FindWitnesses;
  /// The size and the alignment in bytes of a value of type \p T in
  /// memory, on the 64-bit targets of the compiler: the layout CodeGen
  /// gives it, which checks that both agree. \p T has no type parameter.
  struct Layout {
    uint64_t Size = 0, Align = 1;
  };
  static Layout layoutOf(const Type *T);
  /// The generic struct or enum the type \p T is an instance of, with its
  /// arguments; null for any other type.
  static const void *instanceOf(const Type *T,
                                const std::vector<Type *> *&Args);
  /// What the generic impls of a concept are kept by (GenericImpls): the
  /// generic struct or enum \p T is an instance of, one key for every
  /// array and one for every pointer; null for any other type.
  static const void *implKey(const Type *T);
  static const void *instanceOf(const Type *T) {
    const std::vector<Type *> *Args;
    return instanceOf(T, Args);
  }
  /// `impl<T> C<S<T>> for S<T>`, by concept and generic struct or enum
  /// (instanceOf): Sema fills it. A generic impl gives every requirement, so
  /// the witnesses of an instance that only monomorphisation meets (`Pair<U>`
  /// in a generic) are made from it then.
  std::map<std::pair<const ConceptDecl *, const void *>,
           std::vector<ConceptImplDecl *>>
      GenericImpls;
  /// Whether the type \p X is the pattern \p Pattern of a generic impl
  /// (`Result<T, f64>`) for some types in place of its parameters, which
  /// \p Map then gives. \p X may itself be made with type parameters.
  static bool matchPattern(Type *Pattern, Type *X, TypeMap &Map);
  /// Whether the value pattern \p P, `N + 1`, is the number \p V for
  /// some values of its parameters, which \p Map then has.
  static bool matchValue(Type *P, int64_t V, TypeMap &Map);
  static bool matchValueFree(Type *P, int64_t V) {
    TypeMap Map;
    return matchValue(P, V, Map);
  }
  /// Whether some type is both of the patterns \p A and \p B, whose
  /// parameters are not the same.
  static bool patternsOverlap(Type *A, Type *B);
  /// The same for the impl \p A and an impl of \p C for \p ForTy: the
  /// type and the arguments of the concept, together.
  static bool implsOverlap(const ConceptImplDecl *A, Type *ForTy,
                           const ConceptDecl *C);
  /// The generic impl of \p C whose pattern \p X is, with what its
  /// parameters stand for; null when there is none. The patterns of a
  /// concept do not overlap, so there is at most one.
  ConceptImplDecl *genericImplFor(const ConceptDecl *C, Type *X, TypeMap &Map);
  /// The witnesses of \p C for \p X: those Sema found, else those of the
  /// generic impl of its struct, made and kept with its associated types.
  /// Null when there are none.
  const std::vector<Witness> *witnessesOf(const ConceptDecl *C, Type *X);

  /// The associated types that the impl of a concept gives for a type, one
  /// per `type Name;` of the concept. `substitute` reads them: a type
  /// without impl gives the error type.
  std::map<std::pair<const ConceptDecl *, const Type *>, std::vector<Type *>>
      AssocTypes;

  /// Why \p T cannot exist, when an instantiation made a type the language
  /// has not: a view of references, a field that is a reference, an array
  /// of negative size, a value that cannot be computed. Empty when the
  /// type is fine. Meaningful once the move-only structs are
  /// known.
  std::string findInvalidType(const Type *T);
};

} // namespace sverd

#endif
