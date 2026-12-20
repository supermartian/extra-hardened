#include "cache.h"
#include <algorithm>
#include <atomic>
#include <charconv>
#include <chrono>
#include <clang/Tooling/JSONCompilationDatabase.h>
#include <iostream>
#include <llvm/Config/llvm-config.h>
#include <llvm/Support/JSON.h>
#include <llvm/Support/raw_ostream.h>
#include <llvm/Support/thread.h>
#include <optional>
#include <set>
#include <sstream>
#include <string_view>
#include <thread>

namespace lint {
namespace {

using Args = std::vector<std::string>;
struct Options {
    unsigned jobs = std::max(1u, std::thread::hardware_concurrency());
    fs::path database, cache;
    std::string language;
    Args paths, flags;
    std::set<std::string> filter;
    bool json = false, stats = false, persistent = false;
    bool extended = true, listRules = false;
};

Options options(int argc, char **argv) {
    Options o;
    bool profileSet = false;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto value = [&]() -> std::string {
            if (++i >= argc)
                throw std::runtime_error("Missing value for " + a);
            return argv[i];
        };
        if (a == "--help" || a == "-h") {
            std::cout << R"(extra-harden-lint [options] [FILE|DIR ...] [-- CLANG_FLAGS ...]
  -p DIR|FILE       read compile_commands.json (optionally select paths)
  -j N              workers (default: logical CPU count)
  --language c|cpp  override file language, including .h
  --no-extended     run only MISRA checks
  --extended        include Linux kernel checks for C and MySQL checks for C++ (default)
  --rules IDS       comma-separated subset, e.g. c-15.1,cpp-9.6.1
  --list-rules      list checks enabled by the selected profile
  --cache DIR       reuse results after dependency validation
  --version         show reference editions and LLVM version
  --json            machine-readable report including statistics
  --persistent      one scan per stdin line, one JSON response per scan
  --stats           print timing and cache counts to stderr
Exit: 0 no findings in selected checks, 1 findings, 2 errors.
)";
            std::exit(0);
        } else if (a == "--version") {
            auto extra = std::count_if(rules.begin(), rules.end(),
                                       [](const auto &row) { return supplemental(row.first); });
            std::cout << "extra-harden-lint 0.3.0 (LLVM " LLVM_VERSION_STRING ")\n"
                      << "Default: " << rules.size() << " checks including " << extra
                      << " Linux kernel and MySQL checks\n"
                      << "--no-extended: " << rules.size() - extra
                      << " MISRA checks (C:2025, C++:2023 with TC1:2026)\n";
            std::exit(0);
        } else if (a == "--extended" || a == "--no-extended") {
            bool enable = a == "--extended";
            if (profileSet && o.extended != enable)
                throw std::runtime_error("Cannot combine --extended and --no-extended");
            o.extended = enable;
            profileSet = true;
        } else if (a == "--list-rules") {
            o.listRules = true;
        } else if (a == "--json")
            o.json = true;
        else if (a == "--persistent") {
            o.persistent = true;
            o.json = true;
        } else if (a == "--stats")
            o.stats = true;
        else if (a == "--cache")
            o.cache = fs::absolute(value());
        else if (a == "-p")
            o.database = fs::absolute(value());
        else if (a == "--language") {
            o.language = value();
            if (o.language != "c" && o.language != "cpp")
                throw std::runtime_error("Expected c or cpp");
        } else if (a == "-j" || a.compare(0, 2, "-j") == 0) {
            auto n = a.size() == 2 ? value() : a.substr(2);
            auto end = n.data() + n.size();
            auto result = std::from_chars(n.data(), end, o.jobs);
            if (result.ec != std::errc{} || result.ptr != end || !o.jobs || o.jobs > 1024)
                throw std::runtime_error("Invalid job count");
        } else if (a == "--rules") {
            auto ids = value();
            if (ids.empty() || ids.back() == ',')
                throw std::runtime_error("Empty rule");
            std::istringstream input(ids);
            for (std::string s; std::getline(input, s, ',');) {
                if (!rules.count(s))
                    throw std::runtime_error("Unknown rule: " + s);
                o.filter.insert(s);
            }
        } else if (a == "--") {
            o.flags.assign(argv + i + 1, argv + argc);
            break;
        } else if (a.empty() || a.front() == '-')
            throw std::runtime_error("Unknown option: " + a);
        else
            o.paths.push_back(a);
    }
    for (const auto &id : o.filter)
        if (!o.extended && supplemental(id))
            throw std::runtime_error("Rule " + id + " is disabled by --no-extended");
    if (o.listRules) {
        for (auto &[id, msg] : rules)
            if (o.extended || !supplemental(id))
                std::cout << id << "  " << msg << '\n';
        std::exit(0);
    }
    return o;
}

