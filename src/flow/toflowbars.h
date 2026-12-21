// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program
// with the Oracle Client libraries and distribute executables, as long
// as you follow the requirements of the GNU GPL in regard to all of the
// software in the executable aside from Oracle client libraries.

#pragma once

class QMenuBar;
class QWidget;

/** The toolbars inside the tools as the Flow workspace draws them: the
 * actions keep their names, keys and order, their pictures become the
 * workspace's outline marks in its colors. An action whose picture has no
 * outline mark keeps the picture it has. */
namespace toFlowBars
{
    /** The toolbars under @a root, actions added or given another picture
     * since the last call as well */
    void dress(QWidget *root);
    /** The same pictures in the colors of now, after light or dark changed */
    void restyle(QWidget *root);
    /** The pictures the tools gave */
    void undress(QWidget *root);

    /** The same three for the entries of a menu bar's menus, those under them as well */
    void dressMenus(QMenuBar *bar);
    void restyleMenus(QMenuBar *bar);
    void undressMenus(QMenuBar *bar);
}
