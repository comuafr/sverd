//===- Sema.h - Name resolution and type checking ---------------*- C++ -*-===//
#ifndef SVERD_SEMA_SEMA_H
#define SVERD_SEMA_SEMA_H

#include "sverd/AST/AST.h"
#include "sverd/AST/ASTContext.h"
#include "sverd/Basic/Diagnostics.h"
#include "sverd/Lower/ASTToHIR.h"
#include "sverd/Sema/Completion.h"
#include "llvm/ADT/StringSet.h"
#include <map>
#include <memory>
#include <optional>
#include <set>

namespace sverd {

/// What is known about the type parameters: the constraints their `where`
/// clauses give (plan §6.4). The body of a generic is checked against it,
/// and nothing else is assumed of a type parameter. For now a constraint
/// says how a value of the type is called, `where F: fn(A) -> R` (plan
/// §3.8); concepts and constant predicates come next.
class ConstraintEnv {
public:
  /// `where T: Concept`, and where it is written.
  struct Bound {
    ConceptDecl *Concept;
    SourceLoc Loc;
  };

private:
  std::map<const TypeParamType *, FunctionType *> Callables;
  std::map<const TypeParamType *, std::vector<Bound>> Concepts;
  std::map<const TypeParamType *, std::vector<FunctionDecl *>> Slots;

public:
  /// The concepts that constrain \p T, as written.
  const std::vector<Bound> &concepts(const TypeParamType *T) const {
    static const std::vector<Bound> None;
    auto It = Concepts.find(T);
    return It == Concepts.end() ? None : It->second;
  }
  void addConcept(const TypeParamType *T, ConceptDecl *C, SourceLoc Loc) {
    Concepts[T].push_back({C, Loc});
  }
  /// The requirements of these concepts and of those they require, as
  /// functions on \p T: what the body of the generic may call.
  const std::vector<FunctionDecl *> &slots(const TypeParamType *T) const {
    static const std::vector<FunctionDecl *> None;
    auto It = Slots.find(T);
    return It == Slots.end() ? None : It->second;
  }
  void addSlot(const TypeParamType *T, FunctionDecl *F) {
    Slots[T].push_back(F);
  }
  /// The signature a value of type \p T is called with, or null.
  FunctionType *callable(const TypeParamType *T) const {
    auto It = Callables.find(T);
    return It == Callables.end() ? nullptr : It->second;
  }
  void setCallable(const TypeParamType *T, FunctionType *Sig) {
    Callables[T] = Sig;
  }
};

/// What an unsuffixed literal is, its type being free to follow the
/// context: a number, or a string (`str`, or `*u8` for C, D82).
enum class LitClass { None, Int, Float, Str };

class Sema {
  ASTContext &Ctx;
  DiagnosticEngine &Diags;

