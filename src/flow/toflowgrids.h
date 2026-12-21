// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
#pragma once

class QWidget;

/** The grids of a tool as the Flow workspace draws them: rows with room in
 * them, a line under each row and none between the columns, headings at the
 * left, the last column running to the edge. Only how they are drawn: the
 * rows, their order, what is chosen and what can be edited stay the tool's. */
namespace toFlowGrids
{
    /** The grids under @a root, those made since the last call as well */
    void dress(QWidget *root);
    /** The grids under @a root as they were */
    void undress(QWidget *root);
}
