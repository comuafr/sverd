//===- CodeGen.cpp - HIR to LLVM IR ---------------------------------------===//
//
// Values follow the usual front-end model: every local is an alloca in the
// entry block (so mem2reg can promote it), scalars are loaded into registers
// and aggregates (structs, arrays) are built and copied in memory.
//
//===----------------------------------------------------------------------===//
#include "sverd/CodeGen/CodeGen.h"
#include "llvm/ADT/StringMap.h"
#include "llvm/Frontend/OpenMP/OMPIRBuilder.h"
#include "llvm/IR/CFG.h"
#include "llvm/IR/DIBuilder.h"
#include "llvm/IR/IRBuilder.h"
#include "llvm/IR/IntrinsicInst.h"
#include "llvm/IR/MDBuilder.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/Path.h"
#include "llvm/Support/SaveAndRestore.h"
#include "llvm/Transforms/Utils/BasicBlockUtils.h"
#include <cmath>
#include <functional>
#include <map>

using namespace sverd;
using llvm::cast;
using llvm::dyn_cast;
using llvm::isa;

namespace {

struct Address {
  llvm::Value *Ptr = nullptr;
  llvm::Align Align;
};

/// How one source-level argument is passed.
enum class ArgKind {
  Direct,   // one scalar
  Expand,   // a small aggregate, one argument per scalar leaf (plan §6.7)
  Indirect, // a large aggregate, by pointer to a copy made by the caller
};

struct FunctionInfo {
  llvm::Function *Fn = nullptr;
  /// The result is written through a leading `sret` pointer.
  bool SRet = false;
  std::vector<ArgKind> Args;
};

/// Aggregates with at most this many scalar leaves are passed expanded.
const unsigned MaxExpandedLeaves = 8;

class CodeGenModule {
public:
  llvm::LLVMContext &C;
  std::unique_ptr<llvm::Module> Mod;
  const llvm::DataLayout &DL;
  const CodeGenOptions &Opts;
  /// With `-fthreads`: builds the calls to the OpenMP runtime.
  std::unique_ptr<llvm::OpenMPIRBuilder> OMP;
  const SourceManager &SM;
  const hir::Module &HIR;
  /// The function of the program each LLVM function is.
  llvm::DenseMap<const llvm::Function *, const hir::Function *> SverdOf;

private:
  llvm::StringMap<llvm::Value *> FileNames;
  std::map<const StructDecl *, llvm::StructType *> StructTypes;
  std::map<const EnumDecl *, llvm::StructType *> SumTypes;
  std::map<const hir::Function *, FunctionInfo> Functions;
  llvm::MDNode *TBAARoot = nullptr;
  llvm::MDNode *TBAAChar = nullptr;
  std::map<std::string, llvm::MDNode *> TBAATags;

public:
  CodeGenModule(llvm::LLVMContext &C, const llvm::TargetMachine &TM,
                const CodeGenOptions &Opts, const SourceManager &SM,
                const hir::Module &HIR)
      : C(C), Mod(std::make_unique<llvm::Module>(SM.getFilename(), C)),
        DL(Mod->getDataLayout()), Opts(Opts), SM(SM), HIR(HIR) {
    Mod->setTargetTriple(TM.getTargetTriple());
    Mod->setDataLayout(TM.createDataLayout());
    Mod->setSourceFileName(SM.getFilename());
    if (Opts.Threads) {
      OMP = std::make_unique<llvm::OpenMPIRBuilder>(*Mod);
      OMP->setConfig(llvm::OpenMPIRBuilderConfig(false, false, false, false,
                                                 false, false, false));
      OMP->initialize();
    }
    if (Opts.DebugInfo) {
      DIB = std::make_unique<llvm::DIBuilder>(*Mod);
      llvm::SmallString<256> Dir;
      llvm::sys::fs::current_path(Dir);
      DIFile = DIB->createFile(SM.getFilename(), Dir);
      DIB->createCompileUnit(llvm::DISourceLanguageName(llvm::dwarf::DW_LANG_C),
                             DIFile, "sverdc", /*isOptimized=*/false, "", 0, "",
                             llvm::DICompileUnit::LineTablesOnly);
      Mod->addModuleFlag(llvm::Module::Warning, "Debug Info Version",
                         llvm::DEBUG_METADATA_VERSION);
      Mod->addModuleFlag(llvm::Module::Max, "Dwarf Version", 5);
    }
  }

  std::unique_ptr<llvm::DIBuilder> DIB;
  llvm::DIFile *DIFile = nullptr;

  /// The position of \p Loc in the function \p Fn, for the line table.
  llvm::DebugLoc getDebugLoc(SourceLoc Loc, llvm::Function *Fn) {
    LineCol LC = SM.getLineCol(Loc);
    return llvm::DILocation::get(C, LC.Line, LC.Col, Fn->getSubprogram());
  }

  /// The source file name, as the runtime prints it in a panic.
  llvm::Value *getFileName(llvm::IRBuilder<> &B, SourceLoc Loc) {
    // One string per file: a module imported has its own.
    llvm::StringRef File = SM.getFilename(Loc);
    llvm::Value *&Name = FileNames[File];
    if (!Name)
      Name = B.CreateGlobalString(File, "file");
    return Name;
  }

  /// A function of the runtime that reports a panic: never returns, and
  /// stays out of the way of the hot path (plan §7).
  llvm::FunctionCallee getRuntimePanic(llvm::StringRef Name,
                                       std::vector<llvm::Type *> Leading) {
    llvm::Type *Ptr = llvm::PointerType::getUnqual(C);
    llvm::Type *I64 = llvm::Type::getInt64Ty(C);
    Leading.insert(Leading.end(), {Ptr, I64, I64}); // file, line, column
    llvm::FunctionCallee Callee = Mod->getOrInsertFunction(
        Name,
        llvm::FunctionType::get(llvm::Type::getVoidTy(C), Leading, false));
    if (auto *Fn = dyn_cast<llvm::Function>(Callee.getCallee())) {
      Fn->addFnAttr(llvm::Attribute::NoReturn);
      Fn->addFnAttr(llvm::Attribute::Cold);
      Fn->addFnAttr(llvm::Attribute::NoUnwind);
    }
    return Callee;
  }

  /// Type of a value held in a register.
  llvm::Type *convertType(const Type *T) {
    switch (T->getKind()) {
    case Type::TK_Builtin: {
      const auto *B = cast<BuiltinType>(T);
      switch (B->getBuiltinKind()) {
      case BuiltinType::F32:
        return llvm::Type::getFloatTy(C);
      case BuiltinType::F64:
        return llvm::Type::getDoubleTy(C);
      case BuiltinType::Void:
        return llvm::Type::getVoidTy(C);
      default:
        return llvm::IntegerType::get(C, B->getBitWidth());
      }
    }
    case Type::TK_Enum: {
      if (!T->isSum())
        // The representation of a C enum, for `import c` (plan §3.12).
        return llvm::Type::getInt32Ty(C);
      // `Option<&T>`: the reference, or null for `None`.
      if (T->isOptionRef())
        return llvm::PointerType::getUnqual(C);
      // A tag, then room for the payload of any variant (plan §7): as
      // many integers of the strictest alignment as the largest takes.
      const EnumDecl *D = cast<EnumType>(T)->getDecl();
      llvm::StructType *&ST = SumTypes[D];
      if (!ST) {
        uint64_t Size = 0;
        llvm::Align Align(1);
        for (unsigned I = 0; I != D->Variants.size(); ++I) {
          llvm::StructType *VT = variantType(D, I);
          Size = std::max<uint64_t>(Size, DL.getTypeAllocSize(VT));
          Align = std::max(Align, DL.getABITypeAlign(VT));
        }
        llvm::Type *Unit = llvm::Type::getInt8Ty(C);
        for (unsigned Bits = 8; DL.getABITypeAlign(Unit) < Align; Bits *= 2) {
          assert(Bits < 128 && "no integer has the alignment of the payload");
          Unit = llvm::IntegerType::get(C, Bits * 2);
        }
        uint64_t UnitSize = DL.getTypeAllocSize(Unit);
        ST = llvm::StructType::create(
            C,
            {llvm::Type::getInt8Ty(C),
             llvm::ArrayType::get(Unit, (Size + UnitSize - 1) / UnitSize)},
            ("enum." + D->Name).str());
        checkLayout(T, ST);
      }
      return ST;
    }
    case Type::TK_Pointer:
    case Type::TK_Reference:
    case Type::TK_Function:
      return llvm::PointerType::getUnqual(C);
    case Type::TK_Array: {
      const auto *A = cast<ArrayType>(T);
      return llvm::ArrayType::get(convertTypeForMem(A->getElement()),
                                  A->getSize());
    }
    case Type::TK_HeapArray:
    case Type::TK_View: {
      // A data pointer, the extents, and for a view the strides.
      std::vector<llvm::Type *> Fields(
          1 + cast<DescriptorType>(T)->getNumInts(), llvm::Type::getInt64Ty(C));
      Fields[0] = llvm::PointerType::getUnqual(C);
      return llvm::StructType::get(C, Fields);
    }
    case Type::TK_Struct: {
      const StructDecl *D = cast<StructType>(T)->getDecl();
      llvm::StructType *&ST = StructTypes[D];
      if (!ST) {
        // Field order and layout are those of C (plan §3.2).
        std::vector<llvm::Type *> Fields;
        for (const FieldDecl *F : D->Fields)
          Fields.push_back(convertTypeForMem(F->Ty));
        ST = llvm::StructType::create(C, Fields, ("struct." + D->Name).str());
        checkLayout(T, ST);
      }
      return ST;
    }
    case Type::TK_TypeParam:
    case Type::TK_Assoc:
    case Type::TK_ConstInt:
    case Type::TK_ConstExpr:
    case Type::TK_Error:
      break;
    }
    llvm_unreachable("type has no LLVM representation");
  }

  /// `sizeof` is computed without LLVM (ASTContext::layoutOf): the two
  /// layouts must be the same one.
  void checkLayout(const Type *T, llvm::Type *LT) {
    ASTContext::Layout L = ASTContext::layoutOf(T);
    if (L.Size != DL.getTypeAllocSize(LT) ||
        L.Align != DL.getABITypeAlign(LT).value())
      llvm::report_fatal_error(
          llvm::Twine("sverdc: the layout of '") + T->str() +
          "' is not the one 'sizeof' computes (" + llvm::Twine(L.Size) +
          " bytes against " + llvm::Twine(DL.getTypeAllocSize(LT)) + ")");
  }

  /// What the variant \p I of the enum \p D carries, laid out as a struct
  /// at the start of the payload area.
  llvm::StructType *variantType(const EnumDecl *D, unsigned I) {
    std::vector<llvm::Type *> Fields;
    for (const Type *P : D->Variants[I].Payload)
      Fields.push_back(convertTypeForMem(P));
    return llvm::StructType::get(C, Fields);
  }

  /// Type of a value stored in memory: `bool` is i1 in a register and i8 in
  /// memory (plan §7).
  llvm::Type *convertTypeForMem(const Type *T) {
    if (T->isBool())
      return llvm::Type::getInt8Ty(C);
    return convertType(T);
  }

  llvm::Align alignOf(const Type *T) {
    return DL.getABITypeAlign(convertTypeForMem(T));
  }
  uint64_t sizeOf(const Type *T) {
    return DL.getTypeAllocSize(convertTypeForMem(T));
  }

  /// Number of scalar leaves of \p T, counting no further than \p Limit + 1.
  unsigned countLeaves(const Type *T, unsigned Limit) {
    if (const auto *A = dyn_cast<ArrayType>(T)) {
      unsigned Per = countLeaves(A->getElement(), Limit);
      if (Per != 0 && A->getSize() > Limit / Per)
        return Limit + 1;
      return Per * A->getSize();
    }
    if (const auto *S = dyn_cast<StructType>(T)) {
      unsigned N = 0;
      for (const FieldDecl *F : S->getDecl()->Fields) {
        N += countLeaves(F->Ty, Limit);
        if (N > Limit)
          return Limit + 1;
      }
      return N;
    }
    if (const auto *D = dyn_cast<DescriptorType>(T))
      return 1 + D->getNumInts();
    // An enum with payloads has no fixed leaves: it stays in memory.
    if (T->isSum())
      return Limit + 1;
    return 1;
  }

  ArgKind classifyArg(const Type *T) {
    if (!T->isAggregate())
      return ArgKind::Direct;
    return countLeaves(T, MaxExpandedLeaves) <= MaxExpandedLeaves
               ? ArgKind::Expand
               : ArgKind::Indirect;
  }

  /// Calls \p Fn on each scalar leaf of the aggregate at \p Addr, in order.
  void forEachLeaf(const Type *T, llvm::IRBuilder<> &B, llvm::Value *Addr,
                   const std::function<void(const Type *, llvm::Value *)> &Fn) {
    if (const auto *A = dyn_cast<ArrayType>(T)) {
      llvm::Type *LT = convertTypeForMem(T);
      for (uint64_t I = 0; I != A->getSize(); ++I)
        forEachLeaf(A->getElement(), B,
                    B.CreateConstInBoundsGEP2_64(LT, Addr, 0, I), Fn);
    } else if (const auto *S = dyn_cast<StructType>(T)) {
      llvm::Type *LT = convertTypeForMem(T);
      for (const FieldDecl *F : S->getDecl()->Fields)
        forEachLeaf(F->Ty, B, B.CreateStructGEP(LT, Addr, F->Index), Fn);
    } else if (const auto *D = dyn_cast<DescriptorType>(T)) {
      llvm::Type *LT = convertTypeForMem(T);
      Fn(D->getDataPointer(), B.CreateStructGEP(LT, Addr, 0));
      for (unsigned I = 1; I <= D->getNumInts(); ++I)
        Fn(D->getIndexType(), B.CreateStructGEP(LT, Addr, I));
    } else {
      Fn(T, Addr);
    }
  }

  /// Scalar TBAA tag for an access of type \p T. `u8` is the parent of every
  /// other type, so byte accesses may alias anything (plan §7).
  llvm::MDNode *getTBAA(const Type *T) {
    if (T->isAggregate() || T->isVoid())
      return nullptr;
    llvm::MDBuilder MDB(C);
    if (!TBAARoot) {
      TBAARoot = MDB.createTBAARoot("Sverd TBAA");
      TBAAChar = MDB.createTBAAScalarTypeNode("u8", TBAARoot);
    }
    std::string Name = T->isPointer() || T->isReference() ||
                               isa<FunctionType>(T) || T->isOptionRef()
                           ? "any pointer"
                           : T->str();
    llvm::MDNode *&Tag = TBAATags[Name];
    if (!Tag) {
      llvm::MDNode *Node = Name == "u8"
                               ? TBAAChar
                               : MDB.createTBAAScalarTypeNode(Name, TBAAChar);
      Tag = MDB.createTBAAStructTagNode(Node, Node, 0);
    }
    return Tag;
  }

  /// Attributes of a pointer that is known to reference a live object.
  void addReferenceAttrs(llvm::AttrBuilder &AB, const Type *Pointee) {
    AB.addAttribute(llvm::Attribute::NonNull);
    AB.addAttribute(llvm::Attribute::NoUndef);
    AB.addAlignmentAttr(alignOf(Pointee));
    if (uint64_t Size = sizeOf(Pointee))
      AB.addDereferenceableAttr(Size);
  }

  const FunctionInfo &getFunction(const hir::Function *F) {
    auto It = Functions.find(F);
    if (It != Functions.end())
      return It->second;

    FunctionInfo Info;
    std::vector<llvm::Type *> ParamTys;
    std::vector<llvm::AttributeSet> ParamAttrs;
    const FunctionType *FT = F->Ty;

    llvm::Type *RetTy = convertType(FT->getResult());
    llvm::AttrBuilder RetAttrs(C);
    if (FT->getResult()->isAggregate()) {
      Info.SRet = true;
      llvm::AttrBuilder AB(C);
      AB.addStructRetAttr(RetTy);
      AB.addAttribute(llvm::Attribute::NoAlias);
      AB.addAlignmentAttr(alignOf(FT->getResult()));
      ParamTys.push_back(llvm::PointerType::getUnqual(C));
      ParamAttrs.push_back(llvm::AttributeSet::get(C, AB));
      RetTy = llvm::Type::getVoidTy(C);
    } else {
      // On every function, C or not: a call through a function pointer
      // cannot tell them apart, and the two sides must agree.
      addCExtension(RetAttrs, FT->getResult());
    }

    for (size_t I = 0; I != FT->getParams().size(); ++I) {
      const Type *T = FT->getParams()[I];
      ArgKind Kind = classifyArg(T);
      Info.Args.push_back(Kind);
      switch (Kind) {
      case ArgKind::Direct: {
        llvm::AttrBuilder AB(C);
        // The aliasing contract and the reference guarantees hold between
        // Sverd functions; a C declaration only promises what C promises.
        bool SverdCallee = !F->IsExternC || F->Body;
        if (const auto *R = dyn_cast<ReferenceType>(T); R && SverdCallee) {
          // A parameter that may alias may alias any other one: none of
          // them is `noalias` then.
          bool MayAlias = llvm::any_of(
              F->Params, [](const hir::Local *P) { return P->MayAlias; });
          // On a declaration it would say nothing to the callers.
          if (Opts.NoAlias && !MayAlias && F->Body)
            AB.addAttribute(llvm::Attribute::NoAlias);
          if (!R->isMut())
            AB.addAttribute(llvm::Attribute::ReadOnly);
          addReferenceAttrs(AB, R->getPointee());
        }
        addCExtension(AB, T);
        ParamTys.push_back(convertType(T));
        ParamAttrs.push_back(llvm::AttributeSet::get(C, AB));
        break;
      }
      case ArgKind::Expand: {
        size_t First = ParamTys.size();
        countLeafTypes(T, ParamTys);
        while (ParamAttrs.size() < ParamTys.size())
          ParamAttrs.emplace_back();
        // The aliasing contract covers the elements of a view parameter as
        // it does the target of a reference (plan §3.4).
        if (const auto *V = dyn_cast<ViewType>(T)) {
          llvm::AttrBuilder AB(C);
          // A parameter that may alias may alias any other one: none of
          // them is `noalias` then.
          bool MayAlias = llvm::any_of(
              F->Params, [](const hir::Local *P) { return P->MayAlias; });
          // On a declaration it would say nothing to the callers.
          if (Opts.NoAlias && !MayAlias && F->Body)
            AB.addAttribute(llvm::Attribute::NoAlias);
          if (!V->isMut())
            AB.addAttribute(llvm::Attribute::ReadOnly);
          AB.addAttribute(llvm::Attribute::NoUndef);
          ParamAttrs[First] = llvm::AttributeSet::get(C, AB);
        }
        break;
      }
      case ArgKind::Indirect: {
        llvm::AttrBuilder AB(C);
        AB.addAttribute(llvm::Attribute::NoAlias);
        AB.addAttribute(llvm::Attribute::ReadOnly);
        addReferenceAttrs(AB, T);
        ParamTys.push_back(llvm::PointerType::getUnqual(C));
        ParamAttrs.push_back(llvm::AttributeSet::get(C, AB));
        break;
      }
      }
    }

    auto *FnTy = llvm::FunctionType::get(RetTy, ParamTys, FT->isVariadic());
    auto Linkage = llvm::GlobalValue::InternalLinkage;
    if (F->Link == hir::Linkage::External)
      Linkage = llvm::GlobalValue::ExternalLinkage;
    else if (F->Link == hir::Linkage::LinkOnce)
      Linkage = llvm::GlobalValue::LinkOnceODRLinkage;
    else if (F->Link == hir::Linkage::Available)
      Linkage = llvm::GlobalValue::AvailableExternallyLinkage;
    llvm::Function *Fn =
        llvm::Function::Create(FnTy, Linkage, F->Symbol, Mod.get());
    for (size_t I = 0; I != ParamAttrs.size(); ++I)
      Fn->addParamAttrs(I, llvm::AttrBuilder(C, ParamAttrs[I]));
    Fn->addRetAttrs(RetAttrs);

    if (DIB && F->Body) {
      unsigned Line = SM.getLineCol(F->Loc).Line;
      Fn->setSubprogram(DIB->createFunction(
          DIFile, F->Name, F->Symbol, DIFile, Line,
          DIB->createSubroutineType(DIB->getOrCreateTypeArray({})), Line,
          llvm::DINode::FlagPrototyped,
          F->Link != hir::Linkage::Internal
              ? llvm::DISubprogram::SPFlagDefinition
              : llvm::DISubprogram::SPFlagDefinition |
                    llvm::DISubprogram::SPFlagLocalToUnit));
    }

    // No exceptions anywhere (plan §7).
    Fn->addFnAttr(llvm::Attribute::NoUnwind);
    // The block of a list or a queue, as `realloc` gives it: a new block
    // that nothing else points to (the old one is dead after the call, the
    // library never reads it again), never null (the runtime panics).
    if (!F->Body && F->Symbol == "sverd_mem_realloc") {
      Fn->setReturnDoesNotAlias();
      Fn->addRetAttr(llvm::Attribute::NonNull);
    }
    if (F->Body) {
      if (F->Link == hir::Linkage::Internal)
        Fn->setUnnamedAddr(llvm::GlobalValue::UnnamedAddr::Global);
      // A frame larger than the guard page is touched one page at a time:
      // without the probes, a large local array could jump over the guard
      // page into other memory instead of stopping on it (issue #25).
      Fn->addFnAttr("probe-stack", "inline-asm");
      if (!Opts.CPU.empty())
        Fn->addFnAttr("target-cpu", Opts.CPU);
      if (!Opts.Features.empty())
        Fn->addFnAttr("target-features", Opts.Features);
      if (F->Inline == InlineKind::Always)
        Fn->addFnAttr(llvm::Attribute::AlwaysInline);
      if (F->Inline == InlineKind::Never)
        Fn->addFnAttr(llvm::Attribute::NoInline);
      if (F->IsCold)
        Fn->addFnAttr(llvm::Attribute::Cold);
    }
    // What a pure function does to memory, from the code it really
    // has: nothing is said as soon as a path can panic, in a debug check
    // for instance (plan §7). For a function of another module, from what
    // its interface says.
    const hir::Effects &Fx = F->Fx;
    if (F->IsPure && !F->IsExternC && Fx.Known && !Fx.Panics && !Fx.Writes &&
        !Fx.Unknown) {
      // An aggregate comes by pointer, a view with its pointer.
      bool PointerParam = false;
      for (size_t I = Info.SRet; I != ParamTys.size(); ++I)
        PointerParam |= ParamTys[I]->isPointerTy();
      llvm::MemoryEffects ME = llvm::MemoryEffects::none();
      if (Fx.Reads == hir::Effects::Any)
        ME = llvm::MemoryEffects::readOnly();
      else if (Fx.Reads == hir::Effects::Args || PointerParam)
        ME = llvm::MemoryEffects::argMemOnly(llvm::ModRefInfo::Ref);
      // The result of an aggregate is written where the caller says.
      if (Info.SRet)
        ME |= llvm::MemoryEffects::argMemOnly(llvm::ModRefInfo::Mod);
      Fn->setMemoryEffects(ME);
      Fn->addFnAttr(llvm::Attribute::NoSync);
      Fn->addFnAttr(llvm::Attribute::NoFree);
      if (Fx.Returns)
        Fn->addFnAttr(llvm::Attribute::WillReturn);
    }
    Info.Fn = Fn;
    SverdOf[Fn] = F;
    return Functions.emplace(F, std::move(Info)).first->second;
  }