  // The names of the module being checked: its own declarations, those of
  // the prelude and the `pub` ones of the modules it imports (plan §3.14).
  // Those of the other modules wait in ModuleNames.
  std::map<llvm::StringRef, StructDecl *> Structs;
  std::map<llvm::StringRef, EnumDecl *> Enums;
  std::map<llvm::StringRef, ConceptDecl *> Concepts;
  struct NameSet {
    std::map<llvm::StringRef, StructDecl *> Structs;
    std::map<llvm::StringRef, EnumDecl *> Enums;
    std::map<llvm::StringRef, ConceptDecl *> Concepts;
    std::map<llvm::StringRef, ConstDecl *> Consts;
    std::map<llvm::StringRef, std::vector<FunctionDecl *>> Functions;
  };
  std::map<const ModuleInfo *, NameSet> ModuleNames;
  /// `std::sum`, `std::List<T>` (D104): the library of the prelude, named as
  /// a module that every unit imports, whatever the program declares under
  /// the same names. Its name set is filled by seedStd and seedStdFunctions.
  ModuleInfo StdModule;
  void seedStd(TranslationUnit &TU);
  void seedStdFunctions();
  /// Whether \p D is what \p M gives to who imports it.
  template <typename DeclT>
  bool exportedBy(const ModuleInfo *M, const DeclT *D) const {
    return M == &StdModule ? D->Loc.isPrelude() : D->Module == M && D->IsPub;
  }
  /// The first declaration of each C function, in any module.
  std::map<llvm::StringRef, FunctionDecl *> ExternDecls;
  /// The program has more than one module. With one, the names never move.
  bool MultiModule = false;
  /// The module whose names are current; null for the prelude.
  const ModuleInfo *CurModule = nullptr;
  void swapNames(NameSet &NS);
  void enterModule(const ModuleInfo *M);
  struct ModuleScope {
    Sema &S;
    const ModuleInfo *Saved;
    ModuleScope(Sema &S, const ModuleInfo *M) : S(S), Saved(S.CurModule) {
      S.enterModule(M);
    }
    ~ModuleScope() { S.enterModule(Saved); }
  };
  /// `geom::f`: the module the current one imports under that name, when
  /// the name is not that of a type in scope.
  const ModuleInfo *importedModule(llvm::StringRef Name);
  std::vector<FunctionDecl *> exportedFunctions(const ModuleInfo *M,
                                                llvm::StringRef Name);
  /// Removes the functions of `impl` blocks of other modules that are not
  /// `pub`.
  /// Whether the field \p F of \p S is one the current module cannot
  /// name: declared without `pub` in another module (plan §3.14).
  bool fieldHidden(const StructDecl *S, const FieldDecl *F, SourceLoc At) const;
  /// After an unknown name: says when a C header declares it in a way the
  /// language cannot express.
  void noteCSkipped(SourceLoc Loc, llvm::StringRef Name);
  void dropHidden(std::vector<FunctionDecl *> &Fns) const;
  /// What the type \p P of a parameter tells an argument before the call
  /// is resolved: nothing when it depends on a type parameter, except for
  /// `[N]i32`, which gives a literal the type of its elements.
  static Type *argumentHint(Type *P);
  /// The module that declares the struct or the enum \p T is; null for
  /// any other type and for a type of the prelude.
  static const ModuleInfo *homeOf(const Type *T);
  /// Whether the module \p M may say how \p X satisfies \p C: it declares
  /// one of the two, so that every module that sees both sees it too.
  bool mayWitness(const ModuleInfo *M, const Type *X,
                  const ConceptDecl *C) const;
  void seedImportedNames(TranslationUnit &TU);
  void mergeImportedFunctions(TranslationUnit &TU);
  /// Free functions, by name.
  std::map<llvm::StringRef, std::vector<FunctionDecl *>> Functions;
  /// Functions of `impl` blocks, by type and name: `Type::name`.
  std::map<std::pair<Type *, llvm::StringRef>, std::vector<FunctionDecl *>>
      ImplFunctions;
  /// The same functions by name alone, for `x.f(y)` and for operators.
  std::map<llvm::StringRef, std::vector<FunctionDecl *>> Methods;
  std::vector<std::map<llvm::StringRef, VarDecl *>> Scopes;

