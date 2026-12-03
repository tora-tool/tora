// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include "widgets/totoolwidget.h"

#include <QtCore/QElapsedTimer>
#include <QtCore/QHash>

class QAction;
class QComboBox;
class QLabel;
class QMenu;
class QPlainTextEdit;
class QSortFilterProxyModel;
class QStandardItemModel;
class QTabWidget;
class QTreeWidget;
class toRefreshCombo;
class toResultParam;
class toResultTableView;

/** Server Tuning on a MySQL connection: what the server is doing.
 *
 * Overview: the measures a DBA looks at first, with rates per second since
 * the last refresh (since the server started, the first time). Status: every
 * counter of SHOW GLOBAL STATUS, with its rate. Variables: the server's and
 * the session's settings, which can be changed. InnoDB: SHOW ENGINE INNODB
 * STATUS. Reports: the sys schema's views of statements, tables, indexes,
 * files, waits and memory. What the login may not read is said in place.
 */
class toMySqlServer : public toToolWidget
{
        Q_OBJECT;
    public:
        toMySqlServer(toTool &tool, QWidget *parent, toConnection &connection);

    public slots:
        void refresh();
        void slotWindowActivated(toToolWidget *widget) override;

    private:
        void readStatus();
        void showOverview();
        void showStatus();
        void readInnoDb();
        void showReport();
        // the rate of a counter: since the last refresh, or since the server started
        QString rate(const QString &name) const;
        double rateValue(const QString &name, bool *ok) const;
        bool readable(const QString &sql);

        QTabWidget *Tabs;
        QTreeWidget *Overview;
        QStandardItemModel *StatusModel;
        QSortFilterProxyModel *StatusFilter;
        toResultParam *Variables;
        QPlainTextEdit *InnoDb;
        QComboBox *ReportChoice = nullptr;
        toResultTableView *Report = nullptr;
        QLabel *Since;
        toRefreshCombo *Refresh;
        QAction *RefreshAct;
        QMenu *ToolMenu = nullptr;

        QHash<QString, QString> Status, Variable, Previous;
        double Seconds = 0;       // between the last two readings; 0: the first
        QElapsedTimer LastRead;
};
