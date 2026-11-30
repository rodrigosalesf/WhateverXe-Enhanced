// Always evaluate test expressions, including under NDEBUG. No production use.
#pragma once
#include <cstdio>
#include <cstdlib>
#define TEST_REQUIRE(expr) do { \
    if (!(expr)) { \
        std::fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #expr); \
        std::abort(); \
    } \
} while (0)
