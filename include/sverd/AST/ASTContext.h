//===- ASTContext.h - Owner of AST nodes and types --------------*- C++ -*-===//
#ifndef SVERD_AST_ASTCONTEXT_H
#define SVERD_AST_ASTCONTEXT_H

#include "sverd/AST/Type.h"
#include "llvm/ADT/StringRef.h"
#include <deque>
#include <map>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace sverd {

/// Owns every AST node, HIR node and type of a compilation.
class ASTContext {
  std::vector<std::pair<void *, void (*)(void *)>> Nodes;
  std::deque<std::string> Strings;

  BuiltinType Builtins[BuiltinType::Void + 1];
  ErrorType Error;
  std::map<std::pair<Type *, bool>, PointerType *> Pointers;
  std::map<std::pair<Type *, bool>, ReferenceType *> References;
  std::map<std::pair<Type *, uint64_t>, ArrayType *> Arrays;
  std::map<std::pair<Type *, unsigned>, HeapArrayType *> HeapArrays;
  std::map<std::tuple<Type *, bool, unsigned, ViewLayout>, ViewType *> Views;
  std::map<std::tuple<std::vector<Type *>, Type *, bool>, FunctionType *>
      Functions;
  std::map<ViewType *, StructType *> Splits;

public:
  ASTContext();
  ~ASTContext();
  ASTContext(const ASTContext &) = delete;
  ASTContext &operator=(const ASTContext &) = delete;

  /// Allocates a node that lives as long as the context.
  template <class T, class... Args> T *make(Args &&...A) {
    T *Node = new T(std::forward<Args>(A)...);
    Nodes.emplace_back(Node, [](void *P) { delete static_cast<T *>(P); });
    return Node;
  }

  /// Copies \p S into storage owned by the context.
  llvm::StringRef intern(llvm::StringRef S) {
    Strings.emplace_back(S);
    return Strings.back();
  }

  Type *getBuiltin(BuiltinType::BuiltinKind K) { return &Builtins[K]; }
  Type *getISize() { return getBuiltin(BuiltinType::ISize); }
  Type *getF64() { return getBuiltin(BuiltinType::F64); }
  Type *getBool() { return getBuiltin(BuiltinType::Bool); }
  Type *getVoid() { return getBuiltin(BuiltinType::Void); }
  Type *getU8() { return getBuiltin(BuiltinType::U8); }
  Type *getError() { return &Error; }
  /// Builtin type named \p Name, or null.
  Type *lookupBuiltin(llvm::StringRef Name);

  PointerType *getPointer(Type *Pointee, bool Mut);
  ReferenceType *getReference(Type *Pointee, bool Mut);
  HeapArrayType *getHeapArray(Type *Element, unsigned Rank);
  ViewType *getView(Type *Element, bool Mut, unsigned Rank,
                    ViewLayout Layout = ViewLayout::ColMajor);
  /// `Split<T, R>`: the struct of two views of type \p Half that
  /// `split_at` returns.
  StructType *getSplit(ViewType *Half);
  ArrayType *getArray(Type *Element, uint64_t Size);
  FunctionType *getFunction(std::vector<Type *> Params, Type *Result,
                            bool Variadic);
};

} // namespace sverd

#endif
