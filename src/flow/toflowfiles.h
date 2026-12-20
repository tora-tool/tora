// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
#pragma once

#include <QtWidgets/QWidget>

class QLineEdit;
class QToolButton;
class QTreeView;
class toViewDirectory;

/** The files of a folder as a tree, for the column at the left of the Flow
 * workspace: folders open in place, a file opens in the editor.
 *
 * It shows the Directory panel's own list of files (its folder, its kinds of
 * file) and opens a file the way that panel does. */
class toFlowFiles : public QWidget
{
        Q_OBJECT;
    public:
        toFlowFiles(toViewDirectory *panel, QWidget *parent);

        /** Colors of the appearance in effect */
        void restyle();

    private:
        void root(const QString &folder);

        toViewDirectory *Panel;
        QLineEdit *Path;
        QToolButton *Up, *Choose, *All;
        QTreeView *Tree;
};