  // Shared with the calls through function pointers.
  /// C requires small integers to be extended by the caller on most targets.
  void addCExtension(llvm::AttrBuilder &AB, const Type *T) {
    const auto *B = dyn_cast<BuiltinType>(T);
    if (!B || !(T->isInteger() || T->isBool()) || B->getBitWidth() >= 32)
      return;
    AB.addAttribute(T->isSignedInteger() ? llvm::Attribute::SExt
                                         : llvm::Attribute::ZExt);
  }

  void countLeafTypes(const Type *T, std::vector<llvm::Type *> &Out) {
    if (const auto *A = dyn_cast<ArrayType>(T)) {
      for (uint64_t I = 0; I != A->getSize(); ++I)
        countLeafTypes(A->getElement(), Out);
    } else if (const auto *S = dyn_cast<StructType>(T)) {
      for (const FieldDecl *F : S->getDecl()->Fields)
        countLeafTypes(F->Ty, Out);
    } else if (const auto *D = dyn_cast<DescriptorType>(T)) {
      Out.push_back(convertType(D->getDataPointer()));
      for (unsigned I = 0; I != D->getNumInts(); ++I)
        Out.push_back(convertType(D->getIndexType()));
    } else {
      Out.push_back(convertType(T));
    }
  }
};

class CodeGenFunction {
  CodeGenModule &CGM;
  const hir::Function &F;
  const FunctionInfo &Info;
  llvm::Function *Fn;
  llvm::IRBuilder<> B;
  /// The value of the update of a reduction variable being emitted.
  const hir::Expr *ReduceValue = nullptr;
  llvm::BasicBlock *EntryBB = nullptr;
  /// Inside a `parallel for` run by threads: the block of the variables of
  /// the region, which becomes a function of its own.
  llvm::BasicBlock *RegionAllocaBB = nullptr;
  /// In the region of a `parallel for` on threads: how many times each
  /// block of a loop of the body runs for one iteration of the region,
  /// as far as the compiler can tell: a number, times the counts of the
  /// loops whose length is known only when the program runs, and before
  /// the region. A block that is not here runs once.
  struct Runs {
    double Times = 1;
    std::vector<const hir::ForStmt *> Loops;
  };
  llvm::DenseMap<llvm::BasicBlock *, Runs> BlockRuns;
  /// The cost of one iteration of the region: a sum of terms, each a
  /// number of instructions times the counts of some loops.
  std::map<std::vector<const hir::ForStmt *>, double> BodyCost;
  /// The variables that had a place before the region: the body writes
  /// none of them, so what they hold can be read ahead of it.
  llvm::SmallPtrSet<const hir::Local *, 16> RegionOuter;
  /// A loop of the body has a count that nothing gives before the region
  /// (a `while`, a range that depends on the iteration): the cost of an
  /// iteration of the region is not known.
  bool UnknownTrip = false;
  /// What a call is counted for, in instructions.
  static constexpr double CallCost = 10;
  /// The cost of the body that `-fthreads-min=` is about: an element
  /// read, computed and written, as it is before optimisation.
  static constexpr double UnitCost = 24;

  /// A loop of the body of a region was emitted: its blocks, those made
  /// since the \p First of the function but \p Exit, run \p Trip times, or
  /// as many times as \p S counts when its source does not say.
  void scaleLoop(size_t First, llvm::BasicBlock *Exit, double Trip,
                 const hir::ForStmt *S = nullptr) {
    if (!RegionAllocaBB)
      return;
    bool Ahead = Trip < 0 && S && countedAhead(S);
    if (Trip < 0 && !Ahead) {
      UnknownTrip = true;
      return;
    }
    size_t N = 0;
    for (llvm::BasicBlock &BB : *Fn)
      if (N++ >= First && &BB != Exit) {
        Runs &R = BlockRuns[&BB];
        if (Ahead)
          R.Loops.push_back(S);
        else
          R.Times = std::min(R.Times * Trip, 1e12);
      }
  }

  /// A place of a variable of before the region.
  bool outerPlace(const hir::Expr *E) const {
    if (const auto *L = dyn_cast<hir::LocalExpr>(E))
      return RegionOuter.count(L->L);
    if (const auto *F = dyn_cast<hir::FieldExpr>(E))
      return outerPlace(F->Base);
    if (const auto *D = dyn_cast<hir::DerefExpr>(E))
      if (const auto *C = dyn_cast<hir::CopyExpr>(D->Ref))
        return isa<ReferenceType>(C->Ty) && outerPlace(C->Place);
    return false;
  }

  /// The value of \p E as it is before the region, when the body cannot
  /// change it and computing it does nothing else: a number, a variable
  /// or an extent of before the region, their sums, differences and
  /// products. Null otherwise. Without \p Emit, says only whether there is
  /// one. Used for a cost only: an overflow wraps.
  llvm::Value *ahead(const hir::Expr *E, bool Emit) {
    llvm::Value *Yes = B.getTrue();
    if (!E->Ty->isInteger())
      return nullptr;
    if (isa<hir::IntLitExpr>(E))
      return Emit ? emitScalar(E) : Yes;
    if (const auto *C = dyn_cast<hir::CopyExpr>(E)) {
      const auto *L = dyn_cast<hir::LocalExpr>(C->Place);
      if (!L || !RegionOuter.count(L->L))
        return nullptr;
      return Emit ? loadScalar(Locals.at(L->L), L->L->Ty) : Yes;
    }
    if (const auto *X = dyn_cast<hir::ExtentExpr>(E)) {
      if (X->What != hir::ExtentExpr::Extent || !outerPlace(X->Base) ||
          (X->Dim && !isa<hir::IntLitExpr>(X->Dim)))
        return nullptr;
      return Emit ? emitExtent(X) : Yes;
    }
    const auto *Bin = dyn_cast<hir::BinaryExpr>(E);
    if (!Bin || (Bin->Op != BinaryOp::Add && Bin->Op != BinaryOp::Sub &&
                 Bin->Op != BinaryOp::Mul))
      return nullptr;
    llvm::Value *L = ahead(Bin->LHS, Emit), *R = L ? ahead(Bin->RHS, Emit) : L;
    if (!L || !R)
      return nullptr;
    if (!Emit)
      return Yes;
    if (L->getType() != R->getType())
      R = B.CreateSExtOrTrunc(R, L->getType());
    return Bin->Op == BinaryOp::Add   ? B.CreateAdd(L, R)
           : Bin->Op == BinaryOp::Sub ? B.CreateSub(L, R)
                                      : B.CreateMul(L, R);
  }

  /// Whether the count of \p S, a loop of the body of a region, can be
  /// computed before the region. A step the source does not give could be
  /// zero, which the loop itself checks.
  bool countedAhead(const hir::ForStmt *S) {
    const auto *Step = dyn_cast<hir::IntLitExpr>(S->Step);
    return Step && Step->Value != 0 && ahead(S->Lo, false) &&
           ahead(S->Hi, false);
  }

  /// How many iterations \p S makes, when its source says so; -1 if not.
  static double tripOf(const hir::ForStmt *S) {
    const auto *Lo = dyn_cast<hir::IntLitExpr>(S->Lo);
    const auto *Hi = dyn_cast<hir::IntLitExpr>(S->Hi);
    const auto *Step = dyn_cast<hir::IntLitExpr>(S->Step);
    if (!Lo || !Hi || !Step || Step->Value == 0)
      return -1;
    double Dist = double(int64_t(Hi->Value)) - double(int64_t(Lo->Value));
    double By = double(int64_t(Step->Value));
    double N = std::floor(Dist / By) + (S->Inclusive ? 1 : 0);
    if (!S->Inclusive && std::fmod(Dist, By) != 0)
      N += 1;
    return std::max(N, 0.0);
  }

  /// Adds to the cost of the body the instructions one run of \p BB
  /// executes, weighted by how many times it runs.
  void addCost(llvm::BasicBlock &BB) {
    double Cost = 0;
    for (llvm::Instruction &In : BB) {
      if (isa<llvm::PHINode>(In) || isa<llvm::AllocaInst>(In) ||
          In.isTerminator())
        continue;
      const auto *Call = dyn_cast<llvm::CallBase>(&In);
      Cost += Call && !isa<llvm::IntrinsicInst>(In) ? CallCost : 1;
    }
    auto It = BlockRuns.find(&BB);
    if (It == BlockRuns.end()) {
      BodyCost[{}] += Cost;
      return;
    }
    std::vector<const hir::ForStmt *> Loops = It->second.Loops;
    llvm::sort(Loops);
    BodyCost[Loops] += Cost * It->second.Times;
  }
  bool UsesThreads = false;
  llvm::Value *SRetPtr = nullptr;
  std::map<const hir::Local *, Address> Locals;

  struct LoopTargets {
    llvm::BasicBlock *Continue;
    llvm::BasicBlock *Break;
  };
  std::vector<LoopTargets> Loops;

  llvm::BasicBlock *newBlock(const llvm::Twine &Name) {
    return llvm::BasicBlock::Create(CGM.C, Name, Fn);
  }

  /// Allocas go to the entry block, whatever the current position.
  Address createAlloca(const Type *T, const llvm::Twine &Name) {
    // In a region run by several threads, each has its own variables.
    llvm::BasicBlock *BB = RegionAllocaBB ? RegionAllocaBB : EntryBB;
    llvm::IRBuilder<> EB(BB);
    if (llvm::Instruction *Term = BB->getTerminatorOrNull())
      EB.SetInsertPoint(Term);
    llvm::AllocaInst *A =
        EB.CreateAlloca(CGM.convertTypeForMem(T), nullptr, Name);
    A->setAlignment(CGM.alignOf(T));
    return {A, CGM.alignOf(T)};
  }

  llvm::Value *loadScalar(Address A, const Type *T,
                          const llvm::Twine &Name = "") {
    llvm::LoadInst *L =
        B.CreateAlignedLoad(CGM.convertTypeForMem(T), A.Ptr, A.Align, Name);
    if (llvm::MDNode *Tag = CGM.getTBAA(T))
      L->setMetadata(llvm::LLVMContext::MD_tbaa, Tag);
    if (T->isBool())
      return B.CreateTrunc(L, B.getInt1Ty());
    return L;
  }

  void storeScalar(llvm::Value *V, Address A, const Type *T) {
    if (T->isBool())
      V = B.CreateZExt(V, B.getInt8Ty());
    llvm::StoreInst *S = B.CreateAlignedStore(V, A.Ptr, A.Align);
    if (llvm::MDNode *Tag = CGM.getTBAA(T))
      S->setMetadata(llvm::LLVMContext::MD_tbaa, Tag);
  }

  void copyAggregate(Address Dest, Address Src, const Type *T) {
    if (uint64_t Size = CGM.sizeOf(T))
      B.CreateMemCpy(Dest.Ptr, Dest.Align, Src.Ptr, Src.Align, Size);
  }

  /// Evaluates \p E into \p Dest, which nothing else can observe yet.
  void emitInit(const hir::Expr *E, Address Dest) {
    if (E->Ty->isAggregate())
      emitAggregate(E, Dest);
    else
      storeScalar(emitScalar(E), Dest, E->Ty);
  }

  //===--------------------------------------------------------------------===//
  // Moves and destructions (plan §3.5)
  //===--------------------------------------------------------------------===//

  /// Records in the drop flag of \p L, if it has one, whether it holds a
  /// value.
  void setLive(const hir::Local *L, bool Live) {
    if (!L->DropFlag)
      return;
    auto It = Locals.find(L->DropFlag);
    if (It == Locals.end())
      It = Locals
               .emplace(L->DropFlag,
                        createAlloca(L->DropFlag->Ty, L->DropFlag->Name))
               .first;
    storeScalar(B.getInt1(Live), It->second, L->DropFlag->Ty);
  }

  /// A move leaves its source without a value.
  void noteMove(const hir::CopyExpr *E) {
    if (E->IsMove)
      if (const auto *L = dyn_cast<hir::LocalExpr>(E->Place))
        setLive(L->L, false);
  }

  /// Destroys the value at \p A: the destructor of the type, then its
  /// fields in declaration order.
  void emitDrop(Address A, const Type *T) {
    if (!T->isMoveOnly())
      return;
    llvm::Type *LT = CGM.convertTypeForMem(T);
    if (const auto *ST = dyn_cast<StructType>(T)) {
      const StructDecl *D = ST->getDecl();
      auto It = CGM.HIR.Destructors.find(D);
      if (It != CGM.HIR.Destructors.end())
        B.CreateCall(CGM.getFunction(It->second).Fn, {A.Ptr});
      for (const FieldDecl *Field : D->Fields)
        emitDrop({B.CreateStructGEP(LT, A.Ptr, Field->Index),
                  CGM.alignOf(Field->Ty)},
                 Field->Ty);
      return;
    }
    if (const auto *ET = dyn_cast<EnumType>(T)) {
      // What the variant in place carries, and nothing for the others.
      const EnumDecl *D = ET->getDecl();
      llvm::Value *Tag = B.CreateLoad(B.getInt8Ty(), A.Ptr, "tag");
      llvm::Value *Area = B.CreateStructGEP(LT, A.Ptr, 1);
      llvm::BasicBlock *EndBB = newBlock("drop.end");
      llvm::SwitchInst *Sw = B.CreateSwitch(Tag, EndBB);
      for (unsigned I = 0; I != D->Variants.size(); ++I) {
        const EnumDecl::Variant &V = D->Variants[I];
        if (llvm::none_of(V.Payload,
                          [](const Type *P) { return P->isMoveOnly(); }))
          continue;
        llvm::BasicBlock *BB = newBlock("drop." + V.Name);
        Sw->addCase(B.getInt8(I), BB);
        B.SetInsertPoint(BB);
        llvm::StructType *VT = CGM.variantType(D, I);
        for (unsigned J = 0; J != V.Payload.size(); ++J)
          emitDrop({B.CreateStructGEP(VT, Area, J), CGM.alignOf(V.Payload[J])},
                   V.Payload[J]);
        B.CreateBr(EndBB);
      }
      B.SetInsertPoint(EndBB);
      return;
    }
    if (const auto *HT = dyn_cast<HeapArrayType>(T)) {
      // The elements are Copy: only the memory goes.
      llvm::Value *Data = loadDesc(A, HT, 0, "data");
      llvm::FunctionCallee Free = CGM.Mod->getOrInsertFunction(
          "sverd_array_free",
          llvm::FunctionType::get(B.getVoidTy(), {B.getPtrTy()}, false));
      B.CreateCall(Free, {Data});
      return;
    }
    const auto *AT = cast<ArrayType>(T);
    if (AT->getSize() == 0)
      return;
    llvm::BasicBlock *Pre = B.GetInsertBlock();
    llvm::BasicBlock *LoopBB = newBlock("drop.elem");
    llvm::BasicBlock *EndBB = newBlock("drop.end");
    B.CreateBr(LoopBB);
    B.SetInsertPoint(LoopBB);
    llvm::PHINode *I = B.CreatePHI(B.getInt64Ty(), 2, "drop.i");
    I->addIncoming(B.getInt64(0), Pre);
    emitDrop({B.CreateInBoundsGEP(LT, A.Ptr, {B.getInt64(0), I}),
              CGM.alignOf(AT->getElement())},
             AT->getElement());
    llvm::Value *Next = B.CreateAdd(I, B.getInt64(1), "", true, true);
    I->addIncoming(Next, B.GetInsertBlock());
    B.CreateCondBr(B.CreateICmpULT(Next, B.getInt64(AT->getSize())), LoopBB,
                   EndBB);
    B.SetInsertPoint(EndBB);
  }

  /// Destroys the value of \p L; with \p IfLive, only when its drop flag
  /// says it still has one.
  void emitDropLocal(const hir::Local *L, bool IfLive) {
    llvm::BasicBlock *EndBB = nullptr;
    if (IfLive) {
      llvm::BasicBlock *DropBB = newBlock("drop");
      EndBB = newBlock("drop.done");
      llvm::Value *Live =
          loadScalar(Locals.at(L->DropFlag), L->DropFlag->Ty, "live");
      B.CreateCondBr(Live, DropBB, EndBB);
      B.SetInsertPoint(DropBB);
    }
    emitDrop(Locals.at(L), L->Ty);
    if (EndBB) {
      B.CreateBr(EndBB);
      B.SetInsertPoint(EndBB);
    }
  }

  /// Address of an aggregate value: its place when it is one, else a
  /// temporary.
  Address emitAggregateAddress(const hir::Expr *E) {
    if (const auto *Copy = dyn_cast<hir::CopyExpr>(E)) {
      Address A = emitPlace(Copy->Place);
      noteMove(Copy);
      return A;
    }
    Address Tmp = createAlloca(E->Ty, "tmp");
    emitAggregate(E, Tmp);
    return Tmp;
  }

  //===--------------------------------------------------------------------===//
  // Places
  //===--------------------------------------------------------------------===//

  /// Where the enum at \p A keeps the value \p Index of its variant
  /// \p Variant.
  Address payloadAddress(Address A, const EnumDecl *D, unsigned Variant,
                         unsigned Index) {
    // The pointer of an `Option<&T>` is the reference itself.
    if (D->Ty->isOptionRef())
      return A;
    llvm::Value *Area =
        B.CreateStructGEP(CGM.convertTypeForMem(D->Ty), A.Ptr, 1);
    const Type *Ty = D->Variants[Variant].Payload[Index];
    return {B.CreateStructGEP(CGM.variantType(D, Variant), Area, Index),
            CGM.alignOf(Ty)};
  }

