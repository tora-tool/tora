// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include "core/tora_export.h"

#include <QtCore/QByteArray>
#include <QtCore/QString>
#include <QtCore/QVariant>

// Render a typed SQL literal that round-trips the grid value, including quotes,
// semicolons and line breaks. Callers supply all dialect settings.
namespace toSqlLiteral
{
    enum Dialect { Oracle, MySql, PostgreSql, Other };

    // Oracle shows dates and timestamps in the formats of its session; the
    // same formats read them back. timestampTz is the one for WITH TIME ZONE
    struct Formats
    {
        QString date, timestamp, timestampTz;
    };

    // a text as a string literal
    TORA_EXPORT QString text(Dialect dialect, const QString &value);
    // a text too long for a string literal of Oracle (over 4,000 bytes), or
    // of a CLOB: TO_CLOB('...') || TO_CLOB('...'); elsewhere as text()
    TORA_EXPORT QString longText(Dialect dialect, const QString &value);
    // bytes: HEXTORAW('..') (Oracle, up to 2,000 bytes; more cannot be
    // written as a literal there: NULL with a comment that says so),
    // X'..' (MySQL), '\x..' (PostgreSQL)
    TORA_EXPORT QString binary(Dialect dialect, const QByteArray &bytes);
    // Choose SQL literals using both the reported column type and runtime value.
    // Emit NULL for nulls.
    TORA_EXPORT QString value(Dialect dialect, const QString &type, const QVariant &value, const Formats &formats);
}
