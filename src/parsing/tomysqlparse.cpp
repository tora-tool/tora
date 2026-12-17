// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "parsing/tomysqlparse.h"

#include <QtCore/QRegularExpression>
#include <QtCore/QString>

void toMySqlParse::setUp(MySQLLexer &lexer, MySQLParser *parser, int version, bool ansiQuotes, bool noBackslashEscapes)
{
    // The character sets of MySQL 8.4 (SHOW CHARACTER SET), for the
    // introducer of a string: _utf8mb4'text'. utf8 is the old name of utf8mb3.
    static const char *const charSets[] = {
        "armscii8", "ascii", "big5", "binary", "cp1250", "cp1251", "cp1256", "cp1257", "cp850", "cp852", "cp866", "cp932",
        "dec8", "eucjpms", "euckr", "gb18030", "gb2312", "gbk", "geostd8", "greek", "hebrew", "hp8", "keybcs2", "koi8r",
        "koi8u", "latin1", "latin2", "latin5", "latin7", "macce", "macroman", "sjis", "swe7", "tis620", "ucs2", "ujis",
        "utf16", "utf16le", "utf32", "utf8", "utf8mb3", "utf8mb4"
    };
    lexer.charSets.clear();
    for (const char *name : charSets)
        lexer.charSets.insert(std::string("_") + name);
    const int server = version > 0 ? version : NewestVersion;
    std::set<toMySqlGrammar::SqlMode> modes;
    if (ansiQuotes)
        modes.insert(toMySqlGrammar::SqlMode::AnsiQuotes);
    if (noBackslashEscapes)
        modes.insert(toMySqlGrammar::SqlMode::NoBackslashEscapes);
    lexer.serverVersion = server;
    lexer.sqlModes = modes;
    if (parser)
    {
        parser->serverVersion = server;
        parser->sqlModes = modes;
    }
}

void toMySqlParse::prepare(antlr4::CommonTokenStream &tokens, bool ansiQuotes)
{
    if (ansiQuotes)
        return;
    for (antlr4::Token *token : tokens.getTokens())
        if (token->getType() == MySQLLexer::DOUBLE_QUOTED_TEXT)
            if (auto *writable = dynamic_cast<antlr4::WritableToken*>(token))
                writable->setType(MySQLLexer::SINGLE_QUOTED_TEXT);
}

int toMySqlParse::version(const QString &text)
{
    static const QRegularExpression number("^(\\d+)\\.(\\d+)\\.(\\d+)");
    const QRegularExpressionMatch found = number.match(text.trimmed());
    if (!found.hasMatch())
        return 0;
    return found.captured(1).toInt() * 10000 + found.captured(2).toInt() * 100 + found.captured(3).toInt();
}