  Address emitPlace(const hir::Expr *E) {
    switch (E->getKind()) {
    case hir::Expr::EK_Local:
      return Locals.at(cast<hir::LocalExpr>(E)->L);
    case hir::Expr::EK_Field: {
      const auto *FE = cast<hir::FieldExpr>(E);
      Address Base = emitPlace(FE->Base);
      llvm::Value *P =
          B.CreateStructGEP(CGM.convertTypeForMem(FE->Base->Ty), Base.Ptr,
                            FE->Field->Index, FE->Field->Name);
      return {P, CGM.alignOf(E->Ty)};
    }
    case hir::Expr::EK_EnumPayload: {
      const auto *P = cast<hir::EnumPayloadExpr>(E);
      return payloadAddress(emitPlace(P->Base),
                            cast<EnumType>(P->Base->Ty)->getDecl(), P->Variant,
                            P->Index);
    }
    case hir::Expr::EK_Index: {
      const auto *IE = cast<hir::IndexExpr>(E);
      Address Base = emitPlace(IE->Base);
      llvm::Value *Index = emitScalar(IE->Index);
      llvm::Value *P = B.CreateInBoundsGEP(CGM.convertTypeForMem(IE->Base->Ty),
                                           Base.Ptr, {B.getInt64(0), Index});
      return {P, CGM.alignOf(E->Ty)};
    }
    case hir::Expr::EK_Element:
      return emitElement(cast<hir::ElementExpr>(E));
    case hir::Expr::EK_Deref:
      return {emitScalar(cast<hir::DerefExpr>(E)->Ref), CGM.alignOf(E->Ty)};
    case hir::Expr::EK_Materialize: {
      Address Tmp = createAlloca(E->Ty, "tmp");
      emitInit(cast<hir::MaterializeExpr>(E)->Value, Tmp);
      return Tmp;
    }
    default:
      llvm_unreachable("not a place");
    }
  }

  //===--------------------------------------------------------------------===//
  // Scalars
  //===--------------------------------------------------------------------===//

  //===--------------------------------------------------------------------===//
  // Panics and debug checks
  //===--------------------------------------------------------------------===//

  /// Calls a panic function of the runtime; \p Args are its leading
  /// arguments, the source position follows.
  void emitPanicCall(llvm::StringRef Name, std::vector<llvm::Value *> Args,
                     SourceLoc Loc) {
    std::vector<llvm::Type *> Leading;
    for (llvm::Value *A : Args)
      Leading.push_back(A->getType());
    LineCol LC = CGM.SM.getLineCol(Loc);
    Args.insert(Args.end(), {CGM.getFileName(B, Loc), B.getInt64(LC.Line),
                             B.getInt64(LC.Col)});
    llvm::CallInst *Call =
        B.CreateCall(CGM.getRuntimePanic(Name, std::move(Leading)), Args);
    Call->setDoesNotReturn();
    B.CreateUnreachable();
  }

  /// Panics with \p Message unless \p Ok holds.
  void emitCheck(llvm::Value *Ok, const char *Message, SourceLoc Loc) {
    llvm::BasicBlock *ContBB = newBlock("ok");
    llvm::BasicBlock *FailBB = newBlock("panic");
    B.CreateCondBr(Ok, ContBB, FailBB);
    B.SetInsertPoint(FailBB);
    emitPanicCall("sverd_panic", {B.CreateGlobalString(Message, "msg")}, Loc);
    B.SetInsertPoint(ContBB);
  }

  llvm::Value *emitBoundsCheck(const hir::BoundsCheckExpr *E) {
    llvm::Value *Index = emitScalar(E->Index);
    llvm::Value *Extent = B.getInt64(E->Extent);
    llvm::BasicBlock *ContBB = newBlock("ok");
    llvm::BasicBlock *FailBB = newBlock("panic");
    // One unsigned comparison covers both ends.
    B.CreateCondBr(B.CreateICmpULT(Index, Extent), ContBB, FailBB);
    B.SetInsertPoint(FailBB);
    emitPanicCall("sverd_panic_bounds", {Index, Extent}, E->Loc);
    B.SetInsertPoint(ContBB);
    return Index;
  }

  //===--------------------------------------------------------------------===//
  // Arrays and views (plan §3.6)
  //===--------------------------------------------------------------------===//

  /// Leaf \p Field of the descriptor at \p A: 0 is the data pointer, then
  /// come the extents and, for a view, the strides.
  Address descField(Address A, const DescriptorType *D, unsigned Field) {
    return {B.CreateStructGEP(CGM.convertTypeForMem(D), A.Ptr, Field),
            llvm::Align(8)};
  }
  llvm::Value *loadDesc(Address A, const DescriptorType *D, unsigned Field,
                        const llvm::Twine &Name = "") {
    return loadScalar(descField(A, D, Field),
                      Field ? D->getIndexType() : D->getDataPointer(), Name);
  }
  void storeDesc(llvm::Value *V, Address A, const DescriptorType *D,
                 unsigned Field) {
    storeScalar(V, descField(A, D, Field),
                Field ? D->getIndexType() : D->getDataPointer());
  }

  /// Address of the descriptor an element access starts from: the place of
  /// an array, or a view value.
  Address emitContainer(const hir::Expr *Base) {
    return isa<ViewType>(Base->Ty) ? emitAggregateAddress(Base)
                                   : emitPlace(Base);
  }

  Address emitElement(const hir::ElementExpr *E) {
    const auto *D = cast<DescriptorType>(E->Base->Ty);
    bool IsView = isa<ViewType>(D);
    Address Desc = emitContainer(E->Base);
    unsigned Rank = D->getRank();
    llvm::SmallVector<llvm::Value *, 4> Idx;
    for (unsigned I = 0; I != Rank; ++I) {
      llvm::Value *V = emitScalar(E->Indices[I]);
      if (E->Checked) {
        llvm::Value *Extent = loadDesc(Desc, D, 1 + I, "extent");
        llvm::BasicBlock *ContBB = newBlock("ok");
        llvm::BasicBlock *FailBB = newBlock("panic");
        B.CreateCondBr(B.CreateICmpULT(V, Extent), ContBB, FailBB);
        B.SetInsertPoint(FailBB);
        emitPanicCall("sverd_panic_bounds", {V, Extent}, E->Indices[I]->Loc);
        B.SetInsertPoint(ContBB);
      }
      Idx.push_back(V);
    }
    // Column-major: the first index varies fastest (plan §3.6, D18). A view
    // has a stride per dimension; in an array it is the product of the
    // extents before it.
    llvm::Value *Linear;
    if (IsView) {
      Linear = nullptr;
      for (unsigned I = 0; I != Rank; ++I) {
        llvm::Value *Term = Idx[I];
        if (I != 0 || cast<ViewType>(D)->isStrided())
          Term = B.CreateNSWMul(Term, loadStride(Desc, D, I));
        Linear = Linear ? B.CreateNSWAdd(Linear, Term) : Term;
      }
    } else {
      Linear = Idx[Rank - 1];
      for (unsigned I = Rank - 1; I-- != 0;) {
        llvm::Value *Extent = loadDesc(Desc, D, 1 + I, "extent");
        Linear = B.CreateNSWAdd(B.CreateNSWMul(Linear, Extent), Idx[I]);
      }
    }
    llvm::Value *Data = loadDesc(Desc, D, 0, "data");
    llvm::Value *P = B.CreateInBoundsGEP(CGM.convertTypeForMem(D->getElement()),
                                         Data, Linear, "elem");
    return {P, CGM.alignOf(D->getElement())};
  }

  /// The extents of a new array or of a view: one value per dimension, or
  /// an array of them.
  llvm::SmallVector<llvm::Value *, 4>
  emitExtents(const std::vector<hir::Expr *> &From) {
    llvm::SmallVector<llvm::Value *, 4> Extents;
    const auto *All = From.empty() ? nullptr : dyn_cast<ArrayType>(From[0]->Ty);
    if (!All) {
      for (const hir::Expr *X : From)
        Extents.push_back(emitScalar(X));
      return Extents;
    }
    Address Tmp = createAlloca(All, "extents");
    emitInit(From[0], Tmp);
    llvm::Type *LT = CGM.convertTypeForMem(All);
    for (uint64_t I = 0; I != All->getSize(); ++I)
      Extents.push_back(B.CreateAlignedLoad(
          B.getInt64Ty(), B.CreateConstInBoundsGEP2_64(LT, Tmp.Ptr, 0, I),
          llvm::Align(8), "extent"));
    return Extents;
  }

  void emitArrayNew(const hir::ArrayNewExpr *E, Address Dest) {
    const auto *A = cast<HeapArrayType>(E->Ty);
    llvm::SmallVector<llvm::Value *, 4> Extents = emitExtents(E->Extents);
    for (unsigned I = 0; I != A->getRank(); ++I)
      storeDesc(Extents[I], Dest, A, 1 + I);
    llvm::Type *I64 = B.getInt64Ty();
    llvm::Type *Ptr = B.getPtrTy();
    llvm::FunctionCallee Alloc = CGM.Mod->getOrInsertFunction(
        "sverd_array_alloc",
        llvm::FunctionType::get(Ptr, {Ptr, I64, I64, Ptr, I64, I64}, false));
    if (auto *Fn = dyn_cast<llvm::Function>(Alloc.getCallee())) {
      Fn->setReturnDoesNotAlias();
      Fn->addRetAttr(llvm::Attribute::NonNull);
      Fn->addRetAttr(llvm::Attribute::getWithAlignment(CGM.C, llvm::Align(64)));
      Fn->addFnAttr(llvm::Attribute::NoUnwind);
      // The runtime only reads the extents: without this, LLVM reloads them
      // after the call and loses the sizes known at compile time.
      Fn->addParamAttr(0, llvm::Attribute::ReadOnly);
      Fn->addParamAttr(0, llvm::Attribute::getWithCaptureInfo(
                              CGM.C, llvm::CaptureInfo::none()));
    }
    LineCol LC = CGM.SM.getLineCol(E->Loc);
    llvm::Value *Data = B.CreateCall(
        Alloc,
        {descField(Dest, A, 1).Ptr, B.getInt64(A->getRank()),
         B.getInt64(CGM.sizeOf(A->getElement())), CGM.getFileName(B, E->Loc),
         B.getInt64(LC.Line), B.getInt64(LC.Col)},
        "data");
    storeDesc(Data, Dest, A, 0);
  }

  /// `clone(&a)`: the extents of `a`, and a copy of its elements.
  void emitArrayClone(const hir::ArrayCloneExpr *E, Address Dest) {
    const auto *A = cast<HeapArrayType>(E->Ty);
    Address Src = emitPlace(E->Array);
    llvm::Value *SrcData = loadDesc(Src, A, 0, "data");
    for (unsigned I = 0; I != A->getRank(); ++I)
      storeDesc(loadDesc(Src, A, 1 + I, "extent"), Dest, A, 1 + I);
    llvm::Type *I64 = B.getInt64Ty();
    llvm::Type *Ptr = B.getPtrTy();
    llvm::FunctionCallee Clone = CGM.Mod->getOrInsertFunction(
        "sverd_array_clone",
        llvm::FunctionType::get(Ptr, {Ptr, I64, I64, Ptr, Ptr, I64, I64},
                                false));
    if (auto *Fn = dyn_cast<llvm::Function>(Clone.getCallee())) {
      Fn->setReturnDoesNotAlias();
      Fn->addRetAttr(llvm::Attribute::NonNull);
      Fn->addRetAttr(llvm::Attribute::getWithAlignment(CGM.C, llvm::Align(64)));
      Fn->addFnAttr(llvm::Attribute::NoUnwind);
      // The runtime only reads the extents and the elements.
      for (unsigned P : {0u, 3u}) {
        Fn->addParamAttr(P, llvm::Attribute::ReadOnly);
        Fn->addParamAttr(P, llvm::Attribute::getWithCaptureInfo(
                                CGM.C, llvm::CaptureInfo::none()));
      }
    }
    LineCol LC = CGM.SM.getLineCol(E->Loc);
    llvm::Value *Data = B.CreateCall(
        Clone,
        {descField(Dest, A, 1).Ptr, B.getInt64(A->getRank()),
         B.getInt64(CGM.sizeOf(A->getElement())), SrcData,
         CGM.getFileName(B, E->Loc), B.getInt64(LC.Line), B.getInt64(LC.Col)},
        "data");
    storeDesc(Data, Dest, A, 0);
  }

  /// Stride of dimension \p Dim, in elements: stored in a view, except the
  /// first of a `ColMajor` one which is 1; in an array, the product of the
  /// extents before it.
  llvm::Value *loadStride(Address Desc, const DescriptorType *D, unsigned Dim) {
    unsigned Rank = D->getRank();
    if (const auto *V = dyn_cast<ViewType>(D)) {
      if (V->isStrided())
        return loadDesc(Desc, D, 1 + Rank + Dim, "stride");
      return Dim == 0 ? B.getInt64(1) : loadDesc(Desc, D, Rank + Dim, "stride");
    }
    llvm::Value *Stride = B.getInt64(1);
    for (unsigned I = 0; I != Dim; ++I)
      Stride = B.CreateNSWMul(Stride, loadDesc(Desc, D, 1 + I, "extent"));
    return Stride;
  }

  /// Writes a view at \p Dest from its parts. The first stride of a
  /// `ColMajor` view is not stored: it is 1.
  void storeView(Address Dest, const ViewType *V, llvm::Value *Data,
                 llvm::ArrayRef<llvm::Value *> Extents,
                 llvm::ArrayRef<llvm::Value *> Strides) {
    unsigned Rank = V->getRank();
    storeDesc(Data, Dest, V, 0);
    for (unsigned I = 0; I != Rank; ++I) {
      storeDesc(Extents[I], Dest, V, 1 + I);
      if (V->isStrided())
        storeDesc(Strides[I], Dest, V, 1 + Rank + I);
      else if (I != 0)
        storeDesc(Strides[I], Dest, V, Rank + I);
    }
  }

  /// The view of every element of the array or view at \p Src, of type
  /// \p D: `a.view()`, an array passed for a view, a `ColMajor` view used
  /// as a `Strided` one.
  void emitWholeView(Address Src, const DescriptorType *D, const ViewType *V,
                     Address Dest) {
    llvm::SmallVector<llvm::Value *, 4> Extents, Strides;
    for (unsigned I = 0; I != D->getRank(); ++I) {
      Extents.push_back(loadDesc(Src, D, 1 + I, "extent"));
      Strides.push_back(loadStride(Src, D, I));
    }
    storeView(Dest, V, loadDesc(Src, D, 0, "data"), Extents, Strides);
  }

  /// `View::<T, R>::from_raw(p, n0, ...)`: the elements are laid out as
  /// those of an array, the stride of a dimension being the product of
  /// the extents before it.
  void emitViewFromRaw(const hir::ViewFromRawExpr *E, Address Dest) {
    llvm::Value *Data = emitScalar(E->Ptr);
    llvm::SmallVector<llvm::Value *, 4> Extents = emitExtents(E->Extents);
    llvm::SmallVector<llvm::Value *, 4> Strides;
    llvm::Value *Stride = B.getInt64(1), *Count = B.getInt64(1);
    for (size_t I = 0; I != Extents.size(); ++I) {
      Strides.push_back(Stride);
      if (E->Checked)
        emitCheck(B.CreateICmpSGE(Extents[I], B.getInt64(0)),
                  "an extent of a view made from a raw pointer is negative",
                  E->Extents[std::min(I, E->Extents.size() - 1)]->Loc);
      Stride = B.CreateNSWMul(Stride, Extents[I]);
      Count = B.CreateNSWMul(Count, Extents[I]);
    }
    // `from_raw_strides`: the strides given, each at least what the
    // elements before it take (the `lda` of a matrix is at least its
    // number of rows), so that no two elements are the same.
    if (!E->Strides.empty()) {
      bool All = cast<ViewType>(E->Ty)->isStrided();
      llvm::Value *Least = B.getInt64(1);
      for (size_t I = 0; I != Extents.size(); ++I) {
        if (All || I != 0) {
          const hir::Expr *X = E->Strides[All ? I : I - 1];
          Strides[I] = emitScalar(X);
          if (E->Checked)
            emitCheck(B.CreateICmpSGE(Strides[I], Least),
                      "a stride of a view made from a raw pointer is "
                      "smaller than the elements before it take",
                      X->Loc);
        }
        Least = B.CreateNSWMul(Strides[I], Extents[I]);
      }
    }
    // The number of elements.
    if (E->Checked)
      emitCheck(B.CreateOr(B.CreateIsNotNull(Data),
                           B.CreateICmpEQ(Count, B.getInt64(0))),
                "a view with elements is made from a null pointer",
                E->Ptr->Loc);
    storeView(Dest, cast<ViewType>(E->Ty), Data, Extents, Strides);
  }

  void emitViewOf(const hir::ViewOfExpr *E, Address Dest) {
    emitWholeView(emitPlace(E->Array), cast<HeapArrayType>(E->Array->Ty),
                  cast<ViewType>(E->Ty), Dest);
  }

  /// One comparison of a sub-view bound, with its panic.
  void emitRangeCheck(llvm::Value *Ok, llvm::Value *Lo, llvm::Value *Hi,
                      llvm::Value *Extent, SourceLoc Loc) {
    llvm::BasicBlock *ContBB = newBlock("ok");
    llvm::BasicBlock *FailBB = newBlock("panic");
    B.CreateCondBr(Ok, ContBB, FailBB);
    B.SetInsertPoint(FailBB);
    emitPanicCall("sverd_panic_range", {Lo, Hi, Extent}, Loc);
    B.SetInsertPoint(ContBB);
  }

  /// `x[i, lo..hi, ..]`: the data pointer moves to the first element kept;
  /// each dimension kept as a range keeps its stride (plan §3.6).
  void emitSubview(const hir::SubviewExpr *E, Address Dest) {
    const auto *D = cast<DescriptorType>(E->Base->Ty);
    const auto *V = cast<ViewType>(E->Ty);
    Address Desc = emitContainer(E->Base);
    llvm::SmallVector<llvm::Value *, 4> Extents, Strides;
    llvm::Value *Offset = B.getInt64(0);
    for (unsigned I = 0; I != D->getRank(); ++I) {
      const hir::SubviewExpr::Dim &Dim = E->Dims[I];
      llvm::Value *Extent = loadDesc(Desc, D, 1 + I, "extent");
      llvm::Value *Stride = loadStride(Desc, D, I);
      llvm::Value *Lo = Dim.Lo ? emitScalar(Dim.Lo) : B.getInt64(0);
      if (!Dim.IsRange) {
        if (E->Checked) {
          llvm::BasicBlock *ContBB = newBlock("ok");
          llvm::BasicBlock *FailBB = newBlock("panic");
          B.CreateCondBr(B.CreateICmpULT(Lo, Extent), ContBB, FailBB);
          B.SetInsertPoint(FailBB);
          emitPanicCall("sverd_panic_bounds", {Lo, Extent}, Dim.Loc);
          B.SetInsertPoint(ContBB);
        }
      } else {
        llvm::Value *Hi = Dim.Hi ? emitScalar(Dim.Hi) : Extent;
        // 0 <= lo <= hi <= extent, as two unsigned comparisons.
        if (E->Checked && (Dim.Lo || Dim.Hi))
          emitRangeCheck(
              B.CreateAnd(B.CreateICmpULE(Hi, Extent), B.CreateICmpULE(Lo, Hi)),
              Lo, Hi, Extent, Dim.Loc);
        Extents.push_back(B.CreateNSWSub(Hi, Lo));
        Strides.push_back(Stride);
      }
      Offset = B.CreateNSWAdd(Offset, B.CreateNSWMul(Lo, Stride));
    }
    // Not `inbounds`: the first element of an empty section of rank 2 or
    // more (`a[4..4, 3..3]`) may be past the end of the array.
    llvm::Value *Data =
        B.CreateGEP(CGM.convertTypeForMem(D->getElement()),
                    loadDesc(Desc, D, 0, "data"), Offset, "sub");
    storeView(Dest, V, Data, Extents, Strides);
  }

