// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// The order a grid sorts a column in is one order: for any three values,
// whatever they are mixed of.

#include "core/tovalueorder.h"

#include <QtCore/QList>
#include <QtCore/QStringList>

#include <algorithm>
#include <cstdio>

using namespace toValueOrder;

static int failures = 0;

static void check(bool ok, const char *what)
{
    if (!ok)
    {
        std::fprintf(stderr, "FAIL: %s\n", what);
        ++failures;
    }
}

static int sign(int n)
{
    return n < 0 ? -1 : n > 0 ? 1 : 0;
}

int main()
{
    QList<Key> keys;
    QStringList names;
    const auto add = [&](const QString &name, const Key &key)
    {
        names << name;
        keys << key;
    };
    add("null", Key());
    add("null again", Key());
    for (const char *text : { "2", "10", "1a", "2", "", " ", "abc", "ABC", "-3", "2.5", "2.0", "1e3", "nan", "inf", "-inf", "0x10",
                              "9007199254740992", "9007199254740993", "9007199254740993.0", "99999999999999999999", "010", "+2",
                              "18446744073709551615", "18446744073709551614", "9223372036854775807", "9223372036854775808",
                              "-9223372036854775808", "-9223372036854775809", "-99999999999999999999", "99999999999999999999.5",
                              "00018446744073709551615", "123456789012345678901234567890", "123456789012345678901234567891" })
        add(QString("text %1").arg(text), ofText(QString::fromLatin1(text)));
    add("whole 2", ofWhole(2));
    add("whole 9007199254740993", ofWhole(Q_INT64_C(9007199254740993)));
    add("whole 9007199254740992", ofWhole(Q_INT64_C(9007199254740992)));
    add("double 2", ofNumber(2.0));
    add("double 2.5", ofNumber(2.5));
    add("double nan", ofNumber(std::nan("")));
    add("bytes 00", ofBytes(QByteArray("\0", 1)));
    add("bytes 41", ofBytes(QByteArray("A")));
    add("bytes empty", ofBytes(QByteArray()));

    const int n = int(keys.size());
    bool reflexive = true, antisymmetric = true, transitive = true;
    for (int a = 0; a < n; a++)
    {
        reflexive = reflexive && compare(keys.at(a), keys.at(a)) == 0;
        for (int b = 0; b < n; b++)
        {
            const int ab = sign(compare(keys.at(a), keys.at(b)));
            antisymmetric = antisymmetric && ab == -sign(compare(keys.at(b), keys.at(a)));
            for (int c = 0; c < n; c++)
            {
                const int bc = sign(compare(keys.at(b), keys.at(c))), ac = sign(compare(keys.at(a), keys.at(c)));
                // a <= b and b <= c give a <= c; strictly when either is strict
                if (ab <= 0 && bc <= 0 && !(ac <= 0 && (ac < 0 || (ab == 0 && bc == 0))))
                {
                    if (transitive)
                        std::fprintf(stderr, "  %s, %s, %s: %d %d %d\n", qPrintable(names.at(a)), qPrintable(names.at(b)),
                                     qPrintable(names.at(c)), ab, bc, ac);
                    transitive = false;
                }
            }
        }
    }
    check(reflexive, "a value is with itself");
    check(antisymmetric, "before one way is after the other way");
    check(transitive, "the order holds over any three values");

    // what the grid shows for a column of numbers and codes, whatever order they came in
    const auto sorted = [](QStringList texts)
    {
        std::stable_sort(texts.begin(), texts.end(), [](const QString &l, const QString &r) { return compare(ofText(l), ofText(r)) < 0; });
        return texts.join(' ');
    };
    check(sorted({ "2", "10", "1a" }) == "2 10 1a", "numbers by value, then codes");
    check(sorted({ "1a", "10", "2" }) == "2 10 1a", "the same from another order of arrival");
    check(sorted({ "10", "1a", "2" }) == "2 10 1a", "and from a third");
    check(compare(Key(), ofText("")) < 0 && compare(Key(), ofWhole(-5)) < 0, "empty values first");
    check(compare(ofText("9007199254740992"), ofText("9007199254740993")) < 0, "whole numbers past what a double holds");
    check(compare(ofText("18446744073709551614"), ofText("18446744073709551615")) < 0
          && compare(ofText("18446744073709551615"), ofText("18446744073709551614")) > 0, "whole numbers past 64 bits, either way round");
    check(sorted({ "18446744073709551615", "18446744073709551614", "9223372036854775808", "9223372036854775807" })
          == "9223372036854775807 9223372036854775808 18446744073709551614 18446744073709551615", "across the end of the signed range");
    check(sorted({ "-9223372036854775808", "-9223372036854775809", "-99999999999999999999" })
          == "-99999999999999999999 -9223372036854775809 -9223372036854775808", "and below zero");
    check(compare(ofText("00018446744073709551615"), ofText("18446744073709551615")) == 0, "leading zeros change nothing");
    check(compare(ofText("123456789012345678901234567890"), ofText("123456789012345678901234567891")) < 0, "thirty digits");
    check(compare(ofWhole(2), ofText("2")) == 0 && compare(ofText("2.0"), ofNumber(2.0)) == 0, "a number is the same number as text");
    check(compare(ofBytes("A"), ofText("A")) < 0 && compare(ofWhole(7), ofBytes("A")) < 0, "numbers, then binary, then text");

    if (failures == 0)
        std::printf("value order: ok\n");
    return failures == 0 ? 0 : 1;
}