bool source(const fs::path &file) {
    static const std::set<std::string> exts{".c", ".C", ".cc", ".cpp", ".cxx", ".c++", ".CPP"};
    return exts.count(file.extension().string());
}
bool starts(const std::string &a, const char *prefix) {
    return a.rfind(prefix, 0) == 0;
}

// Forward only parsing options. Never run the build command, load plugins,
// expand response files, or pass output paths to the compiler.
void parseFlags(Unit &u, const Args &args, bool database) {
    static const std::set<std::string> paired = {
        "-I",        "-D",        "-U", "-isystem",    "-iquote", "-idirafter", "-include", "-imacros",
        "-isysroot", "--sysroot", "-F", "-iframework", "-target", "--target",   "-arch",    "-x"};
    static const std::set<std::string> single = {"-nostdinc",
                                                 "-nostdinc++",
                                                 "-nostdlibinc",
                                                 "-pthread",
                                                 "-ffreestanding",
                                                 "-fhosted",
                                                 "-fno-exceptions",
                                                 "-fexceptions",
                                                 "-fno-rtti",
                                                 "-frtti",
                                                 "-fshort-enums",
                                                 "-fshort-wchar",
                                                 "-fsigned-char",
                                                 "-funsigned-char",
                                                 "-fms-extensions",
                                                 "-fno-builtin",
                                                 "-m32",
                                                 "-m64",
                                                 "-fno-signed-char",
                                                 "-funsigned-bitfields",
                                                 "-fpack-struct",
                                                 "-fopenmp",
                                                 "-fblocks",
                                                 "-fno-common",
                                                 "-fno-strict-aliasing",
                                                 "-fPIC",
                                                 "-fpic",
                                                 "-fPIE",
                                                 "-fpie"};
    for (size_t i = database ? 1 : 0; i < args.size(); ++i) {
        const auto &a = args[i];
        if (a == "-Xclang" || a == "-Xpreprocessor" || starts(a, "-fplugin") || starts(a, "@") ||
            starts(a, "-include-pch") || starts(a, "-fmodule-file") || a == "-ivfsoverlay")
            throw std::runtime_error("Unsupported compiler option: " + a);
        if (paired.count(a)) {
            if (++i == args.size())
                throw std::runtime_error("Missing argument: " + a);
            if (a == "-x") {
                if (args[i] == "c++" || args[i] == "c++-header")
                    u.cpp = true;
                else if (args[i] == "c" || args[i] == "c-header")
                    u.cpp = false;
                else
                    throw std::runtime_error("Unsupported -x " + args[i]);
            } else
                u.args.insert(u.args.end(), {a, args[i]});
        } else if (single.count(a) || starts(a, "-std=") || starts(a, "-stdlib=") || starts(a, "-I") ||
                   starts(a, "-D") || starts(a, "-U") || starts(a, "-F") || starts(a, "-isystem") ||
                   starts(a, "-iquote") || starts(a, "-isysroot") || starts(a, "--sysroot=") ||
                   starts(a, "--target=") || starts(a, "-march=") || starts(a, "-mcpu=") ||
                   starts(a, "-mabi=") || starts(a, "-O") || starts(a, "-mmacosx-version-min=") ||
                   starts(a, "-fpack-struct=")) {
            u.args.push_back(a);
        } else if (database && (a == "-o" || a == "-MF" || a == "-MT" || a == "-MQ" || a == "-MJ"))
            ++i;
        else if (!database)
            throw std::runtime_error("Unsupported compiler option: " + a);
    }
}
Unit prepare(const Options &o, fs::path file, fs::path dir, const Args &args = {}) {
    if (!fs::is_regular_file(file))
        throw std::runtime_error("Missing source: " + file.string());
    Unit u{file,
           dir,
           {CLANG_BIN, "--no-default-config", "-resource-dir", RESOURCE_DIR},
           file.extension() != ".c" && file.extension() != ".h",
           o.extended};
#ifdef MAC_SDK
    u.args.insert(u.args.end(), {"-isysroot", MAC_SDK});
#endif
    parseFlags(u, args, true);
    parseFlags(u, o.flags, false);
    if (!o.language.empty())
        u.cpp = o.language == "cpp";
    if (std::none_of(u.args.begin(), u.args.end(), [](auto &arg) { return starts(arg, "-std="); }))
        u.args.push_back(u.cpp ? "-std=c++17" : "-std=c17");
    u.args.insert(u.args.end(), {"-x", u.cpp ? "c++" : "c", "-fsyntax-only", "-Wno-everything", "-Wundef",
                                 "-Wreturn-type", "-Wuninitialized", "-Wreturn-stack-address",
                                 "-Wimplicit-fallthrough", "-fno-color-diagnostics", file.string()});
    return u;
}

