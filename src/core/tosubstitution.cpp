// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
#include "core/tosubstitution.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QRegularExpression>

#include <functional>

namespace
{
    QString tr(const char *text)
    {
        return QCoreApplication::translate("toSubstitution", text);
    }

    bool nameChar(QChar c)
    {
        return c.isLetterOrNumber() || c == QLatin1Char('_') || c == QLatin1Char('$') || c == QLatin1Char('#');
    }

    QChar closingOf(QChar open)
    {
        switch (open.unicode())
        {
            case '[': return QLatin1Char(']');
            case '{': return QLatin1Char('}');
            case '(': return QLatin1Char(')');
            case '<': return QLatin1Char('>');
            default:  return open;
        }
    }

    /** One variable found in a text */
    struct Found
    {
        int From = 0;       // of the prefix character
        int To = 0;         // behind the name, and behind the "." that ends it
        QString Name;       // in upper case
        bool Twice = false; // "&&name"
    };

    // Walks the text: comments are passed over, strings and quoted names are
    // read as text (a "--" inside one is no comment), and each variable
    // outside a comment is handed to each().
    void walk(const QString &text, QChar prefix, const std::function<void(const Found &)> &each)
    {
        const int size = text.size();
        // inside: 0 nothing, '\'' a string, '"' a quoted name, 'q' a q-string that ends with qEnd + '
        QChar inside, qEnd;
        int i = 0;
        while (i < size)
        {
            const QChar c = text.at(i);
            const QChar next = i + 1 < size ? text.at(i + 1) : QChar();
            if (inside.isNull())
            {
                if (c == QLatin1Char('-') && next == QLatin1Char('-'))
                {
                    const int end = text.indexOf(QLatin1Char('\n'), i);
                    i = end < 0 ? size : end;
                    continue;
                }
                if (c == QLatin1Char('/') && next == QLatin1Char('*'))
                {
                    const int end = text.indexOf(QLatin1String("*/"), i + 2);
                    i = end < 0 ? size : end + 2;
                    continue;
                }
                if ((c == QLatin1Char('q') || c == QLatin1Char('Q')) && next == QLatin1Char('\'') && i + 2 < size
                        && (i == 0 || !nameChar(text.at(i - 1)) || ((text.at(i - 1) == QLatin1Char('n') || text.at(i - 1) == QLatin1Char('N'))
                                                                  && (i == 1 || !nameChar(text.at(i - 2))))))
                {
                    inside = QLatin1Char('q');
                    qEnd = closingOf(text.at(i + 2));
                    i += 3;
                    continue;
                }
                if (c == QLatin1Char('\'') || c == QLatin1Char('"'))
                {
                    inside = c;
                    ++i;
                    continue;
                }
            }
            else if (inside == QLatin1Char('q'))
            {
                if (c == qEnd && next == QLatin1Char('\''))
                {
                    inside = QChar();
                    i += 2;
                    continue;
                }
            }
            else if (c == inside)
            {
                // '' inside a string is a quote of the string: leaving and entering again reads the same
                inside = QChar();
                ++i;
                continue;
            }

            if (c == prefix)
            {
                Found found;
                found.From = i;
                int at = i + 1;
                if (at < size && text.at(at) == prefix)
                {
                    found.Twice = true;
                    ++at;
                }
                const int nameFrom = at;
                while (at < size && nameChar(text.at(at)))
                    ++at;
                if (at > nameFrom)
                {
                    found.Name = text.mid(nameFrom, at - nameFrom).toUpper();
                    if (at < size && text.at(at) == QLatin1Char('.'))
                        ++at;
                    found.To = at;
                    each(found);
                    i = at;
                    continue;
                }
                // a prefix character with no name behind it is text
                i = at > i + 1 ? at : i + 1;
                continue;
            }
            ++i;
        }
    }
}

