# Makefile  using clang++

# Compiler and flags
CXX := clang++
# Kept in sync with Dir.xcodeproj (CLANG_WARN_* / GCC_WARN_* build settings).
# Objective-C-only warnings (objc-isa-usage, objc-root-class, objc-literal-conversion,
# objc-implicit-retain-self, duplicate-method-match, undeclared-selector,
# quoted-include-in-framework-header, completion-handler) and C-only
# missing-prototypes/strict-prototypes are omitted: this target is pure C++.
CXXWARN := -Wall \
           -Wextra \
           -Werror \
           -Warray-bounds \
           -Warray-bounds-pointer-arithmetic \
           -Wassign-enum \
           -Watomic-implicit-seq-cst \
           -Wbool-conversion \
           -Wbuiltin-memcpy-chk-size \
           -Wcomma \
           -Wconditional-uninitialized \
           -Wconstant-conversion \
           -Wconversion \
           -Wdeprecated-declarations \
           -Wdocumentation \
           -Wempty-body \
           -Wenum-conversion \
           -Werror=incompatible-pointer-types \
           -Werror=return-type \
           -Werror=sign-conversion \
           -Wfloat-conversion \
           -Wformat-nonliteral \
           -Wimplicit-fallthrough \
           -Winfinite-recursion \
           -Wint-conversion \
           -Winvalid-offsetof \
           -Wmissing-braces \
           -Wmove \
           -Wnewline-eof \
           -Wno-gcc-compat \
           -Wno-missing-field-initializers \
           -Wno-missing-prototypes \
           -Wno-unused-label \
           -Wno-unused-parameter \
           -Wnon-literal-null-conversion \
           -Wnon-virtual-dtor \
           -Woverloaded-virtual \
           -Wparentheses \
           -Wrange-loop-analysis \
           -Wshadow \
           -Wshorten-64-to-32 \
           -Wsign-compare \
           -Wsizeof-array-div \
           -Wsizeof-pointer-div \
           -Wsuspicious-memaccess \
           -Wswitch \
           -Wuninitialized \
           -Wunknown-pragmas \
           -Wunreachable-code \
           -Wunsafe-buffer-usage \
           -Wno-exit-time-destructors

CXXFLAGS := -std=c++23 \
             -O3 \
             -fdiagnostics-show-note-include-stack \
             -fmacro-backtrace-limit=0 \
             -fstrict-aliasing \
             -fsafe-buffer-usage-suggestions \
             $(CXXWARN)

