// SPDX-License-Identifier: GPL-3.0-or-later
// Additional permission under GPLv3 section 7: see LICENSING.md

#pragma once

// A minimal test harness: TEST(name) { CHECK(...); REQUIRE(...); }
// CHECK records a failure and continues; REQUIRE also leaves the test.

namespace harmless::test {

using TestFn = void (*)();

struct Registrar {
    Registrar(const char* name, TestFn fn);
};

void fail(const char* file, int line, const char* expr);

} // namespace harmless::test

#define HARMLESS_TEST_CAT2(a, b) a##b
#define HARMLESS_TEST_CAT(a, b) HARMLESS_TEST_CAT2(a, b)

#define TEST(name)                                                                  \
    static void name();                                                             \
    static const ::harmless::test::Registrar HARMLESS_TEST_CAT(name, _registrar){   \
        #name, name};                                                               \
    static void name()

#define CHECK(expr)                                                                 \
    do {                                                                            \
        if (!(expr)) {                                                              \
            ::harmless::test::fail(__FILE__, __LINE__, #expr);                      \
        }                                                                           \
    } while (0)

#define REQUIRE(expr)                                                               \
    do {                                                                            \
        if (!(expr)) {                                                              \
            ::harmless::test::fail(__FILE__, __LINE__, #expr);                      \
            return;                                                                 \
        }                                                                           \
    } while (0)
