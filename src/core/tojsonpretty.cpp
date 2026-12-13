// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
#include "core/tojsonpretty.h"

#include <QtCore/QCoreApplication>

namespace
{
    QString tr(const char *text)
    {
        return QCoreApplication::translate("toJsonPretty", text);
    }

    struct Layout
    {
        const QString &In;
        QString Out;
        qsizetype At = 0;
        QString Problem;
        static const int Deepest = 500;

        explicit Layout(const QString &in) : In(in)
        {
            Out.reserve(in.size() + in.size() / 4);
        }

        bool fail(const QString &what)
        {
            if (Problem.isEmpty())
                Problem = tr("%1 at character %2").arg(what).arg(At + 1);
            return false;
        }

        void space()
        {
            while (At < In.size())
            {
                const ushort c = In.at(At).unicode();
                if (c == ' ' || c == '\t' || c == '\n' || c == '\r')
                    ++At;
                else
                    break;
            }
        }

        void line(int depth)
        {
            Out += QLatin1Char('\n');
            Out += QString(depth * 2, QLatin1Char(' '));
        }

        // a string, copied as it is written
        bool string()
        {
            const qsizetype from = At;
            ++At;   // the opening quote
            while (At < In.size())
            {
                const ushort c = In.at(At).unicode();
                if (c == '\\')
                {
                    if (At + 1 >= In.size())
                        break;
                    At += 2;
                }
                else if (c == '"')
                {
                    ++At;
                    Out += QStringView(In).mid(from, At - from);
                    return true;
                }
                else if (c < 0x20)
                    return fail(tr("A control character in a string"));
                else
                    ++At;
            }
            return fail(tr("A string without its end"));
        }

        // a number, true, false or null, copied as it is written
        bool word()
        {
            const qsizetype from = At;
            while (At < In.size())
            {
                const ushort c = In.at(At).unicode();
                if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '-' || c == '+' || c == '.')
                    ++At;
                else
                    break;
            }
            const QStringView text = QStringView(In).mid(from, At - from);
            if (text.isEmpty())
                return fail(tr("A value is missing"));
            if (text != QLatin1String("true") && text != QLatin1String("false") && text != QLatin1String("null"))
            {
                // a number: [-] digits [. digits] [e [+-] digits]
                qsizetype i = 0;
                const auto digits = [&]()
                {
                    const qsizetype start = i;
                    while (i < text.size() && text.at(i).unicode() >= '0' && text.at(i).unicode() <= '9')
                        ++i;
                    return i > start;
                };
                if (i < text.size() && text.at(i) == QLatin1Char('-'))
                    ++i;
                bool good = digits();
                if (good && i < text.size() && text.at(i) == QLatin1Char('.'))
                {
                    ++i;
                    good = digits();
                }
                if (good && i < text.size() && (text.at(i) == QLatin1Char('e') || text.at(i) == QLatin1Char('E')))
                {
                    ++i;
                    if (i < text.size() && (text.at(i) == QLatin1Char('+') || text.at(i) == QLatin1Char('-')))
                        ++i;
                    good = digits();
                }
                if (!good || i != text.size())
                {
                    At = from;
                    return fail(tr("\"%1\" is no JSON value").arg(text.left(30).toString()));
                }
            }
            Out += text;
            return true;
        }

        bool value(int depth)
        {
            if (depth > Deepest)
                return fail(tr("Nested deeper than %1").arg(Deepest));
            space();
            if (At >= In.size())
                return fail(tr("A value is missing"));
            const ushort c = In.at(At).unicode();
            if (c == '"')
                return string();
            if (c != '{' && c != '[')
                return word();

            const bool object = c == '{';
            const QChar closing = object ? QLatin1Char('}') : QLatin1Char(']');
            Out += In.at(At++);
            space();
            if (At < In.size() && In.at(At) == closing)
            {
                // an empty one stays on its line
                Out += In.at(At++);
                return true;
            }
            for (;;)
            {
                line(depth + 1);
                space();
                if (object)
                {
                    if (At >= In.size() || In.at(At) != QLatin1Char('"'))
                        return fail(tr("The name of a member is missing"));
                    if (!string())
                        return false;
                    space();
                    if (At >= In.size() || In.at(At) != QLatin1Char(':'))
                        return fail(tr("A colon is missing after the name of a member"));
                    ++At;
                    Out += QLatin1String(": ");
                }
                if (!value(depth + 1))
                    return false;
                space();
                if (At >= In.size())
                    return fail(object ? tr("An object without its end") : tr("An array without its end"));
                if (In.at(At) == QLatin1Char(','))
                {
                    Out += In.at(At++);
                    continue;
                }
                if (In.at(At) == closing)
                {
                    line(depth);
                    Out += In.at(At++);
                    return true;
                }
                return fail(tr("A comma or the end is missing"));
            }
        }
    };
}

bool toJsonPretty::looksLike(const QString &text)
{
    qsizetype first = 0, last = text.size() - 1;
    while (first <= last && text.at(first).isSpace())
        ++first;
    while (last > first && text.at(last).isSpace())
        --last;
    if (first >= last)
        return false;
    const QChar a = text.at(first), b = text.at(last);
    return (a == QLatin1Char('{') && b == QLatin1Char('}')) || (a == QLatin1Char('[') && b == QLatin1Char(']'));
}

bool toJsonPretty::format(const QString &text, QString &out, QString *why)
{
    if (text.size() > Most)
    {
        if (why)
            *why = tr("Longer than %1 characters").arg(Most);
        return false;
    }
    if (!looksLike(text))
    {
        if (why)
            *why = tr("Not a JSON object or array");
        return false;
    }
    Layout layout(text);
    bool good = layout.value(0);
    if (good)
    {
        layout.space();
        if (layout.At != text.size())
            good = layout.fail(tr("Text after the end of the value"));
    }
    if (!good)
    {
        if (why)
            *why = layout.Problem;
        return false;
    }
    out = layout.Out;
    return true;
}