  /// The two halves of `x.split_at(k, d)`: the same extents and strides
  /// but along dimension `d`, cut at `k`.
  void emitSplit(const hir::SplitExpr *E, Address Dest) {
    const auto *D = cast<DescriptorType>(E->Base->Ty);
    const StructDecl *SD = cast<StructType>(E->Ty)->getDecl();
    const ViewType *V = SD->SplitOf;
    Address Desc = emitContainer(E->Base);
    llvm::Value *At = emitScalar(E->At);
    unsigned Last = E->Dim;
    llvm::SmallVector<llvm::Value *, 4> Extents, Strides;
    for (unsigned I = 0; I != D->getRank(); ++I) {
      Extents.push_back(loadDesc(Desc, D, 1 + I, "extent"));
      Strides.push_back(loadStride(Desc, D, I));
    }
    llvm::Value *Whole = Extents[Last];
    if (E->Checked)
      emitRangeCheck(B.CreateICmpULE(At, Whole), B.getInt64(0), At, Whole,
                     E->At->Loc);
    llvm::Value *Data = loadDesc(Desc, D, 0, "data");
    llvm::Type *LT = CGM.convertTypeForMem(E->Ty);
    llvm::Align Align = CGM.alignOf(V);
    Extents[Last] = At;
    storeView({B.CreateStructGEP(LT, Dest.Ptr, 0, "left"), Align}, V, Data,
              Extents, Strides);
    Extents[Last] = B.CreateNSWSub(Whole, At);
    llvm::Value *Right =
        B.CreateInBoundsGEP(CGM.convertTypeForMem(D->getElement()), Data,
                            B.CreateNSWMul(At, Strides[Last]), "right.data");
    storeView({B.CreateStructGEP(LT, Dest.Ptr, 1, "right"), Align}, V, Right,
              Extents, Strides);
  }

  llvm::Value *emitExtent(const hir::ExtentExpr *E) {
    const auto *D = cast<DescriptorType>(E->Base->Ty);
    Address Desc = emitContainer(E->Base);
    if (E->What == hir::ExtentExpr::Data)
      return loadDesc(Desc, D, 0, "data");
    if (E->What == hir::ExtentExpr::Stride) {
      // Of any dimension: the first of a `ColMajor` view is 1, those of
      // an array are products of extents.
      llvm::Value *Dim = emitScalar(E->Dim);
      llvm::Value *Stride = loadStride(Desc, D, 0);
      for (unsigned I = 1; I != D->getRank(); ++I)
        Stride = B.CreateSelect(B.CreateICmpEQ(Dim, B.getInt64(I)),
                                loadStride(Desc, D, I), Stride);
      return Stride;
    }
    if (!E->Dim) {
      llvm::Value *Len = loadDesc(Desc, D, 1, "extent");
      for (unsigned I = 1; I != D->getRank(); ++I)
        Len = B.CreateNSWMul(Len, loadDesc(Desc, D, 1 + I, "extent"));
      return Len;
    }
    // The extents follow one another after the data pointer.
    llvm::Value *Dim = emitScalar(E->Dim);
    llvm::Value *P =
        B.CreateInBoundsGEP(B.getInt64Ty(), descField(Desc, D, 1).Ptr, Dim);
    return loadScalar({P, llvm::Align(8)}, D->getIndexType(), "extent");
  }

  /// The functions of `math` are LLVM intrinsics, so that the optimizer
  /// folds them and, with a vector library, vectorizes them (plan §8.1).
  llvm::Value *emitMath(const hir::MathExpr *E) {
    llvm::SmallVector<llvm::Value *, 3> Args;
    for (const hir::Expr *A : E->Args)
      Args.push_back(emitScalar(A));
    const Type *T = E->Ty;
    llvm::Type *LT = Args[0]->getType();
    auto Call = [&](llvm::Intrinsic::ID ID) -> llvm::Value * {
      auto *C = llvm::cast<llvm::CallInst>(B.CreateIntrinsic(ID, {LT}, Args));
      // The `min` or `max` of a reduction: which zero comes out of +0 and
      // -0 is not told, and a NaN is left out (plan §3.11).
      if (E == ReduceValue && T->isFloat())
        C->setHasNoSignedZeros(true);
      return C;
    };
    switch (E->Fn.K) {
    case MathFn::Declared: {
      std::string Name = E->Fn.getName().str();
      if (!E->Fn.Decl->IsLibm) {
        llvm::Intrinsic::ID ID =
            llvm::Intrinsic::lookupIntrinsicID("llvm." + Name);
        assert(ID != llvm::Intrinsic::not_intrinsic && "not one of LLVM");
        return Call(ID);
      }
      // The optimizer knows those of libm by their names. They are called
      // for their result alone: `errno` is not read.
      llvm::FunctionCallee Callee = CGM.Mod->getOrInsertFunction(
          LT->isFloatTy() ? Name + "f" : Name,
          llvm::FunctionType::get(
              LT, llvm::SmallVector<llvm::Type *, 3>(Args.size(), LT), false));
      llvm::CallInst *C = B.CreateCall(Callee, Args);
      C->setDoesNotAccessMemory();
      C->setDoesNotThrow();
      C->addFnAttr(llvm::Attribute::WillReturn);
      return C;
    }
    case MathFn::Abs:
      if (T->isFloat())
        return Call(llvm::Intrinsic::fabs);
      // As for negation, the smallest integer has no absolute value.
      if (E->Checked && T->isSignedInteger())
        emitCheck(
            B.CreateICmpNE(Args[0], llvm::ConstantInt::get(
                                        LT, llvm::APInt::getSignedMinValue(
                                                LT->getIntegerBitWidth()))),
            "integer overflow", E->Loc);
      return B.CreateBinaryIntrinsic(llvm::Intrinsic::abs, Args[0],
                                     B.getTrue());
    case MathFn::Min:
      return Call(T->isFloat()           ? llvm::Intrinsic::minnum
                  : T->isSignedInteger() ? llvm::Intrinsic::smin
                                         : llvm::Intrinsic::umin);
    case MathFn::Max:
      return Call(T->isFloat()           ? llvm::Intrinsic::maxnum
                  : T->isSignedInteger() ? llvm::Intrinsic::smax
                                         : llvm::Intrinsic::umax);
    }
    llvm_unreachable("unknown math function");
  }

  /// Two reference parameters must not designate overlapping memory.
  void emitAliasCheck(const hir::AliasCheckStmt *S) {
    // The bytes a parameter designates: [Begin, End). For a view the range
    // is that of its elements when they are contiguous, which is known at
    // run time (`Exact`); a view of rank 2 or more may also be a block with
    // gaps, and then only its first element is certain.
    auto Range = [&](const hir::Local *P, llvm::Value *&Begin,
                     llvm::Value *&End, llvm::Value *&Exact) {
      Exact = B.getTrue();
      if (const auto *R = dyn_cast<ReferenceType>(P->Ty)) {
        llvm::Value *Ptr = loadScalar(Locals.at(P), P->Ty);
        Begin = B.CreatePtrToInt(Ptr, B.getInt64Ty());
        End = B.CreateAdd(Begin, B.getInt64(CGM.sizeOf(R->getPointee())));
        return;
      }
      const auto *V = cast<ViewType>(P->Ty);
      Address Desc = Locals.at(P);
      Begin = B.CreatePtrToInt(loadDesc(Desc, V, 0), B.getInt64Ty());
      llvm::Value *Len = B.getInt64(1);
      for (unsigned I = 0; I != V->getRank(); ++I) {
        Exact = B.CreateAnd(Exact, B.CreateICmpEQ(loadStride(Desc, V, I), Len));
        Len = B.CreateMul(Len, loadDesc(Desc, V, 1 + I));
      }
      End = B.CreateAdd(
          Begin, B.CreateMul(Len, B.getInt64(CGM.sizeOf(V->getElement()))));
    };
    llvm::Value *BeginA, *EndA, *BeginB, *EndB, *ExactA, *ExactB;
    Range(S->A, BeginA, EndA, ExactA);
    Range(S->B, BeginB, EndB, ExactB);
    llvm::Value *NonEmpty = B.CreateAnd(B.CreateICmpULT(BeginA, EndA),
                                        B.CreateICmpULT(BeginB, EndB));
    llvm::Value *Overlap = B.CreateAnd(B.CreateICmpULT(BeginA, EndB),
                                       B.CreateICmpULT(BeginB, EndA));
    // Certain overlap: both ranges exact, or the same first element.
    llvm::Value *Certain =
        B.CreateOr(B.CreateAnd(ExactA, ExactB), B.CreateICmpEQ(BeginA, BeginB));
    llvm::Value *Disjoint =
        B.CreateNot(B.CreateAnd(NonEmpty, B.CreateAnd(Overlap, Certain)));
    // Two views of rank 1 are arithmetic progressions of elements: the
    // runtime intersects them exactly, so that interleaved views pass. A
    // reference to an element is a progression of one.
    auto Progression = [&](const hir::Local *P, const Type *&Elem,
                           llvm::Value *&Stride, llvm::Value *&Len) {
      if (const auto *R = dyn_cast<ReferenceType>(P->Ty)) {
        Elem = R->getPointee();
        Stride = Len = B.getInt64(1);
        return true;
      }
      const auto *V = cast<ViewType>(P->Ty);
      if (V->getRank() != 1)
        return false;
      Elem = V->getElement();
      Stride = loadStride(Locals.at(P), V, 0);
      Len = loadDesc(Locals.at(P), V, 1);
      return true;
    };
    const Type *ElemA = nullptr, *ElemB = nullptr;
    llvm::Value *StrideA, *LenA, *StrideB, *LenB;
    if ((isa<ViewType>(S->A->Ty) || isa<ViewType>(S->B->Ty)) &&
        Progression(S->A, ElemA, StrideA, LenA) &&
        Progression(S->B, ElemB, StrideB, LenB) && ElemA == ElemB) {
      llvm::Type *I64 = B.getInt64Ty();
      llvm::FunctionCallee Fn = CGM.Mod->getOrInsertFunction(
          "sverd_views_overlap",
          llvm::FunctionType::get(B.getInt32Ty(),
                                  {I64, I64, I64, I64, I64, I64, I64}, false));
      llvm::Value *Shared =
          B.CreateCall(Fn, {BeginA, StrideA, LenA, BeginB, StrideB, LenB,
                            B.getInt64(CGM.sizeOf(ElemA))});
      Disjoint = B.CreateICmpEQ(Shared, B.getInt32(0));
    }
    std::string Message =
        ("parameters '" + S->A->Name + "' and '" + S->B->Name +
         "' overlap, against the aliasing "
         "contract")
            .str();
    llvm::BasicBlock *ContBB = newBlock("ok");
    llvm::BasicBlock *FailBB = newBlock("panic");
    B.CreateCondBr(Disjoint, ContBB, FailBB);
    B.SetInsertPoint(FailBB);
    emitPanicCall("sverd_panic", {B.CreateGlobalString(Message, "msg")},
                  S->Loc);
    B.SetInsertPoint(ContBB);
  }

  /// The integer operations whose undefined cases are caught in debug.
  llvm::Value *emitCheckedOp(BinaryOp Op, llvm::Value *L, llvm::Value *R,
                             bool Signed, SourceLoc Loc) {
    auto *Ty = cast<llvm::IntegerType>(L->getType());
    auto WithOverflow = [&](llvm::Intrinsic::ID ID) {
      llvm::Value *Pair = B.CreateBinaryIntrinsic(ID, L, R);
      llvm::Value *Result = B.CreateExtractValue(Pair, 0);
      emitCheck(B.CreateNot(B.CreateExtractValue(Pair, 1)), "integer overflow",
                Loc);
      return Result;
    };
    switch (Op) {
    case BinaryOp::Add:
      return WithOverflow(llvm::Intrinsic::sadd_with_overflow);
    case BinaryOp::Sub:
      return WithOverflow(llvm::Intrinsic::ssub_with_overflow);
    case BinaryOp::Mul:
      return WithOverflow(llvm::Intrinsic::smul_with_overflow);
    case BinaryOp::Div:
    case BinaryOp::Rem:
      emitCheck(B.CreateICmpNE(R, llvm::ConstantInt::get(Ty, 0)),
                "division by zero", Loc);
      if (Signed) {
        llvm::Value *Min = llvm::ConstantInt::get(
            Ty, llvm::APInt::getSignedMinValue(Ty->getBitWidth()));
        llvm::Value *Overflow = B.CreateAnd(
            B.CreateICmpEQ(L, Min),
            B.CreateICmpEQ(R, llvm::ConstantInt::getAllOnesValue(Ty)));
        emitCheck(B.CreateNot(Overflow), "integer overflow", Loc);
      }
      break;
    case BinaryOp::Shl:
    case BinaryOp::Shr:
      emitCheck(
          B.CreateICmpULT(R, llvm::ConstantInt::get(Ty, Ty->getBitWidth())),
          "shift amount out of range", Loc);
      break;
    default:
      break;
    }
    return nullptr; // checked; the caller emits the operation itself
  }

  //===--------------------------------------------------------------------===//
  // Scalars (continued)
  //===--------------------------------------------------------------------===//

  llvm::Value *emitBinaryOp(BinaryOp Op, llvm::Value *L, llvm::Value *R,
                            const Type *OperandTy, bool Checked = false,
                            SourceLoc Loc = SourceLoc()) {
    bool Signed = OperandTy->isSignedInteger();
    if (Checked)
      if (llvm::Value *V = emitCheckedOp(Op, L, R, Signed, Loc))
        return V;
    if (OperandTy->isFloat()) {
      switch (Op) {
      case BinaryOp::Add:
        return B.CreateFAdd(L, R);
      case BinaryOp::Sub:
        return B.CreateFSub(L, R);
      case BinaryOp::Mul:
        return B.CreateFMul(L, R);
      case BinaryOp::Div:
        return B.CreateFDiv(L, R);
      case BinaryOp::Lt:
        return B.CreateFCmpOLT(L, R);
      case BinaryOp::Le:
        return B.CreateFCmpOLE(L, R);
      case BinaryOp::Gt:
        return B.CreateFCmpOGT(L, R);
      case BinaryOp::Ge:
        return B.CreateFCmpOGE(L, R);
      case BinaryOp::Eq:
        return B.CreateFCmpOEQ(L, R);
      case BinaryOp::Ne:
        return B.CreateFCmpUNE(L, R);
      default:
        llvm_unreachable("invalid floating-point operator");
      }
    }
    switch (Op) {
    // Signed overflow is undefined (plan D11); unsigned arithmetic wraps.
    case BinaryOp::Add:
      return B.CreateAdd(L, R, "", false, Signed);
    case BinaryOp::Sub:
      return B.CreateSub(L, R, "", false, Signed);
    case BinaryOp::Mul:
      return B.CreateMul(L, R, "", false, Signed);
    case BinaryOp::Div:
      return Signed ? B.CreateSDiv(L, R) : B.CreateUDiv(L, R);
    case BinaryOp::Rem:
      return Signed ? B.CreateSRem(L, R) : B.CreateURem(L, R);
    case BinaryOp::Shl:
      return B.CreateShl(L, R);
    case BinaryOp::Shr:
      return Signed ? B.CreateAShr(L, R) : B.CreateLShr(L, R);
    case BinaryOp::BitAnd:
      return B.CreateAnd(L, R);
    case BinaryOp::BitOr:
      return B.CreateOr(L, R);
    case BinaryOp::BitXor:
      return B.CreateXor(L, R);
    case BinaryOp::Lt:
      return Signed ? B.CreateICmpSLT(L, R) : B.CreateICmpULT(L, R);
    case BinaryOp::Le:
      return Signed ? B.CreateICmpSLE(L, R) : B.CreateICmpULE(L, R);
    case BinaryOp::Gt:
      return Signed ? B.CreateICmpSGT(L, R) : B.CreateICmpUGT(L, R);
    case BinaryOp::Ge:
      return Signed ? B.CreateICmpSGE(L, R) : B.CreateICmpUGE(L, R);
    case BinaryOp::Eq:
      return B.CreateICmpEQ(L, R);
    case BinaryOp::Ne:
      return B.CreateICmpNE(L, R);
    case BinaryOp::LogAnd:
    case BinaryOp::LogOr:
      break;
    }
    llvm_unreachable("invalid integer operator");
  }

  /// `a && b`, `a || b`: the right operand runs only when it decides.
  llvm::Value *emitLogical(const hir::BinaryExpr *E) {
    bool IsAnd = E->Op == BinaryOp::LogAnd;
    llvm::Value *L = emitScalar(E->LHS);
    llvm::BasicBlock *LHSEnd = B.GetInsertBlock();
    llvm::BasicBlock *RHSBB = newBlock(IsAnd ? "and.rhs" : "or.rhs");
    llvm::BasicBlock *EndBB = newBlock(IsAnd ? "and.end" : "or.end");
    if (IsAnd)
      B.CreateCondBr(L, RHSBB, EndBB);
    else
      B.CreateCondBr(L, EndBB, RHSBB);
    B.SetInsertPoint(RHSBB);
    llvm::Value *R = emitScalar(E->RHS);
    llvm::BasicBlock *RHSEnd = B.GetInsertBlock();
    B.CreateBr(EndBB);
    B.SetInsertPoint(EndBB);
    llvm::PHINode *Phi = B.CreatePHI(B.getInt1Ty(), 2);
    Phi->addIncoming(B.getInt1(!IsAnd), LHSEnd);
    Phi->addIncoming(R, RHSEnd);
    return Phi;
  }

  llvm::Value *emitCast(const hir::CastExpr *E) {
    llvm::Value *V = emitScalar(E->Sub);
    const Type *From = E->Sub->Ty, *To = E->Ty;
    llvm::Type *ToTy = CGM.convertType(To);
    // References and raw pointers share a representation.
    bool FromPtr = From->isPointer() || From->isReference();
    if (FromPtr && To->isPointer())
      return V;
    if (FromPtr)
      return B.CreatePtrToInt(V, ToTy);
    if (To->isPointer())
      return B.CreateIntToPtr(V, ToTy);
    if (From->isBool())
      return B.CreateZExtOrTrunc(V, ToTy);
    // The value of a variant may be negative.
    if (From->isEnum())
      return B.CreateSExtOrTrunc(V, ToTy);
    if (From->isInteger() && To->isInteger())
      return B.CreateIntCast(V, ToTy, From->isSignedInteger());
    if (From->isInteger())
      return From->isSignedInteger() ? B.CreateSIToFP(V, ToTy)
                                     : B.CreateUIToFP(V, ToTy);
    if (To->isInteger()) {
      if (E->Checked) {
        // What is kept is the integer part: it is what must fit. NaN
        // fails both comparisons.
        bool Signed = To->isSignedInteger();
        unsigned Bits = ToTy->getIntegerBitWidth();
        llvm::Value *Whole = B.CreateUnaryIntrinsic(llvm::Intrinsic::trunc, V);
        double Limit = std::ldexp(1.0, Signed ? Bits - 1 : Bits);
        llvm::Value *Lo =
            llvm::ConstantFP::get(V->getType(), Signed ? -Limit : 0.0);
        llvm::Value *Hi = llvm::ConstantFP::get(V->getType(), Limit);
        emitCheck(
            B.CreateAnd(B.CreateFCmpOGE(Whole, Lo), B.CreateFCmpOLT(Whole, Hi)),
            "the floating-point value does not fit in the integer type",
            E->Loc);
      }
      return To->isSignedInteger() ? B.CreateFPToSI(V, ToTy)
                                   : B.CreateFPToUI(V, ToTy);
    }
    return B.CreateFPCast(V, ToTy);
  }

  /// Emits a call. An aggregate result is written to \p AggDest.
  /// Evaluates the arguments of a call, each as its kind says.
  void emitCallArgs(llvm::ArrayRef<hir::Expr *> ArgExprs,
                    const std::vector<ArgKind> &Kinds,
                    std::vector<llvm::Value *> &Args) {
    for (size_t I = 0; I != ArgExprs.size(); ++I) {
      const hir::Expr *A = ArgExprs[I];
      ArgKind Kind = I < Kinds.size() ? Kinds[I] : ArgKind::Direct;
      switch (Kind) {
      case ArgKind::Direct:
        Args.push_back(emitScalar(A));
        break;
      case ArgKind::Expand: {
        Address Src = emitAggregateAddress(A);
        CGM.forEachLeaf(
            A->Ty, B, Src.Ptr, [&](const Type *LeafTy, llvm::Value *LeafPtr) {
              Args.push_back(
                  loadScalar({LeafPtr, CGM.alignOf(LeafTy)}, LeafTy));
            });
        break;
      }
      case ArgKind::Indirect: {
        // Always a private copy: the callee sees it as its own value.
        Address Tmp = createAlloca(A->Ty, "arg");
        emitAggregate(A, Tmp);
        Args.push_back(Tmp.Ptr);
        break;
      }
      }
    }
  }

