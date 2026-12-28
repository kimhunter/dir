// probe.cpp - static analyzer probe catalogue
//
// Every probe compiles to nothing unless PROBING=1 is defined, so normal
// builds, tests and `xcodebuild analyze` are unaffected. Keep one probe
// per checker; the expected checker tag is in the comment above each.
//
// Quick probe of a single checker (fast, bypasses xcodebuild):
//   cd /Users/kim/src/dir
//   xcrun clang++ -std=c++23 --analyze -DPROBING=1 \
//       -Xclang -analyzer-tidy-checker=bugprone-dangling-handle \
//       src/probe.cpp
//
// Through the project itself:
//   xcodebuild -project Dir.xcodeproj -scheme dir analyze \
//       GCC_PREPROCESSOR_DEFINITIONS='PROBING=1'
// (the analyzer-tidy flags live in OTHER_CPLUSPLUSFLAGS in the project)
//
// VERDICT RULE: silence means "checker not registered in this toolchain"
// ONLY IF the control probe below fires in the same run. A control that
// fires while a probe stays silent can also mean the probe's pattern is
// too conservative to match - refine the pattern before trusting it.

#if defined(PROBING)

// Several probes are deliberately UB-shaped, which the project's
// -Werror compile flags (as opposed to the analyzer) would reject:
// make_dangling_view trips -Wreturn-stack-address, and the cert-str34
// sink trips -Wunsafe-buffer-usage-in-libc-call. This file only ever
// compiles under PROBING, so silencing them here cannot hide real bugs.
#pragma clang diagnostic ignored "-Wreturn-stack-address"
#pragma clang diagnostic ignored "-Wunsafe-buffer-usage"
#pragma clang diagnostic ignored "-Wunsafe-buffer-usage-in-libc-call"

#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace dir::probing
{

// CONTROL - VERIFIED LIVE in Apple clang 21 (2026-12-28, end-to-end
// through xcodebuild analyze). If this probe goes silent, nothing in
// this file proves anything.
[[maybe_unused]] std::size_t control_bugprone_sizeof_container()
{
    std::vector<int> c(4);
    return sizeof(c); // expected: [bugprone-sizeof-container]
}

// Xcode pins this via CLANG_TIDY_BUGPRONE_ASSERT_SIDE_EFFECT.
// expected: [bugprone-assert-side-effect]
[[maybe_unused]] int probe_bugprone_assert_side_effect()
{
    static int bumps = 0;
    assert(++bumps > 0); // side effect inside assert()
    return bumps;
}

// Xcode pins this via CLANG_TIDY_BUGPRONE_INFINITE_LOOP.
[[maybe_unused]] int probe_bugprone_infinite_loop(int n)
{
    while (n > 0) // expected: [bugprone-infinite-loop] (n never changes)
        printf("tick\n");
    return n;
}

// Xcode pins this via CLANG_TIDY_BUGPRONE_MOVE_FORWARDING_REFERENCE.
void take_string(std::string&&);
template <class T> void forward_string(T&& t)
{
    take_string(std::move(t)); // expected: [bugprone-move-forwarding-reference]
}
template void forward_string(std::string&); // instantiate to trigger

// Xcode pins this via CLANG_TIDY_BUGPRONE_REDUNDANT_BRANCH_CONDITION.
// VERDICT 2026-12-28: FIRES, but only for bool operands - int-comparison
// conditions (if (a > 0 && b > 0) { if (a > 0) }) are NOT diagnosed.
[[maybe_unused]] int probe_bugprone_redundant_branch_condition(bool a, bool b)
{
    if (a && b)
    {
        if (a) // expected: [bugprone-redundant-branch-condition]
            return 1;
        return 2;
    }
    return 0;
}

// Reading a moved-from object without reinitialising it.
// VERDICT 2026-12-28: FIRES.
// expected: [bugprone-use-after-move]
[[maybe_unused]] int probe_bugprone_use_after_move()
{
    std::string s = "hello world";
    std::string moved = std::move(s);
    return static_cast<int>(moved.size() + s.size());
}

// A handle (string_view) outliving the object it refers into.
// VERDICT 2026-12-28: FIRES for a free function returning string_view
// with an implicit conversion from a temporary std::string; the lambda
// and explicit string_view(...) shapes stay silent, so do not reshape
// this probe.
std::string_view make_dangling_view()
{
    return std::string("temporary"); // handle binds to the temporary
}
[[maybe_unused]] std::size_t probe_bugprone_dangling_handle()
{
    return make_dangling_view().size(); // expected: [bugprone-dangling-handle]
}

// Ignored return value of an error-reporting C function.
// VERDICT 2026-12-28: FIRES.
// expected: [cert-err34-c]
[[maybe_unused]] void probe_cert_err34_c() { std::atoi("42"); }

// Character array passed to a string function with no room for '\0'.
// VERDICT 2026-12-28: SILENT for strlen/puts/strcmp/printf sinks -
// presumed not registered in Apple clang 21; keep for future toolchains.
// expected: [cert-str34-cpp]
[[maybe_unused]] std::size_t probe_cert_str34_cpp()
{
    char buf[3] = { 'a', 'b', 'c' }; // exactly full: never terminated
    printf("%s\n", buf);
    return std::strlen(buf);
}

// Side effect in assert (same pattern as bugprone-assert-side-effect).
// VERDICT 2026-12-28: SILENT under the cert name while the bugprone one
// fires on the identical pattern - use bugprone-assert-side-effect.
// expected: [cert-exp34-c]
[[maybe_unused]] int probe_cert_exp34_c()
{
    static int counter = 0;
    assert(++counter != 0);
    return counter;
}

// Value parameter that is only ever read - should be const&.
// VERDICT 2026-12-28: FIRES.
// expected: [performance-unnecessary-value-param]
[[maybe_unused]] std::size_t probe_performance_unnecessary_value_param(std::string text) { return text.size(); }

// std::move on a const object silently selects the copy path.
// VERDICT 2026-12-28: FIRES.
// expected: [performance-move-const-arg]
[[maybe_unused]] int probe_performance_move_const_arg()
{
    const int value = 1;
    int copy = std::move(value);
    return copy;
}

// Missing comma silently concatenates two adjacent string literals,
// shrinking the array - perfect bait for CLI option tables like ours.
// VERDICT 2026-12-28: SILENT even with 7 entries (upstream gates on a
// concatenation-size threshold) - presumed not registered.
// expected: [readability-suspicious-missing-comma]
[[maybe_unused]] const char* probe_readability_suspicious_missing_comma()
{
    static const char* flags[] = {
        "--all",
        "--human-readable",
        "--long",
        "--json",
        "--inode"
        "--group" // comma missing here
        "--colors",
    };
    return flags[4];
}

} // namespace dir::probing

#endif // PROBING
