#pragma once
#include "checks.h"
#include <clang/AST/Decl.h>
#include <clang/AST/Expr.h>
#include <llvm/ADT/DenseMap.h>
namespace lint {
class Calls {
    struct Edge {
        unsigned to;
        clang::SourceLocation loc;
    };
    struct Node {
        std::vector<Edge> calls;
        std::vector<unsigned> callers;
    };
    Reporter r;
    llvm::DenseMap<const clang::FunctionDecl *, unsigned> index;
    std::vector<Node> graph;
    unsigned node(const clang::FunctionDecl *);
    void library(llvm::StringRef, clang::SourceLocation);

  public:
    explicit Calls(Reporter r) : r(r) {}
    void add(const clang::FunctionDecl *caller, const clang::CallExpr *call);
    void cycles();
};
} // namespace lint
