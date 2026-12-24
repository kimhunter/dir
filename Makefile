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

.PHONY: all clean test run buildc analyze-static format

# Default target
all: $(EXECUTABLE)

# Link the executable
$(EXECUTABLE): $(OBJS)
	$(CXX) $(CXXFLAGS) -o $@ $^

# Compile each .cpp to .o
src/%.o: src/%.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@

format:
	xcrun clang-format -i src/*.*pp

# Run tests
# test: $(EXECUTABLE)
# 	./$(EXECUTABLE) --unittest--

# Run the program
run: $(EXECUTABLE)
	./$(EXECUTABLE)

# Clean build artifacts
clean:
	rm -f $(OBJS) $(EXECUTABLE)

# ============================================================================
# STATIC ANALYSIS TARGET (Clang Static Analyzer)
# ============================================================================
analyze-static:
	@echo "Running Clang Static Analyzer..."
	@for src in $(SRCS); do \
	    echo "Analyzing $$src..."; \
	    $(CXX) $(CXXFLAGS) --analyze "$$src"; \
	done
