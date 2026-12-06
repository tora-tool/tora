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

// A password has no place in a message: an error of the database quotes the
// statement that failed, and "CREATE USER ... IDENTIFIED BY ..." carries one.
// Everything TOra shows or writes about a statement goes through mask():
// errors, the status line and its history, the list of statements run, the
// logs. The statement that is sent to the database is never changed.
namespace toPasswordMask
{
    // the text with each password in it replaced by ********, quotes kept:
    //   IDENTIFIED BY x, IDENTIFIED BY "x", IDENTIFIED BY 'x' (and
    //   IDENTIFIED WITH plugin BY|AS 'x', IDENTIFIED BY VALUES 'x'), a
    //   REPLACE x behind it; PASSWORD 'x', PASSWORD = 'x', PASSWORD('x'),
    //   SET PASSWORD FOR u = 'x'; CONNECT user/x of SQL*Plus
    TORA_EXPORT QString mask(const QString &text);
}