  // Generics (plan §3.9).
  /// The type parameters in scope, by name, and what the `where` clauses
  /// say of every type parameter of the unit: each declaration has its
  /// own, so one environment serves all.
  std::map<llvm::StringRef, TypeParamType *> TypeScope;
  ConstraintEnv Env;
  /// Functions of `impl<T> S<...>` blocks, by generic struct or enum
  /// (ASTContext::instanceOf) and name.
  std::map<std::pair<const void *, llvm::StringRef>,
           std::vector<FunctionDecl *>>
      GenericImplFunctions;
  /// `std::drop`, which is not found under its name alone.
  std::vector<FunctionDecl *> StdOnly;
  /// Types made by instantiation before the move-only structs are known;
  /// validated once they are.
  std::vector<std::pair<SourceLoc, Type *>> PendingTypes;
  /// The parameters being deduced and what each stands for so far.
  struct Deduction {
    std::vector<TypeParamType *> Params;
    std::vector<Type *> Bound;
    TypeMap map() const {
      TypeMap M;
      for (size_t I = 0; I != Params.size(); ++I)
        if (Bound[I])
          M[Params[I]] = Bound[I];
      return M;
    }
  };
  void declareGenerics(std::vector<GenericParam> &Params, bool &Unsupported);
  // Concepts (plan §3.9).
  void declareConcepts(TranslationUnit &TU);
  void checkDestructorWheres(TranslationUnit &TU);
  void declareConceptImpls(TranslationUnit &TU);
  /// `Clone`, the predefined concept of `fn clone(x: &T) -> T` (plan
  /// §3.5).
  ConceptDecl *CloneConcept = nullptr;
  Type *checkBuiltinClone(CallExpr *E);
  /// `impl Concept<X> for X`, one per couple in the program (plan §3.9,
  /// coherence).
  std::map<std::pair<const ConceptDecl *, const Type *>, ConceptImplDecl *>
      ConceptImpls;
  /// The concept being declared: its requirements see its associated
  /// types and those of the concepts it requires.
  ConceptDecl *CurConcept = nullptr;
  Type *resolveAssoc(const TypeRepr *T);
  Type *resolveAssocOf(const TypeRepr *T, Type *X);
  bool asksNoMore(const TypeParamType *Mine, const TypeParamType *Req) const;
  FunctionDecl *slotFor(ConceptDecl *C, Type *X, size_t I);
  ConceptDecl *conceptNamed(const TypeRepr *R, size_t First, bool Quiet);
  bool satisfies(Type *X, ConceptDecl *C, const TypeMap &Map, std::string &Why,
                 SourceLoc &WhyLoc);
  void ensureAssocSlots(Type *T);
  bool witnessNeedsSlot(const ConceptDecl *C, Type *X, size_t I) const;
  std::vector<FunctionDecl *> requirementsFor(CallExpr *E, llvm::StringRef Name,
                                              bool &Failed, bool All = false,
                                              const ModuleInfo *Of = nullptr);
  std::vector<FunctionDecl *> receiverRequirements(Type *X,
                                                   llvm::StringRef Name,
                                                   size_t NumArgs,
                                                   SourceLoc Loc);
  std::vector<FunctionDecl *> associatedFor(Type *X, llvm::StringRef Name,
                                            SourceLoc Loc);
  std::map<std::tuple<const ConceptDecl *, Type *, size_t>, FunctionDecl *>
      TypeSlots;
  /// The call whose arguments requirementsFor checked to find a type.
  const CallExpr *PreChecked = nullptr;
  void conceptClosure(ConceptDecl *C, std::vector<ConceptDecl *> &Out,
                      bool &Copy, Type *Self = nullptr) const;
  ConceptDecl *requiredOf(const ConceptDecl *C, const ConceptDecl::Required &R,
                          Type *Self) const;
  ConceptDecl *boundOf(const ConceptDecl *C,
                       const ConceptDecl::Associated::Bound &B,
                       Type *Self) const;
  void bindConcept(GenericParam &GP, ConceptDecl *C, SourceLoc Loc);
  void makeSlots(TypeParamType *Owner, Type *Self, ConceptDecl *D,
                 SourceLoc Loc);
  std::vector<FunctionDecl *> slotsNamed(llvm::StringRef Name,
                                         const TypeParamType *Of,
                                         bool Associated,
                                         const Type *Self = nullptr) const;
  bool satisfies(Type *X, ConceptDecl *C, std::string &Why, SourceLoc &WhyLoc);
  /// Why a type does not satisfy a concept, once found.
  std::map<std::pair<const ConceptDecl *, const Type *>,
           std::pair<std::string, SourceLoc>>
      Unsatisfied;
  void enterGenerics(const std::vector<GenericParam> &Params);
  bool checkTypeValid(SourceLoc Loc, Type *T);
  Type *resolveInstance(const TypeRepr *T, EnumDecl *QualEnum = nullptr,
                        StructDecl *QualStruct = nullptr);
  Type *resolveGenericArg(const TypeRepr *A);
  Type *valueArgType(const Expr *E);
  bool checkArgKind(SourceLoc Loc, const GenericParam &P, Type *&Arg,
                    bool Diagnose);
  bool mentionsValueParam(const Expr *E) const;
  Type *symbolicValue(const Expr *E);
  Type *sizeValue(Expr *E);
  bool unify(Type *P, Type *A, Deduction &D);
  bool isCallableAs(Type *T, FunctionType *Sig) const;
  bool deduce(CallExpr *E, llvm::StringRef Name, FunctionDecl *F, Type *QualTy,
              llvm::ArrayRef<Type *> Explicit, Type *Hint, bool Diagnose,
              std::vector<Type *> &Out, bool AsValue = false);
  /// What the constraints of a generic say of the types of a call, for
  /// the choice of the most constrained overload (plan §3.7).
  using Facts = std::set<std::pair<const Type *, const void *>>;
  Facts constraintFacts(const FunctionDecl *F,
                        const std::vector<Type *> &Bound);
  Type *resolveCall(CallExpr *E, llvm::StringRef Name,
                    llvm::ArrayRef<FunctionDecl *> Candidates, Type *QualTy,
                    const std::vector<TypeRepr *> &TypeArgs, Type *Hint);
  Type *resolveAmong(CallExpr *E, llvm::StringRef Name,
                     llvm::ArrayRef<FunctionDecl *> Candidates, Type *QualTy,
                     const std::vector<TypeRepr *> &TypeArgs, Type *Hint);
  Type *checkStructLit(StructLitExpr *L, Type *Hint);
  Type *checkVariant(CallExpr *E, PathExpr *Path, Type *Hint);
  EnumDecl *variantEnum(PathExpr *P, EnumDecl *G, unsigned Index, Type *Hint,
                        CallExpr *Call);
  /// The scopes of the functions enclosing the lambda being checked: its
  /// body does not see them (plan §3.8).
  std::vector<std::vector<std::map<llvm::StringRef, VarDecl *>>> Hidden;
  TranslationUnit *Unit = nullptr;
  FunctionDecl *CurFn = nullptr;
  unsigned LoopDepth = 0;
  /// The assignment of a `where` being checked, with its mask (D75).
  /// The names of the `[[elemental]]` functions of `impl` blocks.
  llvm::StringSet<> ElementalInImpls;
  /// The expression that is the statement being checked: `p.write(v)` is
  /// only that.
  const Expr *StmtExpr = nullptr;
  /// `str` of the prelude (D81), the type of a string literal; and whether
  /// what is being checked is the prelude itself, which sees its fields.
  StructDecl *StrDecl = nullptr;
  /// `Format` of the prelude, which the holes of an interpolated string
  /// ask of their type (D83).
  ConceptDecl *FormatConcept = nullptr;
  /// The structs of the prelude that the program masks with one of its
  /// own name: the prelude finds its own under `maskedName`, which
  /// `nameAt` gives for a name written in the prelude.
  llvm::StringSet<> MaskedPrelude;
  llvm::StringRef maskedName(llvm::StringRef Name);
  bool isSealed(const ConceptDecl *C) const;
  void prunePrelude(std::vector<FunctionDecl *> &Candidates,
                    llvm::ArrayRef<Expr *> Args, Type *Recv,
                    bool Always = false);
  llvm::StringRef nameAt(llvm::StringRef Name, SourceLoc At);
  Type *StrTy = nullptr;
  /// The type an unsuffixed literal has when nothing says another, and
  /// whether it can be of the type \p T.
  Type *literalDefault(LitClass C);
  bool literalFits(LitClass C, Type *T);
  const AssignExpr *WhereAssign = nullptr;
  const Expr *WhereMask = nullptr;
  bool WhereNot = false;
  /// The `try` of the statement being checked; null where one cannot be
  /// written yet (a loop condition).
  std::vector<TryExpr *> *TryList = nullptr;
  /// The borrows of a temporary (D88) of the statement being checked.
  std::vector<AddrOfExpr *> *TempList = nullptr;
  /// The temporary arrays used in place in that statement.
  std::vector<Expr *> *HeldList = nullptr;
  std::set<const Expr *> Holding;
  /// Whether \p Base, the array a method or an index is applied to, is a
  /// temporary; \p Held when it can live in a variable ahead of the
  /// statement, and is then marked so.
  bool temporaryArray(Expr *Base, bool &Held);
  /// The variables of the `reduce` of the loops around, and the uses of
  /// their names that are their updates.
  std::map<const VarDecl *, ReduceOp> ReduceVars;
  std::set<const Expr *> ReduceUses;
  /// A `parallel for` around: the variables declared in its body, those
  /// of its `reduce`, and the depth of its loop (plan §3.13).
  struct ParallelFrame {
    std::set<const VarDecl *> Locals, Reductions;
    unsigned Depth;
  };
  std::vector<ParallelFrame> ParallelFrames;
  /// The `parallel for` and `reduce(...) for` loops around the statement
  /// checked, by loop depth and kind: each runs all its iterations whole,
  /// `break` and `continue` are refused there (D50).
  std::vector<std::pair<unsigned, const char *>> WholeLoops;
  /// The depths of the loops over the elements of an array, `for x in v`.
  std::vector<std::pair<unsigned, ForStmt *>> ElementLoops;
  /// In a `parallel for`, a variable declared outside the loop is only
  /// read: reports a write to the place \p E, or a `&mut` borrow of it.
  void checkParallelWrite(const Expr *E, bool IsAssignment);
  bool checkReduceUpdate(AssignExpr *A);
  void checkReduceCall(AssignExpr *A);
  /// The element type and the rank of the arrays of the right-hand side
  /// of an element-wise assignment being checked: an array there counts
  /// as one of its elements (plan §3.6).
  struct {
    Type *Elem = nullptr;
    /// A constant, or the parameter of a generic over the rank.
    Type *Rank = nullptr;
    bool Any = false;
    /// The value of a `let` or a `return` (D71): the arrays give the rank
    /// and each has its own element type; there is no left-hand side.
    bool Infer = false;
    /// Inside a comparison or the condition of a `?:`: the arrays there
    /// are of any element type.
    unsigned Free = 0;
    bool active() const { return Elem || Infer; }
    /// The operands that are arrays, with their type: while the
    /// right-hand side is checked they have that of an element.
    std::vector<std::pair<Expr *, Type *>> Leaves;
  } Elementwise;
  /// The left-hand side of an array assignment with `op=` while its
  /// operator is chosen: it stands for an element, which is written.
  const Expr *ElementPlace = nullptr;
  bool isElementwiseOp(const Expr *E);
  /// The value of the `let` or the `return` being checked, which may be
  /// an expression on arrays (D71).
  const Expr *ArrayValueRoot = nullptr;
  bool mayMakeArray(const Expr *E);
  bool misplacedArrayExpr(const Expr *E, llvm::StringRef Op, Type *T);
  Type *checkArrayValue(Expr *E, Type *Hint);
  /// An argument of a `[[fused]]` parameter (D100) while the function is
  /// chosen: it has then the type of a view of its elements.
  struct FusedArg {
    size_t Index;
    Expr *Root;
    Type *Elem, *Rank;
    std::vector<std::pair<Expr *, Type *>> Types; // given back after
  };
  bool fusedArgs(CallExpr *E, llvm::StringRef Name,
                 std::vector<FunctionDecl *> &Candidates,
                 std::vector<FusedArg> &Out);
  void finishFused(CallExpr *E, llvm::ArrayRef<FusedArg> Args);
  void checkFusedDecl(FunctionDecl *F);
  /// The name about to be checked, where that of a `[[fused]]` parameter
  /// may be.
  const Expr *FusedRead = nullptr;
  bool isNumberParam(Type *T);
  /// The `?:` whose condition check() has just checked, to see whether
  /// it has an array: checkImpl does not check it again.
  const TernaryExpr *CondDone = nullptr;
  Type *checkArrayAssign(AssignExpr *A, Type *LT, bool Section);
  void planArrayAssign(AssignExpr *A);
  struct TryScope;
  Type *checkTry(TryExpr *T);
  bool tryOrder(Expr *E);
  bool spillBefore(Expr *E, llvm::ArrayRef<Expr *> After);
  /// What `tryOrder` has spilled so far in the statement, and whether the
  /// statement has an expression on arrays, where nothing is spilled.
  std::vector<const Expr *> Spills;
  bool SawElementwise = false;
  /// Number of enclosing `unsafe` blocks.
  unsigned UnsafeDepth = 0;

