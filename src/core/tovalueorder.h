// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include <QtCore/QByteArray>
#include <QtCore/QString>

#include <cmath>

/** The order a result grid sorts a column in.
 *
 * A sort needs one order for all the values of a column, whatever they are
 * mixed of: empty values first, then numbers by their value (a text that
 * reads as a number is one), then binary values by their bytes, then other
 * text. Comparing two values at a time by what both happen to be gives no
 * such order ("2" before "10" as numbers, "10" before "1a" and "1a" before
 * "2" as text). */
namespace toValueOrder
{
    enum Kind { Null, Number, Binary, Text };

    struct Key
    {
        Kind kind = Null;
        double number = 0;
        // whole numbers also by their exact value: a double holds 53 bits
        bool exact = false;
        qlonglong whole = 0;
        // a whole number past 64 bits: its digits without sign and leading zeros
        QString big;
        bool negative = false;
        QString text;
        QByteArray bytes;
    };

    inline Key ofWhole(qlonglong value)
    {
        Key key;
        key.kind = Number;
        key.number = double(value);
        key.exact = true;
        key.whole = value;
        return key;
    }

    inline Key ofNumber(double value)
    {
        Key key;
        if (std::isnan(value))
        {
            key.kind = Text;
            key.text = QStringLiteral("nan");
            return key;
        }
        key.kind = Number;
        key.number = value;
        return key;
    }

    inline Key ofBytes(const QByteArray &bytes)
    {
        Key key;
        key.kind = Binary;
        key.bytes = bytes;
        return key;
    }

    inline Key ofText(const QString &text)
    {
        bool ok = false;
        const qlonglong whole = text.toLongLong(&ok);
        if (ok)
            return ofWhole(whole);
        // a whole number too long for 64 bits keeps its digits: as doubles
        // such numbers are equal from the seventeenth digit on
        {
            const QString trimmed = text.trimmed();
            const bool negative = trimmed.startsWith(QLatin1Char('-'));
            qsizetype at = negative || trimmed.startsWith(QLatin1Char('+')) ? 1 : 0;
            bool digits = at < trimmed.size();
            for (qsizetype i = at; digits && i < trimmed.size(); ++i)
                digits = trimmed.at(i) >= QLatin1Char('0') && trimmed.at(i) <= QLatin1Char('9');
            if (digits)
            {
                while (at < trimmed.size() - 1 && trimmed.at(at) == QLatin1Char('0'))
                    ++at;
                Key key;
                key.kind = Number;
                key.number = trimmed.toDouble();
                key.big = trimmed.mid(at);
                key.negative = negative;
                return key;
            }
        }
        const double number = text.toDouble(&ok);
        if (ok && !std::isnan(number))
            return ofNumber(number);
        Key key;
        key.kind = Text;
        key.text = text;
        return key;
    }

    /** Negative, zero or positive as left comes before, with or after right. */
    inline int compare(const Key &left, const Key &right)
    {
        if (left.kind != right.kind)
            return left.kind < right.kind ? -1 : 1;
        switch (left.kind)
        {
            case Null:
                return 0;
            case Number:
                if (left.number != right.number)
                    return left.number < right.number ? -1 : 1;
                // Equal as doubles. Whole numbers go by their exact value: those
                // of 64 bits, then (below zero: before them) the longer ones;
                // a number with a fraction comes after the whole ones.
                {
                    const auto rank = [](const Key &key)
                    {
                        return key.exact ? 1 : key.big.isEmpty() ? 3 : key.negative ? 0 : 2;
                    };
                    if (rank(left) != rank(right))
                        return rank(left) < rank(right) ? -1 : 1;
                    if (left.exact)
                        return left.whole == right.whole ? 0 : left.whole < right.whole ? -1 : 1;
                    if (!left.big.isEmpty())
                    {
                        const int byDigits = left.big.size() != right.big.size() ? (left.big.size() < right.big.size() ? -1 : 1)
                                             : left.big < right.big ? -1 : right.big < left.big ? 1 : 0;
                        return left.negative ? -byDigits : byDigits;
                    }
                }
                return 0;
            case Binary:
                return left.bytes < right.bytes ? -1 : right.bytes < left.bytes ? 1 : 0;
            case Text:
                return left.text < right.text ? -1 : right.text < left.text ? 1 : 0;
        }
        return 0;
    }
}
