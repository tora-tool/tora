
/* BEGIN_COMMON_COPYRIGHT_HEADER
 *
 * TOra - An Oracle Toolkit for DBA's and developers
 *
 * Shared/mixed copyright is held throughout files in this product
 *
 * Portions Copyright (C) 2000-2001 Underscore AB
 * Portions Copyright (C) 2003-2005 Quest Software, Inc.
 * Portions Copyright (C) 2004-2013 Numerous Other Contributors
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation;  only version 3 of
 * the License is valid for this program.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program as the file COPYING.txt; if not, please see
 * https://www.gnu.org/licenses/.
 *
 *      As a special exception, you have permission to link this program
 *      with the Oracle Client libraries and distribute executables, as long
 *      as you follow the requirements of the GNU GPL in regard to all of the
 *      software in the executable aside from Oracle client libraries.
 *
 * All trademarks belong to their respective owners.
 *
 * END_COMMON_COPYRIGHT_HEADER */

#pragma once

#include "widgets/totoolwidget.h"
#include "ui_tosessionsetupui.h"
#include "ui_tosessiondisconnectdlgui.h"
#include "core/tosettingtab.h"
#include "tools/toresultlong.h"

#include "tools/toresulttableview.h"

#include <QtCore/QPointer>
#include <QLabel>
#include <QMenu>
#include <QAction>

#include <list>

class QComboBox;
class QSplitter;
class QTabWidget;

class toConnection;
class toMain;
class toResultBar;
class toResultSchema;
class toResultItem;
class toResultSql;
class toResultPlanConnection;
class toResultLock;
class toResultLockNew;
class toResultStats;
class toResultTableView;
class toSGAStatement;
class toSessionFilter;
class toTreeWidgetItem;
class toWaitEvents;
class toWaitPanel;
class toRefreshCombo;

#define TO_SESSION_WAIT "toSession:SessionWait"
#define TO_SESSION_IO   "toSession:SessionIO"
#define TO_SESSION_TXN  "toSession:SessionTXN"

namespace ToConfiguration
{
    class Session : public ConfigContext
    {
            Q_OBJECT;
        public:
            Session() : ConfigContext("Session", ENUM_REF(Session,OptionTypeEnum)) {};
            enum OptionTypeEnum
            {
                KillProcUseKillProcBool = 17000,
                KillProcName,
                KillProcSID,
                KillProcSerial,
                KillProcInstance,
                KillProcInstanceBool,
                KillProcImmediate,
                KillProcImmediateBool,
                KillSessionModeInt
            };
            Q_ENUM(OptionTypeEnum)

            enum KillSessionModeEnum
            {
                Disconnect = 1,
                Kill,
                KillImmediate
            };
            QVariant defaultValue(int option) const;
    };
};

#include "result/tomvc.h"
#include "widgets/totableview.h"
#include "widgets/totreeview.h"

namespace Sessions
{
    class TableView : public Views::toTableView
    {
    public:
        using Views::toTableView::toTableView;
        int sizeHintForColumn(int column) const override;
        void fitSessionColumns();
    };

    struct Traits : public MVCTraits
    {
        static const bool AlternatingRowColorsEnabled = true;
        static const int  ShowRowNumber = NoRowNumber;
        static const bool ShowWorkingWidget = true;
        static const int  ColumnResize = RowColumResize;
        static const int  ContextMenuPolicy = Qt::DefaultContextMenu; // the widget's QWidget::contextMenuEvent() handler is called
        static const bool HideColumns = true;
        static const int  SelectionBehavior = QAbstractItemView::SelectRows;
        // every session, not the first 50: the rest were never read, so
        // they could not be seen, counted, filtered or disconnected
        static const toEventQuery::FETCH_MODE FetchMode = toEventQuery::READ_ALL;

        typedef TableView View;
    };

    class MVC
            : public TOMVC
              <
              ::Sessions::Traits,
              Views::DefaultTableViewPolicy,
              ::DefaultDataProviderPolicy
              >
    {
        Q_OBJECT;
    public:
        typedef TOMVC<
                ::Sessions::Traits,
                 Views::DefaultTableViewPolicy,
                ::DefaultDataProviderPolicy
                  > _s;
        MVC(QWidget *parent) : _s(parent)
        {};
        virtual ~MVC() {};
    };
}

/**
 * A result table displaying information about sessions
 */
class toResultSessions: public Sessions::MVC
{
    Q_OBJECT;

public:
    toResultSessions(QWidget *parent, const char *name = NULL);
signals:
    void queryDone();
protected:
    void observeDone() override;
};

class toSession : public toToolWidget
{
        typedef toToolWidget super;
        Q_OBJECT;

        toResultSessions  *Sessions;
        QTabWidget        *ResultTab;

        QWidget *CurrentTab;

        toResultSchema *Select;

        toSGAStatement    *CurrentStatement;
        toSGAStatement    *PreviousStatement;
        toResultItem      *Transaction;
        toResultLong      *LongOps;
        toResultStats     *SessionStatistics;

