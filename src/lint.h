#pragma once
#include <filesystem>
#include <map>
#include <string>
#include <tuple>
#include <vector>

namespace lint {
namespace fs = std::filesystem;
struct Finding {
    std::string file;
    unsigned line, column;
    std::string rule;
    auto key() const { return std::tie(file, line, column, rule); }
};
struct Unit {
    fs::path file, directory;
    std::vector<std::string> args;
    bool cpp;
    bool extended;
};
struct Result {
    std::vector<Finding> findings;
    std::vector<std::string> errors;
    bool hit = false;
    bool cacheable = true;
};
using Dependencies = std::map<std::string, std::string>;
extern const std::map<std::string, std::string> rules;
bool supplemental(const std::string &id);
void analyze(const Unit &, Result &, Dependencies *);
std::string signature(const std::string &path);
fs::path cacheFile(const fs::path &dir, const Unit &unit);
void save(const fs::path &, const Result &, const Dependencies &);
} // namespace lint
