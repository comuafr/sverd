//===- ConstEval.cpp - Compile-time evaluation of the HIR -----------------===//
//
// The interpreter behind constant expressions and `const fn` (plan §3.10).
// It works on the HIR, so the values it computes are those the generated
// code would compute. What is undefined or a panic at run time (overflow of
// a signed integer, division by zero, index out of bounds) is an error
// here, whatever the debug checks the HIR carries.
//
// Values are trees: there is no memory to point into. References, pointers
// and views are outside the set of a `const fn`, which Sema enforces.
//
//===----------------------------------------------------------------------===//
#include "sverd/HIR/HIR.h"
#include "llvm/Support/Casting.h"
#include <cmath>
#include <deque>

using llvm::cast;
using llvm::dyn_cast;
using llvm::isa;
using llvm::Twine;

namespace sverd {
namespace hir {
namespace {

/// How an integer, a bool or an enum variant is held in 64 bits.
struct IntInfo {
  unsigned Bits;
  bool Signed;
};

IntInfo intInfo(const Type *T) {
  if (T->isBool())
    return {1, false};
  if (T->isEnum())
    return {32, false};
  return {cast<BuiltinType>(T)->getBitWidth(), T->isSignedInteger()};
}

/// Truncates \p V to the width of the type and extends it back to 64 bits.
uint64_t normalize(uint64_t V, IntInfo I) {
  if (I.Bits >= 64)
    return V;
  uint64_t Mask = (uint64_t(1) << I.Bits) - 1;
  V &= Mask;
  if (I.Signed && (V >> (I.Bits - 1)))
    V |= ~Mask;
  return V;
}

bool isIntLike(const Type *T) {
  return T->isInteger() || T->isBool() || T->isEnum();
}

bool isF32(const Type *T) {
  const auto *B = dyn_cast<BuiltinType>(T);
  return B && B->getBuiltinKind() == BuiltinType::F32;
}

/// The value of type \p T nearest to \p V.
double roundTo(const Type *T, double V) {
  return isF32(T) ? static_cast<double>(static_cast<float>(V)) : V;
}

std::string quote(const Type *T) { return "'" + T->str() + "'"; }

std::string formatFloat(double V) {
  // A NaN has no sign worth saying.
  if (std::isnan(V))
    return "nan";
  char Buffer[32];
  snprintf(Buffer, sizeof(Buffer), "%g", V);
  return Buffer;
}

class Evaluator {
  DiagnosticEngine &Diags;
  const TypeMap *Values;

  struct Frame {
    const Function *F;
    SourceLoc CallLoc;
    std::vector<ConstValue> Locals;
    /// The temporaries of MaterializeExpr. A deque: their addresses stay.
    std::deque<ConstValue> Temps;
    ConstValue Result;
  };
  std::vector<Frame *> Stack;
  uint64_t Steps = 0;
  bool Failed = false;

  enum Flow { Next, Break, Continue, Return, Fail };

  // Enough for a table of a million entries; an endless loop is reported
  // in well under a second.
  static constexpr uint64_t MaxSteps = 20'000'000;
  static constexpr unsigned MaxDepth = 256;

  bool fail(SourceLoc Loc, const Twine &Reason) {
    if (Failed)
      return false;
    Failed = true;
    Diags.error(Loc, "constant evaluation failed: " + Reason);
    // The calls that led here, innermost first. The first frame is the
    // constant expression itself.
    // A recursion shows the same call again and again: once is enough.
    unsigned Notes = 0;
    uint32_t Last = ~0u;
    for (size_t I = Stack.size(); I > 1 && Notes != 6; --I) {
      SourceLoc CallLoc = Stack[I - 1]->CallLoc;
      if (CallLoc.Offset == Last)
        continue;
      Last = CallLoc.Offset;
      Diags.note(CallLoc, "in this call to '" + Stack[I - 1]->F->Name + "'");
      ++Notes;
    }
    return false;
  }

  static uint64_t elements(const ConstValue &V) {
    uint64_t N = V.Elems.size();
    for (const ConstValue &E : V.Elems)
      if (!E.Elems.empty())
        N += elements(E);
    return N;
  }

  bool step(SourceLoc Loc, uint64_t N = 1) {
    Steps += N;
    if (Steps <= MaxSteps)
      return true;
    return fail(Loc, "more than " + Twine(MaxSteps) +
                         " steps; is this an endless loop?");
  }

