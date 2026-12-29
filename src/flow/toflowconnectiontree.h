// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
#pragma once

#include "core/toconnection.h"

#include <QtCore/QPointer>
#include <QtCore/QSet>
#include <QtWidgets/QWidget>

class QAction;
class QLineEdit;
class QMenu;
class QTreeWidget;
class QTreeWidgetItem;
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

        /** The schema that a connection works in: the one of the tab in front */
        void setSchema(const QString &schema, toConnection *connection);
        /** Reads the objects of the connection in front again */
        void reload();
        /** Colors of the appearance in effect */
        void restyle();
        /** The open connection of the row chosen, made the one in front; nullptr if the row has none */
        toConnection *takeChosen();

        // The chosen row is a saved connection that is not open: it is connected,
        // as a double click does (which opens its editor). False when it is not such a row.
        bool connectChosen();
        /** An SQL Editor on that connection: the one it has, or with @a another (or none there) a new one */
        void editorOn(toConnection *connection, bool another);

    private:
        void fill();
        /** The kinds and objects under an open connection's row */
        void fillObjects(QTreeWidgetItem *row, toConnection *connection);
        /** The columns of a table's or view's row, from the local index */
        void fillColumns(QTreeWidgetItem *row);
        void filter(const QString &text);
        void activated(QTreeWidgetItem *item);
        /** What can be done with the row, at a right click */
        void menu(const QPoint &where);
        void fillMenu(QMenu &menu, QTreeWidgetItem *item);
        /** The rows that show, each by the texts from its connection down; a row chosen by such a path */
        QStringList paths(int most) const;
        QString pathOf(const QTreeWidgetItem *item) const;
        QString choosePath(const QString &path);
        /** An object in a Schema Browser of its connection */
        void browse(toConnection *connection, const QString &schema, const QString &kind, const QString &name);
        /** Has the index built, or the schema added to it */
        void read(toConnection *connection, const QString &schema);
        void progressed(int done, int total, const QString &what);
        QString schemaOf(toConnection *connection) const;
        /** The schema an object's row was listed for */
        static QString schemaOf(const QTreeWidgetItem *object);
        static QString kindOf(const QTreeWidgetItem *object);
        toConnection *connectionOf(QTreeWidgetItem *item) const;
        void showEvent(QShowEvent *event) override;

        toViewConnections *Panel;
        QAction *Browser;
        QLineEdit *Filter;
        QTreeWidget *Tree;
        QMenu *RowMenu = nullptr;
        // the schema the tab in front works in, and the connection it is of
        QString Schema;
        QPointer<toConnection> SchemaIn;
        // connections whose row the user opened, and what was read for that: once each
        QSet<QString> Asked, Tried;
        // open connections seen so far; a saved one was opened from here and has not shown up yet
        QSet<QString> Known;
        bool Wanted = false;
        // rows the user has closed or opened, by connection and kind
        QSet<QString> Open, Closed;
        bool Filling = false;
};
