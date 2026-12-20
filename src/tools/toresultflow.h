// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
#pragma once

class QTabWidget;
class toResultTableView;

namespace toResultFlow
{
    /** Show the optional Flow chart beside the SQL Editor's result grid. */
    void attach(QTabWidget *tabs, toResultTableView *grid);
}
