// Always evaluate test expressions, including under NDEBUG. No production use.
#pragma once
#include <cstdio>
#include <cstdlib>
#define TEST_REQUIRE(expr) do { \
    if (!(expr)) { \
        if (std::fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #expr) < 0) { \
            std::_Exit(EXIT_FAILURE); \
        } \
        std::abort(); \
    } \
} while (0)
