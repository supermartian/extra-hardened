#pragma once
#include "lint.h"
#include <clang/Basic/SourceLocation.h>

namespace clang {
class SourceManager;
class ASTContext;
} // namespace clang
namespace lint {
struct Reporter {
    const Unit &unit;
    Result &result;
    const clang::SourceManager &sm;
    bool cpp() const { return unit.cpp; }
    bool user(clang::SourceLocation loc) const;
    void report(clang::SourceLocation loc, const char *id) const;
};
void checkAST(Reporter, clang::ASTContext &);
} // namespace lint
