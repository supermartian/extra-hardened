#include "extra.h"
#include <clang/AST/ASTConsumer.h>
#include <clang/Basic/SourceManager.h>
#include <clang/Frontend/CompilerInstance.h>
#include <clang/Frontend/FrontendAction.h>
#include <clang/Lex/PPCallbacks.h>
#include <clang/Lex/Preprocessor.h>
#include <clang/Tooling/Tooling.h>
#include <llvm/Support/VirtualFileSystem.h>

using namespace clang;
namespace lint {
bool Reporter::user(SourceLocation loc) const {
    if (!loc.isValid())
        return false;
    auto physical = sm.getExpansionLoc(loc);
    return (sm.isWrittenInMainFile(physical) ||
            (!sm.isInSystemHeader(physical) && sm.getFileEntryRefForID(sm.getFileID(physical)))) &&
           !sm.isInSystemMacro(loc);
}
void Reporter::report(SourceLocation loc, const char *id) const {
    if (!user(loc))
        return;
    loc = sm.getExpansionLoc(loc);
    auto name = sm.getFilename(loc);
    if (name.empty())
        return;
    auto path = unit.directory / name.str();
    result.findings.push_back({path.lexically_normal().string(), sm.getSpellingLineNumber(loc),
                               sm.getSpellingColumnNumber(loc), id});
}

namespace {
// Observe actual Clang lookups, including failed probes for __has_include
// and files that could shadow a header later in the include search path.
class TrackingFS final : public llvm::vfs::ProxyFileSystem {
    Dependencies &deps;
    fs::path cwd;
    void record(const llvm::Twine &name) {
        auto path = (cwd / name.str()).string();
        auto [it, added] = deps.try_emplace(path);
        if (added)
            it->second = signature(path);
    }

  public:
    TrackingFS(llvm::IntrusiveRefCntPtr<llvm::vfs::FileSystem> base, Dependencies &deps, fs::path cwd)
        : ProxyFileSystem(std::move(base)), deps(deps), cwd(std::move(cwd)) {}
    llvm::ErrorOr<llvm::vfs::Status> status(const llvm::Twine &path) override {
        record(path);
        return ProxyFileSystem::status(path);
    }
    llvm::ErrorOr<std::unique_ptr<llvm::vfs::File>> openFileForRead(const llvm::Twine &path) override {
        record(path);
        return ProxyFileSystem::openFileForRead(path);
    }
#if LLVM_VERSION_MAJOR >= 19
    bool exists(const llvm::Twine &path) override {
        record(path);
        return ProxyFileSystem::exists(path);
    }
#endif
};

class Directives final : public PPCallbacks {
    Reporter r;

  public:
    explicit Directives(Reporter r) : r(r) {}
    void MacroDefined(const Token &name, const MacroDirective *def) override {
        auto loc = name.getLocation();
        if (!r.user(loc))
            return;
        auto *info = def->getMacroInfo();
        if (r.unit.extended && !r.cpp())
            kernelMacro(r, name, *info);
        if (r.cpp() && info->isFunctionLike())
            r.report(loc, "cpp-19.0.2");
        for (auto &token : info->tokens()) {
            if (token.isOneOf(tok::hash, tok::hashhash)) {
                r.report(token.getLocation(), r.cpp() ? "cpp-19.3.1" : "c-20.10");
                break;
            }
        }
    }
    void MacroUndefined(const Token &name, const MacroDefinition &md, const MacroDirective *) override {
        auto loc = name.getLocation();
        if (!r.cpp())
            r.report(loc, "c-20.5");
        else if (!md || !r.sm.isWrittenInSameFile(loc, md.getMacroInfo()->getDefinitionLoc()))
            r.report(loc, "cpp-19.0.4");
    }
    void MacroExpands(const Token &name, const MacroDefinition &, SourceRange, const MacroArgs *) override {
        auto id = name.getIdentifierInfo()->getName();
        if (r.unit.extended && !r.cpp()) {
            if (id == "BUG" || id == "BUG_ON")
                r.report(name.getLocation(), "linux-bug");
            // Fortified libc headers can replace the call with a compiler builtin.
            if (id == "strcpy" || id == "strncpy" || id == "strlcpy")
                r.report(name.getLocation(), "linux-string-copy");
        }
        if (r.cpp() && id == "offsetof")
            r.report(name.getLocation(), "cpp-21.2.4");
        if (id == "__TIME__" || id == "__DATE__" || id == "__TIMESTAMP__")
            r.result.cacheable = false;
    }
    void PragmaDirective(SourceLocation loc, PragmaIntroducerKind) override {
        if (r.cpp())
            r.report(loc, "cpp-19.6.1");
    }
    void InclusionDirective(SourceLocation loc, const Token &, StringRef name, bool, CharSourceRange,
                            OptionalFileEntryRef, StringRef, StringRef, const Module *,
#if LLVM_VERSION_MAJOR >= 19
                            bool,
#endif
                            SrcMgr::CharacteristicKind) override {
        if (!r.user(loc))
            return;
        if (r.cpp()) {
            if (r.unit.extended) {
                StringRef rest = name;
                while (!rest.empty()) {
                    auto [part, tail] = rest.split('/');
                    if (part == "." || part == "..") {
                        r.report(loc, "mysql-include-path");
                        break;
                    }
                    rest = tail;
                }
            }
            if (name == "csetjmp" || name == "setjmp.h")
                r.report(loc, "cpp-21.10.2");
        } else if (name == "stdarg.h")
            r.report(loc, "c-17.1");
        else if (name == "setjmp.h")
            r.report(loc, "c-21.4");
        else if (name == "signal.h")
            r.report(loc, "c-21.5");
        else if (name == "tgmath.h")
            r.report(loc, "c-21.11");
        else if (name == "fenv.h")
            r.report(loc, "c-21.12");
    }
};

class Consumer final : public ASTConsumer {
    Reporter r;