  bool unsupported(const Expr *E) {
    return fail(E->Loc, "this expression cannot be evaluated at compile time");
  }

  //===--------------------------------------------------------------------===//
  // Arithmetic
  //===--------------------------------------------------------------------===//

  bool overflow(SourceLoc Loc, const Type *T, const char *Op) {
    return fail(Loc, "overflow of " + quote(T) + " in '" + Op + "'");
  }

  /// \p L \p Op \p R on integers of type \p T; the right operand of a shift
  /// has type \p RT.
  bool intBinary(BinaryOp Op, const Type *T, const Type *RT, uint64_t L,
                 uint64_t R, SourceLoc Loc, ConstValue &Out) {
    IntInfo I = intInfo(T);
    auto Fits = [&](__int128 V) {
      if (I.Bits >= 64)
        return V >= INT64_MIN && V <= INT64_MAX;
      __int128 Lim = __int128(1) << (I.Bits - 1);
      return V >= -Lim && V < Lim;
    };
    int64_t SL = static_cast<int64_t>(L), SR = static_cast<int64_t>(R);
    bool Min = I.Signed &&
               SL == (I.Bits >= 64 ? INT64_MIN : -(int64_t(1) << (I.Bits - 1)));
    switch (Op) {
    case BinaryOp::Add:
    case BinaryOp::Sub:
    case BinaryOp::Mul: {
      if (!I.Signed) {
        uint64_t V = Op == BinaryOp::Add   ? L + R
                     : Op == BinaryOp::Sub ? L - R
                                           : L * R;
        Out = ConstValue::getInt(normalize(V, I));
        return true;
      }
      __int128 V = Op == BinaryOp::Add   ? __int128(SL) + SR
                   : Op == BinaryOp::Sub ? __int128(SL) - SR
                                         : __int128(SL) * SR;
      if (!Fits(V))
        return overflow(Loc, T, getSpelling(Op));
      Out = ConstValue::getInt(static_cast<uint64_t>(static_cast<int64_t>(V)));
      return true;
    }
    case BinaryOp::Div:
    case BinaryOp::Rem:
      if (R == 0)
        return fail(Loc, "division by zero");
      if (Min && SR == -1)
        return overflow(Loc, T, getSpelling(Op));
      if (I.Signed)
        Out = ConstValue::getInt(
            static_cast<uint64_t>(Op == BinaryOp::Div ? SL / SR : SL % SR));
      else
        Out = ConstValue::getInt(Op == BinaryOp::Div ? L / R : L % R);
      return true;
    case BinaryOp::Shl:
    case BinaryOp::Shr: {
      if ((intInfo(RT).Signed && SR < 0) || R >= I.Bits)
        return fail(Loc, "shift by " +
                             (intInfo(RT).Signed ? Twine(SR) : Twine(R)) +
                             " is out of range for " + quote(T));
      uint64_t V = Op == BinaryOp::Shl ? L << R
                   : I.Signed          ? static_cast<uint64_t>(SL >> R)
                                       : L >> R;
      Out = ConstValue::getInt(normalize(V, I));
      return true;
    }
    case BinaryOp::BitAnd:
      Out = ConstValue::getInt(L & R);
      return true;
    case BinaryOp::BitOr:
      Out = ConstValue::getInt(L | R);
      return true;
    case BinaryOp::BitXor:
      Out = ConstValue::getInt(normalize(L ^ R, I));
      return true;
    case BinaryOp::Lt:
      Out = ConstValue::getInt(I.Signed ? SL < SR : L < R);
      return true;
    case BinaryOp::Le:
      Out = ConstValue::getInt(I.Signed ? SL <= SR : L <= R);
      return true;
    case BinaryOp::Gt:
      Out = ConstValue::getInt(I.Signed ? SL > SR : L > R);
      return true;
    case BinaryOp::Ge:
      Out = ConstValue::getInt(I.Signed ? SL >= SR : L >= R);
      return true;
    case BinaryOp::Eq:
      Out = ConstValue::getInt(L == R);
      return true;
    case BinaryOp::Ne:
      Out = ConstValue::getInt(L != R);
      return true;
    case BinaryOp::LogAnd:
    case BinaryOp::LogOr:
      break; // evaluated lazily by the caller
    }
    llvm_unreachable("not an integer operation");
  }

