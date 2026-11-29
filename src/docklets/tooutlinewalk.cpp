// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "docklets/tooutlinewalk.h"
#include "parsing/tsqlparse.h"

#include <algorithm>

QList<toOutlineEntry> toOutlineWalk(const SQLParser::Statement &source)
{
    using SQLParser::Token;

    QList<toOutlineEntry> entries;
    const QMultiMap<QString, const Token*> declarations = source.declarations();
    for (auto i = declarations.begin(); i != declarations.end(); ++i)
    {
        const Token &node = *i.value();
        if (node.getTokenUsageType() != Token::Declaration)
            continue;

        toOutlineEntry entry;
        switch (node.getTokenType())
        {
            case Token::L_PROCEDURENAME:
                entry.kind = toOutlineEntry::Procedure;
                break;
            case Token::L_FUNCTIONNAME:
                entry.kind = toOutlineEntry::Function;
                break;
            case Token::L_CURSORNAME:
                entry.kind = toOutlineEntry::Cursor;
                break;
            case Token::L_DATATYPE:
                entry.kind = toOutlineEntry::Type;
                break;
            case Token::L_EXCEPTIONNAME:
                entry.kind = toOutlineEntry::Exception;
                break;
            default:
                continue;
        }
        entry.name = i.key();
        entry.line = int(node.getValidPosition().getLine());
        entries.append(entry);
    }
    std::stable_sort(entries.begin(), entries.end(),
                     [](const toOutlineEntry &a, const toOutlineEntry &b) { return a.line < b.line; });
    return entries;
}
