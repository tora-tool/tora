// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// The rows of a script's query written as text.

#include "core/toscriptoutput.h"

#include <cstdio>

static int failures = 0;

static void check(bool ok, const char *what, const QString &got = QString())
{
    if (!ok)
    {
        failures++;
        std::printf("FAIL %s\n%s\n", what, got.toUtf8().constData());
    }
}

int main()
{
    using namespace toScriptOutput;
    QString text = table({ "NAME", "N" }, { { "one", "1" }, { "twenty", "20" } }, { false, true });
    check(text == "NAME    N\n------ --\none     1\ntwenty 20\n", "names to the left, numbers to the right", text);

    text = table({ "A", "B" }, {});
    check(text == "A B\n- -\n", "no rows: the headings and their dashes", text);

    text = table({ "A", "LONGER" }, { { "x", "y" } });
    check(text == "A LONGER\n- ------\nx y\n", "the last column is not filled out with spaces", text);

    text = table({ "T" }, { { "two\nlines\tand a tab" } });
    check(text == "T\n-------------------\ntwo lines and a tab\n", "a line break in a value does not break the table", text);

    const QString wide(100, QLatin1Char('w'));
    check(cell(wide).size() == MostWidth && cell(wide).endsWith(QChar(0x2026)), "a long value is cut, with an ellipsis");
    check(cell("short") == "short", "a short one is left");

    text = table({ "A", "B", "C" }, { { "1" } });
    check(text == "A B C\n- - -\n1   \n", "a row with fewer values than columns", text);

    check(table({}, { { "x" } }).isEmpty(), "no columns: nothing");
    check(counted(0, false) == "no rows selected" && counted(1, false) == "1 row selected." && counted(12, false) == "12 rows selected.", "the count");
    check(counted(500, true).contains("500") && counted(500, true).contains("more"), "not all rows read: said so");

    if (failures == 0)
        std::printf("scriptoutput: all checks passed\n");
    return failures == 0 ? 0 : 1;
}