  static void floatBinary(BinaryOp Op, const Type *T, double L, double R,
                          ConstValue &Out) {
    switch (Op) {
    case BinaryOp::Add:
      Out = ConstValue::getFloat(roundTo(T, L + R));
      return;
    case BinaryOp::Sub:
      Out = ConstValue::getFloat(roundTo(T, L - R));
      return;
    case BinaryOp::Mul:
      Out = ConstValue::getFloat(roundTo(T, L * R));
      return;
    case BinaryOp::Div:
      Out = ConstValue::getFloat(roundTo(T, L / R));
      return;
    case BinaryOp::Rem:
      Out = ConstValue::getFloat(roundTo(T, std::fmod(L, R)));
      return;
    case BinaryOp::Lt:
      Out = ConstValue::getInt(L < R);
      return;
    case BinaryOp::Le:
      Out = ConstValue::getInt(L <= R);
      return;
    case BinaryOp::Gt:
      Out = ConstValue::getInt(L > R);
      return;
    case BinaryOp::Ge:
      Out = ConstValue::getInt(L >= R);
      return;
    case BinaryOp::Eq:
      Out = ConstValue::getInt(L == R);
      return;
    case BinaryOp::Ne:
      Out = ConstValue::getInt(L != R);
      return;
    default:
      break;
    }
    llvm_unreachable("not a floating-point operation");
  }

  /// \p L \p Op \p R, the operands having type \p T.
  bool binary(BinaryOp Op, const Type *T, const Type *RT, const ConstValue &L,
              const ConstValue &R, SourceLoc Loc, ConstValue &Out) {
    if (T->isFloat()) {
      floatBinary(Op, T, L.Float, R.Float, Out);
      return true;
    }
    if (!isIntLike(T))
      return fail(Loc, "this operation cannot be evaluated at compile time");
    return intBinary(Op, T, RT, L.Int, R.Int, Loc, Out);
  }

  bool evalCast(const CastExpr *E, ConstValue &Out) {
    ConstValue V;
    if (!eval(E->Sub, V))
      return false;
    const Type *From = E->Sub->Ty, *To = E->Ty;
    // An enum is its variant's rank here, its value as an integer.
    if (From->isEnum())
      V.Int = uint64_t(cast<EnumType>(From)->getDecl()->Variants[V.Int].Value);
    if (isIntLike(From) && isIntLike(To)) {
      Out = ConstValue::getInt(normalize(V.Int, intInfo(To)));
      return true;
    }
    if (isIntLike(From) && To->isFloat()) {
      bool Signed = intInfo(From).Signed;
      int64_t S = static_cast<int64_t>(V.Int);
      // Straight to the target type: going through `double` would round
      // twice.
      double D =
          isF32(To)
              ? (Signed ? static_cast<float>(S) : static_cast<float>(V.Int))
              : (Signed ? static_cast<double>(S) : static_cast<double>(V.Int));
      Out = ConstValue::getFloat(D);
      return true;
    }
    if (From->isFloat() && To->isFloat()) {
      Out = ConstValue::getFloat(roundTo(To, V.Float));
      return true;
    }
    if (From->isFloat() && To->isInteger()) {
      IntInfo I = intInfo(To);
      double D = std::trunc(V.Float);
      double Lo = I.Signed ? -std::ldexp(1.0, I.Bits - 1) : 0.0;
      double Hi = std::ldexp(1.0, I.Signed ? I.Bits - 1 : I.Bits);
      if (!(D >= Lo && D < Hi))
        return fail(E->Loc, "the conversion of " + formatFloat(V.Float) +
                                " to " + quote(To) + " is out of range");
      Out = ConstValue::getInt(
          I.Signed ? static_cast<uint64_t>(static_cast<int64_t>(D))
                   : static_cast<uint64_t>(D));
      return true;
    }
    return unsupported(E);
  }

