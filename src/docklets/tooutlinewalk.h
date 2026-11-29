// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include <QtCore/QList>
#include <QtCore/QString>

namespace SQLParser
{
    class Statement;
}

/** One name a piece of PL/SQL declares, as the Outline panel lists it */
struct toOutlineEntry
{
    enum Kind { Procedure, Function, Cursor, Type, Exception };

    Kind kind;
    QString name;
    /** Line of the name, counted from 1 at the start of the parsed text */
    int line;
};

/** The procedures, functions, cursors, types and exceptions a statement
 * declares at any depth, in the order they appear in the text. */
QList<toOutlineEntry> toOutlineWalk(const SQLParser::Statement &source);