  // Compile-time evaluation (plan §3.10).
  std::map<llvm::StringRef, ConstDecl *> Consts;
  /// Every struct, function and constant is declared: bodies can be
  /// checked, so constant expressions can call `const fn`.
  bool DeclsDone = false;
  /// Number of constant expressions being checked.
  unsigned ConstExprDepth = 0;
  /// One error per statement about a type outside the set of a `const fn`.
  bool ConstTypeReported = false;
  /// An expression got the error type since this was last cleared. It can
  /// happen without a new diagnostic, when the cause was reported before:
  /// what contains it must not be evaluated.
  bool SawErrorType = false;
  std::unique_ptr<ConstLowering> ConstLower;
  /// What checking has to set aside to check something else, a function or
  /// a constant, from the start.
  struct FreshContext;

  void declareConsts(TranslationUnit &TU);
  bool inConst() const { return ConstExprDepth || (CurFn && CurFn->IsConst); }
  const char *constContext() const {
    return ConstExprDepth ? "a constant expression" : "a const fn";
  }
  bool isConstType(const Type *T) const;
  void requireConstCallee(SourceLoc Loc, const FunctionDecl *Target);
  bool constValue(ConstDecl *C, SourceLoc Use);
  /// How many constants are being evaluated, each for the one before.
  unsigned ConstDepth = 0;
  /// The C symbols the program defines.
  std::map<llvm::StringRef, FunctionDecl *> ExportedSymbols;
  std::optional<ConstValue> evalConst(Expr *E, Type *Ty);
  hir::Function *lowerConstExpr(Expr *E, Type *Ty);
  std::optional<ConstValue> runConst(hir::Function *F, SourceLoc Loc,
                                     const TypeMap *Values);
  void preparePredicates(FunctionDecl *F);
  void preparePredicates(TypeDecl *S);
  void preparePredicates(ConceptImplDecl *I);
  void prepareWhere(const std::vector<GenericParam> &Generics,
                    std::vector<WherePredicate> &Where);
  bool samePredicate(const Expr *Theirs, const Expr *Ours, const TypeMap &Map,
                     const TypeMap *OursMap = nullptr);
  bool predicateStated(const Expr *Theirs, const TypeMap &Map);
  // `where` on a struct (plan §3.9).
  void declareStructWheres(TranslationUnit &TU);
  /// The concepts of the prelude (`Zero`, `Numeric`), which a program may
  /// declare again: its own then has the name, except for the prelude.
  std::map<llvm::StringRef, ConceptDecl *> PreludeConcepts;
  /// The questions `satisfies` is answering, innermost last.
  std::set<std::pair<const ConceptDecl *, Type *>> Satisfying;
  ConceptDecl *findConcept(llvm::StringRef Name, SourceLoc From);
  void resolveFields(StructDecl *S);
  void resolvePayloads(EnumDecl *E);
  void completeLateFields(TranslationUnit &TU);
  bool layoutKnown(Type *T, SourceLoc Loc);
  void bindWhere(std::vector<GenericParam> &Generics,
                 std::vector<WherePredicate> &Where, llvm::StringRef Owner,
                 const char *What, bool Quiet);
  bool checkInstanceWhere(SourceLoc Loc, TypeDecl *G,
                          const std::vector<Type *> &Args);
  /// The declaration whose signature or fields are being resolved, outside
  /// any body: its `where` clause is what is known of its parameters.
  FunctionDecl *DeclFn = nullptr;
  TypeDecl *DeclStruct = nullptr;
  /// A constant expression is evaluated while the declarations are made:
  /// the size of an array in the type of a field or of a parameter.
  bool EarlyConst = false;
  /// Instances named before the functions were declared, checked once
  /// they are, each with the declaration it was named in.
  struct PendingInstance {
    SourceLoc Loc;
    TypeDecl *G;
    std::vector<Type *> Args;
    FunctionDecl *Fn;
    TypeDecl *In;
  };
  std::vector<PendingInstance> PendingInstances;
  bool checkPredicates(SourceLoc Loc, FunctionDecl *F, const Deduction &D,
                       bool Diagnose);
  std::optional<int64_t> evalConstISize(Expr *E);

