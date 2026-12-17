// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// What the reader of a script takes for code, text, a quoted name and a
// comment, above all where the grammars' lexers had to be corrected for
// it: see tora-lexer-changes.cmake of the Oracle and the MySQL grammar.

#include "parsing/tosqltokens.h"

#include <QtCore/QTextStream>

namespace
{
    int Failed = 0;

    // each token as the letter of its kind and its text
    QString shape(const QString &text, toScriptSplit::Dialect dialect, int modes = 0)
    {
        static const char letters[] = "c #xtnTCX";
        toSqlTokens::Reader reader(text, dialect, modes);
        QStringList all;
        for (toSqlTokens::Token token = reader.next(); token.kind != toSqlTokens::End; token = reader.next())
            if (token.kind != toSqlTokens::Blank)
                all << QChar(letters[token.kind]) + QString(":") + text.mid(token.start, token.end - token.start).replace('\n', "\\n");
        return all.join(' ');
    }

    void check(const char *what, const QString &is, const QString &wanted)
    {
        if (is == wanted)
            return;
        ++Failed;
        QTextStream(stdout) << "FAILED: " << what << "\n  is     " << is << "\n  wanted " << wanted << "\n";
    }
}

int main()
{
    using namespace toScriptSplit;

    check("Oracle: a national text in alternative quotes", shape("select nq'[a;b'c]' x from dual", Oracle),
          "c:select t:nq'[a;b'c]' c:x c:from c:dual");
    check("Oracle: alternative quotes with a letter as the delimiter", shape("select q'!a'b;!' from dual", Oracle),
          "c:select t:q'!a'b;!' c:from c:dual");
    check("Oracle: a doubled quote is no end of a text", shape("select 'a'';b' x", Oracle), "c:select t:'a'';b' c:x");
    check("Oracle: a text never closed", shape("select 'a; b\nselect 2;", Oracle), "c:select T:'a; b\\nselect 2;");
    check("Oracle: alternative quotes never closed", shape("select q'[a; b'\nselect 2;", Oracle), "c:select T:q'[a; b'\\nselect 2;");
    check("Oracle: a quoted name never closed", shape("select \"a; b\nselect 2;", Oracle), "c:select T:\"a; b\\nselect 2;");
    check("Oracle: a comment never closed", shape("select 1 /* a; b\nselect 2;", Oracle), "c:select c:1 C:/* a; b\\nselect 2;");
    check("Oracle: comments, the one to the end of the line with its line end", shape("select 1 -- a; 'b\n/* c; */ from dual", Oracle), "c:select c:1 #:-- a; 'b\\n #:/* c; */ c:from c:dual");
    check("Oracle: a character the lexer does not know is a token, and the quote behind it opens a text",
          shape("a \\'b;' c", Oracle), "c:a c:\\ t:'b;' c:c");
    check("Oracle: REM in a script is a word, its line for the reader of the script to judge",
          shape("rem a\nselect 1", Oracle), "c:rem c:a c:select c:1");
    check("Oracle: positions behind a character of two units", shape(QString::fromUtf8("select '\xF0\x9F\x98\x80;' x, 'y'"), Oracle),
          QString::fromUtf8("c:select t:'\xF0\x9F\x98\x80;' c:x c:, t:'y'"));

    check("MySQL: a backslash escapes the quote", shape("select 'C:\\'; select 2;", MySql), "c:select T:'C:\\'; select 2;");
    check("MySQL: and does not with NO_BACKSLASH_ESCAPES", shape("select 'C:\\'; select 2;", MySql, NoBackslashEscapes),
          "c:select t:'C:\\' c:; c:select c:2 c:;");
    check("MySQL: double quotes hold a text", shape("select \"a\\\"b;\" x", MySql), "c:select t:\"a\\\"b;\" c:x");
    check("MySQL: and a name with ANSI_QUOTES", shape("select \"a;b\" x", MySql, AnsiQuotes), "c:select n:\"a;b\" c:x");
    check("MySQL: a name in backticks", shape("select `a;b` x", MySql), "c:select n:`a;b` c:x");
    check("MySQL: a name in backticks never closed", shape("select `a;b x", MySql), "c:select T:`a;b x");
    check("MySQL: a text never closed", shape("select 'a; b\nselect 2;", MySql), "c:select T:'a; b\\nselect 2;");
    check("MySQL: a comment never closed", shape("select 1 /* a; b", MySql), "c:select c:1 C:/* a; b");
    check("MySQL: a comment the server runs is one token", shape("select 1 /*!50000 + 'a;' */ ;", MySql), "c:select c:1 x:/*!50000 + 'a;' */ c:;");
    check("MySQL: without a version too", shape("/*! select 1; */ x", MySql), "x:/*! select 1; */ c:x");
    check("MySQL: MariaDB's form", shape("/*M!100000 select 1; */ x", MySql), "x:/*M!100000 select 1; */ c:x");
    check("MySQL: such a comment never closed", shape("/*!50000 select 1;", MySql), "X:/*!50000 select 1;");
    check("MySQL: line comments", shape("select 1 # a; 'b\n-- c; 'd\nfrom t", MySql), "c:select c:1 #:# a; 'b #:-- c; 'd c:from c:t");
    check("MySQL: two dashes without a blank are no comment", shape("select 1--2", MySql), "c:select c:1 c:- c:- c:2");
    check("MySQL: a backslash in code is a token, and the quote behind it opens a text", shape("x ibd\\'a;' y", MySql), "c:x c:ibd c:\\ t:'a;' c:y");
    check("MySQL: hexadecimal and bit values in quotes are texts", shape("select x'4D', b'10', 0x4D", MySql), "c:select t:x'4D' c:, t:b'10' c:, c:0x4D");

    check("PostgreSQL: dollar quotes are one text", shape("select $a$x; $$ 'y$a$ z;", Postgres), "c:select t:$a$x; $$ 'y$a$ c:z c:;");
    check("PostgreSQL: dollar quotes never closed", shape("select $a$x; $$ z;", Postgres), "c:select T:$a$x; $$ z;");
    check("PostgreSQL: a text never closed", shape("select 'a; b\nselect 2;", Postgres), "c:select T:'a; b\\nselect 2;");
    check("PostgreSQL: a text with escapes", shape("select E'a\\';b' x", Postgres), "c:select t:E'a\\';b' c:x");
    check("PostgreSQL: comments nest", shape("/* a /* b; */ c; */ x", Postgres), "#:/* a /* b; */ c; */ c:x");
    check("PostgreSQL: a nested comment never closed", shape("x /* a /* b; */ c;", Postgres), "c:x C:/* a /* b; */ c;");
    check("PostgreSQL: a backslash command ends with its line", shape("select 1 \\gset\n\nbegin;", Postgres), "c:select c:1 c:\\gset c:begin c:;");

    {
        // a new place to read from: behind a line that is a command of the client
        const QString text = "prompt it's\nselect 'a' from dual";
        toSqlTokens::Reader reader(text, Oracle);
        reader.next();
        reader.seek(text.indexOf('\n') + 1);
        QStringList rest;
        for (toSqlTokens::Token token = reader.next(); token.kind != toSqlTokens::End; token = reader.next())
            if (token.kind != toSqlTokens::Blank)
                rest << text.mid(token.start, token.end - token.start);
        check("reading on from another place", rest.join(' '), "select 'a' from dual");
    }

    QTextStream(stdout) << (Failed ? QString("%1 check(s) failed\n").arg(Failed) : QString("sql tokens: ok\n"));
    return Failed ? 1 : 0;
}
