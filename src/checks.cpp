#include "calls.h"
#include "extra.h"
#include <clang/AST/RecursiveASTVisitor.h>
#include <clang/Basic/SourceManager.h>
#include <clang/Lex/Lexer.h>
#include <llvm/ADT/SmallVector.h>

using namespace clang;
namespace lint {
namespace {
const ParmVarDecl *parameter(const Expr *e) {
    auto *ref = dyn_cast<DeclRefExpr>(e->IgnoreParenImpCasts());
    return ref ? dyn_cast<ParmVarDecl>(ref->getDecl()) : nullptr;
}
bool boolean(const Expr *e) {
    e = e->IgnoreParenImpCasts();
    if (e->getType()->isBooleanType())
        return true;
    if (auto *op = dyn_cast<BinaryOperator>(e))
        return op->isLogicalOp() || op->isComparisonOp();
    if (auto *op = dyn_cast<UnaryOperator>(e))
        return op->getOpcode() == UO_LNot;
    if (auto *cond = dyn_cast<ConditionalOperator>(e))
        return boolean(cond->getTrueExpr()) && boolean(cond->getFalseExpr());
    return false;
}
class Visitor : public RecursiveASTVisitor<Visitor> {
    Reporter r;
    ASTContext &ctx;
    bool cpp;
    Calls calls;
    ExtraChecks extra;
    const FunctionDecl *function = nullptr;
    llvm::SmallVector<Stmt *, 32> path;

    // Skip transparent AST wrappers when deciding if a value is discarded.
    bool discarded() const {
        for (size_t i = path.size(); i > 1; --i) {
            auto *child = path[i - 1], *p = path[i - 2];
            if (isa<ParenExpr, ImplicitCastExpr, ExprWithCleanups, CXXBindTemporaryExpr,
                    MaterializeTemporaryExpr, AttributedStmt>(p))
                continue;
            if (auto *s = dyn_cast<ForStmt>(p))
                return s->getInit() == child || s->getInc() == child || s->getBody() == child;
            if (auto *s = dyn_cast<IfStmt>(p))
                return s->getThen() == child || s->getElse() == child || s->getInit() == child;
            if (auto *s = dyn_cast<WhileStmt>(p))
                return s->getBody() == child;
            if (auto *s = dyn_cast<DoStmt>(p))
                return s->getBody() == child;
            if (auto *s = dyn_cast<SwitchCase>(p))
                return s->getSubStmt() == child;
            return isa<CompoundStmt, LabelStmt>(p);
        }
        return false;
    }
    void checkType(const ValueDecl *decl) {
        auto type = decl->getType();
        auto loc = decl->getLocation();
        if (!cpp && type.isRestrictQualified())
            r.report(loc, "c-8.14");
        if (!cpp && type->isVariableArrayType())
            r.report(loc, "c-18.8");
        for (unsigned level = 0; type->isPointerType(); ++level) {
            if (level == 2) {
                r.report(loc, cpp ? "cpp-11.3.2" : "c-18.5");
                break;
            }
            type = type->getPointeeType();
        }
    }
    void pointerTest(Expr *e) {
        if (e && e->getType()->isPointerType())
            r.report(e->getExprLoc(), "c-11.11");
    }
    void body(Stmt *s) {
        if (s && !isa<CompoundStmt>(s))
            r.report(s->getBeginLoc(), cpp ? "cpp-9.3.1" : "c-15.6");
    }
    void control(Expr *e, Stmt *s) {
        body(s);
        if (!cpp && e && !boolean(e)) {
            if (e->getType()->isPointerType())
                pointerTest(e);
            else if (!r.sm.isInSystemMacro(e->getExprLoc()))
                r.report(e->getExprLoc(), "c-14.4");
        }
    }
    void memory(SourceLocation loc) {
        r.report(loc, "cpp-21.6.1");
        r.report(loc, "cpp-21.6.2");
    }
    void literal(Expr *e, bool integer) {
        auto loc = e->getBeginLoc();
        if (!r.user(loc))
            return;
        auto spell = r.sm.getSpellingLoc(loc);
        auto text =
            Lexer::getSourceText(CharSourceRange::getTokenRange(spell, spell), r.sm, ctx.getLangOpts());
        if (text.empty())
            return;
        if (integer) {
            auto digits = text.drop_front().ltrim("'");
            if (text.front() == '0' && !digits.empty() && digits.front() >= '0' && digits.front() <= '7')
                r.report(loc, cpp ? "cpp-5.13.3" : "c-7.1");
            if (e->getType()->isUnsignedIntegerType() && text.find_first_of("uU") == StringRef::npos)
                r.report(loc, cpp ? "cpp-5.13.4" : "c-7.2");
        }
        if (!cpp && text.contains('l'))
            r.report(loc, "c-7.3");
        if (cpp) {
            auto last = text.find_last_not_of("lLuU");
            if (last != StringRef::npos && last + 1 < text.size() && text[last + 1] == 'l')
                r.report(loc, "cpp-5.13.5");
        }
    }

