// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// Generated scripts whose statements are known, cut as Run Script, the
// statement at the cursor and Step cut them, in both choices of the
// preference. Each script is put together from statements chosen at random:
// keyword-spelled names (begin, end, case, atomic, if, loop) beside the real
// openers, routines with nested blocks, comments and blank lines inside and
// between, written ends left out. What the cut must give is known from how
// the script was put together.
//
//   f9generatortest [seed] [scripts per dialect]
//
// A failure prints the seed and the script, so that it can be run again.
#include "parsing/toscriptsplit.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QRandomGenerator>
#include <QtCore/QMap>
#include <QtCore/QStringList>

#include <iostream>

using namespace toScriptSplit;

namespace
{
int failures = 0;
int shown = 0;
QMap<QString, int> kinds;   // failures by what failed, for the summary

QRandomGenerator rng;

int pick(int n) { return int(rng.bounded(n)); }
bool chance(int percent) { return pick(100) < percent; }
template <typename T> const T &one(const QList<T> &of) { return of.at(pick(int(of.size()))); }

// A statement as written, without what ends it
struct Piece
{
    QString text;
    QString end;          // ";", "\n/", ";\n/" ... what ends it as written
    bool unit = false;    // a block or routine: its own semicolons inside
    bool command = false; // SQL*Plus: one line, no end
    bool starts = true;   // its first word plainly begins a statement
};

// Words between which a statement is laid out: a blank, a line end, a
// comment holding what looks like an end or an opener
QString between(Dialect dialect, bool blankLine)
{
    const int kind = pick(blankLine ? 8 : 7);
    switch (kind)
    {
    case 0: case 1: case 2: return " ";
    case 3: return "\n  ";
    case 4: return " /* ; end; begin */ ";
    case 5: return dialect == MySql && chance(50) ? " # ; end\n  " : " -- ; begin end;\n  ";
    case 6: return chance(50) ? "\n" : "\t";
    default: return "\n\n  ";
    }
}

// blankLines: a blank line may stand before a word that cannot begin a
// statement; anywhere: before any word (SQL*Plus's SET SQLBLANKLINES ON)
QString lay(const QStringList &words, Dialect dialect, bool blankLines, bool anywhere = false)
{
    QString text = words.first();
    for (int i = 1; i < words.size(); ++i)
    {
        static const QStringList beginsNone = { "FROM", "WHERE", "AND", "SET", "VALUES", ",", ")", "THEN", "ELSE", "USING", "ON", "WHEN" };
        text += between(dialect, anywhere || (blankLines && beginsNone.contains(words.at(i)))) + words.at(i);
    }
    return text;
}

QString name(Dialect dialect, const QString &word)
{
    return dialect == MySql ? "`" + word + "`" : dialect == Postgres ? "\"" + word.toLower() + "\"" : "\"" + word.toUpper() + "\"";
}

const QStringList keywords = { "begin", "end", "case", "atomic", "if", "loop", "declare", "then", "is", "as", "language", "delimiter", "go" };

// A value: texts and names that hold what looks like an end or an opener
QString value(Dialect dialect)
{
    switch (pick(dialect == Oracle ? 9 : 8))
    {
    case 0: return QString::number(pick(100));
    case 1: return "'a;b'";
    case 2: return "'begin'";
    case 3: return "'end;'";
    case 4: return name(dialect, one(keywords));
    case 5: return "t." + (dialect == Oracle ? name(dialect, one(keywords)) : one(QStringList { "end", "begin", "case", "atomic" }));
    case 6: return dialect == Postgres ? "$$x;end$$" : dialect == MySql ? "'it\\'s;'" : "'it''s;'";
    case 7: return "CASE WHEN 1 = 1 THEN 'end' ELSE 'begin' END";
    default: return "q'[x;y]'";
    }
}

QString alias(Dialect dialect)
{
    // names spelled as keywords, where the cut reads them as names: quoted,
    // or behind AS
    return chance(50) ? name(dialect, one(keywords)) : (dialect == Oracle ? name(dialect, one(keywords)) : one(QStringList { "end", "begin", "case", "atomic" }));
}

Piece plain(Dialect dialect, bool blankLines, bool anywhere = false)
{
    Piece piece;
    piece.end = ";";
    QStringList words;
    const QString table = dialect == Oracle ? one(QStringList { "dual", "t", "\"LOOP\"" }) : one(QStringList { "t", name(dialect, "loop") });
    switch (pick(dialect == Postgres ? 8 : 9))
    {
    case 7:
        if (dialect == MySql)
            // an executable comment: code to MySQL
            words << one(QStringList { "/*!40101 SET @x = 1 */", "SELECT /*!32312 SQL_NO_CACHE */ 1 AS `end`", "/*!50003 CREATE TABLE IF NOT EXISTS t2 (a INT) */" });
        else
            words << "MERGE INTO" << table << "t" << "USING" << (dialect == Oracle ? "(SELECT 1 AS a FROM dual) s" : "(SELECT 1 AS a) s") << "ON"
                  << "(t.id = s.a)" << "WHEN" << "MATCHED THEN" << "UPDATE" << "SET" << (dialect == Oracle ? "t." : "") + name(dialect, one(keywords)) + " = 1"
                  << "WHEN" << "NOT MATCHED THEN" << "INSERT" << "(id)" << "VALUES" << "(s.a)";
        // Oracle: a clause that begins with a word that begins statements, behind a
        // whole statement (a blank line before it ends the MERGE but with SQLBLANKLINES ON)
        if (dialect == Oracle && chance(50))
            words.insert(int(words.indexOf("WHEN", 8)), "DELETE WHERE (1 = 0)");
        break;
    case 8:
        if (dialect == Oracle)
            words << "CREATE VIEW" << one(QStringList { "v", "\"END\"" }) << "AS" << "SELECT" << "1 AS a" << "FROM" << "dual" << "WITH READ ONLY";
        else
            words << "SELECT" << "1" << "AS" << "`begin`" << "FROM" << "t";
        break;
    case 0: case 1: case 2:
        words << "SELECT" << value(dialect) << "AS" << alias(dialect) << "," << value(dialect) << "FROM" << table;
        if (chance(50))
            words << "WHERE" << value(dialect) << "=" << value(dialect) << "AND" << "1" << "=" << "1";
        break;
    case 3:
        words << "UPDATE" << table << "SET" << name(dialect, one(keywords)) << "=" << value(dialect) << "WHERE" << "id" << "=" << "2";
        break;
    case 4:
        words << "INSERT INTO" << table << "(" + name(dialect, one(keywords)) + ")" << "VALUES" << "(" + value(dialect) + ")";
        break;
    case 5:
        words << "DELETE FROM" << table << "WHERE" << name(dialect, one(keywords)) << "=" << value(dialect);
        break;
    default:
        words << "WITH" << "x AS (SELECT 1 AS a" << (dialect == Oracle ? "FROM dual)" : ")") << "SELECT" << "a" << "FROM" << "x";
        break;
    }
    piece.text = lay(words, dialect, blankLines, anywhere);
    // the end written behind a comment on the same line, at times
    if (dialect == Oracle && chance(15))
        piece.end = "\n/";
    return piece;
}

// Statements of PostgreSQL and MySQL that a body opener spells: a
// transaction begun, not a block
Piece transaction(Dialect dialect)
{
    Piece piece;
    piece.end = ";";
    piece.text = dialect == Postgres ? one(QStringList { "BEGIN", "BEGIN ISOLATION LEVEL SERIALIZABLE", "COMMIT", "BEGIN TRANSACTION" })
                                     : one(QStringList { "BEGIN", "BEGIN WORK", "START TRANSACTION", "COMMIT" });
    return piece;
}

QString oracleBody(int depth)
{
    QStringList lines;
    const int count = 1 + pick(4);
    for (int i = 0; i < count; ++i)
    {
        switch (pick(depth < 2 ? 11 : 9))
        {
        case 0: lines << "NULL;"; break;
        case 1: lines << "x := 'end;';"; break;
        case 2: lines << "IF x = 1 THEN NULL; END IF;"; break;
        case 3: lines << "CASE x WHEN 1 THEN NULL; ELSE NULL; END CASE;"; break;
        case 4: lines << "FOR i IN 1..2 LOOP NULL; END LOOP;"; break;
        case 5: lines << "-- end;"; break;
        case 6: lines << "/* begin */ NULL;"; break;
        case 7: lines << "\"END\" := 2;"; break;
        case 8: lines << "\n"; break;
        case 9: lines << "BEGIN\n" + oracleBody(depth + 1) + "\nEXCEPTION WHEN OTHERS THEN NULL;\nEND;"; break;
        default: lines << "<<lbl>> LOOP EXIT; END LOOP lbl;"; break;
        }
    }
    return lines.join("\n");
}

Piece oracleUnit()
{
    Piece piece;
    piece.unit = true;
    piece.end = "\n/";
    const QString declare = "  x NUMBER;\n  \"END\" NUMBER;";
    const int n = pick(1000);
    switch (pick(11))
    {
    case 0: piece.text = "BEGIN\n" + oracleBody(0) + "\nEND;"; break;
    case 1: piece.text = "DECLARE\n" + declare + "\nBEGIN\n" + oracleBody(0) + "\nEND;"; break;
    case 3: piece.text = QString("CREATE OR REPLACE TRIGGER tr_%1 BEFORE INSERT ON t FOR EACH ROW\nBEGIN\n  :new.x := 1;\n").arg(n) + oracleBody(0) + "\nEND;"; break;
    case 4: piece.text = QString("CREATE OR REPLACE TRIGGER tr_%1\n  BEFORE UPDATE OF x ON t\n  FOR EACH ROW\n  WHEN (new.x > 0)\nDECLARE\n").arg(n) + declare + "\nBEGIN\n" + oracleBody(0) + "\nEND tr;"; break;
    case 5:
        piece.text = QString("CREATE OR REPLACE TRIGGER tr_%1 FOR INSERT ON t COMPOUND TRIGGER\n  n NUMBER;\n  BEFORE STATEMENT IS\n  BEGIN\n    n := 0;\n  END BEFORE STATEMENT;\n"
                             "  AFTER EACH ROW IS\n  BEGIN\n    n := n + 1;\n  END AFTER EACH ROW;\nEND tr_%1;").arg(n);
        break;
    case 6: piece.text = QString("CREATE OR REPLACE PACKAGE pk_%1 AS\n  PROCEDURE a;\n  \"END\" NUMBER;\n  FUNCTION f RETURN NUMBER;\nEND pk_%1;").arg(n); break;
    case 7:
        piece.text = QString("CREATE OR REPLACE PACKAGE BODY pk_%1 AS\n  PROCEDURE a IS\n  BEGIN\n").arg(n) + oracleBody(1) + "\n  END a;\n  FUNCTION f RETURN NUMBER IS\n  BEGIN\n    RETURN 1;\n  END f;\nBEGIN\n  NULL;\nEND;";
        break;
    case 8: piece.text = QString("CREATE OR REPLACE TYPE ty_%1 AS OBJECT (\n  a NUMBER,\n  MEMBER FUNCTION f RETURN NUMBER\n);").arg(n); break;
    case 9: piece.text = QString("CREATE OR REPLACE TYPE BODY ty_%1 AS\n  MEMBER FUNCTION f RETURN NUMBER IS\n  BEGIN\n    RETURN a;\n  END;\nEND;").arg(n); break;
    case 10: piece.text = QString("CREATE FUNCTION f_%1 (\"BEGIN\" NUMBER) RETURN NUMBER\nIS\n").arg(n) + declare + "\nBEGIN\n" + oracleBody(0) + "\n  RETURN 1;\nEND;"; break;
    default:
        piece.text = QString("CREATE OR REPLACE PROCEDURE p_%1 AS\n").arg(pick(1000)) + declare + "\nBEGIN\n" + oracleBody(0) + "\nEND;";
        break;
    }
    return piece;
}

Piece oracleCommand()
{
    Piece piece;
    piece.command = true;
    piece.starts = false;
    piece.text = one(QStringList { "SET SERVEROUTPUT ON", "PROMPT begin; end", "SET DEFINE OFF", "SET SQLBLANKLINES ON", "SET SQLBLANKLINES OFF", "REM end; begin" });
    return piece;
}

// psql: a command of the client, to the end of its line
Piece psqlCommand()
{
    Piece piece;
    piece.command = true;
    piece.starts = false;
    piece.text = one(QStringList { "\\set x 1", "\\echo begin; end", "\\timing on", "\\pset null '(end)'" });
    return piece;
}

QString postgresBody()
{
    QStringList lines;
    const int count = 1 + pick(4);
    for (int i = 0; i < count; ++i)
        lines << one(QStringList { "  SELECT 1;", "  SELECT CASE WHEN true THEN 1 END;", "  INSERT INTO t VALUES (1);", "  SELECT 1 AS end;",
                                   "  SELECT t.end FROM t;", "  SELECT begin + 1 FROM t;", "", "  -- end;", "  SELECT 'end;';" });
    return lines.join("\n");
}

Piece postgresUnit()
{
    Piece piece;
    piece.unit = true;
    piece.end = ";";
    switch (pick(3))
    {
    case 0:
        piece.text = QString("CREATE FUNCTION f_%1(begin int) RETURNS int LANGUAGE sql\nBEGIN ATOMIC\n").arg(pick(1000)) + postgresBody() + "\nEND";
        break;
    // a body in a dollar-quoted text: one text to the cut, but a routine
    // all the same, whose beginning ends what stands above it
    case 1:
        piece.text = QString("CREATE PROCEDURE p_%1() LANGUAGE plpgsql AS $$\nBEGIN\n  NULL;\nEND;\n$$").arg(pick(1000));
        break;
    default:
        piece.unit = false;
        piece.text = "DO $body$\nBEGIN\n  RAISE NOTICE 'end;';\nEND\n$body$";
        break;
    }
    return piece;
}

QString mysqlBody(int depth)
{
    QStringList lines;
    const int count = 1 + pick(4);
    for (int i = 0; i < count; ++i)
    {
        switch (pick(depth < 2 ? 12 : 10))
        {
        case 0: lines << "  SELECT 1;"; break;
        case 1: lines << "  IF 1 THEN SELECT 2; END IF;"; break;
        case 2: lines << "  CASE WHEN 1 THEN SELECT 1; ELSE SELECT 2; END CASE;"; break;
        case 3: lines << "  lbl: LOOP LEAVE lbl; END LOOP lbl;"; break;
        case 4: lines << "  WHILE 0 DO SELECT 1; END WHILE;"; break;
        case 5: lines << "  REPEAT SELECT 1; UNTIL 1 END REPEAT;"; break;
        case 6: lines << "  SELECT 1 AS `end`;"; break;
        case 7: lines << "  SELECT CASE WHEN 1 THEN 'end;' END AS c;"; break;
        case 8: lines << ""; break;
        case 9: lines << "  -- end;"; break;
        default: lines << "  BEGIN\n" + mysqlBody(depth + 1) + "\n  END;"; break;
        }
    }
    return lines.join("\n");
}

Piece mysqlUnit()
{
    Piece piece;
    piece.unit = true;
    piece.end = ";";
    // a routine's body is one statement: a compound one of any kind, or a
    // plain one, whose functions are spelled as compound statements
    // conditions of every shape, chosen apart from the body: brackets with
    // commas (row comparisons), functions spelled as compound statements,
    // CASE expressions
    const auto condition = []()
    {
        return one(QStringList { "1 = 0", "(1 = 0)", "(1, 2) IN ((3, 4), (5, 6))", "(1, 2) = (3, 4)", "COALESCE(1, 2) = 0", "IF(1, 0, 1) = 1",
                                 "CASE WHEN 1 THEN IF(0, 1, 2) END = 1", "NOT EXISTS (SELECT 1)", "REPEAT('a', 2) = 'aa'", "(SELECT IF(1, 2, 3)) > 9" });
    };
    const auto outer = [&condition](bool function)
    {
        // at least two statements, so that a body ended too soon leaves one alone
        const QString body = mysqlBody(0) + "\n  SELECT 2;", more = mysqlBody(1);
        const QString ret = function ? "\n  RETURN 1;" : "";
        switch (pick(9))
        {
        case 0: return "IF " + condition() + " THEN\n" + body + ret + "\nELSEIF " + condition() + " THEN\n  SELECT 1;" + ret + "\nELSE\n" + more + ret + "\nEND IF";
        case 1:
        {
            const bool labeled = chance(50);
            return QString(labeled ? "w: " : "") + "WHILE " + condition() + " DO\n" + body + "\nEND WHILE" + (labeled ? " w" : "");
        }
        case 2: return chance(50) ? "REPEAT\n" + body + "\nUNTIL " + condition() + " END REPEAT" : "r: REPEAT\n" + body + "\nUNTIL 1 END REPEAT r";
        case 3: return "lbl: LOOP\n" + body + "\n  LEAVE lbl;\nEND LOOP lbl";
        case 4: return chance(50) ? "CASE 1\n  WHEN 0 THEN\n" + body + ret + "\n  ELSE SELECT 2;" + ret + "\nEND CASE"
                                  : "CASE\n  WHEN " + condition() + " THEN\n" + body + ret + "\n  ELSE SELECT 2;" + ret + "\nEND CASE";
        case 5: return function ? QString("RETURN IF(1, 2, 3)") : one(QStringList { "SELECT IF(1, 2, 3) AS `if`", "DELETE FROM t WHERE id = IF(1, 2, 3)",
                                                                                      "SET @x = REPEAT('a', 2)", "DROP TABLE IF EXISTS t" });
        default: return chance(70) ? "BEGIN\n" + body + ret + "\nEND" : "b: BEGIN\n" + body + ret + "\nEND b";
        }
    };
    // what may stand between a routine's header and its body
    const auto traits = []()
    {
        return one(QStringList { "", "", "COMMENT 'begin; end if;'\n", "LANGUAGE SQL\n", "READS SQL DATA\n", "SQL SECURITY INVOKER\n",
                                 "NOT DETERMINISTIC MODIFIES SQL DATA\n" });
    };
    switch (pick(5))
    {
    case 0: piece.text = QString("CREATE PROCEDURE p_%1()\n").arg(pick(1000)) + traits() + outer(false); break;
    case 1: piece.text = QString("CREATE FUNCTION f_%1() RETURNS INT DETERMINISTIC\n").arg(pick(1000)) + traits() + outer(true); break;
    case 2: piece.text = QString("CREATE TRIGGER tr_%1 BEFORE INSERT ON t FOR EACH ROW\n").arg(pick(1000)) + outer(false); break;
    case 3: piece.text = QString("CREATE EVENT ev_%1 ON SCHEDULE EVERY 1 DAY DO\n").arg(pick(1000)) + outer(false); break;
    default:
        piece.text = chance(50) ? "BEGIN NOT ATOMIC\n" + mysqlBody(0) + "\nEND"
                                : "BEGIN NOT ATOMIC\n  IF 1 THEN\n" + mysqlBody(1) + "\n  END IF;\nEND";
        break;
    }
    return piece;
}

Piece anyPiece(Dialect dialect, bool blankLines, bool anywhere = false)
{
    const int kind = pick(11);
    if (kind < 6)
        return plain(dialect, blankLines, anywhere);
    if (kind < 9)
        return dialect == Oracle ? oracleUnit() : dialect == Postgres ? postgresUnit() : mysqlUnit();
    if (kind == 9 && dialect == Postgres)
        return psqlCommand();
    return dialect == Oracle ? oracleCommand() : transaction(dialect);
}

// What a cut statement and a piece are compared by: their code, without
// comments and what ends them
QString code(const QString &sql, Dialect dialect)
{
    QString bareSql = bare(sql, dialect).simplified();
    while (bareSql.endsWith(';') || bareSql.endsWith('/'))
        bareSql = bareSql.chopped(1).trimmed();
    return bareSql;
}

struct Placed
{
    Piece piece;
    bool ended = true;      // its end written
    int firstLine = 0, lastLine = 0, firstColumn = 0;  // where its code stands (lines from 1)
    QString wanted;         // its code, or that of the pieces it is joined with
};

struct Script
{
    QString text;
    QList<Placed> placed;
};

// The lines and columns of positions in a text
struct Where
{
    QList<qsizetype> starts;
    explicit Where(const QString &text)
    {
        starts << 0;
        for (qsizetype i = 0; i < text.size(); ++i)
            if (text.at(i) == '\n')
                starts << i + 1;
    }
    int line(qsizetype at) const { return int(std::upper_bound(starts.begin(), starts.end(), at) - starts.begin()); }
    int column(qsizetype at) const { return int(at - starts.at(line(at) - 1)); }
};

// Separators between two statements
QString gap(Dialect dialect, const Placed &before, const Piece &next, bool allowSameLine)
{
    QList<QString> gaps = { "\n", "\n\n", "\n-- note; end\n", "\n/* begin; */\n\n", "\n\n-- x\n\n" };
    if (dialect == MySql)
        gaps << "\n# end;\n";
    if (allowSameLine && before.ended && !before.piece.unit && !before.piece.command && !next.unit && !next.command && before.piece.end == ";")
        gaps << " " << "  ";
    return one(gaps);
}

void fail(const QString &what, const Script &script, quint32 seed, int index)
{
    ++failures;
    ++kinds[what.section(':', 0, 0)];
    // F9GEN_ONLY: show the failures whose kind holds this; F9GEN_SHOW: how many
    const QString only = qEnvironmentVariable("F9GEN_ONLY");
    if (!only.isEmpty() && !what.section(':', 0, 0).contains(only))
        return;
    if (shown++ >= (qEnvironmentVariableIsSet("F9GEN_SHOW") ? qEnvironmentVariable("F9GEN_SHOW").toInt() : 8))
        return;
    std::cout << "FAILED (seed " << seed << ", script " << index << "): " << what.toStdString() << "\n----\n"
              << script.text.toStdString() << "\n----\n";
}

QString list(const QList<Statement> &statements, Dialect dialect)
{
    QStringList parts;
    for (const Statement &each : statements)
        parts << QString("%1-%2%3 [%4]").arg(each.firstLine).arg(each.lastLine).arg(each.unitBelow ? QString(" unit below at %1").arg(each.unitBelow) : QString())
                 .arg(code(each.sql, dialect).left(60));
    return parts.join(" | ");
}

QString dialectName(Dialect dialect) { return dialect == Oracle ? "Oracle" : dialect == MySql ? "MySQL" : "PostgreSQL"; }

// Every piece ended as written: Run Script, and the statements at the cursor
// in both choices, give exactly the pieces; every cursor position on a piece's
// code chooses that piece, and Step goes from each to the next.
void written(Dialect dialect, quint32 seed, int scripts)
{
    for (int index = 0; index < scripts; ++index)
    {
        Script script;
        const int count = 2 + pick(5);
        bool anywhere = false;          // Oracle: SET SQLBLANKLINES ON in force
        QString delimiter = ";";        // MySQL: as DELIMITER set it
        for (int i = 0; i < count; ++i)
        {
            Placed placed;
            placed.piece = anyPiece(dialect, true, anywhere);
            bool sameLine = true;
            // MySQL: DELIMITER, on a line of its own, changes what ends what follows
            if (dialect == MySql && chance(15))
            {
                delimiter = delimiter == ";" ? one(QStringList { "//", "$$", ";;" }) : QString(";");
                script.text += (script.text.isEmpty() ? QString() : QString("\n")) + "DELIMITER " + delimiter + (i == 0 ? "\n" : "");
                sameLine = false;
            }
            if (i > 0)
                script.text += gap(dialect, script.placed.last(), placed.piece, sameLine && delimiter == ";");
            else if (chance(30))
                script.text += "-- first; begin\n";
            const qsizetype from = script.text.size();
            script.text += placed.piece.text;
            const qsizetype to = script.text.size();
            if (!placed.piece.command)
                script.text += delimiter == ";" ? placed.piece.end : delimiter;
            if (placed.piece.text.startsWith("SET SQLBLANKLINES"))
                anywhere = placed.piece.text.endsWith("ON");
            const Where where(script.text);
            placed.firstLine = where.line(from);
            placed.firstColumn = where.column(from);
            placed.lastLine = where.line(to - 1);
            placed.wanted = code(placed.piece.text, dialect);
            script.placed << placed;
        }
        if (delimiter != ";" && chance(50))
            script.text += "\nDELIMITER ;";
        script.text += chance(50) ? "\n" : "";
        // Windows line ends: lines and columns stay as they are
        if (chance(20))
            script.text.replace("\n", "\r\n");

        const auto same = [&](const QList<Statement> &cut, const QString &how)
        {
            bool ok = cut.size() == script.placed.size();
            for (int i = 0; ok && i < cut.size(); ++i)
            {
                const Placed &want = script.placed.at(i);
                // its code, its text exactly as written (names and texts are
                // masked in the code), a command of the client as such, and
                // nothing that would refuse it
                ok = code(cut.at(i).sql, dialect) == want.wanted && QString(cut.at(i).sql).replace("\r\n", "\n").contains(want.piece.text)
                     && cut.at(i).sqlplus == want.piece.command && !cut.at(i).unitBelow && !cut.at(i).undecided && !cut.at(i).bodyUnknown
                     && cut.at(i).firstLine <= want.firstLine && cut.at(i).lastLine >= want.lastLine;
            }
            if (!ok)
            {
                QStringList wanted;
                for (const Placed &each : script.placed)
                    wanted << QString("%1-%2 [%3]").arg(each.firstLine).arg(each.lastLine).arg(each.wanted.left(60));
                fail(QString("%1, %2: got %3; wanted %4").arg(dialectName(dialect), how, list(cut, dialect), wanted.join(" | ")), script, seed, index);
            }
            return ok;
        };
        if (!same(split(script.text, dialect), "Run Script"))
            continue;
        for (const bool blankEnds : { false, true })
        {
            const QList<Statement> cut = splitUnrun(script.text, dialect, 0, blankEnds);
            if (!same(cut, blankEnds ? "at the cursor, blank lines may end" : "at the cursor, only ; and / end"))
                break;
            // every line, at its first column, at the first column of each piece
            // that begins on it, and at its end
            const QStringList lines = script.text.split('\n');
            bool ok = true;
            for (int line = 1; ok && line <= lines.size(); ++line)
            {
                QList<int> columns = { 0, int(lines.at(line - 1).size()) };
                for (const Placed &each : script.placed)
                    if (each.firstLine == line)
                        columns << each.firstColumn;
                for (const int column : columns)
                {
                    // the piece whose code covers the place; on a line two
                    // share, the last that begins at or before it
                    int wanted = -1;
                    for (int i = 0; i < script.placed.size(); ++i)
                    {
                        const Placed &each = script.placed.at(i);
                        if (each.firstLine > line || each.lastLine < line)
                            continue;
                        if (wanted >= 0 && each.firstLine == line && each.firstColumn > column)
                            break;
                        wanted = i;
                    }
                    const Statement *chosen = at(cut, line, column);
                    const int got = chosen ? int(chosen - cut.constData()) : -1;
                    // lines of no piece: no statement, or the one next to it
                    const bool right = wanted >= 0 ? got == wanted
                                                   : got < 0 || (got < script.placed.size()
                                                                 && (script.placed.at(got).firstLine > line || script.placed.at(got).lastLine < line));
                    if (!right)
                    {
                        fail(QString("%1, %2: the cursor at line %3, column %4 chose %5, wanted %6; cut %7")
                             .arg(dialectName(dialect), blankEnds ? "blank lines may end" : "only ; and / end").arg(line).arg(column)
                             .arg(got).arg(wanted).arg(list(cut, dialect)), script, seed, index);
                        ok = false;
                        break;
                    }
                }
            }
            // Step: from each statement to the next
            for (int i = 0; ok && i < cut.size(); ++i)
            {
                const Statement *next = after(cut, cut.at(i).firstLine, cut.at(i).firstColumn);
                const int got = next ? int(next - cut.constData()) : -1;
                if (got != (i + 1 < cut.size() ? i + 1 : -1))
                {
                    fail(QString("%1: Step from statement %2 went to %3").arg(dialectName(dialect)).arg(i).arg(got), script, seed, index);
                    ok = false;
                }
            }
            if (!ok)
                break;
        }
    }
}

// A plain statement whose end was left out, a blank line, then the next. Run
// Script and "only ; and / end" never send it alone: joined with the next
// plain one, refused above a block or routine. "Blank lines may end" ends it
// at the blank line, or joins it (when the grammar does not take it for
// whole): never anything cut inside a statement.
void unended(Dialect dialect, quint32 seed, int scripts)
{
    for (int index = 0; index < scripts; ++index)
    {
        Script script;
        Placed first;
        first.piece = plain(dialect, false);
        first.ended = false;
        first.firstLine = 1;
        first.wanted = code(first.piece.text, dialect);
        Placed second;
        second.piece = chance(50) ? plain(dialect, false) : dialect == Oracle ? oracleUnit() : dialect == Postgres ? postgresUnit() : mysqlUnit();
        second.wanted = code(second.piece.text, dialect);
        // MySQL: the block between DELIMITER lines; the first of them ends
        // the statement above as a block would
        const bool delimited = dialect == MySql && second.piece.unit && chance(40);
        const QString mark = one(QStringList { "//", "$$", ";;" });
        // Oracle: SET SQLBLANKLINES ON above, under which no blank line ends a
        // statement, also where blank lines may end one
        const bool sqlBlankLines = dialect == Oracle && chance(30);
        const int above = sqlBlankLines ? 1 : 0;
        script.text = (sqlBlankLines ? "SET SQLBLANKLINES ON\n" : "") + first.piece.text + "\n\n"
                      + (delimited ? "DELIMITER " + mark + "\n" + second.piece.text + mark + "\nDELIMITER ;\n"
                                   : second.piece.text + second.piece.end + "\n");
        const bool crlf = chance(20);
        if (crlf)
            script.text.replace("\n", "\r\n");
        script.placed << first << second;
        const int firstLast = above + int(first.piece.text.count('\n')) + 1;
        // the line of the block, or of the DELIMITER line above it
        const int unitLine = firstLast + 2;
        const int secondFirst = unitLine + (delimited ? 1 : 0);
        // the last line of its code (a / on a line of its own is no code)
        const int lastLine = secondFirst + int(second.piece.text.count('\n'));
        const QString joined = code(first.piece.text + "\n\n" + second.piece.text, dialect);

        for (const int how : { 0, 1, 2 })
        {
            QList<Statement> cut = how == 0 ? split(script.text, dialect) : splitUnrun(script.text, dialect, 0, how == 2);
            const QString name = QString(how == 0 ? "Run Script" : how == 1 ? "only ; and / end" : "blank lines may end") + (sqlBlankLines ? ", SQLBLANKLINES ON" : "");
            // the command is a statement of its own, the first
            if (sqlBlankLines)
            {
                if (cut.isEmpty() || !cut.first().sqlplus || cut.first().lastLine != 1)
                {
                    fail(QString("Oracle, SET SQLBLANKLINES ON above: %1 gave %2").arg(name, list(cut, dialect)), script, seed, index);
                    break;
                }
                cut.removeFirst();
            }
            // where SQLBLANKLINES ON, a blank line ends nothing in any choice
            const bool blankMayEnd = how == 2 && !sqlBlankLines;
            bool ok;
            if (second.piece.unit)
                // the text above is never sent with the block, nor alone, but
                // where blank lines may end and it is whole
                ok = cut.size() == 2 && code(cut.at(0).sql, dialect) == first.wanted && code(cut.at(1).sql, dialect) == second.wanted
                     && (blankMayEnd ? !cut.at(0).unitBelow : cut.at(0).unitBelow == unitLine && cut.at(0).delimiterBelow == delimited)
                     && !cut.at(1).unitBelow && !cut.at(0).bodyUnknown && !cut.at(1).bodyUnknown;
            else if (!blankMayEnd)
                ok = cut.size() == 1 && code(cut.at(0).sql, dialect) == joined;
            else
                ok = (cut.size() == 2 && code(cut.at(0).sql, dialect) == first.wanted && code(cut.at(1).sql, dialect) == second.wanted)
                     || (cut.size() == 1 && code(cut.at(0).sql, dialect) == joined);
            // the cursor: on the first statement's lines the first, on the
            // second's the second (or the joined one), never anything on the
            // blank line but one of the two
            for (int line = 1 + above; ok && how > 0 && line <= lastLine; ++line)
            {
                if (line == firstLast + 1 || (delimited && line == unitLine))
                    continue;
                const Statement *chosen = at(cut, line, 0);
                const int got = chosen ? int(chosen - cut.constData()) : -1;
                const int wanted = cut.size() == 1 ? 0 : line <= firstLast ? 0 : 1;
                if (got != wanted)
                {
                    fail(QString("%1, the ; of the first left out, %2 below: %3, the cursor at line %4 chose %5, wanted %6; cut %7")
                         .arg(dialectName(dialect), second.piece.unit ? "a block" : "a statement", name).arg(line).arg(got).arg(wanted).arg(list(cut, dialect)),
                         script, seed, index);
                    ok = false;
                }
            }
            // Step from each to the next, from the last to none
            for (int i = 0; ok && how > 0 && i < cut.size(); ++i)
            {
                const Statement *next = after(cut, cut.at(i).firstLine, cut.at(i).firstColumn);
                const int got = next ? int(next - cut.constData()) : -1;
                if (got != (i + 1 < cut.size() ? i + 1 : -1))
                {
                    fail(QString("%1, the ; of the first left out: %2, Step from statement %3 went to %4").arg(dialectName(dialect), name).arg(i).arg(got),
                         script, seed, index);
                    ok = false;
                }
            }
            if (!ok)
            {
                fail(QString("%1, the ; of the first left out, %2 below: %3 gave %4").arg(dialectName(dialect), second.piece.unit ? "a block" : "a statement", name,
                                                                                      list(cut, dialect)), script, seed, index);
                break;
            }
        }
    }
}
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const quint32 seed = argc > 1 ? QString(argv[1]).toUInt() : 20261218;
    const int scripts = argc > 2 ? QString(argv[2]).toInt() : 400;
    for (const Dialect dialect : { Oracle, Postgres, MySql })
    {
        rng.seed(seed + quint32(dialect));
        written(dialect, seed, scripts);
        unended(dialect, seed, scripts / 2);
    }
    for (auto each = kinds.cbegin(); each != kinds.cend(); ++each)
        std::cout << each.value() << "  " << each.key().toStdString() << "\n";
    if (failures)
        std::cout << failures << " generated script(s) failed\n";
    else
        std::cout << "generated scripts: ok\n";
    return failures ? 1 : 0;
}
