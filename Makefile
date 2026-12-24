# Makefile  using clang++

# Compiler and flags
CXX := clang++
CXXWARN := -Wall -Wextra -Werror \
           -Winvalid-offsetof \
           -Werror=incompatible-pointer-types \
           -Werror=return-type \
           -Wunreachable-code \
           -Wswitch \
           -Winfinite-recursion \
           -Wrange-loop-analysis \
           -Wdeprecated-declarations

CXXFLAGS := -std=c++23 \
             -O3 \
             -fdiagnostics-show-note-include-stack \
             -fmacro-backtrace-limit=0 \
             -fstrict-aliasing \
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

.PHONY: all clean test run buildc analyze-static format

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

# ============================================================================
# STATIC ANALYSIS TARGET (Clang Static Analyzer)
# ============================================================================
analyze-static:
	@echo "Running Clang Static Analyzer..."
	@for src in $(SRCS); do \
	    echo "Analyzing $$src..."; \
	    $(CXX) $(CXXFLAGS) --analyze "$$src"; \
	done
