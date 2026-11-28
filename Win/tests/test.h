#pragma once

// Test harness tối giản (ADR 0002): TEST_CASE, CHECK, REQUIRE.

#include <cstdio>
#include <functional>
#include <string>
#include <vector>

namespace aumtest {

struct Case {
    const char* name;
    std::function<void()> fn;
};

inline std::vector<Case>& registry() {
    static std::vector<Case> cases;
    return cases;
}

inline int& failures() {
    static int n = 0;
    return n;
}

struct Registrar {
    Registrar(const char* name, std::function<void()> fn) { registry().push_back({name, std::move(fn)}); }
};

struct RequireFailed {};

inline void report(const char* file, int line, const char* expr) {
    std::fprintf(stderr, "  FAILED %s:%d: %s\n", file, line, expr);
    ++failures();
}

std::string fixturePath(const char* relative);
std::string readFixture(const char* relative);

} // namespace aumtest

#define AUMTEST_CAT2(a, b) a##b
#define AUMTEST_CAT(a, b) AUMTEST_CAT2(a, b)

#define TEST_CASE(name)                                                                                                \
    static void AUMTEST_CAT(aumtest_fn_, __LINE__)();                                                                  \
    static ::aumtest::Registrar AUMTEST_CAT(aumtest_reg_, __LINE__)(name, &AUMTEST_CAT(aumtest_fn_, __LINE__));        \
    static void AUMTEST_CAT(aumtest_fn_, __LINE__)()

#define CHECK(expr)                                                                                                    \
    do {                                                                                                               \
        if (!(expr))                                                                                                   \
            ::aumtest::report(__FILE__, __LINE__, #expr);                                                              \
    } while (0)

#define REQUIRE(expr)                                                                                                  \
    do {                                                                                                               \
        if (!(expr)) {                                                                                                 \
            ::aumtest::report(__FILE__, __LINE__, #expr);                                                              \
            throw ::aumtest::RequireFailed{};                                                                          \
        }                                                                                                              \
    } while (0)