  llvm::Value *emitCall(const hir::CallExpr *E, const Address *AggDest) {
    const FunctionInfo &Callee = CGM.getFunction(E->Callee);
    std::vector<llvm::Value *> Args;
    if (Callee.SRet)
      Args.push_back(AggDest->Ptr);
    emitCallArgs(E->Args, Callee.Args, Args);
    llvm::CallInst *Call = B.CreateCall(Callee.Fn, Args);
    // Inlined, its reads keep the scopes of the call.
    if (llvm::MDNode *Scopes = readOnlyCall(E))
      ScopedReads.push_back({Call, Scopes});
    // Parameter and return attributes carry ABI information (sret, sign
    // extension): repeat them at the call site.
    llvm::AttributeList FnAttrs = Callee.Fn->getAttributes();
    std::vector<llvm::AttributeSet> ParamAttrs;
    for (unsigned I = 0, N = Callee.Fn->arg_size(); I != N; ++I)
      ParamAttrs.push_back(FnAttrs.getParamAttrs(I));
    Call->setAttributes(llvm::AttributeList::get(
        CGM.C, llvm::AttributeSet(), FnAttrs.getRetAttrs(), ParamAttrs));
    return Call->getType()->isVoidTy() ? nullptr : Call;
  }

  /// A call through a function pointer (plan §3.8). Its type alone gives
  /// the convention: the one of a Sverd function, which is that of C when
  /// no aggregate is passed by value.
  llvm::Value *emitIndirectCall(const hir::CallIndirectExpr *E,
                                const Address *AggDest) {
    const auto *FT = cast<FunctionType>(E->Callee->Ty);
    llvm::Value *Callee = emitScalar(E->Callee);
    std::vector<llvm::Type *> ParamTys;
    std::vector<llvm::AttributeSet> ParamAttrs;
    std::vector<ArgKind> Kinds;
    std::vector<llvm::Value *> Args;
    llvm::Type *RetTy = CGM.convertType(FT->getResult());
    Address Tmp;
    if (FT->getResult()->isAggregate()) {
      if (!AggDest) {
        Tmp = createAlloca(FT->getResult(), "result");
        AggDest = &Tmp;
      }
      llvm::AttrBuilder AB(CGM.C);
      AB.addStructRetAttr(RetTy);
      AB.addAlignmentAttr(CGM.alignOf(FT->getResult()));
      ParamTys.push_back(B.getPtrTy());
      ParamAttrs.push_back(llvm::AttributeSet::get(CGM.C, AB));
      Args.push_back(AggDest->Ptr);
      RetTy = B.getVoidTy();
    }
    for (const Type *P : FT->getParams()) {
      ArgKind Kind = CGM.classifyArg(P);
      Kinds.push_back(Kind);
      if (Kind == ArgKind::Expand) {
        CGM.countLeafTypes(P, ParamTys);
      } else if (Kind == ArgKind::Indirect) {
        ParamTys.push_back(B.getPtrTy());
      } else {
        // As on the function itself, C or not.
        ParamTys.push_back(CGM.convertType(P));
        ParamAttrs.resize(ParamTys.size() - 1);
        llvm::AttrBuilder AB(CGM.C);
        CGM.addCExtension(AB, P);
        ParamAttrs.push_back(llvm::AttributeSet::get(CGM.C, AB));
      }
      ParamAttrs.resize(ParamTys.size());
    }
    emitCallArgs(E->Args, Kinds, Args);
    llvm::CallInst *Call = B.CreateCall(
        llvm::FunctionType::get(RetTy, ParamTys, false), Callee, Args);
    llvm::AttrBuilder RetAttrs(CGM.C);
    if (!FT->getResult()->isAggregate())
      CGM.addCExtension(RetAttrs, FT->getResult());
    Call->setAttributes(llvm::AttributeList::get(
        CGM.C, llvm::AttributeSet(), llvm::AttributeSet::get(CGM.C, RetAttrs),
        ParamAttrs));
    Call->setDoesNotThrow();
    return Call->getType()->isVoidTy() ? nullptr : Call;
  }

  llvm::Value *emitScalar(const hir::Expr *E) {
    if (isa<hir::CallExpr>(E) || isa<hir::CallIndirectExpr>(E) ||
        isa<hir::BinaryExpr>(E) || isa<hir::MathExpr>(E) ||
        isa<hir::BoundsCheckExpr>(E))
      setLocation(E->Loc);
    switch (E->getKind()) {
    case hir::Expr::EK_ParamValue:
    case hir::Expr::EK_TypeQuery:
      llvm_unreachable("generic HIR in CodeGen");
    case hir::Expr::EK_IntLit:
      return llvm::ConstantInt::get(CGM.convertType(E->Ty),
                                    cast<hir::IntLitExpr>(E)->Value,
                                    /*IsSigned=*/false, /*ImplicitTrunc=*/true);
    case hir::Expr::EK_FloatLit:
      return llvm::ConstantFP::get(CGM.convertType(E->Ty),
                                   cast<hir::FloatLitExpr>(E)->Value);
    case hir::Expr::EK_BoolLit:
      return B.getInt1(cast<hir::BoolLitExpr>(E)->Value);
    case hir::Expr::EK_EnumTag: {
      const hir::Expr *Place = cast<hir::EnumTagExpr>(E)->Place;
      Address A = emitPlace(Place);
      // `None` is the variant 0 and the null pointer, `Some` the variant 1.
      if (Place->Ty->isOptionRef())
        return B.CreateZExt(B.CreateIsNotNull(loadScalar(A, Place->Ty, "opt")),
                            B.getInt8Ty(), "tag");
      return B.CreateAlignedLoad(B.getInt8Ty(), A.Ptr, llvm::Align(1), "tag");
    }
    case hir::Expr::EK_EnumMake: {
      // Only an `Option<&T>` is held in a register.
      const auto *M = cast<hir::EnumMakeExpr>(E);
      if (M->Args.empty())
        return llvm::ConstantPointerNull::get(B.getPtrTy());
      return emitScalar(M->Args[0]);
    }
    case hir::Expr::EK_StringLit:
      return B.CreateGlobalString(cast<hir::StringLitExpr>(E)->Value, "str");
    case hir::Expr::EK_Copy: {
      const hir::Expr *Place = cast<hir::CopyExpr>(E)->Place;
      llvm::StringRef Name;
      if (const auto *L = dyn_cast<hir::LocalExpr>(Place))
        Name = L->L->Name;
      Address A = emitPlace(Place);
      Roots R = ParamScopes.empty() ? Roots() : scopesOfPlace(Place);
      if (R.empty())
        return loadScalar(A, E->Ty, Name);
      // The load itself, not those that found the place.
      llvm::BasicBlock *BB = B.GetInsertBlock();
      llvm::Instruction *Last = BB->empty() ? nullptr : &BB->back();
      llvm::Value *V = loadScalar(A, E->Ty, Name);
      if (B.GetInsertBlock() == BB) {
        llvm::MDNode *Scopes = scopeList(R);
        for (auto It = Last ? std::next(Last->getIterator()) : BB->begin();
             It != BB->end(); ++It)
          if (isa<llvm::LoadInst>(*It))
            ScopedReads.push_back({&*It, Scopes});
      }
      return V;
    }
    case hir::Expr::EK_AddrOf:
      return emitPlace(cast<hir::AddrOfExpr>(E)->Place).Ptr;
    case hir::Expr::EK_Unary: {
      const auto *U = cast<hir::UnaryExpr>(E);
      llvm::Value *V = emitScalar(U->Sub);
      switch (U->Op) {
      case UnaryOp::Neg:
        if (U->Checked)
          return emitCheckedOp(BinaryOp::Sub,
                               llvm::ConstantInt::get(V->getType(), 0), V,
                               /*Signed=*/true, E->Loc);
        return E->Ty->isFloat() ? B.CreateFNeg(V) : B.CreateNSWNeg(V);
      case UnaryOp::Not:
      case UnaryOp::BitNot:
        return B.CreateNot(V);
      }
      llvm_unreachable("unknown unary operator");
    }
    case hir::Expr::EK_Binary: {
      const auto *BE = cast<hir::BinaryExpr>(E);
      if (isLogical(BE->Op))
        return emitLogical(BE);
      llvm::Value *L = emitScalar(BE->LHS);
      llvm::Value *R = emitScalar(BE->RHS);
      // `p.offset(n)`: the program promises the result is in the object.
      if (const auto *PT = dyn_cast<PointerType>(BE->LHS->Ty);
          PT && BE->Op == BinaryOp::Add)
        return B.CreateInBoundsGEP(CGM.convertTypeForMem(PT->getPointee()), L,
                                   R);
      return emitBinaryOp(BE->Op, L, R, BE->LHS->Ty, BE->Checked, E->Loc);
    }
    case hir::Expr::EK_Cast:
      return emitCast(cast<hir::CastExpr>(E));
    case hir::Expr::EK_EnumLit:
      // The value of the variant, its rank unless the enum says otherwise.
      return llvm::ConstantInt::getSigned(
          CGM.convertType(E->Ty),
          cast<EnumType>(E->Ty)
              ->getDecl()
              ->Variants[cast<hir::EnumLitExpr>(E)->Variant]
              .Value);
    case hir::Expr::EK_BoundsCheck:
      return emitBoundsCheck(cast<hir::BoundsCheckExpr>(E));
    case hir::Expr::EK_Math:
      return emitMath(cast<hir::MathExpr>(E));
    case hir::Expr::EK_BlockValue:
      emitBlock(cast<hir::BlockValueExpr>(E)->Body);
      return emitScalar(cast<hir::BlockValueExpr>(E)->Value);
    case hir::Expr::EK_Extent:
      return emitExtent(cast<hir::ExtentExpr>(E));
    case hir::Expr::EK_Panic:
      emitPanicCall("sverd_panic",
                    {emitScalar(cast<hir::PanicExpr>(E)->Message)}, E->Loc);
      startDeadBlock();
      return nullptr;
    case hir::Expr::EK_Coerce:
      // Dropping `mut` does not change the representation.
      return emitScalar(cast<hir::CoerceExpr>(E)->Sub);
    case hir::Expr::EK_Call:
      return emitCall(cast<hir::CallExpr>(E), nullptr);
    case hir::Expr::EK_CallIndirect:
      return emitIndirectCall(cast<hir::CallIndirectExpr>(E), nullptr);
    case hir::Expr::EK_CallValue:
      llvm_unreachable("generic HIR reached CodeGen");
    case hir::Expr::EK_FnAddr:
      return CGM.getFunction(cast<hir::FnAddrExpr>(E)->Fn).Fn;
    case hir::Expr::EK_Select: {
      const auto *S = cast<hir::SelectExpr>(E);
      llvm::BasicBlock *ThenBB = newBlock("sel.then");
      llvm::BasicBlock *ElseBB = newBlock("sel.else");
      llvm::BasicBlock *EndBB = newBlock("sel.end");
      B.CreateCondBr(emitScalar(S->Cond), ThenBB, ElseBB);
      B.SetInsertPoint(ThenBB);
      llvm::Value *T = emitScalar(S->Then);
      llvm::BasicBlock *ThenEnd = B.GetInsertBlock();
      B.CreateBr(EndBB);
      B.SetInsertPoint(ElseBB);
      llvm::Value *El = emitScalar(S->Else);
      llvm::BasicBlock *ElseEnd = B.GetInsertBlock();
      B.CreateBr(EndBB);
      B.SetInsertPoint(EndBB);
      llvm::PHINode *Phi = B.CreatePHI(T->getType(), 2);
      Phi->addIncoming(T, ThenEnd);
      Phi->addIncoming(El, ElseEnd);
      return Phi;
    }
    default:
      llvm_unreachable("not a scalar expression");
    }
  }

  //===--------------------------------------------------------------------===//
  // Aggregates
  //===--------------------------------------------------------------------===//

  void emitAggregate(const hir::Expr *E, Address Dest) {
    switch (E->getKind()) {
    case hir::Expr::EK_BlockValue:
      emitBlock(cast<hir::BlockValueExpr>(E)->Body);
      return emitAggregate(cast<hir::BlockValueExpr>(E)->Value, Dest);
    case hir::Expr::EK_Copy:
      copyAggregate(Dest, emitPlace(cast<hir::CopyExpr>(E)->Place), E->Ty);
      noteMove(cast<hir::CopyExpr>(E));
      return;
    case hir::Expr::EK_Call:
      emitCall(cast<hir::CallExpr>(E), &Dest);
      return;
    case hir::Expr::EK_CallIndirect:
      emitIndirectCall(cast<hir::CallIndirectExpr>(E), &Dest);
      return;
    case hir::Expr::EK_ArrayNew:
      emitArrayNew(cast<hir::ArrayNewExpr>(E), Dest);
      return;
    case hir::Expr::EK_ArrayClone:
      emitArrayClone(cast<hir::ArrayCloneExpr>(E), Dest);
      return;
    case hir::Expr::EK_ViewOf:
      emitViewOf(cast<hir::ViewOfExpr>(E), Dest);
      return;
    case hir::Expr::EK_ViewFromRaw:
      emitViewFromRaw(cast<hir::ViewFromRawExpr>(E), Dest);
      return;
    case hir::Expr::EK_Subview:
      emitSubview(cast<hir::SubviewExpr>(E), Dest);
      return;
    case hir::Expr::EK_Split:
      emitSplit(cast<hir::SplitExpr>(E), Dest);
      return;
    case hir::Expr::EK_Coerce: {
      // `View<mut T, R>` as `View<T, R>` has the same representation; a
      // `ColMajor` view as a `Strided` one gains its first stride.
      const hir::Expr *Sub = cast<hir::CoerceExpr>(E)->Sub;
      const auto *From = cast<ViewType>(Sub->Ty);
      const auto *To = cast<ViewType>(E->Ty);
      if (From->getLayout() == To->getLayout())
        emitAggregate(Sub, Dest);
      else
        emitWholeView(emitAggregateAddress(Sub), From, To, Dest);
      return;
    }
    case hir::Expr::EK_Select: {
      const auto *S = cast<hir::SelectExpr>(E);
      llvm::BasicBlock *ThenBB = newBlock("sel.then");
      llvm::BasicBlock *ElseBB = newBlock("sel.else");
      llvm::BasicBlock *EndBB = newBlock("sel.end");
      B.CreateCondBr(emitScalar(S->Cond), ThenBB, ElseBB);
      B.SetInsertPoint(ThenBB);
      emitAggregate(S->Then, Dest);
      B.CreateBr(EndBB);
      B.SetInsertPoint(ElseBB);
      emitAggregate(S->Else, Dest);
      B.CreateBr(EndBB);
      B.SetInsertPoint(EndBB);
      return;
    }
    case hir::Expr::EK_StructLit: {
      const auto *L = cast<hir::StructLitExpr>(E);
      const StructDecl *D = cast<StructType>(E->Ty)->getDecl();
      llvm::Type *LT = CGM.convertTypeForMem(E->Ty);
      for (size_t K = 0; K != L->Fields.size(); ++K) {
        size_t I = L->Order.empty() ? K : L->Order[K];
        llvm::Value *P = B.CreateStructGEP(LT, Dest.Ptr, I, D->Fields[I]->Name);
        emitInit(L->Fields[I], {P, CGM.alignOf(D->Fields[I]->Ty)});
      }
      return;
    }
    case hir::Expr::EK_EnumMake: {
      const auto *M = cast<hir::EnumMakeExpr>(E);
      const EnumDecl *D = cast<EnumType>(E->Ty)->getDecl();
      llvm::Type *LT = CGM.convertTypeForMem(E->Ty);
      llvm::Value *Area = B.CreateStructGEP(LT, Dest.Ptr, 1);
      llvm::StructType *VT = CGM.variantType(D, M->Variant);
      for (size_t I = 0; I != M->Args.size(); ++I)
        emitInit(M->Args[I], {B.CreateStructGEP(VT, Area, I),
                              CGM.alignOf(D->Variants[M->Variant].Payload[I])});
      B.CreateAlignedStore(B.getInt8(M->Variant), Dest.Ptr, llvm::Align(1));
      return;
    }
    case hir::Expr::EK_ArrayLit: {
      const auto *L = cast<hir::ArrayLitExpr>(E);
      const Type *Elem = cast<ArrayType>(E->Ty)->getElement();
      llvm::Type *LT = CGM.convertTypeForMem(E->Ty);
      for (size_t I = 0; I != L->Elements.size(); ++I) {
        llvm::Value *P = B.CreateConstInBoundsGEP2_64(LT, Dest.Ptr, 0, I);
        emitInit(L->Elements[I], {P, CGM.alignOf(Elem)});
      }
      return;
    }
    case hir::Expr::EK_ArrayRepeat:
      emitArrayRepeat(cast<hir::ArrayRepeatExpr>(E), Dest);
      return;
    default:
      llvm_unreachable("not an aggregate expression");
    }
  }

  /// `[value; N]`: the value is evaluated once, then stored N times.
  void emitArrayRepeat(const hir::ArrayRepeatExpr *E, Address Dest) {
    const auto *AT = cast<ArrayType>(E->Ty);
    const Type *Elem = AT->getElement();
    uint64_t N = AT->getSize();
    if (N == 0) {
      // Still evaluate the value, for its side effects.
      Address Tmp = createAlloca(Elem, "tmp");
      emitInit(E->Value, Tmp);
      return;
    }
    llvm::Type *LT = CGM.convertTypeForMem(E->Ty);
    Address First = {B.CreateConstInBoundsGEP2_64(LT, Dest.Ptr, 0, 0),
                     CGM.alignOf(Elem)};
    emitInit(E->Value, First);
    if (N == 1)
      return;
    llvm::Value *Scalar =
        Elem->isAggregate() ? nullptr : loadScalar(First, Elem);
    llvm::BasicBlock *Pre = B.GetInsertBlock();
    llvm::BasicBlock *LoopBB = newBlock("fill");
    llvm::BasicBlock *EndBB = newBlock("fill.end");
    B.CreateBr(LoopBB);
    B.SetInsertPoint(LoopBB);
    llvm::PHINode *I = B.CreatePHI(B.getInt64Ty(), 2, "fill.i");
    I->addIncoming(B.getInt64(1), Pre);
    Address Slot = {B.CreateInBoundsGEP(LT, Dest.Ptr, {B.getInt64(0), I}),
                    CGM.alignOf(Elem)};
    if (Scalar)
      storeScalar(Scalar, Slot, Elem);
    else
      copyAggregate(Slot, First, Elem);
    llvm::Value *Next = B.CreateAdd(I, B.getInt64(1), "", true, true);
    I->addIncoming(Next, LoopBB);
    B.CreateCondBr(B.CreateICmpULT(Next, B.getInt64(N)), LoopBB, EndBB);
    B.SetInsertPoint(EndBB);
  }

  //===--------------------------------------------------------------------===//
  // Statements
  //===--------------------------------------------------------------------===//

  /// After a terminator, later statements of the block are unreachable; they
  /// still need a block to be emitted into.
  void startDeadBlock() { B.SetInsertPoint(newBlock("dead")); }

  void emitBlock(const hir::BlockStmt *Block) {
    for (const hir::Stmt *S : Block->Stmts)
      emitStmt(S);
  }

  /// `L op R`, the update of a variable of a `reduce` if \p Reduce: that
  /// operation alone may be reassociated, not the ones of its operands
  /// (plan §3.11).
  llvm::Value *emitReduced(bool Reduce, BinaryOp Op, llvm::Value *L,
                           llvm::Value *R, const Type *T, bool Checked,
                           SourceLoc Loc) {
    llvm::IRBuilderBase::FastMathFlagGuard Guard(B);
    if (Reduce && T->isFloat()) {
      // `s -= x` adds `-x`: reassociating a subtraction would reach
      // into its operand.
      if (Op == BinaryOp::Sub) {
        // LLVM pushes the negation into a sum, whatever the flags of the
        // sum: a fence keeps it out, at the price of the vector loop.
        if (auto *BO = llvm::dyn_cast<llvm::BinaryOperator>(R);
            BO && (BO->getOpcode() == llvm::Instruction::FAdd ||
                   BO->getOpcode() == llvm::Instruction::FSub))
          R = B.CreateUnaryIntrinsic(llvm::Intrinsic::arithmetic_fence, R);
        R = B.CreateFNeg(R);
        Op = BinaryOp::Add;
      }
      llvm::FastMathFlags FMF = B.getFastMathFlags();
      FMF.setAllowReassoc(true);
      FMF.setNoSignedZeros(true);
      B.setFastMathFlags(FMF);
    }
    return emitBinaryOp(Op, L, R, T, Checked, Loc);
  }