  public:
    explicit Consumer(Reporter r) : r(r) {}
    void HandleTranslationUnit(ASTContext &ctx) override {
        if (!ctx.getDiagnostics().hasErrorOccurred())
            checkAST(r, ctx);
    }
};
class Action final : public ASTFrontendAction {
    const Unit &unit;
    Result &result;

  public:
    Action(const Unit &unit, Result &result) : unit(unit), result(result) {}
    std::unique_ptr<ASTConsumer> CreateASTConsumer(CompilerInstance &ci, StringRef) override {
        Reporter r{unit, result, ci.getSourceManager()};
        ci.getPreprocessor().addPPCallbacks(std::make_unique<Directives>(r));
        if (unit.extended)
            installLayout(r, ci.getPreprocessor());
        return std::make_unique<Consumer>(r);
    }
};
class Messages final : public DiagnosticConsumer {
    const Unit &unit;
    Result &result;

  public:
    Messages(const Unit &unit, Result &result) : unit(unit), result(result) {}
    void HandleDiagnostic(DiagnosticsEngine::Level level, const Diagnostic &info) override {

        auto loc = info.getLocation();
        if (level >= DiagnosticsEngine::Error) {
            llvm::SmallString<256> msg;
            info.FormatDiagnostic(msg);
            auto origin = loc.isValid() && info.hasSourceManager()
                              ? loc.printToString(info.getSourceManager())
                              : unit.file.string();
            result.errors.push_back(origin + ": " + msg.str().str());
        } else if (level == DiagnosticsEngine::Warning && loc.isValid() && info.hasSourceManager()) {
            auto group = info.getDiags()->getDiagnosticIDs()->getWarningOptionForDiag(info.getID());
            Reporter r{unit, result, info.getSourceManager()};
            if (group == "undef")
                r.report(loc, unit.cpp ? "cpp-19.1.3" : "c-20.9");
            if (group == "uninitialized" || group == "sometimes-uninitialized")
                r.report(loc, unit.cpp ? "cpp-11.6.2" : "c-9.1");
            if (group == "return-stack-address")
                r.report(loc, unit.cpp ? "cpp-6.8.2" : "c-18.6");
            if (group == "implicit-fallthrough")
                r.report(loc, unit.cpp ? "cpp-9.4.2" : "c-16.3");
            if (group == "return-type")
                r.report(loc, unit.cpp ? "cpp-9.6.5" : "c-17.4");
        }
    }
};
} // namespace

void analyze(const Unit &unit, Result &out, Dependencies *deps) {
    llvm::IntrusiveRefCntPtr<llvm::vfs::FileSystem> vfs(llvm::vfs::createPhysicalFileSystem().release());
    if (auto ec = vfs->setCurrentWorkingDirectory(unit.directory.string())) {
        out.errors.push_back(unit.directory.string() + ": " + ec.message());
        return;
    }
    if (deps)
        vfs = llvm::makeIntrusiveRefCnt<TrackingFS>(vfs, *deps, unit.directory);
    auto files = llvm::makeIntrusiveRefCnt<FileManager>(FileSystemOptions{}, vfs);
    Messages messages(unit, out);
    tooling::ToolInvocation invocation(unit.args, std::make_unique<Action>(unit, out), files.get());
    invocation.setDiagnosticConsumer(&messages);
    if (!invocation.run() && out.errors.empty())
        out.errors.push_back(unit.file.string() + ": Clang failed");
}
} // namespace lint