QList<toSubstitution::Wanted> toSubstitution::wanted(const QString &text, const State &state)
{
    QList<Wanted> ret;
    if (!state.On || !text.contains(state.Prefix))
        return ret;
    walk(text, state.Prefix, [&](const Found &found)
    {
        if (state.Defined.contains(found.Name))
            return;
        for (Wanted &known : ret)
            if (known.Name == found.Name)
            {
                known.Keep = known.Keep || found.Twice;
                return;
            }
        Wanted wanted;
        wanted.Name = found.Name;
        wanted.Keep = found.Twice;
        ret << wanted;
    });
    return ret;
}

QString toSubstitution::apply(const QString &text, const QMap<QString, QString> &values, State &state)
{
    if (!state.On || !text.contains(state.Prefix))
        return text;
    QString ret;
    int copied = 0;
    QMap<QString, QString> keep;
    walk(text, state.Prefix, [&](const Found &found)
    {
        QString value;
        if (state.Defined.contains(found.Name))
            value = state.Defined.value(found.Name);
        else if (values.contains(found.Name))
        {
            value = values.value(found.Name);
            if (found.Twice)
                keep.insert(found.Name, value);
        }
        else
            return;     // no value: stays as written
        ret += text.mid(copied, found.From - copied);
        ret += value;
        copied = found.To;
    });
    ret += text.mid(copied);
    for (auto it = keep.constBegin(); it != keep.constEnd(); ++it)
        state.Defined.insert(it.key(), it.value());
    return ret;
}

namespace
{
    // a value as DEFINE and ACCEPT write it: quotes around it are taken away
    QString unquoted(QString value)
    {
        value = value.trimmed();
        if (value.size() >= 2 && (value.startsWith(QLatin1Char('\'')) || value.startsWith(QLatin1Char('"'))) && value.endsWith(value.at(0)))
            value = value.mid(1, value.size() - 2);
        return value;
    }
}

