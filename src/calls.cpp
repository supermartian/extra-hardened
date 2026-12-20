#include "calls.h"
#include <clang/AST/DeclCXX.h>
#include <clang/Basic/SourceManager.h>
#include <llvm/ADT/StringSwitch.h>

using namespace clang;
namespace lint {
unsigned Calls::node(const FunctionDecl *f) {
    auto entry = index.try_emplace(f->getCanonicalDecl(), graph.size());
    if (entry.second)
        graph.emplace_back();
    return entry.first->second;
}

void Calls::add(const FunctionDecl *caller, const CallExpr *call) {
    auto *fn = call->getDirectCallee();
    if (!fn)
        return;
    auto loc = call->getExprLoc();
    if (r.sm.isInSystemHeader(fn->getLocation()) || fn->getBuiltinID()) {
        if (!fn->getIdentifier())
            return;
        auto name = fn->getName();
        if (auto *method = dyn_cast<CXXMethodDecl>(fn)) {
            auto *owner = method->getParent();
            if (name == "release" && owner->getIdentifier() && owner->getName() == "unique_ptr" &&
                owner->isInStdNamespace())
                r.report(loc, "cpp-21.6.2");
            return;
        }
        if (fn->isInStdNamespace() &&
            (name == "make_unique" || name == "make_shared" || name == "allocate_shared"))
            r.report(loc, "cpp-21.6.1");
        else if (fn->isExternC() || fn->getDeclContext()->isTranslationUnit() ||
                 (fn->isInStdNamespace() && name == "terminate"))
            library(name, loc);
    } else if (caller) {
        auto from = node(caller), to = node(fn);
        graph[from].calls.push_back({to, loc});
        graph[to].callers.push_back(from);
    }
}

// Iterative Kosaraju. One finding at each call site on a cycle, including self-edges.
void Calls::cycles() {
    std::vector<unsigned> order, stack, component(graph.size());
    std::vector<std::pair<unsigned, size_t>> work;
    for (unsigned i = 0; i < graph.size(); ++i) {
        if (component[i])
            continue;
        component[i] = 1;
        work.emplace_back(i, 0);
        while (!work.empty()) {
            auto &[v, next] = work.back();
            if (next == graph[v].calls.size()) {
                order.push_back(v);
                work.pop_back();
                continue;
            }
            auto to = graph[v].calls[next++].to;
            if (!component[to]) {
                component[to] = 1;
                work.emplace_back(to, 0);
            }
        }
    }
    unsigned group = 1;
    for (auto it = order.rbegin(); it != order.rend(); ++it) {
        if (component[*it] != 1)
            continue;
        component[*it] = ++group;
        stack.push_back(*it);
        while (!stack.empty()) {
            unsigned v = stack.back();
            stack.pop_back();
            for (auto from : graph[v].callers)
                if (component[from] == 1) {
                    component[from] = group;
                    stack.push_back(from);
                }
        }
    }
    for (unsigned i = 0; i < graph.size(); ++i)
        for (auto edge : graph[i].calls)
            if (component[i] == component[edge.to])
                r.report(edge.loc, r.cpp() ? "cpp-8.2.10" : "c-17.2");
}

void Calls::library(StringRef name, SourceLocation loc) {
    auto cpp = r.cpp();
    auto io = cpp ? "cpp-30.0.1" : "c-21.6";
    auto mem = cpp ? "cpp-21.6.1" : "c-21.3";
    auto term = cpp ? "cpp-18.5.2" : "c-21.8";
    auto id = llvm::StringSwitch<const char *>(name)
                  .Case("malloc", mem)
                  .Case("free", mem)
                  .Case("calloc", mem)
                  .Case("realloc", mem)
                  .Case("aligned_alloc", mem)
                  .Case("atof", cpp ? "cpp-21.2.1" : "c-21.7")
                  .Case("atoi", cpp ? "cpp-21.2.1" : "c-21.7")
                  .Case("atol", cpp ? "cpp-21.2.1" : "c-21.7")
                  .Case("atoll", cpp ? "cpp-21.2.1" : "c-21.7")
                  .Case("exit", term)
                  .Case("_Exit", term)
                  .Case("abort", term)
                  .Case("quick_exit", term)
                  .Case("system", cpp ? "cpp-21.2.3" : "c-21.21")
                  .Case("printf", io)
                  .Case("fprintf", io)
                  .Case("sprintf", io)
                  .Case("snprintf", io)
                  .Case("vprintf", io)
                  .Case("vfprintf", io)
                  .Case("vsprintf", io)
                  .Case("vsnprintf", io)
                  .Case("scanf", io)
                  .Case("sscanf", io)
                  .Case("fscanf", io)
                  .Case("vfscanf", io)
                  .Case("vscanf", io)
                  .Case("vsscanf", io)
                  .Case("fopen", io)
                  .Case("fclose", io)
                  .Case("fread", io)
                  .Case("fwrite", io)
                  .Case("fflush", io)
                  .Case("freopen", io)
                  .Case("getc", io)
                  .Case("getchar", io)
                  .Case("fgetc", io)
                  .Case("fgets", io)
                  .Case("gets", io)
                  .Case("ungetc", io)
                  .Case("putc", io)
                  .Case("putchar", io)
                  .Case("puts", io)
                  .Case("fputc", io)
                  .Case("fputs", io)
                  .Case("perror", io)
                  .Case("fgetpos", io)
                  .Case("fsetpos", io)
                  .Case("fseek", io)
                  .Case("ftell", io)
                  .Case("rewind", io)
                  .Case("feof", io)
                  .Case("ferror", io)
                  .Case("clearerr", io)
                  .Case("tmpfile", io)
                  .Case("tmpnam", io)
                  .Case("setvbuf", io)
                  .Case("setbuf", io)
                  .Case("rename", io)
                  .Case("remove", io)
                  .Case("wprintf", io)
                  .Case("fwprintf", io)
                  .Case("swprintf", io)
                  .Case("vwprintf", io)
                  .Case("vfwprintf", io)
                  .Case("vswprintf", io)
                  .Case("wscanf", io)
                  .Case("fwscanf", io)
                  .Case("swscanf", io)
                  .Case("vwscanf", io)
                  .Case("vfwscanf", io)
                  .Case("vswscanf", io)
                  .Case("fgetwc", io)
                  .Case("fgetws", io)
                  .Case("getwc", io)
                  .Case("getwchar", io)
                  .Case("ungetwc", io)
                  .Case("fputwc", io)
                  .Case("fputws", io)
                  .Case("putwc", io)
                  .Case("putwchar", io)
                  .Case("fwide", io)
                  .Default(nullptr);
    if (!id && !cpp)
        id = llvm::StringSwitch<const char *>(name)
                 .Case("bsearch", "c-21.9")
                 .Case("qsort", "c-21.9")
                 .Case("rand", "c-21.24")
                 .Case("srand", "c-21.24")
                 .Case("time", "c-21.10")
                 .Case("clock", "c-21.10")
                 .Case("difftime", "c-21.10")
                 .Case("mktime", "c-21.10")
                 .Case("timespec_get", "c-21.10")
                 .Case("asctime", "c-21.10")
                 .Case("ctime", "c-21.10")
                 .Case("gmtime", "c-21.10")
                 .Case("localtime", "c-21.10")
                 .Case("strftime", "c-21.10")
                 .Case("wcsftime", "c-21.10")
                 .Default(nullptr);
    if (!id && cpp)
        id = llvm::StringSwitch<const char *>(name)
                 .Case("terminate", term)
                 .Case("memcpy", "cpp-24.5.2")
                 .Case("memmove", "cpp-24.5.2")
                 .Case("memcmp", "cpp-24.5.2")
                 .Case("setlocale", "cpp-25.5.1")
                 .Case("isalnum", "cpp-24.5.1")
                 .Case("isalpha", "cpp-24.5.1")
                 .Case("isblank", "cpp-24.5.1")
                 .Case("iscntrl", "cpp-24.5.1")
                 .Case("isdigit", "cpp-24.5.1")
                 .Case("isgraph", "cpp-24.5.1")
                 .Case("islower", "cpp-24.5.1")
                 .Case("isprint", "cpp-24.5.1")
                 .Case("ispunct", "cpp-24.5.1")
                 .Case("isspace", "cpp-24.5.1")
                 .Case("isupper", "cpp-24.5.1")
                 .Case("isxdigit", "cpp-24.5.1")
                 .Case("toupper", "cpp-24.5.1")
                 .Case("tolower", "cpp-24.5.1")
                 .Case("iswalnum", "cpp-24.5.1")
                 .Case("iswalpha", "cpp-24.5.1")
                 .Case("iswblank", "cpp-24.5.1")
                 .Case("iswcntrl", "cpp-24.5.1")
                 .Case("iswdigit", "cpp-24.5.1")
                 .Case("iswgraph", "cpp-24.5.1")
                 .Case("iswlower", "cpp-24.5.1")
                 .Case("iswprint", "cpp-24.5.1")
                 .Case("iswpunct", "cpp-24.5.1")
                 .Case("iswspace", "cpp-24.5.1")
                 .Case("iswupper", "cpp-24.5.1")
                 .Case("iswxdigit", "cpp-24.5.1")
                 .Case("towupper", "cpp-24.5.1")
                 .Case("towlower", "cpp-24.5.1")
                 .Default(nullptr);
    if (id)
        r.report(loc, id);
    if (cpp && id == mem)
        r.report(loc, "cpp-21.6.2");
}
} // namespace lint