std::vector<Unit> inputs(const Options &o) {
    std::vector<Unit> units;
    if (!o.database.empty()) {
        auto dbpath = fs::is_directory(o.database) ? o.database / "compile_commands.json" : o.database;
        std::string error;
        auto db = clang::tooling::JSONCompilationDatabase::loadFromFile(
            dbpath.string(), error, clang::tooling::JSONCommandLineSyntax::Gnu);
        if (!db)
            throw std::runtime_error(dbpath.string() + ": " + error);
        std::set<fs::path> selected, matched;
        for (auto &p : o.paths)
            selected.insert(fs::canonical(p));
        for (auto &cmd : db->getAllCompileCommands()) {
            auto dir = (dbpath.parent_path() / cmd.Directory).lexically_normal();
            auto file = (dir / cmd.Filename).lexically_normal();
            if (!source(file) && o.language.empty())
                continue;
            bool use = selected.empty();
            if (!selected.empty()) {
                for (auto path = fs::weakly_canonical(file);; path = path.parent_path()) {
                    if (selected.count(path)) {
                        matched.insert(path);
                        use = true;
                    }
                    if (path == path.root_path())
                        break;
                }
            }
            if (use)
                units.push_back(prepare(o, file, dir, cmd.CommandLine));
        }
        for (auto &p : selected)
            if (!matched.count(p))
                throw std::runtime_error("No database entry: " + p.string());
    } else {
        std::set<fs::path> files;
        for (auto &path : o.paths) {
            auto p = fs::canonical(path);
            if (fs::is_directory(p)) {
                for (fs::recursive_directory_iterator it(p), end; it != end; ++it) {
                    auto &entry = *it;
                    if (entry.is_directory() &&
                        (entry.path().filename() == ".git" || entry.path() == o.cache))
                        it.disable_recursion_pending();
                    if (entry.is_regular_file() && source(entry.path()))
                        files.insert(entry.path());
                }
            } else {
                static const std::set<std::string> headers{".h", ".H", ".hh", ".hpp", ".hxx"};
                if (!source(p) && !headers.count(p.extension().string()) && o.language.empty())
                    throw std::runtime_error("Unknown file extension: " + p.string());
                files.insert(p);
            }
        }
        auto cwd = fs::current_path();
        for (auto &p : files)
            units.push_back(prepare(o, p, cwd));
    }
    if (units.empty())
        throw std::runtime_error("No C/C++ sources selected. See --help");
    return units;
}

