// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
#pragma once

#include <QtCore/QSet>
#include <QtWidgets/QWidget>

class QAction;
class QLineEdit;
class QMenu;
class QTreeWidget;
class QTreeWidgetItem;
class toConnection;
class toViewConnections;

/** The connections and, under each open one, the objects of its schema by
 * kind: the column at the left of the Flow workspace.
 *
 * It owns no function. The rows are the Connections panel's and a saved one
 * is opened by that panel; the objects come from the local index, so showing
 * them never holds the window and asks the database nothing. Showing the tree
 * never makes or widens an index: that takes the user's opening of the
 * connection's row, or their click on the row that offers it. An object is worked on in the Schema Browser. */
class toFlowConnectionTree : public QWidget
{
        Q_OBJECT;
    public:
        /** @param panel the Connections panel @param browser the action that opens the Schema Browser tool */
        toFlowConnectionTree(toViewConnections *panel, QAction *browser, QWidget *parent);

        /** The schema that the connection in front works in */
        void setSchema(const QString &schema);
        /** Reads the objects of the connection in front again */
        void reload();
        /** Colors of the appearance in effect */
        void restyle();

    private:
        void fill();
        /** The kinds and objects under an open connection's row */
        void fillObjects(QTreeWidgetItem *row, toConnection *connection);
        void filter(const QString &text);
        void activated(QTreeWidgetItem *item);
        /** What can be done with the row, at a right click */
        void menu(const QPoint &where);
        /** The object of a row in the Schema Browser of its connection */
        void browse(QTreeWidgetItem *item);
        /** Has the index built, or the schema added to it */
        void read(toConnection *connection, const QString &schema);
        // the changes to a table, each behind a window that shows its statements
        void tableMenu(QMenu *menu, toConnection *connection, const QString &name);
        void progressed(int done, int total, const QString &what);
        QString schemaOf(toConnection *connection) const;
        toConnection *connectionOf(QTreeWidgetItem *item) const;
        void showEvent(QShowEvent *event) override;

        toViewConnections *Panel;
        QAction *Browser;
        QLineEdit *Filter;
        QTreeWidget *Tree;
        QString Schema;
        // connections whose row the user opened, and what was read for that: once each
        QSet<QString> Asked, Tried;
        // open connections seen so far; a saved one was opened from here and has not shown up yet
        QSet<QString> Known;
        bool Wanted = false;
        // rows the user has closed or opened, by connection and kind
        QSet<QString> Open, Closed;
        bool Filling = false;
};