  enum class PlaceKind { NotPlace, Immutable, Mutable };

  // Declarations.
  Type *resolveType(const TypeRepr *T, bool AllowVoid = false);
  Type *resolveTypeImpl(const TypeRepr *T, bool AllowVoid);
  /// In an arm of a `match` on a value parameter (D79), the number the
  /// parameter is there: every type read in the arm has it in place of
  /// the parameter.
  TypeMap Refined;
  Type *refined(Type *T) {
    return T && !Refined.empty() ? Ctx.substitute(T, Refined) : T;
  }
  void declareStructs(TranslationUnit &TU);
  void declareEnums(TranslationUnit &TU);
  void declareFunctions(TranslationUnit &TU);
  void declareDestructor(FunctionDecl *F);
  void computeMoveOnly(TranslationUnit &TU);
  void checkFunction(FunctionDecl *F);
  void declareVar(VarDecl *V);
  VarDecl *lookupVar(llvm::StringRef Name) const;

  // Statements.
  void checkBlock(BlockStmt *B);
  void checkStmt(Stmt *S);
  void checkFor(ForStmt *F, size_t IterIndex);
  void checkMatch(MatchStmt *M);

  // Expressions. `Hint` is the type the context expects, if any; it only
  // steers the type of unsuffixed literals.
  Type *check(Expr *E, Type *Hint);
  Type *checkImpl(Expr *E, Type *Hint);
  bool expectType(Expr *E, Type *Expected);
  void mismatch(Expr *E, Type *Expected, Type *Actual);
  bool isCoercible(Type *From, Type *To) const;
  Type *checkIntLit(IntLitExpr *E, Type *Hint, bool Negated);
  Type *checkBinary(BinaryExpr *E, Type *Hint);
  Type *checkMath(CallExpr *E, MathFn Fn, Type *Hint);
  Type *resolveGeneric(const TypeRepr *T);
  /// Element types seen before the move-only structs are known; checked
  /// once they are.
  std::vector<std::pair<SourceLoc, Type *>> PendingElements;
  bool MoveOnlyKnown = false;
  /// Whether the associated types of every impl are known.
  bool ImplTypesKnown = false;
  /// The `X::Name` being resolved, for one defined by itself.
  std::set<std::pair<Type *, llvm::StringRef>> AssocOf;
  bool checkElementType(SourceLoc Loc, Type *Elem);
  Type *checkArrayNew(CallExpr *E, PathExpr *Path);
  bool ofLibraryArray(const PathExpr *Path);
  /// The generic struct or enum \p T is an instance of, itself included, or
  /// one key for all `Array<T, R>`; null for any other type.
  static const void *genericOf(const Type *T);
  Type *checkFunctionValue(SourceLoc Loc, llvm::StringRef Name,
                           llvm::ArrayRef<FunctionDecl *> Candidates,
                           Type *Hint, FunctionDecl *&Chosen,
                           const std::vector<TypeRepr *> &Written,
                           std::vector<Type *> &TypeArgs,
                           Type *QualTy = nullptr);
  Type *checkIndirectCall(CallExpr *E, Type *CalleeTy);
  Type *checkLambda(LambdaExpr *L);
  Type *checkElementOrSubview(IndexExpr *I, DescriptorType *D);
  Type *checkDescriptorMethod(CallExpr *E, FieldExpr *Callee,
                              DescriptorType *D);
  bool isMutableContainer(const Expr *E) const;
  bool canViewArg(const Expr *Arg, Type *Param, bool &NeedsMut) const;
  bool expectArg(Expr *E, Type *Param);
  Type *checkBinaryOperands(SourceLoc Loc, BinaryOp Op, Type *LT, Type *RT);
  Type *checkCall(CallExpr *E, Type *Hint);
  Type *lookupNamedType(llvm::StringRef Name) const;
  void checkOperatorDecl(FunctionDecl *F);
  std::vector<FunctionDecl *> visibleFunctions(llvm::StringRef Name) const;
  FunctionDecl *resolveOverload(SourceLoc Loc, llvm::StringRef Name,
                                llvm::ArrayRef<FunctionDecl *> Candidates,
                                std::vector<Expr *> &Args, bool AutoRef,
                                bool Diagnose);
  bool canAutoRef(const Expr *Arg, Type *Param) const;
  bool borrowsReceiver(const Expr *Recv,
                       llvm::ArrayRef<FunctionDecl *> Candidates,
                       size_t NumArgs, bool &Mut);
  Type *checkOperator(SourceLoc Loc, llvm::StringRef Op,
                      std::vector<Expr *> Args, FunctionDecl *&Target,
                      std::vector<Type *> &TypeArgs, bool Diagnose = true);
  Type *checkIndex(IndexExpr *E);
  Type *checkAssign(AssignExpr *E);
  Type *checkCast(CastExpr *E);
  bool requireUnsafe(SourceLoc Loc, const llvm::Twine &What);
  bool checkArgs(CallExpr *E, FunctionDecl *F);
  PlaceKind classifyPlace(const Expr *E) const;
  bool requireMutablePlace(const Expr *E, bool IsAssignment);