  /// What `F` makes of its two parameters field by field, when its body is
  /// `return S { f: a.f op b.f, ... }` on fields of floating-point numbers,
  /// as `operator+` of `complex<T>`: the field and the operation of each,
  /// in the order of the fields. Empty otherwise.
  static llvm::SmallVector<std::pair<const FieldDecl *, BinaryOp>>
  fieldwise(const hir::Function *F) {
    llvm::SmallVector<std::pair<const FieldDecl *, BinaryOp>> Out;
    if (!F->Body || F->Params.size() != 2 || F->Body->Stmts.size() != 1)
      return Out;
    const auto *Ret = dyn_cast<hir::ReturnStmt>(F->Body->Stmts[0]);
    const auto *Lit =
        Ret && Ret->Value ? dyn_cast<hir::StructLitExpr>(Ret->Value) : nullptr;
    if (!Lit)
      return Out;
    // `copy p.f` of the parameter \p P.
    auto Read = [](const hir::Expr *E, const hir::Local *P,
                   unsigned I) -> const FieldDecl * {
      const auto *C = dyn_cast<hir::CopyExpr>(E);
      const auto *FE = C ? dyn_cast<hir::FieldExpr>(C->Place) : nullptr;
      const auto *L = FE ? dyn_cast<hir::LocalExpr>(FE->Base) : nullptr;
      if (!L || L->L != P || FE->Field->Index != I || !FE->Ty->isFloat())
        return nullptr;
      return FE->Field;
    };
    for (unsigned I = 0; I < Lit->Fields.size(); ++I) {
      const auto *BE = dyn_cast<hir::BinaryExpr>(Lit->Fields[I]);
      if (!BE || BE->Checked ||
          (BE->Op != BinaryOp::Add && BE->Op != BinaryOp::Sub &&
           BE->Op != BinaryOp::Mul))
        return {};
      const FieldDecl *FD = Read(BE->LHS, F->Params[0], I);
      if (!FD || Read(BE->RHS, F->Params[1], I) != FD)
        return {};
      Out.push_back({FD, BE->Op});
    }
    return Out;
  }

  void emitAssign(const hir::AssignStmt *S) {
    const Type *T = S->Place->Ty;
    // The update of a variable of a `reduce` by an operator of the program
    // that works field by field (`s += a[i] * b[i]` on `complex<T>`): each
    // field is updated as a number would be, its operation alone
    // reassociated. Reassociating the calls of such an operator is that.
    if (const auto *C = dyn_cast<hir::CallExpr>(S->Value);
        S->Reduce && C && T->isAggregate() && C->Args.size() == 2) {
      const auto *Self = dyn_cast<hir::CopyExpr>(C->Args[0]);
      const auto *SL = Self ? dyn_cast<hir::LocalExpr>(Self->Place) : nullptr;
      const auto *PL = dyn_cast<hir::LocalExpr>(S->Place);
      auto Fields = fieldwise(C->Callee);
      if (SL && PL && SL->L == PL->L && !Fields.empty()) {
        Address X = emitAggregateAddress(C->Args[1]);
        Address Dest = emitPlace(S->Place);
        llvm::Type *LT = CGM.convertTypeForMem(T);
        for (auto [FD, Op] : Fields) {
          Address DF = {B.CreateStructGEP(LT, Dest.Ptr, FD->Index, FD->Name),
                        CGM.alignOf(FD->Ty)};
          Address XF = {B.CreateStructGEP(LT, X.Ptr, FD->Index, FD->Name),
                        CGM.alignOf(FD->Ty)};
          llvm::Value *V =
              emitReduced(true, Op, loadScalar(DF, FD->Ty),
                          loadScalar(XF, FD->Ty), FD->Ty, false, S->Loc);
          storeScalar(V, DF, FD->Ty);
        }
        return;
      }
    }
    if (T->isAggregate()) {
      // The right-hand side may read the destination: build it apart, then
      // copy. A plain copy of another place needs no temporary.
      Address Src = emitAggregateAddress(S->Value);
      Address Dest = emitPlace(S->Place);
      const auto *L = dyn_cast<hir::LocalExpr>(S->Place);
      if (S->DropOld == hir::AssignStmt::DO_Yes)
        emitDrop(Dest, T);
      else if (S->DropOld == hir::AssignStmt::DO_IfLive)
        emitDropLocal(L->L, /*IfLive=*/true);
      copyAggregate(Dest, Src, T);
      if (L)
        setLive(L->L, true);
      return;
    }
    auto Reduced = [&](BinaryOp Op, llvm::Value *L, llvm::Value *R,
                       bool Checked, SourceLoc Loc) {
      return emitReduced(S->Reduce, Op, L, R, T, Checked, Loc);
    };
    if (!S->HasOp) {
      llvm::Value *V;
      const auto *BE = dyn_cast<hir::BinaryExpr>(S->Value);
      if (S->Reduce && BE && BE->LHS->Ty == T && T->isFloat()) {
        // `s = s + x`, what `s += x` is in an instance of a generic.
        llvm::Value *L = emitScalar(BE->LHS);
        llvm::Value *R = emitScalar(BE->RHS);
        V = Reduced(BE->Op, L, R, BE->Checked, BE->Loc);
      } else {
        llvm::SaveAndRestore<const hir::Expr *> Top(
            ReduceValue, S->Reduce ? S->Value : nullptr);
        V = emitScalar(S->Value);
      }
      storeScalar(V, emitPlace(S->Place), T);
      return;
    }
    // `place op= value`: the value first, as for `=` (D39), then the
    // place, evaluated once.
    llvm::Value *R = emitScalar(S->Value);
    Address Place = emitPlace(S->Place);
    llvm::Value *L = loadScalar(Place, T);
    storeScalar(Reduced(S->Op, L, R, S->Checked, S->Loc), Place, T);
  }

  /// Canonical counted loop (plan §3.13, §7). The trip count is computed
  /// once in the preheader and the loop runs a counter k from 0 to that
  /// count, with i = lo + k * step: nothing can overflow inside the loop.
  /// How many iterations \p S makes from \p Lo to \p Hi by \p Step.
  llvm::Value *loopCount(const hir::ForStmt *S, llvm::Value *Lo,
                         llvm::Value *Hi, llvm::Value *Step) {
    llvm::Type *I64 = B.getInt64Ty();
    llvm::Value *Zero = llvm::ConstantInt::get(I64, 0);
    llvm::Value *One = llvm::ConstantInt::get(I64, 1);
    // Dist is the distance to cover in the direction of the step, and Mag
    // the magnitude of the step.
    llvm::Value *Dist, *Mag;
    if (auto *CS = dyn_cast<llvm::ConstantInt>(Step)) {
      bool Up = !CS->isNegative();
      Dist = Up ? B.CreateNSWSub(Hi, Lo) : B.CreateNSWSub(Lo, Hi);
      Mag = llvm::ConstantInt::get(I64, CS->getValue().abs());
    } else {
      llvm::Value *Up = B.CreateICmpSGT(Step, Zero);
      Dist = B.CreateSelect(Up, B.CreateNSWSub(Hi, Lo), B.CreateNSWSub(Lo, Hi));
      // The magnitude of `isize::MIN` fits as an unsigned value: no `nsw`.
      Mag = B.CreateSelect(Up, Step, B.CreateNeg(Step));
    }
    // a..b  : max(0, ceil(Dist / Mag))
    // a..=b : max(0, floor(Dist / Mag) + 1)
    llvm::Value *Count;
    bool UnitStep =
        isa<llvm::ConstantInt>(Mag) && cast<llvm::ConstantInt>(Mag)->isOne();
    if (UnitStep) {
      llvm::Value *Len = S->Inclusive ? B.CreateNSWAdd(Dist, One) : Dist;
      Count = B.CreateBinaryIntrinsic(llvm::Intrinsic::smax, Len, Zero, {},
                                      "for.count");
    } else if (S->Inclusive) {
      llvm::Value *Q = B.CreateAdd(B.CreateUDiv(Dist, Mag), One);
      Count = B.CreateSelect(B.CreateICmpSGE(Dist, Zero), Q, Zero, "for.count");
    } else {
      llvm::Value *Q =
          B.CreateAdd(B.CreateUDiv(B.CreateSub(Dist, One), Mag), One);
      Count = B.CreateSelect(B.CreateICmpSGT(Dist, Zero), Q, Zero, "for.count");
    }
    return Count;
  }

  void emitFor(const hir::ForStmt *S) {
    llvm::Type *I64 = B.getInt64Ty();
    llvm::Value *Lo = emitScalar(S->Lo);
    llvm::Value *Hi = emitScalar(S->Hi);
    llvm::Value *Step = emitScalar(S->Step);
    llvm::Value *Zero = llvm::ConstantInt::get(I64, 0);
    llvm::Value *One = llvm::ConstantInt::get(I64, 1);
    if (S->CheckStep)
      emitCheck(B.CreateICmpNE(Step, Zero), "loop step is zero", S->Step->Loc);

    // The distance between two `isize` may not fit in one: a panic with
    // the debug checks, as any overflow (plan §7).
    if (S->CheckRange) {
      llvm::Value *Up = B.CreateICmpSGT(Step, Zero);
      llvm::Value *From = B.CreateSelect(Up, Hi, Lo);
      llvm::Value *To = B.CreateSelect(Up, Lo, Hi);
      llvm::Value *Sub = B.CreateBinaryIntrinsic(
          llvm::Intrinsic::ssub_with_overflow, From, To);
      llvm::Value *Fits = B.CreateNot(B.CreateExtractValue(Sub, 1));
      // `a..=b` counts one more: all of `isize`, one by one, is too many.
      if (S->Inclusive) {
        llvm::Value *Max =
            llvm::ConstantInt::get(I64, llvm::APInt::getSignedMaxValue(64));
        llvm::Value *Unit = B.CreateOr(
            B.CreateICmpEQ(Step, One),
            B.CreateICmpEQ(Step, llvm::ConstantInt::getSigned(I64, -1)));
        Fits = B.CreateAnd(
            Fits,
            B.CreateNot(B.CreateAnd(
                Unit, B.CreateICmpEQ(B.CreateExtractValue(Sub, 0), Max))));
      }
      emitCheck(Fits, "the range of the loop is too long for 'isize'", S->Loc);
    }
    llvm::Value *Count = loopCount(S, Lo, Hi, Step);

    if (S->Parallel && CGM.OMP && !RegionAllocaBB && sharesOut(S)) {
      emitThreadedFor(S, Lo, Step, Count);
      return;
    }
    // A loop shared with the one around it (`emitThreadedFor`): it runs
    // only the counters it is given.
    llvm::Value *Begin = Zero;
    if (auto R = Ranges.find(S); R != Ranges.end()) {
      Begin = R->second.first;
      Count = R->second.second;
    }

    Address Var = createAlloca(S->Var->Ty, S->Var->Name);
    Locals[S->Var] = Var;

    llvm::BasicBlock *Pre = B.GetInsertBlock();
    size_t FirstBlock = Fn->size();
    llvm::BasicBlock *HeadBB = newBlock("for.head");
    llvm::BasicBlock *BodyBB = newBlock("for.body");
    llvm::BasicBlock *LatchBB = newBlock("for.latch");
    llvm::BasicBlock *ExitBB = newBlock("for.exit");
    B.CreateBr(HeadBB);

    B.SetInsertPoint(HeadBB);
    llvm::PHINode *K = B.CreatePHI(I64, 2, "for.k");
    K->addIncoming(Begin, Pre);
    B.CreateCondBr(B.CreateICmpULT(K, Count), BodyBB, ExitBB);

    B.SetInsertPoint(BodyBB);
    llvm::Value *I = B.CreateNSWAdd(Lo, B.CreateNSWMul(K, Step));
    storeScalar(I, Var, S->Var->Ty);
    Loops.push_back({LatchBB, ExitBB});
    emitBlock(S->Body);
    Loops.pop_back();
    B.CreateBr(LatchBB);
    scaleLoop(FirstBlock, ExitBB, tripOf(S), S);

    // `parallel for` (plan §3.13): what the body does to memory is in an
    // access group, of which the loop says that no iteration depends on
    // another. The body is the first block and those made since.
    llvm::MDNode *Group = nullptr;
    if (S->Parallel) {
      Group = llvm::MDNode::getDistinct(CGM.C, {});
      markAccesses(*BodyBB, Group);
      for (auto It = std::next(ExitBB->getIterator()); It != Fn->end(); ++It)
        markAccesses(*It, Group);
    }

    B.SetInsertPoint(LatchBB);
    llvm::Value *Next = B.CreateAdd(K, One, "for.k.next", true, true);
    K->addIncoming(Next, LatchBB);
    llvm::Instruction *Back = B.CreateBr(HeadBB);
    Back->setMetadata(llvm::LLVMContext::MD_loop, loopID(Group, jams(S)));

    B.SetInsertPoint(ExitBB);
  }

  /// Puts the loads, stores and calls of \p BB in the access group of a
  /// `parallel for`.
  void markAccesses(llvm::BasicBlock &BB, llvm::MDNode *Group) {
    for (llvm::Instruction &In : BB) {
      if (!isa<llvm::LoadInst>(In) && !isa<llvm::StoreInst>(In) &&
          !isa<llvm::CallBase>(In))
        continue;
      // In a loop of the nest already: one group for each.
      llvm::MDNode *Old = In.getMetadata(llvm::LLVMContext::MD_access_group);
      if (!Old) {
        In.setMetadata(llvm::LLVMContext::MD_access_group, Group);
        continue;
      }
      std::vector<llvm::Metadata *> Groups;
      if (Old->getNumOperands() == 0)
        Groups.push_back(Old);
      else
        for (const llvm::MDOperand &Op : Old->operands())
          Groups.push_back(Op);
      Groups.push_back(Group);
      In.setMetadata(llvm::LLVMContext::MD_access_group,
                     llvm::MDNode::get(CGM.C, Groups));
    }
  }

  /// What the body of the inner loop of a pair does, for unroll-and-jam.
  struct JamScan {
    const hir::Local *Outer, *Inner;
    /// The variables declared in the body.
    llvm::SmallPtrSet<const hir::Local *, 8> Own;
    /// An element is written whose place the outer loop does not move.
    bool Saves = false;

    struct Uses {
      bool Outer = false, Inner = false, Own = false;
      bool none() const { return !Outer && !Inner && !Own; }
    };

    /// A variable of the pair, give or take a constant.
    bool isVar(const hir::Expr *E) const {
      if (const auto *C = dyn_cast<hir::CopyExpr>(E))
        E = C->Place;
      if (const auto *L = dyn_cast<hir::LocalExpr>(E))
        return L->L == Outer || L->L == Inner;
      const auto *Bin = dyn_cast<hir::BinaryExpr>(E);
      if (!Bin || (Bin->Op != BinaryOp::Add && Bin->Op != BinaryOp::Sub))
        return false;
      if (isa<hir::IntLitExpr>(Bin->RHS))
        return isVar(Bin->LHS);
      return Bin->Op == BinaryOp::Add && isa<hir::IntLitExpr>(Bin->LHS) &&
             isVar(Bin->RHS);
    }

    /// A subscript: a variable of the pair, or what the pair does not
    /// change. Nothing else: the dependence analysis of LLVM is told that
    /// each subscript stays in its extent, which the language says of
    /// those and of no product written by hand.
    bool subscript(const hir::Expr *E, Uses &U) {
      Uses Mine;
      if (!expr(E, Mine) || !(Mine.none() || isVar(E)))
        return false;
      U.Outer |= Mine.Outer;
      U.Inner |= Mine.Inner;
      return true;
    }

    /// Whether \p E is made of what the transformation allows: reads of
    /// variables and of elements, and arithmetic.
    bool expr(const hir::Expr *E, Uses &U) {
      // The dimension of `len()`.
      if (!E)
        return true;
      switch (E->getKind()) {
      case hir::Expr::EK_Local: {
        const hir::Local *L = cast<hir::LocalExpr>(E)->L;
        U.Outer |= L == Outer;
        U.Inner |= L == Inner;
        U.Own |= Own.count(L) != 0;
        return true;
      }
      case hir::Expr::EK_IntLit:
      case hir::Expr::EK_FloatLit:
      case hir::Expr::EK_BoolLit:
      case hir::Expr::EK_EnumLit:
        return true;
      case hir::Expr::EK_Field:
        return expr(cast<hir::FieldExpr>(E)->Base, U);
      case hir::Expr::EK_Index:
        return expr(cast<hir::IndexExpr>(E)->Base, U) &&
               subscript(cast<hir::IndexExpr>(E)->Index, U);
      case hir::Expr::EK_Element: {
        const auto *El = cast<hir::ElementExpr>(E);
        if (!expr(El->Base, U))
          return false;
        for (const hir::Expr *I : El->Indices)
          if (!subscript(I, U))
            return false;
        return true;
      }
      case hir::Expr::EK_Deref:
        // Of a reference: what a raw pointer reaches has no extents.
        return cast<hir::DerefExpr>(E)->Ref->Ty->isReference() &&
               expr(cast<hir::DerefExpr>(E)->Ref, U);
      case hir::Expr::EK_Materialize:
        return expr(cast<hir::MaterializeExpr>(E)->Value, U);
      case hir::Expr::EK_Copy:
        return expr(cast<hir::CopyExpr>(E)->Place, U);
      case hir::Expr::EK_Unary:
        return expr(cast<hir::UnaryExpr>(E)->Sub, U);
      case hir::Expr::EK_Binary:
        return expr(cast<hir::BinaryExpr>(E)->LHS, U) &&
               expr(cast<hir::BinaryExpr>(E)->RHS, U);
      case hir::Expr::EK_Cast:
        return expr(cast<hir::CastExpr>(E)->Sub, U);
      case hir::Expr::EK_Coerce:
        return expr(cast<hir::CoerceExpr>(E)->Sub, U);
      case hir::Expr::EK_Select: {
        const auto *Sel = cast<hir::SelectExpr>(E);
        return expr(Sel->Cond, U) && expr(Sel->Then, U) && expr(Sel->Else, U);
      }
      case hir::Expr::EK_Math:
        return llvm::all_of(cast<hir::MathExpr>(E)->Args,
                            [&](const hir::Expr *A) { return expr(A, U); });
      case hir::Expr::EK_Extent:
        return expr(cast<hir::ExtentExpr>(E)->Base, U) &&
               expr(cast<hir::ExtentExpr>(E)->Dim, U);
      default:
        return false;
      }
    }

    bool stmt(const hir::Stmt *S) {
      Uses U;
      if (const auto *Blk = dyn_cast<hir::BlockStmt>(S))
        return llvm::all_of(Blk->Stmts,
                            [&](const hir::Stmt *X) { return stmt(X); });
      if (const auto *Let = dyn_cast<hir::LetStmt>(S)) {
        Own.insert(Let->L);
        return (Let->L->Ty->isNumeric() || Let->L->Ty->isBool()) &&
               (!Let->Init || expr(Let->Init, U));
      }
      if (const auto *If = dyn_cast<hir::IfStmt>(S))
        return expr(If->Cond, U) && stmt(If->Then) &&
               (!If->Else || stmt(If->Else));
      const auto *As = dyn_cast<hir::AssignStmt>(S);
      if (!As || As->DropOld != hir::AssignStmt::DO_No || !expr(As->Value, U))
        return false;
      // Written: a variable of the body, or an element. A variable of
      // outside would be updated in another order.
      const hir::Expr *Place = As->Place;
      while (const auto *F = dyn_cast<hir::FieldExpr>(Place))
        Place = F->Base;
      if (const auto *L = dyn_cast<hir::LocalExpr>(Place))
        return Own.count(L->L) != 0;
      if (!isa<hir::ElementExpr>(Place) && !isa<hir::IndexExpr>(Place))
        return false;
      Uses P;
      if (!expr(Place, P))
        return false;
      Saves |= P.Inner && !P.Outer;
      return true;
    }
  };

  /// Whether two passes of \p S are to be fused in the loop that is its
  /// body (unroll-and-jam, plan §7): the pair is perfect, the body of the
  /// inner loop only computes on elements with plain subscripts, and it
  /// writes one that the outer loop does not move, `c[i, j]` under `k`:
  /// fused, the two passes share its read and its write. The pass of LLVM
  /// does the rest, and checks the dependences again.
  bool jams(const hir::ForStmt *S) {
    if (!CGM.Opts.UnrollAndJam || S->Body->Stmts.size() != 1)
      return false;
    const auto *In = dyn_cast<hir::ForStmt>(S->Body->Stmts[0]);
    if (!In)
      return false;
    JamScan Scan{S->Var, In->Var, {}};
    JamScan::Uses Bounds;
    if (!Scan.expr(In->Lo, Bounds) || !Scan.expr(In->Hi, Bounds) ||
        !Scan.expr(In->Step, Bounds) || Bounds.Outer)
      return false;
    return Scan.stmt(In->Body) && Scan.Saves;
  }

