LLVM_CONFIG ?= $(shell command -v llvm-config || ls -1d /opt/homebrew/opt/llvm/bin/llvm-config /usr/local/opt/llvm/bin/llvm-config /usr/lib/llvm-*/bin/llvm-config 2>/dev/null | tail -1)
ifeq ($(strip $(LLVM_CONFIG)),)
$(error Missing LLVM development tools. See README.md or set LLVM_CONFIG)
endif
BIN := $(shell $(LLVM_CONFIG) --bindir)
INC := $(shell $(LLVM_CONFIG) --includedir)
LIB := $(shell $(LLVM_CONFIG) --libdir)
LLVM_LIBS := $(shell $(LLVM_CONFIG) --libs --system-libs --link-shared)
ifeq ($(origin CXX),default)
CXX := $(BIN)/clang++
endif
CPPFLAGS += -isystem $(INC) -DCLANG_BIN='"$(BIN)/clang"' -DRESOURCE_DIR='"$(shell $(BIN)/clang -print-resource-dir)"'
ifeq ($(shell uname -s),Darwin)
CPPFLAGS += -DMAC_SDK='"$(shell xcrun --show-sdk-path)"'
endif
CXXFLAGS ?= -O3 -DNDEBUG
FLAGS = -std=c++17 -Wall -Wextra -Wpedantic -pthread -MMD -MP
OBJECTS := $(patsubst src/%.cpp,build/%.o,$(wildcard src/*.cpp))
ASAN_OBJECTS := $(patsubst build/%.o,build/asan/%.o,$(OBJECTS))
ASAN_FLAGS := -O1 -g -fno-omit-frame-pointer -fsanitize=address
LINT_FLAGS ?= --stats
.PHONY: all test lint asan-test bench clean skill-dist dist
all: extra-harden-lint
extra-harden-lint: $(OBJECTS)
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -pthread -o $@ $^ -L$(LIB) -Wl,-rpath,$(LIB) -lclang-cpp $(LLVM_LIBS)
build/%.o: src/%.cpp Makefile
	@mkdir -p build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(FLAGS) -c $< -o $@
test: extra-harden-lint
	python3 -m unittest discover -s tests -p 'test_*.py'
lint: extra-harden-lint
	./extra-harden-lint $(LINT_FLAGS) src -- $(CPPFLAGS) $(CXXFLAGS) -std=c++17 -pthread

# Keep instrumented objects, dependency files and the test binary out of the release build.
build/asan/%.o: src/%.cpp Makefile
	@mkdir -p build/asan
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(ASAN_FLAGS) $(FLAGS) -c $< -o $@
build/asan/extra-harden-lint: $(ASAN_OBJECTS)
	$(CXX) $(CXXFLAGS) $(LDFLAGS) $(ASAN_FLAGS) -pthread -o $@ $^ -L$(LIB) -Wl,-rpath,$(LIB) -lclang-cpp $(LLVM_LIBS)
asan-test: build/asan/extra-harden-lint
	EXTRA_HARDEN_LINT_BIN="$<" ASAN_OPTIONS="$${ASAN_OPTIONS:+$$ASAN_OPTIONS:}exitcode=86" \
	  python3 -m unittest discover -s tests -p 'test_*.py'
bench: extra-harden-lint
	python3 bench/run.py
skill-dist:
	python3 tools/package_skill.py
dist: skill-dist
	COPYFILE_DISABLE=1 tar -czf extra-harden-lint-src.tar.gz \
	  LICENSE README.md RULES.md PERF.md Makefile .gitignore .clang-format .github/workflows/test.yml \
	  src/*.h src/*.cpp bench/run.py tests/test_*.py tests/fixtures/*.c tests/fixtures/*.cpp \
	  .agents/skills skills/*/SKILL.md skills/*/agents/openai.yaml skills/*/references/*.md tools/package_skill.py
clean:
	rm -f extra-harden-lint $(OBJECTS) $(OBJECTS:.o=.d)
	rm -f build/asan/extra-harden-lint $(ASAN_OBJECTS) $(ASAN_OBJECTS:.o=.d)
-include $(OBJECTS:.o=.d) $(ASAN_OBJECTS:.o=.d)
