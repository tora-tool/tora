// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include "core/tora_export.h"

#include <QtCore/QString>

// Database errors can echo SQL containing passwords. Mask statements and errors
// before display, history or logging. Send the original SQL to the database.
namespace toPasswordMask
{
    // the text with each password in it replaced by ********, quotes kept:
    //   IDENTIFIED BY x, IDENTIFIED BY "x", IDENTIFIED BY 'x' (and
    //   IDENTIFIED WITH plugin BY|AS 'x', IDENTIFIED BY VALUES 'x'), a
    //   REPLACE x behind it; PASSWORD 'x', PASSWORD = 'x', PASSWORD('x'),
    //   SET PASSWORD FOR u = 'x'; CONNECT user/x of SQL*Plus
    TORA_EXPORT QString mask(const QString &text);

    // the same with the quotes gone too: ******** alone, which no database
    // takes for a value. For a statement that can get back to where it is
    // run: the masked one would run, and store the stars
    TORA_EXPORT QString unusable(const QString &text);
}
