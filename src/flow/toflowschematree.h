// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
#pragma once

#include <QtWidgets/QWidget>

#include <QtCore/QSet>

class QAction;
class QLabel;
class QLineEdit;
class QPushButton;
class QTreeWidget;
class QTreeWidgetItem;

/** The objects of the schema in front, by kind, for the column at the left
 * of the Flow workspace. It reads the local index alone, so showing it never
 * holds the window; where the index lacks the schema it has it read, in the
 * background. The full Schema Browser stays the place to work on an object;
 * Enter or a double click opens it. */
class toFlowSchemaTree : public QWidget
{
        Q_OBJECT;
    public:
        /** @param browser the action that opens the Schema Browser tool */
        toFlowSchemaTree(QAction *browser, QWidget *parent);

        /** Shows this schema of the connection in front; the same again reads the index again */
        void show(const QString &connection, const QString &schema);
        void reload();
        /** Colors of the appearance in effect */
        void restyle();

    private:
        void fill();
        void filter(const QString &text);
        /** Has the index built, or this schema added to it */
        void read();
        void progressed(int done, int total, const QString &what);
        void showEvent(QShowEvent *event) override;

        QAction *Browser;
        QLabel *Where, *Note;
        QLineEdit *Filter;
        QTreeWidget *Tree;
        QPushButton *Open, *Read;
        QString Connection, Schema;
        // what a reading was started for by itself: once each, so a schema that cannot be read is not asked for again and again
        QSet<QString> Tried;
        bool Missing = false;
};