  bool evalMath(const MathExpr *E, ConstValue &Out) {
    std::vector<ConstValue> A(E->Args.size());
    for (size_t I = 0; I != A.size(); ++I)
      if (!eval(E->Args[I], A[I]))
        return false;
    const Type *T = E->Ty;
    if (T->isFloat()) {
      double R;
      double X = A[0].Float, Y = A.size() > 1 ? A[1].Float : 0;
      llvm::StringRef Name = E->Fn.getName();
      if (Name == "sqrt")
        R = std::sqrt(X);
      else if (Name == "floor")
        R = std::floor(X);
      else if (Name == "ceil")
        R = std::ceil(X);
      else if (Name == "round")
        R = std::round(X);
      else if (Name == "trunc")
        R = std::trunc(X);
      else if (Name == "copysign")
        R = std::copysign(X, Y);
      else if (Name == "abs")
        R = std::fabs(X);
      else if (Name == "min")
        R = std::fmin(X, Y);
      else if (Name == "max")
        R = std::fmax(X, Y);
      else if (Name == "fma")
        R = isF32(T) ? std::fmaf(X, Y, A[2].Float) : std::fma(X, Y, A[2].Float);
      else
        // Their results depend on the libm at hand.
        return fail(E->Loc, Twine("'") + Name +
                                "' cannot be evaluated at compile time");
      Out = ConstValue::getFloat(roundTo(T, R));
      return true;
    }
    IntInfo I = intInfo(T);
    int64_t S0 = static_cast<int64_t>(A[0].Int);
    switch (E->Fn.K) {
    case MathFn::Abs:
      if (!I.Signed || S0 >= 0) {
        Out = A[0];
        return true;
      }
      if (normalize(static_cast<uint64_t>(-static_cast<__int128>(S0)), I) ==
          A[0].Int)
        return overflow(E->Loc, T, "abs");
      Out = ConstValue::getInt(static_cast<uint64_t>(-S0));
      return true;
    case MathFn::Min:
    case MathFn::Max: {
      bool Less =
          I.Signed ? S0 < static_cast<int64_t>(A[1].Int) : A[0].Int < A[1].Int;
      Out = (E->Fn == MathFn::Min) == Less ? A[0] : A[1];
      return true;
    }
    default:
      return unsupported(E);
    }
  }

  //===--------------------------------------------------------------------===//
  // Places and values
  //===--------------------------------------------------------------------===//

  /// The value the place \p E designates, in the current frame; null after
  /// a failure.
  ConstValue *place(const Expr *E) {
    Frame &F = *Stack.back();
    switch (E->getKind()) {
    case Expr::EK_Local:
      return &F.Locals[cast<LocalExpr>(E)->L->Id];
    case Expr::EK_Field: {
      const auto *FE = cast<FieldExpr>(E);
      ConstValue *Base = place(FE->Base);
      return Base ? &Base->Elems[FE->Field->Index] : nullptr;
    }
    case Expr::EK_Index: {
      const auto *IE = cast<IndexExpr>(E);
      ConstValue *Base = place(IE->Base);
      ConstValue Index;
      if (!Base || !eval(IE->Index, Index))
        return nullptr;
      bool Negative =
          intInfo(IE->Index->Ty).Signed && static_cast<int64_t>(Index.Int) < 0;
      if (Negative || Index.Int >= Base->Elems.size()) {
        fail(IE->Index->Loc,
             "index " +
                 (Negative ? Twine(static_cast<int64_t>(Index.Int))
                           : Twine(Index.Int)) +
                 " is out of bounds for an array of " +
                 Twine(Base->Elems.size()) + " elements");
        return nullptr;
      }
      return &Base->Elems[Index.Int];
    }
    case Expr::EK_Materialize: {
      ConstValue V;
      if (!eval(cast<MaterializeExpr>(E)->Value, V))
        return nullptr;
      F.Temps.push_back(std::move(V));
      return &F.Temps.back();
    }
    default:
      unsupported(E);
      return nullptr;
    }
  }

  bool evalCall(const CallExpr *E, ConstValue &Out) {
    const Function *Callee = E->Callee;
    std::vector<ConstValue> Args(E->Args.size());
    for (size_t I = 0; I != Args.size(); ++I)
      if (!eval(E->Args[I], Args[I]))
        return false;
    // An aggregate passed by value is copied: as many steps as it has
    // elements, so that the limit on steps bounds the memory too.
    uint64_t Copied = 0;
    for (const ConstValue &A : Args)
      Copied += elements(A);
    if (!step(E->Loc, 1 + Copied))
      return false;
    if (!Callee->Body) {
      // Not checked yet, or checked with errors: the caller decides what
      // to say.
      Failed = true;
      Blocked = Callee;
      return false;
    }
    if (Stack.size() > MaxDepth)
      return fail(E->Loc, "more than " + Twine(MaxDepth) +
                              " nested calls; is this an endless recursion?");
    Frame F;
    F.F = Callee;
    F.CallLoc = E->Loc;
    F.Locals.resize(Callee->Locals.size());
    for (size_t I = 0; I != Callee->Params.size(); ++I)
      F.Locals[Callee->Params[I]->Id] = std::move(Args[I]);
    Stack.push_back(&F);
    Flow Fl = exec(Callee->Body);
    Stack.pop_back();
    if (Fl == Fail)
      return false;
    Out = std::move(F.Result);
    return true;
  }