        toResultItem      *ConnectInfo;
        toResultTableView *LockedObjects;
        toResultLock      *PendingLocks;
        toResultTableView *AccessedObjects;
#ifdef TORA_EXPERIMENTAL
        toResultBar       *WaitBar;
        toResultBar       *IOBar;
#endif
        toWaitEvents      *Waits;
        QSplitter         *OpenSplitter;
        QSplitter         *StatisticSplitter;
        toSGAStatement    *OpenStatement;
        toResultTableView *OpenCursors;
        QString            LastSession;
        // session, SQL id and child number of the cursor chosen when the
        // list of open cursors was last read anew
        QStringList        KeptCursor;
        QPointer<QAbstractItemModel> KeptModel;
        // Oracle with more than one instance (tooraclecluster.h): the lists read
        // GV$, and a session is its SID on its instance
        bool Cluster = false;
        void clusterStatements();
        QString OwnInstance;
        // the instance of a row of the session list; empty on one instance
        QString instanceOf(const QModelIndex &session) const;
        // the values for a statement of one session: its SID (and what else is
        // given), then on a cluster its instance, which is every statement's last bind
        toQueryParams ofSession(const QModelIndex &session, toQueryParams values) const;
        // a tab that reads the instance connected to only: whether it may show
        // this session; says so in the status bar when not
        bool onOwnInstance(const QModelIndex &session, const QString &tab);
        bool cursorColumns(int &sqlId, int &child, int &address) const;
        QString cursorAddress(const QModelIndex &session, const QString &heading) const;
        QMenu             *ToolMenu;
        toRefreshCombo    *Refresh;
        QLabel            *Total;
        toSessionFilter   *SessionFilter;

        QAction *refreshAct;
        QAction *enableTimedAct;
        QAction *disableTimedAct;
        QAction *disconnectAct;

        // MySQL: the session's statement and plan, its locks, what it ran
        QAction *killQueryAct = nullptr;
        bool MySqlTransactions = false; // the login may read information_schema.innodb_trx
        bool OwnSessionsOnly = false;   // MySQL without PROCESS: the list holds the login's own sessions
        bool HiddenStatements = false;  // PostgreSQL without pg_read_all_stats: other users' statements are hidden
        QComboBox *PgSelect = nullptr;  // PostgreSQL: which sessions to show
        toResultSql *MySqlStatement = nullptr;
        toResultPlanConnection *MySqlPlan = nullptr;
        toWaitPanel *LockWaits = nullptr;
        toResultTableView *MetadataLocks = nullptr;
        toResultTableView *History = nullptr;
        toResultTableView *MySqlStatus = nullptr;
        toResultTableView *ConnectAttributes = nullptr;

        QString Session;
        QString Serial;

        //void updateSchemas(void);

        friend class toSessionSetting;
    public:
        toSession(QWidget *parent, toConnection &connection);
        ~toSession();

        bool canHandle(const toConnection &conn) override;

        static QString sessionKillProcOracle(ToConfiguration::Session::KillSessionModeEnum, const QMap<QString,QString> params);
    public slots:
        void enableStatistics(bool enable);

        void slotChangeTab(int);
        void slotChangeItem(const QModelIndex &current, const QModelIndex &previous);
        void slotChangeCursor();
        void slotCursorsRead();
        void slotRefresh(void);
        void slotRefreshTabs(void);
        void slotClusterChanged(const toConnection *changed);
        void slotEnableStatistics(void)
        {
            enableStatistics(true);
        }
        void slotDisableStatistics(void)
        {
            enableStatistics(false);
        }
        void slotCancelBackend(void);
        // MySQL: KILL QUERY / KILL; PostgreSQL: pg_cancel_backend / pg_terminate_backend
        void killSessions(bool wholeSession);
        void slotDisconnectSession(void);
        /** Oracle: ends the sessions selected in the list, by the statements
         * of the dialog. @param ask false: without showing the dialog (for
         * the smoke test), in the mode of the preference */
        void disconnectSelected(bool ask);
        void slotWindowActivated(toToolWidget*) override;
        void slotDone(void);
        void slotSelectAll(void);
        void slotSelectNone(void);
        void slotFilterChanged(const QString &text);
    private:
        void applyFilter();
        QString FilterText;
    protected:
        bool eventFilter(QObject *obj, QEvent *event) override;

        static const QString DISCONNECT;
        static const QString ALTER;
        static const QString KPROC;
};

#ifdef TOEXTENDED_MYSQL
#include "tosessionmysql.h"
#endif

class toSessionDisconnect : public QDialog, public Ui::toDisconnectDlg
{
    Q_OBJECT;
    friend class toSession;
public:
    /** @param sessionView the list of sessions, of which the selected rows are ended
     * @param sidColumn, serialColumn the columns of the list that hold SID and Serial# */
    // instanceColumn: the column that holds the instance on a cluster, or -1
    toSessionDisconnect(QAbstractItemView *sessionView, int sidColumn, int serialColumn, int instanceColumn, QWidget *parent = 0, const char *name = 0);
protected:
    enum ReturnType
    {
        Rejected = Rejected,
        Accepted =  QDialog::Accepted,
        Copy = 10
    };
private slots:
    void slotKillDisconnect();
    void slotKill();
    void slotKillImmediate();
    void slotCopy();
    void slotExecuteAll();
private:
    // the statements for the selected sessions, into the text
    void showStatements(ToConfiguration::Session::KillSessionModeEnum mode, bool immediate);
    QAbstractItemView *SessionView;
    int SidColumn, SerialColumn, InstanceColumn;
};

class toSessionSetting
    : public QWidget
    , public Ui::toSessionSetupUI
    , public toSettingTab
{
        Q_OBJECT;
        toTool *Tool;

    public:
        toSessionSetting(toTool *tool, QWidget* parent = 0, const char* name = 0);

        void saveSetting(void) override;
    private slots:
        void killProcToggled(bool);
        void composeKillProc();

    private:
};
