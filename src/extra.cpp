#include "extra.h"
#include <clang/AST/Attr.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/ExprCXX.h>
#include <clang/AST/StmtCXX.h>
#include <clang/Basic/SourceManager.h>
#include <clang/Lex/MacroInfo.h>
#include <llvm/ADT/StringExtras.h>

using namespace clang;
namespace lint {
namespace {
bool hasLower(StringRef s) {
    return s.find_first_of("abcdefghijklmnopqrstuvwxyz") != StringRef::npos;
}
bool lowerName(StringRef s) {
    return !s.empty() && s.front() != '_' && s.find_first_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ") == StringRef::npos;
}

// Never match punctuation in macro expansions against bytes at the invocation.
StringRef before(Reporter r, SourceLocation loc) {
    if (!loc.isValid() || loc.isMacroID())
        return {};
    auto [file, pos] = r.sm.getDecomposedLoc(loc);
    return r.sm.getBufferData(file).take_front(pos);
}
void checkBrace(Reporter r, const Stmt *body, bool function = false) {
    const auto *block = dyn_cast_or_null<CompoundStmt>(body);
    if (!block)
        return;
    auto loc = block->getLBracLoc();
    auto prefix = before(r, loc);
    auto line = prefix.rtrim(" \t");
    if (line.empty() || line.ends_with("*/"))
        return;
    bool attached = line.back() != '\n' && line.back() != '\r';
    if (function && !r.cpp()) {
        if (attached)
            r.report(loc, "linux-function-brace");
    } else if (!attached || prefix.back() != ' ') {
        r.report(loc, function  ? "mysql-function-brace"
                      : r.cpp() ? "mysql-control-brace"
                                : "linux-control-brace");
    }
}

void checkBlock(Reporter r, const CompoundStmt *block) {
    auto open = block->getLBracLoc();
    if (!open.isFileID() || open.isInvalid())
        return;
    auto prefix = before(r, open);
    auto lastBreak = prefix.rfind('\n');
    auto base = lastBreak == StringRef::npos ? prefix : prefix.drop_front(lastBreak + 1);
    const char *indentChar = r.cpp() ? " " : "\t";
    auto indent = base.size() - base.ltrim(indentChar).size();
    bool inCase = false;
    SourceLocation prev;
    for (auto *stmt : block->body()) {
        auto start = stmt->getBeginLoc();
        if (start.isFileID() && start.isValid() && r.sm.isWrittenInSameFile(open, start)) {
            if (!r.cpp() && prev.isValid() && prev.isFileID() && r.sm.isWrittenInSameFile(prev, start) &&
                r.sm.getSpellingLineNumber(prev) == r.sm.getSpellingLineNumber(start))
                r.report(start, "linux-multiple-statements");
            if (isa<SwitchCase>(stmt))
                inCase = true;
            else if (!isa<LabelStmt>(stmt)) {
                auto pre = before(r, start);
                auto left = pre.rtrim(indentChar);
                auto expected = indent + (r.cpp() ? (inCase ? 4 : 2) : 1);
                if (left.ends_with("\n") && pre.size() - left.size() != expected)
                    r.report(start, r.cpp() ? "mysql-indent" : "linux-indent");
            }
        }
        prev = stmt->getEndLoc();
    }
}

void checkPointer(Reporter r, SourceLocation loc) {
    auto prefix = before(r, loc);
    auto mark = prefix.rtrim(" \t");
    if (mark.empty() || !(mark.back() == '*' || (r.cpp() && mark.back() == '&')))
        return;
    auto type = mark.rtrim("*&");
    if (mark.size() != prefix.size() || (!type.empty() && type.back() != '(' && !llvm::isSpace(type.back())))
        r.report(loc, r.cpp() ? "mysql-pointer" : "linux-pointer");
}
void checkMethod(Reporter r, const CXXMethodDecl *m) {
    if (m->isOutOfLine())
        return;
    if (m->size_overridden_methods() &&
        (m->isVirtualAsWritten() || (m->hasAttr<OverrideAttr>() == m->hasAttr<FinalAttr>())))
        r.report(m->getLocation(), "mysql-override");
    if (auto *conv = dyn_cast<CXXConversionDecl>(m)) {
        if (!conv->isExplicit())
            r.report(m->getLocation(), "mysql-explicit-conversion");
    } else if (auto *ctor = dyn_cast<CXXConstructorDecl>(m)) {
        if (ctor->isDeleted() || ctor->isExplicit() || ctor->isCopyOrMoveConstructor() ||
            !ctor->getNumParams() || ctor->getMinRequiredArguments() > 1)
            return;
        auto type = ctor->getParamDecl(0)->getType().getNonReferenceType();
        const auto *record = type->getAsCXXRecordDecl();
        if (record && record->getIdentifier() && record->getName() == "initializer_list" &&
            record->isInStdNamespace())
            return;
        r.report(ctor->getLocation(), "mysql-explicit-ctor");
    }
}

void checkKernelCall(Reporter r, const CallExpr *call) {
    auto *fn = call->getDirectCallee();
    if (!fn || !fn->getIdentifier())
        return;
    StringRef name = fn->getName();
    auto loc = call->getExprLoc();
    if (name == "strcpy" || name == "strncpy" || name == "strlcpy")
        r.report(loc, "linux-string-copy");
    else if (name == "simple_strtol" || name == "simple_strtoll" || name == "simple_strtoul" ||
             name == "simple_strtoull")
        r.report(loc, "linux-simple-strto");
    else if (call->getNumArgs() && (name == "kmalloc" || name == "kzalloc" || name == "vmalloc" ||
                                    name == "vzalloc" || name == "kvmalloc" || name == "kvzalloc")) {
        if (auto *op = dyn_cast<BinaryOperator>(call->getArg(0)->IgnoreParenImpCasts()))
            if (op->getOpcode() == BO_Add || op->getOpcode() == BO_Mul || op->getOpcode() == BO_Shl)
                r.report(op->getOperatorLoc(), "linux-alloc-arithmetic");
    }
}
} // namespace

void ExtraChecks::declaration(const Decl *d) {
    auto loc = d->getLocation();
    if (loc.isInvalid() || loc.isMacroID())
        return;
    if (auto *fn = dyn_cast<FunctionDecl>(d)) {
        if (fn->doesThisDeclarationHaveABody())
            checkBrace(r, fn->getBody(), true);
        else if (!r.cpp() && fn->getStorageClass() == SC_Extern)
            r.report(loc, "linux-extern-function");
        if (r.cpp())
            if (auto *m = dyn_cast<CXXMethodDecl>(d))
                checkMethod(r, m);
        return;
    }
    auto *field = dyn_cast<FieldDecl>(d);
    auto *var = dyn_cast<VarDecl>(d);
    if (field || var) {
        auto *decl = cast<DeclaratorDecl>(d);
        auto type = decl->getType();
        bool pointer = type->isPointerType() || type->isReferenceType();
        if (!isa<ParmVarDecl>(d)) {
            auto begin = d->getBeginLoc();
            if (begin.isValid() && begin == lastDecl) {
                if (!r.cpp())
                    r.report(loc, "linux-multiple-declarations");
                else if (lastPointer || pointer)
                    r.report(loc, "mysql-multi-pointer");
            } else
                lastPointer = false;
            lastDecl = begin;
            lastPointer |= pointer;
        }
        if (pointer && decl->getIdentifier())
            checkPointer(r, loc);
        if (!r.cpp()) {
            if (field) {
                auto *array = dyn_cast_or_null<ConstantArrayType>(type->getAsArrayTypeUnsafe());
                if (array && array->getSize().isZero()) {
                    auto *next = field->getNextDeclInContext();
                    while (next && !isa<FieldDecl>(next))
                        next = next->getNextDeclInContext();
                    if (!next)
                        r.report(loc, "linux-zero-tail");
                }
            }
        } else if (decl->getIdentifier()) {
            auto name = decl->getName();
            if (field) {
                if (!name.starts_with("m_") || !lowerName(name.drop_front(2)))
                    r.report(loc, "mysql-member-name");
            } else if (var->isStaticDataMember()) {
                if (!var->isOutOfLine() && (!name.starts_with("s_") || !lowerName(name.drop_front(2))))
                    r.report(loc, "mysql-static-member-name");
            } else if (!lowerName(name) && !(type.isConstQualified() && name.size() > 1 && name[0] == 'k' &&
                                             clang::isUppercase(name[1])))
                r.report(loc, "mysql-variable-name");
        }
        return;
    }
    if (!r.cpp()) {
        if (auto *item = dyn_cast<EnumConstantDecl>(d))
            if (hasLower(item->getName()))
                r.report(loc, "linux-enum-name");
        return;
    }
    if (isa<UsingDirectiveDecl>(d))
        r.report(loc, "mysql-using-namespace");
    if (auto *ns = dyn_cast<NamespaceDecl>(d))
        if (ns->isInline())
            r.report(loc, "mysql-inline-namespace");
    if (auto *tag = dyn_cast<TagDecl>(d)) {
        if (!tag->isThisDeclarationADefinition())
            return;
        if (auto *record = dyn_cast<CXXRecordDecl>(tag))
            for (auto &base : record->bases())
                if (base.getAccessSpecifier() != AS_public)
                    r.report(base.getBeginLoc(), "mysql-inheritance");
    }
    if (isa<TagDecl, TypedefNameDecl>(d)) {
        auto *type = cast<NamedDecl>(d);
        if (type->getIdentifier() &&
            (!clang::isUppercase(type->getName().front()) || type->getName().contains('_')))
            r.report(loc, "mysql-type-name");
    }
}

void ExtraChecks::statement(const Stmt *s) {
    if (auto *op = dyn_cast<BinaryOperator>(s)) {
        auto loc = op->getOperatorLoc();
        if (loc.isInvalid() || loc.isMacroID() || op->getOpcode() == BO_Comma || op->isPtrMemOp())
            return;
        auto [file, pos] = r.sm.getDecomposedLoc(loc);
        auto text = r.sm.getBufferData(file);
        auto symbol = op->getOpcodeStr();
        auto end = pos + symbol.size();
        if (pos > 0 && end < text.size() && text.substr(pos, symbol.size()) == symbol &&
            (!llvm::isSpace(text[pos - 1]) || !llvm::isSpace(text[end])))
            r.report(loc, r.cpp() ? "mysql-operator-space" : "linux-operator-space");
    } else if (auto *block = dyn_cast<CompoundStmt>(s))
        checkBlock(r, block);
    else if (auto *branch = dyn_cast<IfStmt>(s)) {
        checkBrace(r, branch->getThen());
        checkBrace(r, branch->getElse());
        auto loc = branch->getElseLoc();
        if (isa_and_nonnull<CompoundStmt>(branch->getThen()) && loc.isFileID() && loc.isValid()) {
            auto end = branch->getThen()->getEndLoc();
            if (end.isFileID() && end.isValid() && r.sm.isWrittenInSameFile(end, loc) &&
                r.sm.getSpellingLineNumber(end) != r.sm.getSpellingLineNumber(loc))
                r.report(loc, r.cpp() ? "mysql-else-placement" : "linux-else-placement");
        }
    } else if (auto *loop = dyn_cast<WhileStmt>(s))
        checkBrace(r, loop->getBody());
    else if (auto *loop = dyn_cast<ForStmt>(s))
        checkBrace(r, loop->getBody());
    else if (auto *loop = dyn_cast<CXXForRangeStmt>(s))
        checkBrace(r, loop->getBody());
    else if (auto *loop = dyn_cast<DoStmt>(s))
        checkBrace(r, loop->getBody());
    else if (auto *sw = dyn_cast<SwitchStmt>(s))
        checkBrace(r, sw->getBody());
    else if (r.cpp()) {
        if (isa<CXXThrowExpr, CXXTryStmt>(s))
            r.report(s->getBeginLoc(), "mysql-exceptions");
    } else if (auto *call = dyn_cast<CallExpr>(s))
        checkKernelCall(r, call);
    else if (auto *cast = dyn_cast<ImplicitCastExpr>(s)) {
        if (cast->getCastKind() == CK_IntegralToBoolean)
            if (auto *lit = dyn_cast<IntegerLiteral>(cast->getSubExpr()->IgnoreParenImpCasts()))
                if (lit->getLocation().isFileID() && lit->getValue().ule(1))
                    r.report(lit->getLocation(), "linux-bool-literal");
    }
}

void kernelMacro(Reporter r, const Token &name, const MacroInfo &info) {
    auto tokens = info.tokens();
    if (tokens.empty())
        return;
    bool number = false, arithmetic = false, statements = false;
    unsigned depth = 0;
    for (const auto &t : tokens) {
        if (t.isOneOf(tok::kw_return, tok::kw_goto))
            r.report(t.getLocation(), "linux-macro-control");
        if (t.is(tok::l_paren))
            ++depth;
        if (t.is(tok::r_paren) && depth)
            --depth;
        if (!depth && t.is(tok::semi) && &t != &tokens.back())
            statements = true;
        if (!depth &&
            t.isOneOf(tok::plus, tok::minus, tok::star, tok::slash, tok::percent, tok::lessless,
                      tok::greatergreater, tok::amp, tok::pipe, tok::caret) &&
            &t != &tokens.front())
            arithmetic = true;
        number |= t.isOneOf(tok::numeric_constant, tok::char_constant, tok::string_literal);
    }
    auto loc = name.getLocation();
    if (statements) {
        auto n = tokens.size();
        bool wrapped = n >= 7 && tokens.front().is(tok::kw_do) && tokens[1].is(tok::l_brace) &&
                       tokens[n - 5].is(tok::r_brace) && tokens[n - 4].is(tok::kw_while) &&
                       tokens[n - 3].is(tok::l_paren) && tokens[n - 2].is(tok::numeric_constant) &&
                       tokens[n - 2].getLength() == 1 && *tokens[n - 2].getLiteralData() == '0' &&
                       tokens.back().is(tok::r_paren);
        if (!wrapped)
            r.report(loc, "linux-macro-statements");
    }
    if (!info.isFunctionLike() && number) {
        if (hasLower(name.getIdentifierInfo()->getName()))
            r.report(loc, "linux-macro-name");
        if (arithmetic)
            r.report(loc, "linux-macro-expression");
    }
}
} // namespace lint