  bool eval(const Expr *E, ConstValue &Out) {
    switch (E->getKind()) {
    case Expr::EK_Local:
    case Expr::EK_Field:
    case Expr::EK_Index:
    case Expr::EK_Materialize: {
      ConstValue *P = place(E);
      if (!P)
        return false;
      Out = *P;
      return true;
    }
    case Expr::EK_Copy: {
      ConstValue *P = place(cast<CopyExpr>(E)->Place);
      if (!P)
        return false;
      Out = *P;
      return true;
    }
    case Expr::EK_ParamValue: {
      auto It = Values->find(cast<ParamValueExpr>(E)->Param);
      Out = ConstValue::getInt(cast<ConstIntType>(It->second)->getValue());
      return true;
    }
    case Expr::EK_TypeQuery: {
      // What the type is for this call.
      const auto *Q = cast<TypeQueryExpr>(E);
      Type *Of = Values && Ctx ? Ctx->substitute(Q->Of, *Values) : Q->Of;
      if (Of->isDependent() || Of->isError())
        return fail(E->Loc, "the type " + quote(Q->Of) +
                                " is not known at compile time here");
      Out = ConstValue::getInt(Q->IsCopy ? !Of->isMoveOnly()
                                         : ASTContext::layoutOf(Of).Size);
      return true;
    }
    case Expr::EK_IntLit:
      Out = ConstValue::getInt(
          normalize(cast<IntLitExpr>(E)->Value, intInfo(E->Ty)));
      return true;
    case Expr::EK_FloatLit:
      Out = ConstValue::getFloat(roundTo(E->Ty, cast<FloatLitExpr>(E)->Value));
      return true;
    case Expr::EK_BoolLit:
      Out = ConstValue::getInt(cast<BoolLitExpr>(E)->Value);
      return true;
    case Expr::EK_EnumLit:
      Out = ConstValue::getInt(cast<EnumLitExpr>(E)->Variant);
      return true;
    case Expr::EK_EnumMake:
    case Expr::EK_EnumTag:
    case Expr::EK_EnumPayload:
      // Refused by Sema in a constant context.
      return unsupported(E);
    case Expr::EK_Unary: {
      const auto *U = cast<UnaryExpr>(E);
      ConstValue V;
      if (!eval(U->Sub, V))
        return false;
      if (E->Ty->isFloat()) {
        Out = ConstValue::getFloat(-V.Float);
        return true;
      }
      if (!isIntLike(E->Ty))
        return unsupported(E);
      IntInfo I = intInfo(E->Ty);
      switch (U->Op) {
      case UnaryOp::Neg:
        if (V.Int != 0 && normalize(-V.Int, I) == V.Int)
          return overflow(E->Loc, E->Ty, "-");
        Out = ConstValue::getInt(normalize(-V.Int, I));
        return true;
      case UnaryOp::Not:
        Out = ConstValue::getInt(!V.Int);
        return true;
      case UnaryOp::BitNot:
        Out = ConstValue::getInt(normalize(~V.Int, I));
        return true;
      }
      llvm_unreachable("unknown unary operator");
    }
    case Expr::EK_Binary: {
      const auto *B = cast<BinaryExpr>(E);
      ConstValue L, R;
      if (!eval(B->LHS, L))
        return false;
      if (isLogical(B->Op)) {
        if ((B->Op == BinaryOp::LogAnd) != (L.Int != 0)) {
          Out = L;
          return true;
        }
        return eval(B->RHS, Out);
      }
      if (!eval(B->RHS, R))
        return false;
      return binary(B->Op, B->LHS->Ty, B->RHS->Ty, L, R, E->Loc, Out);
    }
    case Expr::EK_Cast:
      return evalCast(cast<CastExpr>(E), Out);
    case Expr::EK_Coerce:
      return eval(cast<CoerceExpr>(E)->Sub, Out);
    case Expr::EK_Call:
      return evalCall(cast<CallExpr>(E), Out);
    case Expr::EK_Select: {
      const auto *S = cast<SelectExpr>(E);
      ConstValue C;
      if (!eval(S->Cond, C))
        return false;
      return eval(C.Int ? S->Then : S->Else, Out);
    }
    case Expr::EK_ArrayLit: {
      const auto *A = cast<ArrayLitExpr>(E);
      std::vector<ConstValue> Elems(A->Elements.size());
      for (size_t I = 0; I != Elems.size(); ++I)
        if (!eval(A->Elements[I], Elems[I]))
          return false;
      Out = ConstValue::getAggregate(std::move(Elems));
      return true;
    }
    case Expr::EK_ArrayRepeat: {
      ConstValue V;
      if (!eval(cast<ArrayRepeatExpr>(E)->Value, V))
        return false;
      uint64_t N = cast<ArrayType>(E->Ty)->getSize();
      // Charged before it is built: a huge array must not exhaust memory.
      if (!step(E->Loc, N))
        return false;
      Out = ConstValue::getAggregate(std::vector<ConstValue>(N, V));
      return true;
    }
    case Expr::EK_StructLit: {
      const auto *S = cast<StructLitExpr>(E);
      std::vector<ConstValue> Fields(S->Fields.size());
      for (size_t I = 0; I != Fields.size(); ++I)
        // A field has no value after an error in the declaration of the
        // struct.
        if (!S->Fields[I] || !eval(S->Fields[I], Fields[I]))
          return false;
      Out = ConstValue::getAggregate(std::move(Fields));
      return true;
    }
    case Expr::EK_BoundsCheck: {
      const auto *B = cast<BoundsCheckExpr>(E);
      if (!eval(B->Index, Out))
        return false;
      bool Negative =
          intInfo(B->Index->Ty).Signed && static_cast<int64_t>(Out.Int) < 0;
      if (Negative || Out.Int >= B->Extent)
        return fail(E->Loc, "index " +
                                (Negative ? Twine(static_cast<int64_t>(Out.Int))
                                          : Twine(Out.Int)) +
                                " is out of bounds for an array of " +
                                Twine(B->Extent) + " elements");
      return true;
    }
    case Expr::EK_Panic: {
      const Expr *M = cast<PanicExpr>(E)->Message;
      while (const auto *C = dyn_cast<CoerceExpr>(M))
        M = C->Sub;
      if (const auto *S = dyn_cast<StringLitExpr>(M))
        return fail(E->Loc, "panic: " + S->Value);
      return fail(E->Loc, "panic");
    }
    case Expr::EK_Math:
      return evalMath(cast<MathExpr>(E), Out);
    case Expr::EK_FusedCall:
    case Expr::EK_BlockValue:
    case Expr::EK_Element:
    case Expr::EK_Deref:
    case Expr::EK_StringLit:
    case Expr::EK_AddrOf:
    case Expr::EK_CallIndirect:
    case Expr::EK_CallValue:
    case Expr::EK_FnAddr:
    case Expr::EK_ArrayNew:
    case Expr::EK_ArrayClone:
    case Expr::EK_ViewOf:
    case Expr::EK_ViewFromRaw:
    case Expr::EK_Subview:
    case Expr::EK_Split:
    case Expr::EK_Extent:
      return unsupported(E);
    }
    llvm_unreachable("unknown expression");
  }

