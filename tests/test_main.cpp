// SPDX-License-Identifier: GPL-3.0-or-later
// Additional permission under GPLv3 section 7: see LICENSING.md

#include "test.h"

#include <climits>
#include <cstdio>
#include <cstring>
#include <vector>

// Legacy code assumes this. ARM64 Linux and Android need -fsigned-char for it
// (porting-hazards.md, "Data model").
static_assert(CHAR_MIN < 0, "plain char must be signed: build with harmless::options");

namespace harmless::test {
namespace {

struct Test {
    const char* name;
    TestFn fn;
};

std::vector<Test>& registry()
{
    static std::vector<Test> tests;
    return tests;
}

int failures_in_current = 0;

} // namespace

Registrar::Registrar(const char* name, TestFn fn) { registry().push_back({name, fn}); }

void fail(const char* file, int line, const char* expr)
{
    std::fprintf(stderr, "%s:%d: check failed: %s\n", file, line, expr);
    ++failures_in_current;
}

} // namespace harmless::test

// Usage: harmless_tests [substring]  runs the tests whose names contain it.
int main(int argc, char** argv)
{
    using namespace harmless::test;
    const char* filter = argc > 1 ? argv[1] : "";
    int run = 0;
    int failed = 0;
    for (const Test& t : registry()) {
        if (std::strstr(t.name, filter) == nullptr) {
            continue;
        }
        failures_in_current = 0;
        t.fn();
        ++run;
        if (failures_in_current != 0) {
            ++failed;
            std::fprintf(stderr, "FAIL %s\n", t.name);
        }
    }
    std::printf("%d tests, %d failed\n", run, failed);
    return failed == 0 && run > 0 ? 0 : 1;
}