toSubstitution::Command toSubstitution::command(const QString &line, State &state)
{
    Command ret;
    QString text = line.trimmed();
    while (text.endsWith(QLatin1Char(';')))
        text.chop(1);
    text = text.trimmed();
    const QRegularExpression::PatternOptions any = QRegularExpression::CaseInsensitiveOption;

    // SET DEFINE ON | OFF | c, SET SCAN ON | OFF
    static const QRegularExpression set("^SET\\s+(DEFINE|DEF|SCAN)\\s+(\\S+)$", any);
    QRegularExpressionMatch match = set.match(text);
    if (match.hasMatch())
    {
        const QString what = match.captured(2);
        const bool scan = match.captured(1).compare(QLatin1String("SCAN"), Qt::CaseInsensitive) == 0;
        if (what.compare(QLatin1String("ON"), Qt::CaseInsensitive) == 0)
        {
            state.On = true;
            ret.Message = tr("Substitution variables are on: \"%1name\" asks for a value").arg(state.Prefix);
        }
        else if (what.compare(QLatin1String("OFF"), Qt::CaseInsensitive) == 0)
        {
            state.On = false;
            ret.Message = tr("Substitution variables are off: \"%1\" is sent as it is written").arg(state.Prefix);
        }
        else if (!scan && unquoted(what).size() == 1 && !unquoted(what).at(0).isLetterOrNumber() && !unquoted(what).at(0).isSpace())
        {
            state.Prefix = unquoted(what).at(0);
            state.On = true;
            ret.Message = tr("Substitution variables now start with \"%1\"").arg(state.Prefix);
        }
        else
            ret.Message = tr("SET %1 takes ON, OFF%2").arg(match.captured(1).toUpper(), scan ? QString() : tr(" or one character that is no letter or digit"));
        ret.What = Command::Done;
        return ret;
    }

    // DEFINE, DEFINE name, DEFINE name = value
    static const QRegularExpression define("^DEF(?:INE)?(?:\\s+([^\\s=]+)\\s*(?:=\\s*(.*))?)?$", any | QRegularExpression::DotMatchesEverythingOption);
    match = define.match(text);
    if (match.hasMatch())
    {
        ret.What = Command::Done;
        const QString name = match.captured(1).toUpper();
        if (name.isEmpty())
        {
            if (state.Defined.isEmpty())
                ret.Message = tr("No substitution variable has a value");
            else
            {
                QStringList lines;
                for (auto it = state.Defined.constBegin(); it != state.Defined.constEnd(); ++it)
                    lines << QString("DEFINE %1 = \"%2\"").arg(it.key(), it.value());
                ret.Message = lines.join(QLatin1Char('\n'));
            }
        }
        else if (match.capturedStart(2) < 0)
            ret.Message = state.Defined.contains(name) ? QString("DEFINE %1 = \"%2\"").arg(name, state.Defined.value(name))
                          : tr("Substitution variable %1 has no value").arg(name);
        else
        {
            state.Defined.insert(name, unquoted(match.captured(2)));
            ret.Message = tr("Substitution variable %1 is \"%2\"").arg(name, state.Defined.value(name));
        }
        return ret;
    }

    // UNDEFINE name ...
    static const QRegularExpression undefine("^UNDEF(?:INE)?\\s+(.+)$", any);
    match = undefine.match(text);
    if (match.hasMatch())
    {
        ret.What = Command::Done;
        QStringList gone, unknown;
        const QStringList names = match.captured(1).split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
        for (const QString &each : names)
            (state.Defined.remove(each.toUpper()) ? gone : unknown) << each.toUpper();
        QStringList said;
        if (!gone.isEmpty())
            said << tr("Substitution variable without a value now: %1").arg(gone.join(QLatin1String(", ")));
        if (!unknown.isEmpty())
            said << tr("Had no value: %1").arg(unknown.join(QLatin1String(", ")));
        ret.Message = said.join(QLatin1String(". "));
        return ret;
    }

    // ACCEPT name [NUMBER | CHAR | DATE] [FORMAT f] [DEFAULT d] [PROMPT text | NOPROMPT] [HIDE]
    static const QRegularExpression accept("^ACC(?:EPT)?\\s+(\\S+)(.*)$", any | QRegularExpression::DotMatchesEverythingOption);
    match = accept.match(text);
    if (match.hasMatch())
    {
        ret.What = Command::Ask;
        ret.Name = match.captured(1).toUpper();
        const QString rest = match.captured(2);
        static const QRegularExpression word("\\G\\s*(?:'((?:[^']|'')*)'|\"([^\"]*)\"|(\\S+))");
        QStringList words;
        QList<bool> quoted;
        int at = 0;
        for (QRegularExpressionMatch w = word.match(rest, at); w.hasMatch(); w = word.match(rest, at))
        {
            const bool q = w.capturedStart(3) < 0;
            words << (w.capturedStart(1) >= 0 ? w.captured(1).replace(QLatin1String("''"), QLatin1String("'")) : q ? w.captured(2) : w.captured(3));
            quoted << q;
            at = w.capturedEnd();
        }
        for (int i = 0; i < words.size(); ++i)
        {
            const QString key = quoted.at(i) ? QString() : words.at(i).toUpper();
            if (key == QLatin1String("HIDE"))
                ret.Hide = true;
            else if ((key == QLatin1String("DEFAULT") || key == QLatin1String("DEF")) && i + 1 < words.size())
                ret.Default = words.at(++i);
            else if ((key == QLatin1String("FORMAT") || key == QLatin1String("FOR")) && i + 1 < words.size())
                ++i;
            else if (key == QLatin1String("PROMPT") || key == QLatin1String("PROMP"))
            {
                // an unquoted prompt runs to the end of the line, less a HIDE behind it
                if (i + 1 < words.size() && quoted.at(i + 1))
                    ret.Prompt = words.at(++i);
                else
                {
                    QStringList tail = words.mid(i + 1);
                    if (!tail.isEmpty() && tail.last().toUpper() == QLatin1String("HIDE"))
                    {
                        ret.Hide = true;
                        tail.removeLast();
                    }
                    ret.Prompt = tail.join(QLatin1Char(' '));
                    i = words.size();
                }
            }
        }
        if (ret.Prompt.isEmpty())
            ret.Prompt = tr("Value for %1").arg(ret.Name);
        return ret;
    }
    return ret;
}

void toSubstitution::accepted(const QString &name, const QString &value, State &state)
{
    state.Defined.insert(name.toUpper(), value);
}
