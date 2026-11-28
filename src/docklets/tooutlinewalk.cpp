
/* BEGIN_COMMON_COPYRIGHT_HEADER
 *
 * TOra - An Oracle Toolkit for DBA's and developers
 *
 * Shared/mixed copyright is held throughout files in this product
 *
 * Portions Copyright (C) 2000-2001 Underscore AB
 * Portions Copyright (C) 2003-2005 Quest Software, Inc.
 * Portions Copyright (C) 2004-2013 Numerous Other Contributors
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation;  only version 2 of
 * the License is valid for this program.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program as the file COPYING.txt; if not, please see
 * http://www.gnu.org/licenses/old-licenses/gpl-2.0.txt.
 *
 *      As a special exception, you have permission to link this program
 *      with the Oracle Client libraries and distribute executables, as long
 *      as you follow the requirements of the GNU GPL in regard to all of the
 *      software in the executable aside from Oracle client libraries.
 *
 * All trademarks belong to their respective owners.
 *
 * END_COMMON_COPYRIGHT_HEADER */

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
