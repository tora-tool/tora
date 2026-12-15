// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// The retry and cleanup rules of trotl's LOB calls (trotl_lobretry.h), run
// with made-up OCI results.

#include "trotl_lobretry.h"

#include <iostream>
#include <stdexcept>

namespace
{
int failures = 0;

void check(bool ok, const char *what)
{
    if (!ok)
    {
        std::cout << "FAILED: " << what << "\n";
        ++failures;
    }
}

struct Run
{
    int calls = 0, pauses = 0, result = 0;
};

// failing: how many calls fail first (-1: all); code: the error they report; diagnostic: whether it can be read
Run run(int failing, int code, bool diagnostic = true, int failure = -1)
{
    Run r;
    r.result = trotl::lobretry::whileBusy(3127,
        [&]() { ++r.calls; return failing < 0 || r.calls <= failing ? failure : 0; },
        [&](int &out) { out = code; return diagnostic; },
        [&]() { ++r.pauses; });
    return r;
}
}

int main()
{
    using namespace trotl::lobretry;

    Run r = run(0, 0);
    check(r.calls == 1 && r.pauses == 0 && r.result == 0, "a call that succeeds is made once");

    r = run(3, 3127);
    check(r.calls == 4 && r.pauses == 3 && r.result == 0, "a busy session is waited for");

    r = run(-1, 3127);
    check(r.calls == Tries && r.pauses == Tries - 1 && r.result == -1, "a session that stays busy is given up after the limit, with the failure returned");

    r = run(-1, 3113);
    check(r.calls == 1 && r.pauses == 0 && r.result == -1, "another error is returned at once");

    r = run(-1, 3127, false);
    check(r.calls == 1 && r.pauses == 0 && r.result == -1, "a failure whose error code cannot be read is returned at once");

    r = run(1, 3127, true, 1);
    check(r.calls == 1 && r.result == 1, "success with information is success");

    // cleanup in a destructor: nothing escapes, and the descriptor is freed whatever fails before it
    {
        int freed = 0, temporary = 0;
        release([]() -> bool { throw std::runtime_error("the session is gone"); }, [&]() { ++temporary; }, [&]() { ++freed; });
        check(freed == 1 && temporary == 0, "release: the check for a temporary LOB fails, the descriptor is still freed");
        freed = 0;
        release([]() { return true; }, []() { throw 1; }, [&]() { ++freed; });
        check(freed == 1, "release: freeing the temporary LOB fails, the descriptor is still freed");
        release([]() { return true; }, []() {}, []() { throw 1; });
        check(true, "release: freeing the descriptor fails, nothing escapes");
        freed = 0;
        release([]() { return false; }, [&]() { ++temporary; }, [&]() { ++freed; });
        check(freed == 1 && temporary == 0, "release: a LOB that is not temporary is not freed as one");
    }

    if (failures)
        std::cout << failures << " check(s) failed\n";
    else
        std::cout << "lob retry: ok\n";
    return failures ? 1 : 0;
}
