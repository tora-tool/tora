// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.


#include "parsing/topgnames.h"

#include <QtCore/QSet>

namespace toPgNames
{

bool reserved(const QString &word)
{
    static const QSet<QString> words
    {
        "all", "analyse", "analyze", "and", "any", "array", "as", "asc", "asymmetric", "authorization",
        "binary", "both", "case", "cast", "check", "collate", "collation", "column", "concurrently",
        "constraint", "create", "cross", "current_catalog", "current_date", "current_role",
        "current_schema", "current_time", "current_timestamp", "current_user", "default", "deferrable",
        "desc", "distinct", "do", "else", "end", "except", "false", "fetch", "for", "foreign", "freeze",
        "from", "full", "grant", "group", "having", "ilike", "in", "initially", "inner", "intersect",
        "into", "is", "isnull", "join", "lateral", "leading", "left", "like", "limit", "localtime",
        "localtimestamp", "natural", "not", "notnull", "null", "offset", "on", "only", "or", "order",
        "outer", "overlaps", "placing", "primary", "references", "returning", "right", "select",
        "session_user", "similar", "some", "symmetric", "system_user", "table", "tablesample", "then",
        "to", "trailing", "true", "union", "unique", "user", "using", "variadic", "verbose", "when",
        "where", "window", "with"
    };
    return words.contains(word.toLower());
}

bool needsQuotes(const QString &name)
{
    if (name.isEmpty())
        return true;
    for (qsizetype i = 0; i < name.size(); ++i)
    {
        const QChar c = name[i];
        if (c.unicode() > 127)
            continue;
        const bool lower = c >= 'a' && c <= 'z';
        const bool digit = c >= '0' && c <= '9';
        if (i == 0 ? !(lower || c == '_') : !(lower || digit || c == '_' || c == '$'))
            return true;
    }
    return reserved(name);
}

QString quote(const QString &name)
{
    if ((name.size() > 1 && name.startsWith('"') && name.endsWith('"')) || !needsQuotes(name))
        return name;
    return exact(name);
}

QString exact(const QString &name)
{
    if (name.isEmpty())
        return name;
    return QChar('"') + QString(name).replace('"', QString::fromLatin1("\"\"")) + QChar('"');
}

}