int run(const Options &o) {
    using Clock = std::chrono::steady_clock;
    const auto start = Clock::now();
    auto units = inputs(o);
    std::vector<Result> results(units.size());
    if (!o.cache.empty())
        fs::create_directories(o.cache);
    std::atomic<size_t> next{0};
    auto work = [&] {
        CacheReader reader;
        for (;;) {
            auto i = next.fetch_add(1, std::memory_order_relaxed);
            if (i >= units.size())
                return;
            auto &out = results[i];
            try {
                if (o.cache.empty())
                    analyze(units[i], out, nullptr);
                else {
                    auto path = cacheFile(o.cache, units[i]);
                    if (!reader.restore(path, out)) {
                        Dependencies deps;
                        analyze(units[i], out, &deps);
                        save(path, out, deps);
                    }
                }
            } catch (const std::exception &e) {
                out.errors.push_back(units[i].file.string() + ": " + e.what());
            }
        }
    };
    unsigned jobs = std::min<size_t>(o.jobs, units.size());
    std::vector<llvm::thread> workers;
    for (unsigned i = 1; i < jobs; ++i)
        workers.emplace_back(std::optional<unsigned>{8u * 1024 * 1024}, work);
    work();
    for (auto &w : workers)
        w.join();
    std::vector<Finding> rows;
    Args errors;
    size_t hits = 0, failed = 0;
    for (auto &out : results) {
        hits += out.hit;
        failed += !out.errors.empty();
        errors.insert(errors.end(), out.errors.begin(), out.errors.end());
        for (auto &d : out.findings)
            if (o.filter.empty() || o.filter.count(d.rule))
                rows.push_back(std::move(d));
    }
    std::sort(rows.begin(), rows.end(), [](auto &a, auto &b) { return a.key() < b.key(); });
    rows.erase(std::unique(rows.begin(), rows.end(), [](auto &a, auto &b) { return a.key() == b.key(); }),
               rows.end());
    double ms = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
    const int status = failed ? 2 : !rows.empty();
    if (o.json) {
        using namespace llvm::json;
        OStream json(llvm::outs());
        json.object([&] {
            json.attribute("exit_code", status);
            json.attributeArray("diagnostics", [&] {
                for (auto &d : rows)
                    json.object([&] {
                        json.attribute("file", d.file);
                        json.attribute("line", d.line);
                        json.attribute("column", d.column);
                        json.attribute("rule", d.rule);
                        json.attribute("message", rules.at(d.rule));
                    });
            });
            json.attribute(
                "stats",
                Object{
                    {"units", units.size()}, {"jobs", jobs}, {"hits", hits}, {"failed", failed}, {"ms", ms}});
            json.attribute("errors", Array(errors));
        });
        llvm::outs() << '\n';
    } else {
        for (auto &d : rows)
            std::cout << d.file << ':' << d.line << ':' << d.column << ": [" << d.rule << "] "
                      << rules.at(d.rule) << '\n';
        for (auto &error : errors)
            std::cerr << error << '\n';
    }
    if (o.stats)
        std::cerr << units.size() << " units, " << jobs << " workers, " << hits << " cache hits, " << failed
                  << " failed, " << rows.size() << " findings, " << ms << " ms\n";
    return status;
}

int failure(const std::exception &e, bool json) {
    if (json) {
        using namespace llvm::json;
        Object stats{{"units", 0}, {"jobs", 0}, {"hits", 0}, {"failed", 0}, {"ms", 0}};
        Object error{{"exit_code", 2},
                     {"diagnostics", Array{}},
                     {"stats", std::move(stats)},
                     {"errors", Array{e.what()}}};
        llvm::outs() << Value(std::move(error)) << '\n';
    } else
        std::cerr << "extra-harden-lint: " << e.what() << '\n';
    return 2;
}
} // namespace
} // namespace lint
int main(int argc, char **argv) {
    try {
        auto o = lint::options(argc, argv);
        if (!o.persistent)
            return lint::run(o);
        int status = 0;
        for (std::string line; std::getline(std::cin, line);) {
            try {
                status = lint::run(o);
            } catch (const std::exception &e) {
                status = lint::failure(e, true);
            }
            llvm::outs().flush();
        }
        return status;
    } catch (const std::exception &e) {
        for (int i = 1; i < argc && std::string_view(argv[i]) != "--"; ++i) {
            if (std::string_view(argv[i]) == "--json" || std::string_view(argv[i]) == "--persistent")
                return lint::failure(e, true);
        }
        return lint::failure(e, false);
    }
}
