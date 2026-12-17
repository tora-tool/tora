// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// The cutter of scripts beside the scanner released in 4.0.0-alpha.12
// (tests/reference): every file given is cut by both, and the first
// place where they part is printed for each.
//
//   scriptsplitcompare oracle|mysql|postgres run|execute|blank|bare file...
//
// run: as Run Script cuts; execute: as the statement at the cursor is
// found, blank lines no ends; blank: the same with blank lines as ends;
// bare: the text without its comments and with its texts emptied, which
// differs wherever the two read a text, a name or a comment differently.
// The status is 1 when a file differs.
// MySQL files are cut in each of the four readings of the session's mode.

#include "parsing/toscriptsplit.h"
#include "reference/toscriptsplitreference.h"

#include <QtCore/QFile>
#include <QtCore/QRegularExpression>
#include <QtCore/QStringDecoder>
#include <QtCore/QTextStream>

namespace
{
    QString shown(QString text)
    {
        text.replace('\n', "\\n");
        return text.size() > 160 ? text.left(120) + " ... " + text.right(36) : text;
    }
}

int main(int argc, char **argv)
{
    QTextStream out(stdout);
    if (argc < 4)
    {
        out << "usage: scriptsplitcompare oracle|mysql|postgres run|execute|blank|bare file...\n";
        return 2;
    }
    const QString name = argv[1], how = argv[2];
    const toScriptSplit::Dialect dialect = name == "mysql" ? toScriptSplit::MySql : name == "postgres" ? toScriptSplit::Postgres : toScriptSplit::Oracle;
    const auto old = toScriptSplitReference::Dialect(int(dialect));
    int files = 0, differ = 0;
    qsizetype statements = 0;
    for (int arg = 3; arg < argc; ++arg)
    {
        QFile file(argv[arg]);
        if (!file.open(QIODevice::ReadOnly))
            continue;
        const QByteArray bytes = file.readAll();
        QStringDecoder utf8(QStringDecoder::Utf8);
        QString text = utf8.decode(bytes);
        if (utf8.hasError())
            text = QString::fromLatin1(bytes);
        ++files;
        bool parted = false;
        for (int modes = 0; modes < (dialect == toScriptSplit::MySql ? 4 : 1) && !parted; ++modes)
        {
            QList<toScriptSplit::Statement> now;
            QList<toScriptSplitReference::Statement> before;
            if (how == "bare")
            {
                for (int executable = 0; executable < 2 && !parted; ++executable)
                {
                    // a text with doubled quotes was several empty texts, and the letter before a text stood outside it
                    static const QRegularExpression texts("(?:\\b(?:[NBXE]|U&))?(?:'')+", QRegularExpression::CaseInsensitiveOption);
                    const QString is = toScriptSplit::bare(text, dialect, executable, modes).replace(texts, "''");
                    const QString was = toScriptSplitReference::bare(text, old, executable, modes).replace(texts, "''");
                    ++statements;
                    if (is == was)
                        continue;
                    parted = true;
                    qsizetype at = 0;
                    while (at < is.size() && at < was.size() && is.at(at) == was.at(at))
                        ++at;
                    out << "DIFFERS " << argv[arg] << " modes " << modes << " executable " << executable << " at " << at << "\n"
                        << "  before [" << shown(was.mid(std::max<qsizetype>(0, at - 60), 120)) << "]\n"
                        << "  now    [" << shown(is.mid(std::max<qsizetype>(0, at - 60), 120)) << "]\n";
                }
                continue;
            }
            if (how == "run")
            {
                now = toScriptSplit::split(text, dialect, modes);
                before = toScriptSplitReference::split(text, old, modes);
            }
            else
            {
                now = toScriptSplit::splitUnrun(text, dialect, modes, how == "blank");
                before = toScriptSplitReference::splitUnrun(text, old, modes, how == "blank");
            }
            statements += now.size();
            for (qsizetype i = 0; i < std::max(now.size(), before.size()) && !parted; ++i)
            {
                const bool same = i < now.size() && i < before.size() && now[i].sql == before[i].sql && now[i].firstLine == before[i].firstLine
                                  && now[i].lastLine == before[i].lastLine && now[i].firstColumn == before[i].firstColumn
                                  && now[i].endColumn == before[i].endColumn && now[i].block == before[i].block
                                  && now[i].sqlplus == before[i].sqlplus && now[i].rewritten == before[i].rewritten
                                  && now[i].undecided == before[i].undecided && now[i].delimiter == before[i].delimiter;
                if (same)
                    continue;
                parted = true;
                out << "DIFFERS " << argv[arg] << " modes " << modes << " statement " << i + 1 << " of " << before.size() << "/" << now.size() << "\n";
                if (i < before.size())
                    out << "  before " << before[i].firstLine << ":" << before[i].firstColumn << "-" << before[i].lastLine << ":" << before[i].endColumn
                        << (before[i].block ? " block" : "") << (before[i].sqlplus ? " command" : "") << " [" << shown(before[i].sql) << "]\n";
                if (i < now.size())
                    out << "  now    " << now[i].firstLine << ":" << now[i].firstColumn << "-" << now[i].lastLine << ":" << now[i].endColumn
                        << (now[i].block ? " block" : "") << (now[i].sqlplus ? " command" : "") << " [" << shown(now[i].sql) << "]\n";
            }
        }
        if (parted)
            ++differ;
    }
    out << files << " files, " << statements << " statements, " << differ << " files differ\n";
    return differ ? 1 : 0;
}