  //===--------------------------------------------------------------------===//
  // Statements
  //===--------------------------------------------------------------------===//

  Flow execFor(const ForStmt *S) {
    ConstValue Lo, Hi, Step;
    if (!eval(S->Lo, Lo) || !eval(S->Hi, Hi) || !eval(S->Step, Step))
      return Fail;
    auto L = static_cast<int64_t>(Lo.Int), H = static_cast<int64_t>(Hi.Int),
         St = static_cast<int64_t>(Step.Int);
    if (St == 0) {
      fail(S->Step->Loc, "the loop step is zero");
      return Fail;
    }
    // The trip count is fixed on entry (plan §3.13), as in CodeGen.
    __int128 Dist = St > 0 ? __int128(H) - L : __int128(L) - H;
    __int128 Mag = St > 0 ? __int128(St) : -__int128(St);
    __int128 Count = S->Inclusive ? (Dist >= 0 ? Dist / Mag + 1 : 0)
                                  : (Dist > 0 ? (Dist - 1) / Mag + 1 : 0);
    if (Dist > INT64_MAX || Count > INT64_MAX) {
      fail(S->Loc, "the range of the loop is too long for 'isize'");
      return Fail;
    }
    Frame &F = *Stack.back();
    for (__int128 K = 0; K != Count; ++K) {
      if (!step(S->Loc))
        return Fail;
      F.Locals[S->Var->Id] = ConstValue::getInt(
          static_cast<uint64_t>(static_cast<int64_t>(L + K * St)));
      Flow Fl = exec(S->Body);
      if (Fl == Break)
        break;
      if (Fl == Return || Fl == Fail)
        return Fl;
    }
    return Next;
  }

