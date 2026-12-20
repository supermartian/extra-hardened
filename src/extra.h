#pragma once
#include "checks.h"

namespace clang {
class Decl;
class Stmt;
class MacroInfo;
class Preprocessor;
class Token;
} // namespace clang

namespace lint {
// Called during the same AST walk as the MISRA checks.
class ExtraChecks {
    Reporter r;
    clang::SourceLocation lastDecl;
    bool lastPointer = false;

  public:
    explicit ExtraChecks(Reporter r) : r(r) {}
    void declaration(const clang::Decl *d);
    void statement(const clang::Stmt *s);
};
void kernelMacro(Reporter r, const clang::Token &name, const clang::MacroInfo &info);
void installLayout(Reporter r, clang::Preprocessor &pp);
} // namespace lint
