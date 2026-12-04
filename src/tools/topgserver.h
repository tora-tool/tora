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
class QSortFilterProxyModel;
class QStandardItemModel;
class QTabWidget;
class QTreeWidget;
class toRefreshCombo;
class toResultParam;
class toResultTableView;

/** Server Tuning on a PostgreSQL connection: what the server is doing.
 *
 * Overview: the measures a DBA looks at first, with rates per second since
 * the last refresh (since the statistics were last reset, the first time).
 * Statistics: every counter of pg_stat_database (summed over the
 * databases), the checkpointer, the background writer and WAL. Settings:
 * pg_settings, which can be changed for the sessions of the SQL Editor tabs
 * or for the server. Reports: tables, indexes, sizes, statements
 * (pg_stat_statements), replication. What the login may not read is said
 * in place.
 */
class toPgServer : public toToolWidget
{
        Q_OBJECT;
    public:
        toPgServer(toTool &tool, QWidget *parent, toConnection &connection);

    public slots:
        void refresh();
        void slotWindowActivated(toToolWidget *widget) override;

    private:
        void readStatus();
        // one row of a statistics view, its columns under "<prefix>.<column>"
        void readRow(const QString &prefix, const QString &sql);
        void showOverview();
        void showStatus();
        void showReport();
        QString rate(const QString &name) const;
        double rateValue(const QString &name, bool *ok) const;
        // the first problem reading it, or an empty string
        QString problem(const QString &sql);

        QTabWidget *Tabs;
        QTreeWidget *Overview;
        QStandardItemModel *StatusModel;
        QSortFilterProxyModel *StatusFilter;
        toResultParam *Settings;
        QComboBox *ReportChoice;
        QLabel *ReportNote;
        toResultTableView *Report;
        QLabel *Since;
        toRefreshCombo *Refresh;
        QAction *RefreshAct;
        QMenu *ToolMenu = nullptr;

        int Version = 0;            // server_version_num
        bool AllStats = false;      // may read every session's state (pg_read_all_stats)
        QString StatementsProblem;  // why pg_stat_statements cannot be read
        QHash<QString, QString> Status, Previous;
        QHash<QString, double> Base; // per prefix: seconds the counters have run
        double Seconds = 0;          // between the last two readings; 0: the first
        QElapsedTimer LastRead;
};