  Flow exec(const Stmt *S) {
    if (!step(S->Loc))
      return Fail;
    Frame &F = *Stack.back();
    switch (S->getKind()) {
    case Stmt::SK_Block:
      for (const Stmt *Sub : cast<BlockStmt>(S)->Stmts)
        if (Flow Fl = exec(Sub); Fl != Next)
          return Fl;
      return Next;
    case Stmt::SK_Let: {
      const auto *L = cast<LetStmt>(S);
      ConstValue V;
      if (!eval(L->Init, V))
        return Fail;
      F.Locals[L->L->Id] = std::move(V);
      return Next;
    }
    case Stmt::SK_Assign: {
      const auto *A = cast<AssignStmt>(S);
      ConstValue V;
      if (!eval(A->Value, V))
        return Fail;
      ConstValue *P = place(A->Place);
      if (!P)
        return Fail;
      if (A->HasOp) {
        ConstValue R;
        if (!binary(A->Op, A->Place->Ty, A->Value->Ty, *P, V, S->Loc, R))
          return Fail;
        V = std::move(R);
      }
      *P = std::move(V);
      return Next;
    }
    case Stmt::SK_Expr: {
      ConstValue V;
      return eval(cast<ExprStmt>(S)->E, V) ? Next : Fail;
    }
    case Stmt::SK_If: {
      const auto *I = cast<IfStmt>(S);
      ConstValue C;
      if (!eval(I->Cond, C))
        return Fail;
      if (C.Int)
        return exec(I->Then);
      return I->Else ? exec(I->Else) : Next;
    }
    case Stmt::SK_While: {
      const auto *W = cast<WhileStmt>(S);
      for (;;) {
        ConstValue C;
        if (!step(S->Loc) || !eval(W->Cond, C))
          return Fail;
        if (!C.Int)
          return Next;
        Flow Fl = exec(W->Body);
        if (Fl == Break)
          return Next;
        if (Fl == Return || Fl == Fail)
          return Fl;
      }
    }
    case Stmt::SK_For:
      return execFor(cast<ForStmt>(S));
    case Stmt::SK_Break:
      return Break;
    case Stmt::SK_Continue:
      return Continue;
    case Stmt::SK_Return: {
      const Expr *V = cast<ReturnStmt>(S)->Value;
      if (V && !eval(V, F.Result))
        return Fail;
      return Return;
    }
    case Stmt::SK_Drop:
    case Stmt::SK_AliasCheck:
      // Nothing in the set of a `const fn` has a destructor or a target.
      return Next;
    case Stmt::SK_EnumUnpack:
      fail(S->Loc, "this statement cannot be evaluated at compile time");
      return Fail;
    }
    llvm_unreachable("unknown statement");
  }

public:
  const Function *Blocked = nullptr;

  ASTContext *Ctx;
  Evaluator(DiagnosticEngine &Diags, const TypeMap *Values, ASTContext *Ctx)
      : Diags(Diags), Values(Values), Ctx(Ctx) {}

  std::optional<ConstValue> run(const Function &Root) {
    Frame F;
    F.F = &Root;
    F.CallLoc = Root.Loc;
    F.Locals.resize(Root.Locals.size());
    Stack.push_back(&F);
    if (exec(Root.Body) == Fail)
      return std::nullopt;
    return std::move(F.Result);
  }
};

} // namespace

std::optional<ConstValue> evaluate(const Function &F, DiagnosticEngine &Diags,
                                   const Function *&Blocked,
                                   const TypeMap *Values, ASTContext *Ctx) {
  Evaluator E(Diags, Values, Ctx);
  auto Result = E.run(F);
  Blocked = E.Blocked;
  return Result;
}

} // namespace hir
} // namespace sverd
