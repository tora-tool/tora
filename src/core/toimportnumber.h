// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
#pragma once

#include <QtCore/QString>
#include <QtCore/QStringList>

/** How a number is written in a text: one rule for the import window's check
 * and for the number step of an assisted import.
 */
namespace toImportNumber
{
    /** Whether sign stands in t as a thousands sign does: between groups of
     * digits only, three behind each one or two in all but the last group,
     * and none behind the decimal sign. Anywhere else it would turn 10.50
     * into 1050. The first group does not begin with 0: nobody writes a
     * thousands sign behind a lone 0, so "0,125" is a decimal, not 125.
     */
    inline bool groupedBy(const QString &t, const QString &sign, QChar decimal)
    {
        int at = 0;
        if (at < t.size() && (t.at(at) == QLatin1Char('+') || t.at(at) == QLatin1Char('-')))
            ++at;
        qsizetype end = t.indexOf(decimal, at);
        if (end < 0)
            end = t.indexOf(QLatin1Char('e'), at, Qt::CaseInsensitive);
        if (end < 0)
            end = t.size();
        if (t.indexOf(sign, end) >= 0)
            return false;
        const QStringList groups = t.mid(at, end - at).split(sign);
        for (const QString &group : groups)
            for (const QChar c : group)
                if (c < QLatin1Char('0') || c > QLatin1Char('9'))
                    return false;
        const qsizetype first = groups.first().size();
        if (first < 1 || first > 3 || groups.last().size() != 3)
            return false;
        if (groups.first().startsWith(QLatin1Char('0')))
            return false;
        bool threes = true, twos = first <= 2;
        for (qsizetype i = 1; i + 1 < groups.size(); ++i)
        {
            threes = threes && groups.at(i).size() == 3;
            twos = twos && groups.at(i).size() == 2;
        }
        return threes || twos;
    }

    /** Whether t is a lone 0, the sign, and digits: a decimal whatever the
     * number of digits ("0,125", "-0,5", "$0,750").
     */
    inline bool zeroBefore(const QString &t, QChar sign)
    {
        const qsizetype at = t.indexOf(sign);
        if (at < 1 || t.at(at - 1) != QLatin1Char('0'))
            return false;
        // nothing of a number in front of the 0
        if (at > 1 && (t.at(at - 2).isDigit() || t.at(at - 2) == QLatin1Char('.') || t.at(at - 2) == QLatin1Char(',')))
            return false;
        qsizetype digits = 0;
        for (qsizetype i = at + 1; i < t.size() && t.at(i).isDigit(); ++i)
            ++digits;
        if (digits == 0)
            return false;
        // and no other sign behind the digits
        for (qsizetype i = at + 1 + digits; i < t.size(); ++i)
            if (t.at(i).isDigit() || t.at(i) == QLatin1Char('.') || t.at(i) == QLatin1Char(','))
                return false;
        return true;
    }
}
