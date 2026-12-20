#include "cache.h"
#include <llvm/ADT/StringExtras.h>
#include <llvm/ADT/StringMap.h>
#include <llvm/Config/llvm-config.h>
#include <llvm/Support/FileSystem.h>
#include <llvm/Support/JSON.h>
#include <llvm/Support/MemoryBuffer.h>
#include <llvm/Support/SHA256.h>
#include <llvm/Support/raw_ostream.h>
#include <sys/stat.h>

namespace lint {
namespace {
std::string digest(llvm::StringRef data) {
    llvm::SHA256 h;
    h.update(data);
    return llvm::toHex(h.final());
}
std::string environment() {
    auto binary = llvm::sys::fs::getMainExecutable(nullptr, reinterpret_cast<void *>(&environment));
    std::string s = "cache-1/" LLVM_VERSION_STRING "/" + signature(binary);
    for (auto name : {"CPATH", "CPLUS_INCLUDE_PATH", "C_INCLUDE_PATH", "SDKROOT", "MACOSX_DEPLOYMENT_TARGET",
                      "GCC_EXEC_PREFIX", "COMPILER_PATH", "SOURCE_DATE_EPOCH", "DEVELOPER_DIR", "PATH"}) {
        if (auto *value = std::getenv(name)) {
            s.push_back('\0');
            s += name;
            s += '=';
            s += value;
        }
    }
    return s;
}
} // namespace

std::string signature(const std::string &path) {
    struct stat st{};
    if (::stat(path.c_str(), &st) != 0)
        return errno == ENOENT || errno == ENOTDIR ? "-" : "";
    auto stamp = std::to_string(st.st_dev) + ":" + std::to_string(st.st_ino);
    // Specific lookup failures are tracked separately. Unrelated edits in
    // the same directory should not invalidate every translation unit.
    if (S_ISDIR(st.st_mode))
        return "d" + stamp;
    if (!S_ISREG(st.st_mode))
        return "";
#ifdef __APPLE__
    auto mt = st.st_mtimespec, ct = st.st_ctimespec;
#else
    auto mt = st.st_mtim, ct = st.st_ctim;
#endif
    return stamp + ":" + std::to_string(st.st_size) + ":" + std::to_string(mt.tv_sec) + ":" +
           std::to_string(mt.tv_nsec) + ":" + std::to_string(ct.tv_sec) + ":" + std::to_string(ct.tv_nsec);
}

fs::path cacheFile(const fs::path &dir, const Unit &unit) {
    static const std::string env = environment();
    std::string key = env + (unit.extended ? "/extended" : "/misra") + '\0' + unit.directory.string();
    for (auto &arg : unit.args) {
        key.push_back('\0');
        key += arg;
    }
    return dir / (digest(key) + ".json");
}

bool CacheReader::restore(const fs::path &path, Result &out) {
    auto file = llvm::MemoryBuffer::getFile(path.string(), false, false);
    if (!file)
        return false;
    auto text = (*file)->getBuffer();
    if (text.size() < 65 || text.take_front(64) != digest(text.drop_front(65)))
        return false;
    auto doc = llvm::json::parse(text.drop_front(65));
    if (!doc) {
        llvm::consumeError(doc.takeError());
        return false;
    }
    auto *root = doc->getAsObject();
    if (!root)
        return false;
    auto *deps = root->getObject("deps");
    auto *rows = root->getArray("findings");
    if (!deps || deps->empty() || !rows || root->getString("key") != path.filename().string())
        return false;
    for (auto &kv : *deps) {
        auto saved = kv.second.getAsString();
        auto [it, added] = stamps.try_emplace(llvm::StringRef(kv.first));
        if (added)
            it->second = signature(kv.first.str());
        if (!saved || saved->empty() || *saved != it->second)
            return false;
    }
    std::vector<Finding> findings;
    for (auto &row : *rows) {
        auto *a = row.getAsArray();
        if (!a || a->size() != 4)
            return false;
        auto name = (*a)[0].getAsString(), rule = (*a)[3].getAsString();
        auto line = (*a)[1].getAsInteger(), col = (*a)[2].getAsInteger();
        if (!name || !rule || !line || !col || !rules.count(rule->str()))
            return false;
        findings.push_back({name->str(), unsigned(*line), unsigned(*col), rule->str()});
    }
    out.findings = std::move(findings);
    out.hit = true;
    return true;
}

void save(const fs::path &path, const Result &out, const Dependencies &deps) {
    if (!out.errors.empty() || !out.cacheable || deps.empty())
        return;
    llvm::json::Object files;
    for (auto &[name, stamp] : deps) {
        if (stamp.empty())
            return;
        files[name] = stamp;
    }
    llvm::json::Array rows;
    for (auto &d : out.findings)
        rows.emplace_back(llvm::json::Array{d.file, d.line, d.column, d.rule});
    std::string body;
    llvm::raw_string_ostream stream(body);
    stream << llvm::json::Value(llvm::json::Object{
        {"deps", std::move(files)}, {"key", path.filename().string()}, {"findings", std::move(rows)}});
    llvm::SmallString<256> temp;
    int fd;
    auto ec = llvm::sys::fs::createUniqueFile(path.string() + ".tmp-%%%%%%", fd, temp);
    if (ec)
        throw std::system_error(ec, "create cache entry");
    llvm::raw_fd_ostream output(fd, true);
    output << digest(body) << '\n' << body;
    output.close();
    ec = output.error();
    output.clear_error();
    if (!ec)
        ec = llvm::sys::fs::rename(temp, path.string());
    if (ec) {
        llvm::sys::fs::remove(temp);
        throw std::system_error(ec, "write cache entry");
    }
}
} // namespace lint
