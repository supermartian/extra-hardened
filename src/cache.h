#pragma once
#include "lint.h"
#include <llvm/ADT/StringMap.h>

namespace lint {
// One reader per worker per scan. Never carry stat results across requests.
class CacheReader {
    llvm::StringMap<std::string> stamps;

  public:
    bool restore(const fs::path &, Result &);
};
} // namespace lint