  // Completion (lib/Sema/Complete.cpp): each is called where the name at
  // the cursor was looked for, and keeps what could have been found.
  void offer(Completion::Kind K, llvm::StringRef Name,
             const llvm::Twine &Detail, SourceLoc Loc, unsigned Rank);
  void offerFunction(const FunctionDecl *F, unsigned Rank, bool Method = false);
  void offerVariants(const EnumDecl *D, bool Qualified);
  void offerTypes(bool Values);
  void offerVariables();
  /// What the name at the cursor is: see Use.
  void note(Completion C);
  void noteConcept(const ConceptDecl *C);
  void noteTypeParam(const GenericParam &P);
  void noteAssoc(const ConceptDecl *C, unsigned Index);
  void noteFunction(const FunctionDecl *F);
  void noteVariable(const VarDecl *V);
  void noteVariant(const EnumDecl *D, const EnumDecl::Variant &V);
  void noteType(const Type *T);
  void noteTypeName(llvm::StringRef Name, SourceLoc Loc);
  void noteModule(const ModuleInfo *M, llvm::StringRef Name);
  void noteUse(const Expr *E);
  const VarDecl *UseVar = nullptr;
  void addSignature(const FunctionDecl *F, unsigned Rank, bool Method);
  void addSignature(llvm::StringRef Label, SourceLoc Loc);
  void completeName(Type *Hint, bool IsStmt);
  void completeType();
  void completeConcept();
  void completeMember(Expr *Base);
  void completePath(const PathExpr *P);
  void completeExport(const ModuleInfo *M, bool Values);
  void completeAssoc(const TypeRepr *T);
  void completeField(const StructDecl *S, const StructLitExpr *L);
  bool takesReceiver(FunctionDecl *F, Expr *Recv);
  unsigned rankOf(const ModuleInfo *M, SourceLoc Loc) const;
  bool holdsCursor(const FunctionDecl *F) const;

public:
  Sema(ASTContext &Ctx, DiagnosticEngine &Diags);
  /// What could be written at ASTContext::CompletionName, after check()
  /// and completeDropped().
  std::vector<Completion> Completions;
  /// Those of ASTContext::SignaturesOf, the nearest first.
  std::vector<Signature> Signatures;
  /// What the name at the cursor is (ASTContext::Querying), after check()
  /// and findDeclared().
  std::optional<Completion> Use;
  /// With ASTContext::Indexing: each name of the program, the declarations
  /// included, and what it is. A name may come several times.
  struct NameUse {
    SourceLoc At;
    Completion::Kind K;
    llvm::StringRef Name;
    /// Of the declaration; not valid for a module, for what is of the
    /// language.
    SourceLoc Decl;
    bool Fixed = false; // as in Completion
    const VarDecl *Var = nullptr;
  };
  std::vector<NameUse> Uses;
  const DiagnosticEngine &getDiags() const { return Diags; }
  const TranslationUnit &getUnit() const { return *Unit; }
  /// With ASTContext::Indexing: the uses of a variable that change it, or
  /// borrow it as `&mut`; not those that change what it refers to.
  std::set<uint32_t> Changes;
  /// Two declarations that have one name or none: a requirement of a
  /// concept and the function that meets it, a variable and its capture.
  std::vector<std::pair<SourceLoc, SourceLoc>> SameName;
  /// When no use was met at the cursor: the declaration that is there.
  void findDeclared();
  /// When check() did not meet the name, the parser having dropped what
  /// holds it: what is possible in the module \p M there.
  void completeDropped(const ModuleInfo *M);
  /// `-Wtemporary`: tell each array assignment that needs a temporary.
  bool WarnTemporary = false;
  /// `-Warray-copy`: `a = b` between arrays copies every element.
  bool WarnArrayCopy = false;

  /// Checks the whole unit. Returns false if errors were reported.
  bool check(TranslationUnit &TU);

  ~Sema();

  /// Value of \p E if it is an integer written with literals, constants
  /// already evaluated and arithmetic on them. A quick look at an
  /// expression that need not be constant, to report early what is certain
  /// to fail; constant expressions go through the interpreter.
  static std::optional<int64_t> evalConstInt(const Expr *E);
};

} // namespace sverd

#endif