  public:
    Visitor(Reporter r, ASTContext &ctx) : r(r), ctx(ctx), cpp(r.cpp()), calls(r), extra(r) {}
    void run() {
        TraverseDecl(ctx.getTranslationUnitDecl());
        calls.cycles();
    }
    bool TraverseDecl(Decl *d) {
        if (!d)
            return true;
        auto loc = d->getLocation();
        if (loc.isValid() && r.sm.isInSystemHeader(r.sm.getExpansionLoc(loc)))
            return true;
        auto *prev = function;
        if (auto *fn = dyn_cast<FunctionDecl>(d))
            function = fn;
        bool ok = RecursiveASTVisitor::TraverseDecl(d);
        function = prev;
        return ok;
    }
    bool dataTraverseStmtPre(Stmt *s) {
        if (r.unit.extended)
            extra.statement(s);
        path.push_back(s);
        return true;
    }
    bool dataTraverseStmtPost(Stmt *) {
        path.pop_back();
        return true;
    }

    bool VisitDecl(Decl *d) {
        if (r.unit.extended && !d->isImplicit())
            extra.declaration(d);
        return true;
    }
    bool VisitFunctionDecl(FunctionDecl *fn) {
        if (!cpp) {
            if (fn->isInlineSpecified() && fn->getStorageClass() != SC_Static)
                r.report(fn->getLocation(), "c-8.10");
            if (!fn->hasWrittenPrototype())
                r.report(fn->getLocation(), "c-8.2");
            for (auto *p : fn->parameters())
                if (!p->getIdentifier())
                    r.report(p->getLocation(), "c-8.2");
        } else if (fn->doesThisDeclarationHaveABody() && !fn->isDefaulted() && !fn->isImplicit()) {
            for (auto *p : fn->parameters())
                if (p->getIdentifier() && !p->isReferenced() && !p->hasAttr<UnusedAttr>())
                    r.report(p->getLocation(), "cpp-0.2.2");
        }
        return true;
    }
    bool VisitVarDecl(VarDecl *v) {
        checkType(v);
        if (cpp && v->isStaticLocal() && !v->getType().isConstQualified() && !v->isConstexpr() &&
            v->getTLSKind() == VarDecl::TLS_None)
            r.report(v->getLocation(), "cpp-6.7.1");
        if (v->getType()->isIncompleteArrayType() && v->isExternallyVisible())
            r.report(v->getLocation(), cpp ? "cpp-6.0.2" : "c-8.11");
        return true;
    }
    bool VisitFieldDecl(FieldDecl *f) {
        checkType(f);
        if (f->isBitField()) {
            auto loc = f->getLocation();
            if (cpp)
                r.report(loc, "cpp-12.2.1");
            else if (f->getParent()->isUnion())
                r.report(loc, "c-6.3");
            if (f->getIdentifier() && f->getType()->isSignedIntegerType() &&
                !f->getBitWidth()->isValueDependent()) {
                auto width = f->getBitWidth()->getIntegerConstantExpr(ctx);
                if (width && *width == 1)
                    r.report(loc, cpp ? "cpp-12.2.3" : "c-6.2");
            }
        }
        if (!cpp && f->getType()->isIncompleteArrayType())
            r.report(f->getLocation(), "c-18.7");
        return true;
    }
    bool VisitRecordDecl(RecordDecl *d) {
        if (d->isUnion() && !d->isImplicit())
            r.report(d->getBeginLoc(), cpp ? "cpp-12.3.1" : "c-19.2");
        return true;
    }
    bool VisitEnumDecl(EnumDecl *d) {
        if (cpp && !d->isScoped() && d->isThisDeclarationADefinition())
            r.report(d->getBeginLoc(), "cpp-10.2.2");
        return true;
    }
    bool VisitIntegerLiteral(IntegerLiteral *e) {
        literal(e, true);
        return true;
    }
    bool VisitFloatingLiteral(FloatingLiteral *e) {
        literal(e, false);
        return true;
    }
    bool VisitIfStmt(IfStmt *s) {
        control(s->getCond(), s->getThen());
        auto *next = dyn_cast_or_null<IfStmt>(s->getElse());
        if (!next)
            body(s->getElse());
        else if (!next->getElse())
            r.report(next->getIfLoc(), cpp ? "cpp-9.4.1" : "c-15.7");
        return true;
    }
    bool VisitWhileStmt(WhileStmt *s) {
        control(s->getCond(), s->getBody());
        return true;
    }
    bool VisitDoStmt(DoStmt *s) {
        control(s->getCond(), s->getBody());
        return true;
    }
    bool VisitForStmt(ForStmt *s) {
        control(s->getCond(), s->getBody());
        return true;
    }
    bool VisitCXXForRangeStmt(CXXForRangeStmt *s) {
        body(s->getBody());
        return true;
    }
    bool VisitReturnStmt(ReturnStmt *s) {
        if (!cpp && function) {
            auto *block = dyn_cast_or_null<CompoundStmt>(function->getBody());
            if (block && !block->body_empty() && block->body_back() != s)
                r.report(s->getReturnLoc(), "c-15.5");
        }
        return true;
    }
    bool VisitAsmStmt(AsmStmt *s) {
        if (cpp)
            r.report(s->getAsmLoc(), "cpp-10.4.1");
        return true;
    }
    bool VisitConditionalOperator(ConditionalOperator *e) {
        if (!cpp)
            pointerTest(e->getCond());
        return true;
    }
    bool VisitGotoStmt(GotoStmt *s) {
        auto loc = s->getGotoLoc();
        r.report(loc, cpp ? "cpp-9.6.1" : "c-15.1");
        if (r.sm.isBeforeInTranslationUnit(s->getLabel()->getLocation(), loc))
            r.report(loc, cpp ? "cpp-9.6.3" : "c-15.2");
        return true;
    }
    bool VisitSwitchStmt(SwitchStmt *s) {
        body(s->getBody());
        auto loc = s->getSwitchLoc();
        unsigned groups = 0;
        bool def = false;
        for (auto *c = s->getSwitchCaseList(); c; c = c->getNextSwitchCase()) {
            if (!isa<SwitchCase>(c->getSubStmt()))
                ++groups;
            if (isa<DefaultStmt>(c)) {
                def = true;
                if (!cpp && c != s->getSwitchCaseList() && c->getNextSwitchCase())
                    r.report(c->getBeginLoc(), "c-16.5");
            }
        }
        if (!cpp) {
            if (!def)
                r.report(loc, "c-16.4");
            if (groups < 2)
                r.report(loc, "c-16.6");
            if (boolean(s->getCond()))
                r.report(loc, "c-16.7");
        } else {
            auto t = s->getCond()->IgnoreParenImpCasts()->getType();
            auto *et = t->getAs<EnumType>();
            bool exempt = et && !et->getDecl()->isFixed() && s->isAllEnumCasesCovered();
            if ((!def && !exempt) || groups < 2)
                r.report(loc, "cpp-9.4.2");
        }
        return true;
    }
    bool VisitBinaryOperator(BinaryOperator *op) {
        auto loc = op->getOperatorLoc();
        if (op->getOpcode() == BO_Comma)
            r.report(loc, cpp ? "cpp-8.19.1" : "c-12.3");
        if (op->isAssignmentOp()) {
            if (!discarded())
                r.report(loc, cpp ? "cpp-8.18.2" : "c-13.4");
            if (!cpp && parameter(op->getLHS()))
                r.report(loc, "c-17.8");
        }
        if (!cpp) {
            if ((op->isAdditiveOp() || op->getOpcode() == BO_AddAssign || op->getOpcode() == BO_SubAssign) &&
                (op->getLHS()->getType()->isPointerType() || op->getRHS()->getType()->isPointerType()))
                r.report(loc, "c-18.4");
            if (op->isLogicalOp()) {
                pointerTest(op->getLHS());
                pointerTest(op->getRHS());
            }
        }
        return true;
    }
    bool VisitUnaryOperator(UnaryOperator *op) {
        auto *x = op->getSubExpr();
        auto loc = op->getOperatorLoc();
        if (!cpp) {
            if (op->isIncrementDecrementOp() && parameter(x))
                r.report(loc, "c-17.8");
            if (op->getOpcode() == UO_LNot)
                pointerTest(x);
        } else {
            if (op->getOpcode() == UO_Plus)
                r.report(loc, "cpp-8.3.2");
            if (op->getOpcode() == UO_Minus && x->getType()->isUnsignedIntegerType())
                r.report(loc, "cpp-8.3.1");
        }
        return true;
    }
    bool VisitUnaryExprOrTypeTraitExpr(UnaryExprOrTypeTraitExpr *e) {
        if (!cpp && e->getKind() == UETT_SizeOf && !e->isArgumentType()) {
            auto *arg = e->getArgumentExpr();
            auto *p = parameter(arg);
            if (p && p->getOriginalType()->isArrayType())
                r.report(e->getBeginLoc(), "c-12.5");
            if (arg->HasSideEffects(ctx))
                r.report(e->getBeginLoc(), "c-13.6");
        }
        return true;
    }
    bool VisitCastExpr(CastExpr *e) {
        auto to = e->getType();
        auto *arg = e->getSubExpr()->IgnoreParens();
        auto from = arg->getType();
        auto loc = e->getBeginLoc();
        bool nullCast = e->getCastKind() == CK_NullToPointer || e->getCastKind() == CK_NullToMemberPointer;
        if (!cpp) {
            if (from->isVoidPointerType() && to->isPointerType() && to->getPointeeType()->isObjectType() &&
                !nullCast)
                r.report(loc, "c-11.5");
            if (nullCast && from->isIntegerType() && !arg->getExprLoc().isMacroID() &&
                (path.size() < 2 || !isa<InitListExpr>(path[path.size() - 2])))
                r.report(loc, "c-11.9");
        } else {
            if (nullCast && !from->isNullPtrType())
                r.report(r.sm.getExpansionLoc(arg->getExprLoc()), "cpp-7.11.1");
            if (!isa<ExplicitCastExpr>(e) || to->isVoidType())
                return true;
            auto *func = dyn_cast<CXXFunctionalCastExpr>(e);
            if (isa<CStyleCastExpr>(e) ||
                (func && !func->isListInitialization() && !isa<CXXConstructExpr>(arg) && !to->isRecordType()))
                r.report(loc, "cpp-8.2.2");
            if (isa<CXXReinterpretCastExpr>(e))
                r.report(loc, "cpp-8.2.5");
            if (e->getCastKind() == CK_PointerToIntegral)
                r.report(loc, "cpp-8.2.7");
            if (to->isPointerType() && to->getPointeeType()->isObjectType() &&
                (from->isVoidPointerType() ||
                 (e->getCastKind() == CK_IntegralToPointer &&
                  !arg->isNullPointerConstant(ctx, Expr::NPC_ValueDependentIsNotNull))))
                r.report(loc, "cpp-8.2.6");
        }
        auto dropsCV = [](QualType src, QualType dst) {
            return (src.isConstQualified() && !dst.isConstQualified()) ||
                   (src.isVolatileQualified() && !dst.isVolatileQualified());
        };
        if (auto *cast = dyn_cast<ExplicitCastExpr>(e)) {
            from = e->getSubExprAsWritten()->getType();
            if (cpp && cast->getTypeAsWritten()->isReferenceType() && dropsCV(from, to))
                r.report(loc, "cpp-8.2.3");
        }
        while (from->isPointerType() && to->isPointerType()) {
            from = from->getPointeeType();
            to = to->getPointeeType();
            if (dropsCV(from, to)) {
                r.report(loc, cpp ? "cpp-8.2.3" : "c-11.8");
                break;
            }
        }
        return true;
    }
    bool VisitCallExpr(CallExpr *e) {
        calls.add(function, e);
        if (!e->getType()->isVoidType() && !e->isTypeDependent() && !isa<CXXOperatorCallExpr>(e) &&
            discarded())
            r.report(e->getExprLoc(), cpp ? "cpp-0.1.2" : "c-17.7");
        return true;
    }
    bool VisitCXXNewExpr(CXXNewExpr *e) {
        if (!e->getNumPlacementArgs())
            memory(e->getBeginLoc());
        return true;
    }
    bool VisitCXXDeleteExpr(CXXDeleteExpr *e) {
        memory(e->getBeginLoc());
        return true;
    }
    bool VisitCXXThrowExpr(CXXThrowExpr *e) {
        if (e->getSubExpr() && e->getSubExpr()->getType()->isPointerType())
            r.report(e->getThrowLoc(), "cpp-18.1.1");
        return true;
    }
    bool VisitCXXCatchStmt(CXXCatchStmt *s) {
        if (auto *d = s->getExceptionDecl(); d && d->getType()->isRecordType())
            r.report(d->getLocation(), "cpp-18.3.2");
        return true;
    }
};
} // namespace
void checkAST(Reporter r, ASTContext &ctx) {
    Visitor(r, ctx).run();
}
} // namespace lint