# Source files and objects
SRCS := $(wildcard src/*.cpp)
OBJS := $(SRCS:.cpp=.o)

# Executable name
EXECUTABLE := dir 

# Tests: every test/*.cpp is linked with all src objects except main.o (which defines main())
TEST_SRCS := $(wildcard test/*.cpp)
TEST_OBJS := $(TEST_SRCS:.cpp=.o)
LIB_OBJS := $(filter-out src/main.o,$(OBJS))
TEST_RUNNER := test_runner

# Header dependency tracking (-MMD writes .d files) so header edits trigger rebuilds
DEPS := $(OBJS:.o=.d) $(TEST_OBJS:.o=.d)

.PHONY: all clean test run buildc analyze-static format coverage coverage-html

# Default target
all: $(EXECUTABLE)

# Link the executable
$(EXECUTABLE): $(OBJS)
	$(CXX) $(CXXFLAGS) -o $@ $^

# Compile each .cpp to .o
src/%.o: src/%.cpp
	$(CXX) $(CXXFLAGS) -MMD -MP -c $< -o $@

test/%.o: test/%.cpp
	$(CXX) $(CXXFLAGS) -Isrc -MMD -MP -c $< -o $@

-include $(DEPS)

format:
	xcrun clang-format -i src/*.*pp test/*.*pp
	xcrun xcprojformatter --update Dir.xcodeproj

# Build and run tests (optional filter: make test FILTER=formatter)
$(TEST_RUNNER): $(TEST_OBJS) $(LIB_OBJS)
	$(CXX) $(CXXFLAGS) -o $@ $^

test: $(TEST_RUNNER)
	./$(TEST_RUNNER) $(FILTER)

# Run the program
run: $(EXECUTABLE)
	./$(EXECUTABLE)

# Clean build artifacts
clean:
	rm -f $(OBJS) $(EXECUTABLE) $(TEST_OBJS) $(TEST_RUNNER) $(DEPS)
	rm -rf $(COV_DIR)

# ============================================================================
# COVERAGE (llvm-cov). Uses a separate object tree so dir/test_runner stay uninstrumented.
#   make coverage                 terminal report for src/
#   make coverage FILTER=name     only tests whose name contains "name"
#   make coverage-html            HTML report in cov/html (opens it)
# ============================================================================
COV_DIR := cov
COV_FLAGS := -fprofile-instr-generate -fcoverage-mapping -O0 -g
COV_CXXFLAGS := $(filter-out -O3,$(CXXFLAGS)) $(COV_FLAGS)
COV_LIB_OBJS := $(patsubst src/%.o,$(COV_DIR)/src/%.o,$(LIB_OBJS))
COV_TEST_OBJS := $(patsubst test/%.o,$(COV_DIR)/test/%.o,$(TEST_OBJS))
COV_RUNNER := $(COV_DIR)/test_runner
# Report only src/, excluding test code, SDK headers, main.cpp (not linked into tests) and
# terminal.hpp (needs a real /dev/tty; only its ansi:: constants are used)
COV_IGNORE := -ignore-filename-regex='(/test/|/Applications/|/Library/Developer/|src/main\.cpp|src/terminal\.hpp)'
COV_PROFDATA := $(COV_DIR)/test.profdata
# Narrow console report: drop region/branch columns, then keep only file, lines, missed lines, cover
COV_NARROW := -show-region-summary=false -show-branch-summary=false

-include $(COV_LIB_OBJS:.o=.d) $(COV_TEST_OBJS:.o=.d)

$(COV_DIR)/src/%.o: src/%.cpp
	@mkdir -p $(@D)
	$(CXX) $(COV_CXXFLAGS) -MMD -MP -c $< -o $@

$(COV_DIR)/test/%.o: test/%.cpp
	@mkdir -p $(@D)
	$(CXX) $(COV_CXXFLAGS) -Isrc -MMD -MP -c $< -o $@

$(COV_RUNNER): $(COV_TEST_OBJS) $(COV_LIB_OBJS)
	$(CXX) $(COV_CXXFLAGS) -o $@ $^

$(COV_PROFDATA): $(COV_RUNNER)
	rm -f $(COV_DIR)/*.profraw
	LLVM_PROFILE_FILE=$(COV_DIR)/test-%p.profraw ./$(COV_RUNNER) $(FILTER)
	xcrun llvm-profdata merge -sparse $(COV_DIR)/*.profraw -o $@

# .PHONY-style: always rerun the tests so the numbers are fresh
coverage:
	@rm -f $(COV_PROFDATA)
	@$(MAKE) --no-print-directory $(COV_PROFDATA) FILTER="$(FILTER)"
	@xcrun llvm-cov report ./$(COV_RUNNER) -instr-profile=$(COV_PROFDATA) $(COV_IGNORE) $(COV_NARROW)

coverage-html:
	@rm -f $(COV_PROFDATA)
	@$(MAKE) --no-print-directory $(COV_PROFDATA) FILTER="$(FILTER)"
	xcrun llvm-cov show ./$(COV_RUNNER) -instr-profile=$(COV_PROFDATA) $(COV_IGNORE) \
	    -format=html -output-dir=$(COV_DIR)/html -show-line-counts-or-regions
	@[ -n "$(NO_OPEN)" ] || open $(COV_DIR)/html/index.html

# ============================================================================
# STATIC ANALYSIS TARGET (Clang Static Analyzer)
# ============================================================================
analyze-static:
	@echo "Running Clang Static Analyzer..."
	@for src in $(SRCS); do \
	    echo "Analyzing $$src..."; \
	    $(CXX) $(CXXFLAGS) --analyze "$$src"; \
	done