  /// The `llvm.loop` of a `for`, which is finite by construction: only it
  /// carries mustprogress. \p Group is the access group of a `parallel for`.
  llvm::MDNode *loopID(llvm::MDNode *Group, bool Jam = false) {
    llvm::Metadata *MustProgress = llvm::MDNode::get(
        CGM.C, llvm::MDString::get(CGM.C, "llvm.loop.mustprogress"));
    std::vector<llvm::Metadata *> LoopMD = {nullptr, MustProgress};
    if (Jam) {
      LoopMD.push_back(llvm::MDNode::get(
          CGM.C, {llvm::MDString::get(CGM.C, "llvm.loop.unroll_and_jam.count"),
                  llvm::ConstantAsMetadata::get(B.getInt32(2))}));
      // Once: the loops the pass leaves are not asked for it again.
      llvm::Metadata *Done = llvm::MDNode::get(
          CGM.C,
          llvm::MDString::get(CGM.C, "llvm.loop.unroll_and_jam.disable"));
      for (const char *Which :
           {"llvm.loop.unroll_and_jam.followup_outer",
            "llvm.loop.unroll_and_jam.followup_remainder_outer"})
        LoopMD.push_back(llvm::MDNode::get(
            CGM.C, {llvm::MDString::get(CGM.C, Which), Done}));
    }
    if (Group)
      LoopMD.push_back(llvm::MDNode::get(
          CGM.C,
          {llvm::MDString::get(CGM.C, "llvm.loop.parallel_accesses"), Group}));
    llvm::MDNode *LoopID = llvm::MDNode::getDistinct(CGM.C, LoopMD);
    LoopID->replaceOperandWith(0, LoopID);
    return LoopID;
  }

  /// Whether the threads can each have their own of every reduction
  /// variable of \p S: a number or a `bool`, which has a neutral value, or
  /// a type of the program that has its `zero()` or `one()`.
  bool sharesOut(const hir::ForStmt *S) {
    if (S->HasReduce && S->Reductions.empty())
      return false;
    return llvm::all_of(S->Reductions, [&](const hir::ForStmt::Reduction &R) {
      // Or its `zero()` or `one()`, for an operator of the program.
      return (R.Var->Ty->isNumeric() || R.Var->Ty->isBool() || R.Neutral) &&
             Locals.count(R.Var);
    });
  }

  /// The value that changes nothing in a reduction by \p Op.
  llvm::Constant *neutral(ReduceOp Op, const Type *T) {
    llvm::Type *LT = CGM.convertTypeForMem(T);
    if (T->isFloat()) {
      switch (Op) {
      case ReduceOp::Mul:
        return llvm::ConstantFP::get(LT, 1.0);
      case ReduceOp::Min:
        return llvm::ConstantFP::getInfinity(LT);
      case ReduceOp::Max:
        return llvm::ConstantFP::getInfinity(LT, true);
      default:
        // `-0.0 + x` is `x`, whatever the sign of a zero `x`.
        return llvm::ConstantFP::getNegativeZero(LT);
      }
    }
    unsigned Bits = LT->getIntegerBitWidth();
    bool Signed = T->isSignedInteger();
    switch (Op) {
    case ReduceOp::Mul:
    case ReduceOp::LogAnd:
      return llvm::ConstantInt::get(LT, 1);
    case ReduceOp::Min:
      return llvm::ConstantInt::get(
          LT, Signed ? llvm::APInt::getSignedMaxValue(Bits)
                     : llvm::APInt::getMaxValue(Bits));
    case ReduceOp::Max:
      return llvm::ConstantInt::get(
          LT, Signed ? llvm::APInt::getSignedMinValue(Bits)
                     : llvm::APInt::getMinValue(Bits));
    case ReduceOp::And:
      return llvm::Constant::getAllOnesValue(LT);
    default:
      return llvm::Constant::getNullValue(LT);
    }
  }

  /// \p L and \p R, two parts of a reduction by \p R.Op, made one.
  llvm::Value *combine(const hir::ForStmt::Reduction &R, llvm::Value *L,
                       llvm::Value *V, SourceLoc Loc) {
    const Type *T = R.Var->Ty;
    switch (R.Op) {
    case ReduceOp::Add:
      return emitBinaryOp(BinaryOp::Add, L, V, T, R.Checked, Loc);
    case ReduceOp::Mul:
      return emitBinaryOp(BinaryOp::Mul, L, V, T, R.Checked, Loc);
    case ReduceOp::Min:
      return B.CreateBinaryIntrinsic(T->isFloat() ? llvm::Intrinsic::minnum
                                     : T->isSignedInteger()
                                         ? llvm::Intrinsic::smin
                                         : llvm::Intrinsic::umin,
                                     L, V);
    case ReduceOp::Max:
      return B.CreateBinaryIntrinsic(T->isFloat() ? llvm::Intrinsic::maxnum
                                     : T->isSignedInteger()
                                         ? llvm::Intrinsic::smax
                                         : llvm::Intrinsic::umax,
                                     L, V);
    case ReduceOp::And:
    case ReduceOp::LogAnd:
      return B.CreateAnd(L, V);
    case ReduceOp::Or:
    case ReduceOp::LogOr:
      return B.CreateOr(L, V);
    case ReduceOp::Xor:
      return B.CreateXor(L, V);
    }
    llvm_unreachable("unknown reduction");
  }

  /// A loop from 0 to \p N, of which \p Body writes one turn.
  /// The counters a loop of the body of a region runs, from the first to
  /// the end, when it shares its iterations with the loops around it.
  std::map<const hir::ForStmt *, std::pair<llvm::Value *, llvm::Value *>>
      Ranges;

  /// Whether \p E, a bound of a loop of a nest, can be computed before the
  /// nest, once: it reads no variable of \p Nest, nothing but variables of
  /// before and extents, and cannot panic.
  bool invariant(const hir::Expr *E,
                 const llvm::SmallPtrSetImpl<const hir::Local *> &Nest) {
    if (!E->Ty->isInteger())
      return false;
    if (isa<hir::IntLitExpr>(E))
      return true;
    std::function<bool(const hir::Expr *)> Place = [&](const hir::Expr *P) {
      if (const auto *L = dyn_cast<hir::LocalExpr>(P))
        return !Nest.count(L->L) && Locals.count(L->L);
      if (const auto *F = dyn_cast<hir::FieldExpr>(P))
        return Place(F->Base);
      if (const auto *D = dyn_cast<hir::DerefExpr>(P))
        if (const auto *C = dyn_cast<hir::CopyExpr>(D->Ref))
          return isa<ReferenceType>(C->Ty) && Place(C->Place);
      return false;
    };
    if (const auto *C = dyn_cast<hir::CopyExpr>(E))
      return isa<hir::LocalExpr>(C->Place) && Place(C->Place);
    if (const auto *X = dyn_cast<hir::ExtentExpr>(E)) {
      // Of a view or an array, or of a copy of one (`extent(copy a, 1)`).
      const hir::Expr *Base = X->Base;
      if (const auto *C = dyn_cast<hir::CopyExpr>(Base))
        Base = C->Place;
      return X->What == hir::ExtentExpr::Extent && Place(Base) &&
             (!X->Dim || isa<hir::IntLitExpr>(X->Dim));
    }
    const auto *Bin = dyn_cast<hir::BinaryExpr>(E);
    return Bin && !Bin->Checked &&
           (Bin->Op == BinaryOp::Add || Bin->Op == BinaryOp::Sub ||
            Bin->Op == BinaryOp::Mul) &&
           invariant(Bin->LHS, Nest) && invariant(Bin->RHS, Nest);
  }

  /// The loops of the nest of \p S that can share their iterations with it
  /// (plan §3.13, D107): each the only statement of the one before, a
  /// `parallel for` whose bounds `invariant` accepts, with a loop of its
  /// own inside, which stays whole for the vectorizer.
  std::vector<const hir::ForStmt *> sharedWith(const hir::ForStmt *S) {
    std::vector<const hir::ForStmt *> Chain;
    llvm::SmallPtrSet<const hir::Local *, 8> Nest{S->Var};
    auto Single = [](const hir::ForStmt *F) -> const hir::ForStmt * {
      if (F->Body->Stmts.size() != 1)
        return nullptr;
      return dyn_cast<hir::ForStmt>(F->Body->Stmts[0]);
    };
    for (const hir::ForStmt *F = Single(S); F && Single(F); F = Single(F)) {
      if (!F->Parallel || F->CheckStep || F->CheckRange || F->HasReduce ||
          !invariant(F->Lo, Nest) || !invariant(F->Hi, Nest) ||
          !invariant(F->Step, Nest))
        break;
      Chain.push_back(F);
      Nest.insert(F->Var);
    }
    return Chain;
  }

  void emitCountedLoop(llvm::Value *N,
                       llvm::function_ref<void(llvm::Value *)> Body) {
    llvm::Type *Ty = N->getType();
    llvm::BasicBlock *Pre = B.GetInsertBlock();
    llvm::BasicBlock *HeadBB = newBlock("slots.head");
    llvm::BasicBlock *BodyBB = newBlock("slots.body");
    llvm::BasicBlock *ExitBB = newBlock("slots.exit");
    B.CreateBr(HeadBB);
    B.SetInsertPoint(HeadBB);
    llvm::PHINode *K = B.CreatePHI(Ty, 2, "slot");
    K->addIncoming(llvm::ConstantInt::get(Ty, 0), Pre);
    B.CreateCondBr(B.CreateICmpULT(K, N), BodyBB, ExitBB);
    B.SetInsertPoint(BodyBB);
    Body(K);
    K->addIncoming(B.CreateAdd(K, llvm::ConstantInt::get(Ty, 1)),
                   B.GetInsertBlock());
    B.CreateBr(HeadBB);
    B.SetInsertPoint(ExitBB);
  }

  /// `parallel for` with `-fthreads` (plan §3.13, D49): the loop is a
  /// region that the OpenMP runtime runs on its threads, each taking a
  /// contiguous share of the \p Count iterations. `finalize` makes the
  /// region a function, to which what it uses of this one is passed by
  /// address.
  void emitThreadedFor(const hir::ForStmt *S, llvm::Value *Lo,
                       llvm::Value *Step, llvm::Value *Count) {
    using IP = llvm::OpenMPIRBuilder::InsertPointTy;
    llvm::OpenMPIRBuilder &OMP = *CGM.OMP;
    UsesThreads = true;
    // The builder gives a point in a block that ends already: the code goes
    // before the end, in blocks of its own, and joins the rest.
    auto Open = [&](IP At) -> llvm::BasicBlock * {
      llvm::BasicBlock *BB = At.getBlock();
      if (At.getPoint() == BB->end()) {
        B.SetInsertPoint(BB);
        return nullptr;
      }
      llvm::BasicBlock *Tail = BB->splitBasicBlock(At.getPoint(), "omp.rest");
      BB->getTerminator()->eraseFromParent();
      B.SetInsertPoint(BB);
      return Tail;
    };
    auto Fatal = [](llvm::Error E) {
      llvm::report_fatal_error(llvm::Twine("OpenMP IR builder: ") +
                               llvm::toString(std::move(E)));
    };
    llvm::DebugLoc DbgLoc = B.getCurrentDebugLocation();
    llvm::Type *I64 = B.getInt64Ty();
    llvm::Type *I32 = B.getInt32Ty();

    // Too few iterations of the first loop for the threads (three channels
    // of an image): the loops of the nest that `sharedWith` gives join it,
    // one after the other, until there are `PerThread` iterations for each
    // thread. The threads share the iterations of the joined loops, `K`,
    // from which each finds its counters: a loop that joins runs one of its
    // iterations, the others all of theirs. Decided when the nest runs:
    // with a first loop long enough, nothing joins and `K` is its counter.
    struct Joined {
      const hir::ForStmt *L;
      /// Whether it joins; its count; the iterations of `K` that one of
      /// its own spans.
      llvm::Value *Joins, *Count, *Weight;
    };
    std::vector<Joined> Joins;
    llvm::Value *OuterCount = Count, *Weight = nullptr;
    if (std::vector<const hir::ForStmt *> Chain = sharedWith(S);
        !Chain.empty()) {
      constexpr uint64_t PerThread = 4;
      llvm::Value *Target =
          B.CreateMul(B.CreateZExt(B.CreateCall(CGM.Mod->getOrInsertFunction(
                                                    "omp_get_max_threads", I32),
                                                {}),
                                   I64),
                      llvm::ConstantInt::get(I64, PerThread), "threads.target");
      llvm::Value *Joins_ = B.getTrue();
      for (const hir::ForStmt *L : Chain) {
        llvm::Value *N = loopCount(L, emitScalar(L->Lo), emitScalar(L->Hi),
                                   emitScalar(L->Step));
        llvm::Value *Mul = B.CreateBinaryIntrinsic(
            llvm::Intrinsic::umul_with_overflow, Count, N);
        Joins_ =
            B.CreateAnd(B.CreateAnd(Joins_, B.CreateICmpULT(Count, Target)),
                        B.CreateNot(B.CreateExtractValue(Mul, 1)), "joins");
        Count = B.CreateSelect(Joins_, B.CreateExtractValue(Mul, 0), Count,
                               "shared.count");
        Joins.push_back({L, Joins_, N, nullptr});
      }
      // From the innermost: one iteration of a loop spans those of the
      // joined loops inside it.
      llvm::Value *W = llvm::ConstantInt::get(I64, 1);
      for (Joined &J : llvm::reverse(Joins)) {
        J.Weight = W;
        W = B.CreateSelect(J.Joins, B.CreateMul(W, J.Count), W);
      }
      Weight = W;
    }

    // Reductions: each thread reduces into a variable of its own, which
    // starts at the neutral value, and leaves the result in its slot of an
    // array. The slots are combined after the region in the order of the
    // threads, that of the iterations: the result depends on the number of
    // threads, not on which one ends first.
    struct Slot {
      const hir::ForStmt::Reduction *R;
      llvm::Type *Ty;
      /// Null for an operator of the program, whose neutral value is
      /// computed once, at `Start`.
      llvm::Constant *Neutral;
      llvm::Value *Array;
      Address Shared;
      Address Start;
    };
    auto ByOperator = [](const hir::ForStmt::Reduction &R) {
      return R.Neutral && !R.Var->Ty->isNumeric() && !R.Var->Ty->isBool();
    };
    auto CopyValue = [&](Address Dest, Address Src, const Type *T) {
      if (T->isAggregate())
        copyAggregate(Dest, Src, T);
      else
        storeScalar(loadScalar(Src, T), Dest, T);
    };
    auto SlotAt = [&](const Slot &Sl, llvm::Value *K) {
      return Address{B.CreateInBoundsGEP(Sl.Ty, Sl.Array, K),
                     CGM.alignOf(Sl.R->Var->Ty)};
    };
    std::vector<Slot> Slots;
    llvm::Value *Stack = nullptr, *MaxThreads = nullptr;
    if (!S->Reductions.empty()) {
      Stack = B.CreateStackSave();
      MaxThreads = B.CreateCall(
          CGM.Mod->getOrInsertFunction("omp_get_max_threads", I32), {});
      for (const hir::ForStmt::Reduction &R : S->Reductions) {
        llvm::Constant *Zero =
            ByOperator(R) ? nullptr : neutral(R.Op, R.Var->Ty);
        llvm::Type *Ty = CGM.convertTypeForMem(R.Var->Ty);
        Address Start{nullptr, CGM.alignOf(R.Var->Ty)};
        if (!Zero) {
          Start = createAlloca(R.Var->Ty, R.Var->Name + ".neutral");
          emitInit(R.Neutral, Start);
        }
        llvm::AllocaInst *Array =
            B.CreateAlloca(Ty, MaxThreads, R.Var->Name + ".slots");
        Array->setAlignment(CGM.alignOf(R.Var->Ty));
        Slots.push_back({&R, Ty, Zero, Array, Locals.at(R.Var), Start});
      }
      emitCountedLoop(MaxThreads, [&](llvm::Value *K) {
        for (const Slot &Sl : Slots) {
          if (Sl.Neutral)
            B.CreateStore(Sl.Neutral, SlotAt(Sl, K).Ptr);
          else
            CopyValue(SlotAt(Sl, K), Sl.Start, Sl.R->Var->Ty);
        }
      });
    }

    BodyCost.clear();
    auto Region = [&](IP AllocaIP, IP CodeGenIP,
                      llvm::ArrayRef<llvm::BasicBlock *>) -> llvm::Error {
      RegionAllocaBB = AllocaIP.getBlock();
      BlockRuns.clear();
      UnknownTrip = false;
      RegionOuter.clear();
      for (const auto &[L, A] : Locals)
        RegionOuter.insert(L);
      for (const hir::ForStmt::Reduction &R : S->Reductions)
        RegionOuter.erase(R.Var);
      llvm::BasicBlock *Rest = Open(CodeGenIP);
      std::vector<Address> Own;
      for (const Slot &Sl : Slots) {
        Address A = createAlloca(Sl.R->Var->Ty, Sl.R->Var->Name);
        if (Sl.Neutral)
          B.CreateStore(Sl.Neutral, A.Ptr);
        else
          CopyValue(A, Sl.Start, Sl.R->Var->Ty);
        Own.push_back(A);
        Locals.insert_or_assign(Sl.R->Var, A);
      }
      llvm::MDNode *Group = llvm::MDNode::getDistinct(CGM.C, {});
      auto Body = [&](IP BodyIP, llvm::Value *K) -> llvm::Error {
        llvm::BasicBlock *BodyBB = BodyIP.getBlock();
        llvm::BasicBlock *Latch = Open(BodyIP);
        size_t Before = Fn->size();
        Address Var = createAlloca(S->Var->Ty, S->Var->Name);
        Locals[S->Var] = Var;
        llvm::Value *First = Weight ? B.CreateUDiv(K, Weight) : K;
        llvm::Value *I = B.CreateNSWAdd(Lo, B.CreateNSWMul(First, Step));
        storeScalar(I, Var, S->Var->Ty);
        for (const Joined &J : Joins) {
          llvm::Value *One = llvm::ConstantInt::get(I64, 1);
          llvm::Value *Own = B.CreateURem(
              B.CreateUDiv(K, J.Weight), B.CreateSelect(J.Joins, J.Count, One));
          Ranges[J.L] = {
              B.CreateSelect(J.Joins, Own, llvm::ConstantInt::get(I64, 0)),
              B.CreateSelect(J.Joins, B.CreateAdd(Own, One), J.Count)};
        }
        // `break` is refused in a `parallel for`.
        Loops.push_back({Latch, Latch});
        emitBlock(S->Body);
        Loops.pop_back();
        for (const Joined &J : Joins)
          Ranges.erase(J.L);
        B.CreateBr(Latch);
        // A block nothing reaches (after the `break` of a loop of the
        // body) may still jump into the region, and the builder, which
        // looks at once for what the region uses, takes it for a second
        // entry.
        for (bool Changed = true; Changed;) {
          Changed = false;
          size_t N = 0;
          for (llvm::BasicBlock &BB : llvm::make_early_inc_range(*Fn))
            if (N++ >= Before && &BB != Latch && llvm::pred_empty(&BB)) {
              llvm::DeleteDeadBlock(&BB);
              Changed = true;
              break;
            }
        }
        markAccesses(*BodyBB, Group);
        addCost(*BodyBB);
        size_t N = 0;
        for (llvm::BasicBlock &BB : *Fn)
          if (N++ >= Before) {
            markAccesses(BB, Group);
            addCost(BB);
          }
        BlockRuns.clear();
        return llvm::Error::success();
      };
      llvm::OpenMPIRBuilder::LocationDescription Loc(B.saveIP(), DbgLoc);
      auto CLI = OMP.createCanonicalLoop(Loc, Body, Count, "for");
      if (!CLI)
        return CLI.takeError();
      (*CLI)->getLatch()->getTerminator()->setMetadata(
          llvm::LLVMContext::MD_loop, loopID(Group));
      auto After = OMP.applyWorkshareLoop(DbgLoc, *CLI, AllocaIP, false,
                                          llvm::omp::OMP_SCHEDULE_Static);
      if (!After)
        return After.takeError();
      B.restoreIP(*After);
      if (!Slots.empty()) {
        llvm::Value *Me = B.CreateCall(
            CGM.Mod->getOrInsertFunction("omp_get_thread_num", I32), {});
        for (size_t K = 0; K != Slots.size(); ++K) {
          const Slot &Sl = Slots[K];
          CopyValue(SlotAt(Sl, Me), Own[K], Sl.R->Var->Ty);
          Locals.insert_or_assign(Sl.R->Var, Sl.Shared);
        }
      }
      if (Rest)
        B.CreateBr(Rest);
      return llvm::Error::success();
    };
    // What the region uses of the function is shared, as the rule of
    // locality has it: the body writes nothing of it but array elements.
    auto Share =
        [&](IP, IP CodeGenIP, llvm::Value &, llvm::Value &Inner,
            llvm::Value *&Repl) -> llvm::OpenMPIRBuilder::InsertPointOrErrorTy {
      Repl = &Inner;
      return CodeGenIP;
    };
    auto Fini = [](IP) { return llvm::Error::success(); };

    // Too few iterations to pay for the threads: the region runs on the
    // one that is here. How few depends on what one costs, known once the
    // body is emitted.
    // With loops that join it, the work is still that of the iterations of
    // the first loop, and two iterations in all are the least worth sharing.
    auto *Enough =
        new llvm::ICmpInst(llvm::CmpInst::ICMP_UGE, OuterCount,
                           llvm::ConstantInt::get(I64, 2), "threads.enough");
    B.Insert(Enough);
    llvm::Value *Shares = Enough;
    if (!Joins.empty())
      Shares = B.CreateAnd(
          Enough, B.CreateICmpUGE(Count, llvm::ConstantInt::get(I64, 2)));
    double Least = Joins.empty() ? 2.0 : 1.0;
    llvm::Instruction *EntryEnd = EntryBB->getTerminatorOrNull();
    IP OuterAlloca(EntryBB,
                   EntryEnd ? EntryEnd->getIterator() : EntryBB->end());
    llvm::OpenMPIRBuilder::LocationDescription Loc(B.saveIP(), DbgLoc);
    auto After =
        OMP.createParallel(Loc, OuterAlloca, {}, Region, Share, Fini, Shares,
                           nullptr, llvm::omp::OMP_PROC_BIND_default, false);
    RegionAllocaBB = nullptr;
    if (!After)
      Fatal(After.takeError());
    // `-fthreads-min=` iterations of the simplest body are the work worth
    // threads: a body that costs more needs fewer of them, never under two.
    // With a loop inside of which nothing says how long it is, two.
    double Work = double(CGM.Opts.ThreadsMin) * UnitCost;
    if (UnknownTrip) {
      Enough->setOperand(1, llvm::ConstantInt::get(I64, uint64_t(Least)));
    } else if (BodyCost.size() == 1 && BodyCost.begin()->first.empty()) {
      double Min =
          std::ceil(Work / std::max(BodyCost.begin()->second, UnitCost));
      Enough->setOperand(
          1, llvm::ConstantInt::get(I64, uint64_t(std::max(Min, Least))));
    } else {
      // A loop of the body is as long as the program says when it runs:
      // its count is computed here, before the region, and the cost with
      // it.
      B.SetInsertPoint(Enough);
      llvm::Type *F64 = B.getDoubleTy();
      std::map<const hir::ForStmt *, llvm::Value *> Counts;
      llvm::Value *Cost = llvm::ConstantFP::get(F64, 0.0);
      for (const auto &[Loops, Insts] : BodyCost) {
        llvm::Value *Term = llvm::ConstantFP::get(F64, Insts);
        for (const hir::ForStmt *L : Loops) {
          llvm::Value *&N = Counts[L];
          if (!N)
            N = B.CreateUIToFP(
                loopCount(L, B.CreateSExtOrTrunc(ahead(L->Lo, true), I64),
                          B.CreateSExtOrTrunc(ahead(L->Hi, true), I64),
                          emitScalar(L->Step)),
                F64);
          Term = B.CreateFMul(Term, N);
        }
        Cost = B.CreateFAdd(Cost, Term);
      }
      Cost = B.CreateBinaryIntrinsic(llvm::Intrinsic::maxnum, Cost,
                                     llvm::ConstantFP::get(F64, UnitCost));
      llvm::Value *Min = B.CreateUnaryIntrinsic(
          llvm::Intrinsic::ceil,
          B.CreateFDiv(llvm::ConstantFP::get(F64, Work), Cost));
      Min = B.CreateIntrinsic(llvm::Intrinsic::fptoui_sat, {I64, F64}, {Min});
      Enough->setOperand(1, B.CreateBinaryIntrinsic(
                                llvm::Intrinsic::umax, Min,
                                llvm::ConstantInt::get(I64, uint64_t(Least)),
                                {}, "threads.min"));
    }
    B.restoreIP(*After);
    if (Slots.empty())
      return;
    emitCountedLoop(MaxThreads, [&](llvm::Value *K) {
      for (const Slot &Sl : Slots) {
        // By the operator of the program: `Var op Part`, the part being
        // the slot itself.
        if (!Sl.Neutral) {
          const Type *T = Sl.R->Var->Ty;
          Locals.insert_or_assign(Sl.R->Part, SlotAt(Sl, K));
          Address Joined = createAlloca(T, Sl.R->Var->Name + ".joined");
          emitInit(Sl.R->Combine, Joined);
          CopyValue(Sl.Shared, Joined, T);
          continue;
        }
        llvm::Value *Part =
            B.CreateLoad(Sl.Ty, B.CreateInBoundsGEP(Sl.Ty, Sl.Array, K));
        llvm::Value *All = B.CreateLoad(Sl.Ty, Sl.Shared.Ptr);
        B.CreateStore(combine(*Sl.R, All, Part, S->Loc), Sl.Shared.Ptr);
      }
    });
    B.CreateStackRestore(Stack);
  }

