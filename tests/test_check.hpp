// Always evaluate test expressions, including under NDEBUG. No production use.
#pragma once
#include <cstdio>
#include <cstdlib>

namespace TestCheck {
[[noreturn]] inline void fail(const char *file, int line, const char *expression) {
    static_cast<void>(std::fprintf(stderr, "%s:%d: check failed: %s\n", file, line, expression));
    std::abort();
}
}

#define TEST_REQUIRE(expr) \
    ((expr) ? static_cast<void>(0) : ::TestCheck::fail(__FILE__, __LINE__, #expr))
