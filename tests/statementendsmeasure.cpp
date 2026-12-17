// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// Measures the rule for blank lines (toStatementEnds) on the statements
// of script files: those that end at a semicolon and are no unit of
// PL/SQL, as the script is cut at its written ends.
//
//   statementendsmeasure oracle|mysql|postgres file...
//
// One line of counts, to be added up over runs:
//   pairs   two statements that follow each other, a blank line where the
//           semicolon was: right (the line is the end), joined, wrong
//   inner   a statement the grammar accepts with blank lines of its own:
//           how many, and in how many one was taken for an end
//   one     behind a query and a blank line, an accepted statement with a
//           blank line before one of its tokens, each in turn: cases, the
//           end behind the query found, an end inside (wrong)
//   dense   the same with a blank line before every token at once:
//           cases, exact (only the end behind the query), wrong (an end inside)
//   refused a statement the grammar refuses, a blank line before one of
//           its tokens: cases, an end taken
//   late    blank lines the time ran out on
// Every tenth accepted statement is taken for "one" and "dense", none of
// over 60 tokens. A line "WRONG kind file: text" goes to stderr for each wrong case.

#include "parsing/tosqltokens.h"
#include "parsing/tostatementends.h"

#include <QtCore/QFile>
#include <QtCore/QRegularExpression>
#include <QtCore/QStringDecoder>
#include <QtCore/QTextStream>

namespace
{
    using toStatementEnds::Piece;

    struct Made
    {
        QString text;
        QList<Piece> pieces;

        void add(const QString &part)
        {
            if (!pieces.isEmpty())
                text += "\n\n";
            pieces << Piece { text.size(), text.size() + part.size() };
            text += part;
        }
    };

    // where the tokens of a statement begin that are no comments
    QList<qsizetype> tokenStarts(const QString &sql, toScriptSplit::Dialect dialect)
    {
        QList<qsizetype> starts;
        toSqlTokens::Reader reader(sql, dialect);
        for (toSqlTokens::Token token = reader.next(); token.kind != toSqlTokens::End; token = reader.next())
            if (token.kind != toSqlTokens::Blank && token.kind != toSqlTokens::Comment)
                starts << token.start;
        return starts;
    }

    // the parts a statement falls into at blank lines outside its tokens
    QStringList atBlankLines(const QString &sql, toScriptSplit::Dialect dialect)
    {
        QStringList parts;
        qsizetype from = 0, before = 0;
        toSqlTokens::Reader reader(sql, dialect);
        for (toSqlTokens::Token token = reader.next(); token.kind != toSqlTokens::End; token = reader.next())
        {
            if (token.kind == toSqlTokens::Blank)
                continue;
            static const QRegularExpression blank("\n[ \t\r]*\n");
            if (before > from && QStringView(sql).mid(before, token.start - before).contains(blank))
            {
                parts << sql.mid(from, before - from);
                from = token.start;
            }
            before = token.end;
        }
        parts << sql.mid(from).trimmed();
        return parts;
    }

    QString shown(QString text)
    {
        return text.left(300).replace('\n', "\\n");
    }
}