  /// What is emitted from here on comes from the source at \p Loc.
  void setLocation(SourceLoc Loc) {
    if (CGM.DIB)
      B.SetCurrentDebugLocation(CGM.getDebugLoc(Loc, Fn));
  }

  void emitStmt(const hir::Stmt *S) {
    setLocation(S->Loc);
    switch (S->getKind()) {
    case hir::Stmt::SK_Block:
      emitBlock(cast<hir::BlockStmt>(S));
      return;
    case hir::Stmt::SK_Let: {
      const auto *L = cast<hir::LetStmt>(S);
      Address A = createAlloca(L->L->Ty, L->L->Name);
      // The initializer cannot refer to the variable: bind it afterwards.
      if (L->Init)
        emitInit(L->Init, A);
      Locals[L->L] = A;
      setLive(L->L, L->Init != nullptr);
      return;
    }
    case hir::Stmt::SK_Assign:
      emitAssign(cast<hir::AssignStmt>(S));
      return;
    case hir::Stmt::SK_Expr: {
      const hir::Expr *E = cast<hir::ExprStmt>(S)->E;
      if (E->Ty->isAggregate())
        emitAggregateAddress(E);
      else
        emitScalar(E);
      return;
    }
    case hir::Stmt::SK_If: {
      const auto *I = cast<hir::IfStmt>(S);
      llvm::BasicBlock *ThenBB = newBlock("if.then");
      llvm::BasicBlock *EndBB = newBlock("if.end");
      llvm::BasicBlock *ElseBB = I->Else ? newBlock("if.else") : EndBB;
      B.CreateCondBr(emitScalar(I->Cond), ThenBB, ElseBB);
      B.SetInsertPoint(ThenBB);
      emitBlock(I->Then);
      B.CreateBr(EndBB);
      if (I->Else) {
        B.SetInsertPoint(ElseBB);
        emitBlock(I->Else);
        B.CreateBr(EndBB);
      }
      EndBB->moveAfter(B.GetInsertBlock());
      B.SetInsertPoint(EndBB);
      return;
    }
    case hir::Stmt::SK_While: {
      const auto *W = cast<hir::WhileStmt>(S);
      size_t FirstBlock = Fn->size();
      llvm::BasicBlock *CondBB = newBlock("while.cond");
      llvm::BasicBlock *BodyBB = newBlock("while.body");
      llvm::BasicBlock *EndBB = newBlock("while.end");
      B.CreateBr(CondBB);
      B.SetInsertPoint(CondBB);
      B.CreateCondBr(emitScalar(W->Cond), BodyBB, EndBB);
      B.SetInsertPoint(BodyBB);
      Loops.push_back({CondBB, EndBB});
      emitBlock(W->Body);
      Loops.pop_back();
      B.CreateBr(CondBB);
      scaleLoop(FirstBlock, EndBB, -1);
      EndBB->moveAfter(B.GetInsertBlock());
      B.SetInsertPoint(EndBB);
      return;
    }
    case hir::Stmt::SK_For:
      emitFor(cast<hir::ForStmt>(S));
      return;
    case hir::Stmt::SK_AliasCheck:
      emitAliasCheck(cast<hir::AliasCheckStmt>(S));
      return;
    case hir::Stmt::SK_EnumUnpack: {
      const auto *U = cast<hir::EnumUnpackStmt>(S);
      const EnumDecl *D = cast<EnumType>(U->Src->Ty)->getDecl();
      Address Src = Locals.at(U->Src);
      for (unsigned I = 0; I != U->Binds.size(); ++I) {
        const Type *Ty = D->Variants[U->Variant].Payload[I];
        Address From = payloadAddress(Src, D, U->Variant, I);
        const hir::Local *L = U->Binds[I];
        if (!L) {
          emitDrop(From, Ty);
          continue;
        }
        Address To = createAlloca(Ty, L->Name);
        if (Ty->isAggregate())
          copyAggregate(To, From, Ty);
        else
          storeScalar(loadScalar(From, Ty, L->Name), To, Ty);
        Locals[L] = To;
        setLive(L, true);
      }
      setLive(U->Src, false);
      return;
    }
    case hir::Stmt::SK_Drop:
      emitDropLocal(cast<hir::DropStmt>(S)->L, cast<hir::DropStmt>(S)->IfLive);
      return;
    case hir::Stmt::SK_Break:
      B.CreateBr(Loops.back().Break);
      startDeadBlock();
      return;
    case hir::Stmt::SK_Continue:
      B.CreateBr(Loops.back().Continue);
      startDeadBlock();
      return;
    case hir::Stmt::SK_Return: {
      const hir::Expr *V = cast<hir::ReturnStmt>(S)->Value;
      if (!V) {
        B.CreateRetVoid();
      } else if (Info.SRet) {
        emitAggregate(V, {SRetPtr, CGM.alignOf(V->Ty)});
        B.CreateRetVoid();
      } else {
        B.CreateRet(emitScalar(V));
      }
      startDeadBlock();
      return;
    }
    }
  }

public:
  CodeGenFunction(CodeGenModule &CGM, const hir::Function &F)
      : CGM(CGM), F(F), Info(CGM.getFunction(&F)), Fn(Info.Fn), B(CGM.C) {
    if (CGM.Opts.FPContract) {
      llvm::FastMathFlags FMF;
      FMF.setAllowContract(true);
      B.setFastMathFlags(FMF);
    }
  }

  /// The alias scopes of the read-only parameters (plan §3.4, D108): the
  /// function writes nothing that it reads through them, nor do the Sverd
  /// functions it calls, so what it reads through them is in their scopes
  /// and every write it makes is outside. A parameter has one when it
  /// `readsOnly` and the function may assume the contract.
  std::map<const hir::Local *, llvm::MDNode *> ParamScopes;
  /// Loads, and calls that only read, through these parameters.
  std::vector<std::pair<llvm::Instruction *, llvm::MDNode *>> ScopedReads;

  using Roots = llvm::SmallVector<const hir::Local *, 2>;

  /// The parameters with a scope that the variable \p L reaches memory
  /// through, none when it may reach other memory.
  Roots scopesOfLocal(const hir::Local *L) {
    if (ParamScopes.count(L))
      return {L};
    Roots R;
    for (const hir::Local *P : L->ReadsThrough) {
      if (!ParamScopes.count(P))
        return {};
      R.push_back(P);
    }
    return R;
  }

  /// The same for the value \p E, a reference or a view.
  Roots scopesOfValue(const hir::Expr *E) {
    if (const auto *C = dyn_cast<hir::CopyExpr>(E))
      E = C->Place;
    if (const auto *L = dyn_cast<hir::LocalExpr>(E))
      return scopesOfLocal(L->L);
    if (const auto *A = dyn_cast<hir::AddrOfExpr>(E))
      return scopesOfPlace(A->Place);
    if (const auto *C = dyn_cast<hir::CoerceExpr>(E))
      return scopesOfValue(C->Sub);
    if (const auto *S = dyn_cast<hir::SubviewExpr>(E))
      return isa<ViewType>(S->Base->Ty) ? scopesOfValue(S->Base)
                                        : scopesOfPlace(S->Base);
    return {};
  }

  /// The same for the memory of the place \p P.
  Roots scopesOfPlace(const hir::Expr *P) {
    if (const auto *D = dyn_cast<hir::DerefExpr>(P))
      return scopesOfValue(D->Ref);
    if (const auto *F = dyn_cast<hir::FieldExpr>(P))
      return scopesOfPlace(F->Base);
    if (const auto *E = dyn_cast<hir::EnumPayloadExpr>(P))
      return scopesOfPlace(E->Base);
    if (const auto *I = dyn_cast<hir::IndexExpr>(P))
      return scopesOfPlace(I->Base);
    if (const auto *E = dyn_cast<hir::ElementExpr>(P))
      return isa<ViewType>(E->Base->Ty) ? scopesOfValue(E->Base)
                                        : scopesOfPlace(E->Base);
    return {};
  }

  /// Whether a value of \p T holds an address: what a callee may read
  /// through it.
  static bool holdsAddress(const Type *T) {
    if (isa<PointerType>(T) || isa<ReferenceType>(T) ||
        isa<DescriptorType>(T) || isa<FunctionType>(T))
      return true;
    if (const auto *A = dyn_cast<ArrayType>(T))
      return holdsAddress(A->getElement());
    if (const auto *S = dyn_cast<StructType>(T))
      return llvm::any_of(S->getDecl()->Fields, [](const FieldDecl *F) {
        return holdsAddress(F->Ty);
      });
    if (const auto *E = dyn_cast<EnumType>(T))
      for (const EnumDecl::Variant &V : E->getDecl()->Variants)
        for (const Type *P : V.Payload)
          if (holdsAddress(P))
            return true;
    return false;
  }

  llvm::MDNode *scopeList(const Roots &R) {
    std::vector<llvm::Metadata *> Ops;
    for (const hir::Local *P : R)
      if (!llvm::is_contained(Ops, ParamScopes.at(P)))
        Ops.push_back(ParamScopes.at(P));
    return llvm::MDNode::get(CGM.C, Ops);
  }

  /// The scopes of a call to \p E, when it only reads, and only through
  /// arguments that reach memory through parameters with a scope.
  llvm::MDNode *readOnlyCall(const hir::CallExpr *E) {
    const hir::Effects &Fx = E->Callee->Fx;
    if (ParamScopes.empty() || !Fx.Known || Fx.Writes || Fx.Foreign ||
        Fx.Unknown)
      return nullptr;
    Roots All;
    for (const hir::Expr *A : E->Args) {
      if (!holdsAddress(A->Ty))
        continue;
      if (!hir::readsOnly(A->Ty))
        return nullptr;
      Roots R = scopesOfValue(A);
      if (R.empty())
        return nullptr;
      All.append(R.begin(), R.end());
    }
    return All.empty() ? nullptr : scopeList(All);
  }

  /// After the body: the reads in their scopes, and the writes outside
  /// all of them. A write is a store, a memory intrinsic, or a call that
  /// does not only read, to a Sverd function whose writes are all Sverd
  /// code, or to the memory functions of the runtime. A call to code of
  /// another language may write anything: it is left alone.
  void scopeAccesses() {
    if (ParamScopes.empty())
      return;
    std::vector<llvm::Metadata *> Ops;
    for (const auto &[P, S] : ParamScopes)
      Ops.push_back(S);
    llvm::MDNode *All = llvm::MDNode::get(CGM.C, Ops);
    llvm::SmallPtrSet<llvm::Instruction *, 32> Reads;
    for (const auto &[I, Scopes] : ScopedReads) {
      I->setMetadata(llvm::LLVMContext::MD_alias_scope, Scopes);
      Reads.insert(I);
    }
    for (llvm::BasicBlock &BB : *Fn)
      for (llvm::Instruction &I : BB) {
        if (Reads.count(&I) || !I.mayWriteToMemory())
          continue;
        bool Outside = isa<llvm::StoreInst>(I) || isa<llvm::MemIntrinsic>(I);
        if (const auto *Call = dyn_cast<llvm::CallBase>(&I); Call && !Outside) {
          const llvm::Function *Callee = Call->getCalledFunction();
          if (!Callee)
            continue;
          llvm::StringRef Name = Callee->getName();
          const hir::Function *H = CGM.SverdOf.lookup(Callee);
          if (H && H->Body)
            Outside = H->Fx.Known && !H->Fx.Foreign;
          else
            Outside = Name.starts_with("sverd_mem_") ||
                      Name.starts_with("sverd_array_");
        }
        if (Outside)
          I.setMetadata(llvm::LLVMContext::MD_noalias,
                        llvm::MDNode::concatenate(
                            I.getMetadata(llvm::LLVMContext::MD_noalias), All));
      }
  }

  void run() {
    EntryBB = newBlock("entry");
    llvm::BasicBlock *StartBB = newBlock("start");
    B.SetInsertPoint(StartBB);
    setLocation(F.Loc);

    // Bind the parameters: each one gets a stack slot, like any local.
    auto ArgIt = Fn->arg_begin();
    if (Info.SRet) {
      SRetPtr = &*ArgIt++;
      SRetPtr->setName("result");
    }
    for (size_t I = 0; I != F.Params.size(); ++I) {
      const hir::Local *P = F.Params[I];
      switch (Info.Args[I]) {
      case ArgKind::Direct: {
        ArgIt->setName(P->Name);
        Address A = createAlloca(P->Ty, P->Name + ".addr");
        storeScalar(&*ArgIt++, A, P->Ty);
        Locals[P] = A;
        break;
      }
      case ArgKind::Expand: {
        Address A = createAlloca(P->Ty, P->Name);
        unsigned Leaf = 0;
        CGM.forEachLeaf(
            P->Ty, B, A.Ptr, [&](const Type *LeafTy, llvm::Value *LeafPtr) {
              ArgIt->setName(P->Name + "." + llvm::Twine(Leaf++));
              storeScalar(&*ArgIt++, {LeafPtr, CGM.alignOf(LeafTy)}, LeafTy);
            });
        Locals[P] = A;
        break;
      }
      case ArgKind::Indirect:
        // Parameters are immutable: the caller's copy is used in place.
        ArgIt->setName(P->Name);
        Locals[P] = {&*ArgIt++, CGM.alignOf(P->Ty)};
        break;
      }
    }

    for (const hir::Local *P : F.Params)
      setLive(P, true);

    bool MayAlias =
        llvm::any_of(F.Params, [](const hir::Local *P) { return P->MayAlias; });
    if (CGM.Opts.NoAlias && !MayAlias && !F.IsExternC) {
      llvm::MDBuilder MDB(CGM.C);
      llvm::MDNode *Domain = nullptr;
      for (const hir::Local *P : F.Params) {
        if (!hir::readsOnly(P->Ty))
          continue;
        if (!Domain)
          Domain = MDB.createAnonymousAliasScopeDomain(F.Symbol);
        ParamScopes[P] = MDB.createAnonymousAliasScope(Domain, P->Name);
      }
    }

    emitBlock(F.Body);

    // Sema guarantees that a function with a result returns on every path.
    if (!B.GetInsertBlock()->hasTerminator()) {
      if (Fn->getReturnType()->isVoidTy())
        B.CreateRetVoid();
      else
        B.CreateUnreachable();
    }
    llvm::IRBuilder<>(EntryBB).CreateBr(StartBB);
    scopeAccesses();
    // The regions of the `parallel for` become functions.
    if (UsesThreads)
      CGM.OMP->finalize(Fn);
  }
};

} // namespace

std::unique_ptr<llvm::Module> sverd::generateLLVM(const hir::Module &M,
                                                  llvm::LLVMContext &Context,
                                                  const llvm::TargetMachine &TM,
                                                  const CodeGenOptions &Options,
                                                  const SourceManager &SM) {
  CodeGenModule CGM(Context, TM, Options, SM, M);
  // Declare in source order so the output is stable.
  for (const hir::Function *F : M.Functions)
    CGM.getFunction(F);
  for (const hir::Function *F : M.Functions)
    if (F->Body)
      CodeGenFunction(CGM, *F).run();
  // `-fcore-dump`: the module of `main` tells the runtime, whose own
  // definition of this variable is weak.
  if (Options.CoreDump)
    if (llvm::Function *Main = CGM.Mod->getFunction("main");
        Main && !Main->isDeclaration())
      new llvm::GlobalVariable(
          *CGM.Mod, llvm::Type::getInt32Ty(Context),
          /*isConstant=*/false, llvm::GlobalValue::ExternalLinkage,
          llvm::ConstantInt::get(llvm::Type::getInt32Ty(Context), 1),
          "sverd_core_dump");
  if (CGM.DIB)
    CGM.DIB->finalize();
  return std::move(CGM.Mod);
}