int main(int argc, char **argv)
{
    QTextStream out(stdout), err(stderr);
    if (argc < 3)
    {
        out << "usage: statementendsmeasure oracle|mysql|postgres file...\n";
        return 2;
    }
    const QString name = argv[1];
    const toScriptSplit::Dialect dialect = name == "mysql" ? toScriptSplit::MySql : name == "postgres" ? toScriptSplit::Postgres : toScriptSplit::Oracle;
    const QString query = dialect == toScriptSplit::Oracle ? "select 1 from dual" : "select 1";
    long statements = 0, accepted = 0, pairs = 0, pairsRight = 0, pairsJoined = 0, pairsWrong = 0, inner = 0, innerCut = 0;
    long one = 0, oneHead = 0, oneWrong = 0, dense = 0, denseExact = 0, denseWrong = 0, refused = 0, refusedCut = 0, late = 0;
    for (int arg = 2; arg < argc; ++arg)
    {
        QFile file(argv[arg]);
        if (!file.open(QIODevice::ReadOnly))
            continue;
        const QByteArray bytes = file.readAll();
        QStringDecoder utf8(QStringDecoder::Utf8);
        QString text = utf8.decode(bytes);
        if (utf8.hasError())
            text = QString::fromLatin1(bytes);
        QStringList plain;
        for (const toScriptSplit::Statement &statement : toScriptSplit::split(text, dialect, 0))
        {
            const QString sql = statement.sql.trimmed();
            const bool taken = !statement.block && !statement.sqlplus && !statement.rewritten && !statement.undecided && !sql.isEmpty()
                               && !sql.contains(';') && !sql.startsWith('\\') && sql.size() <= 20000;
            plain << (taken ? sql : QString());
        }
        const auto decide = [&](const Made &made)
        {
            const toStatementEnds::Decision decision = toStatementEnds::decide(made.text, made.pieces, dialect);
            late += decision.late.size();
            return decision.ends;
        };
        for (qsizetype i = 0; i < plain.size(); ++i)
        {
            const QString &sql = plain[i];
            if (sql.isEmpty())
                continue;
            ++statements;
            const bool ok = toStatementEnds::complete(sql, dialect);
            accepted += ok;
            const QStringList parts = atBlankLines(sql, dialect);
            if (ok && parts.size() > 1)
            {
                Made made;
                for (const QString &part : parts)
                    made.add(part);
                ++inner;
                if (decide(made).contains(true))
                {
                    ++innerCut;
                    err << "WRONG inner " << argv[arg] << ": " << shown(sql) << "\n";
                }
            }
            if (i + 1 < plain.size() && !plain[i + 1].isEmpty() && parts.size() == 1 && atBlankLines(plain[i + 1], dialect).size() == 1)
            {
                Made made;
                made.add(sql);
                made.add(plain[i + 1]);
                ++pairs;
                if (decide(made).value(0))
                    ++pairsRight;
                else
                    ++pairsJoined;
            }
            const QList<qsizetype> starts = tokenStarts(sql, dialect);
            if (!ok)
            {
                if (starts.size() > 400)
                    continue;
                for (qsizetype k = 1; k < starts.size(); ++k)
                {
                    Made made;
                    made.add(sql.left(starts[k]).trimmed());
                    made.add(sql.mid(starts[k]));
                    ++refused;
                    if (decide(made).value(0))
                    {
                        ++refusedCut;
                        err << "WRONG refused " << argv[arg] << ": " << shown(made.text) << "\n";
                    }
                }
                continue;
            }
            if (starts.size() < 2 || starts.size() > 60 || accepted % 10)
                continue;
            for (qsizetype k = 1; k < starts.size(); ++k)
            {
                Made made;
                made.add(query);
                made.add(sql.left(starts[k]).trimmed());
                made.add(sql.mid(starts[k]));
                const QList<bool> ends = decide(made);
                ++one;
                oneHead += ends.value(0);
                if (ends.value(1))
                {
                    ++oneWrong;
                    err << "WRONG one " << argv[arg] << ": " << shown(made.text) << "\n";
                }
            }
            Made made;
            made.add(query);
            for (qsizetype k = 0; k < starts.size(); ++k)
                made.add(sql.mid(starts[k], (k + 1 < starts.size() ? starts[k + 1] : sql.size()) - starts[k]).trimmed());
            const QList<bool> ends = decide(made);
            ++dense;
            if (ends.mid(1).contains(true))
            {
                ++denseWrong;
                err << "WRONG dense " << argv[arg] << ": " << shown(sql) << "\n";
            }
            else if (ends.value(0))
                ++denseExact;
        }
    }
    out << "statements " << statements << " accepted " << accepted << " pairs " << pairs << " right " << pairsRight << " joined " << pairsJoined
        << " wrong " << pairsWrong << " inner " << inner << " innerCut " << innerCut << " one " << one << " oneHead " << oneHead << " oneWrong "
        << oneWrong << " dense " << dense << " denseExact " << denseExact << " denseWrong " << denseWrong << " refused " << refused
        << " refusedCut " << refusedCut << " late " << late << "\n";
    return 0;
}
