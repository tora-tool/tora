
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

#include "core/tora_export.h"
#include "core/tomainwindow.h"
#include "core/toeditwidget.h"
#include "core/tobackground.h"

#include <QLabel>
#include <QtCore/QPointer>
#include <QtCore/QHash>
#include <QtCore/QElapsedTimer>
#include <QtCore/QTimer>
#include <QMessageBox>
#include <QtWidgets/QComboBox>
#include <QtCore/QMap>

// Complete types for the signatures moc generates code for
Q_MOC_INCLUDE("widgets/todockbar.h")
Q_MOC_INCLUDE("widgets/totoolwidget.h")

class QComboBox;
class QLabel;
class QPlainTextEdit;
class QToolBar;
class QToolButton;
class QTimer;
class toBackgroundLabel;
class toConnection;
class toConnectionRegistry;
class toDockbar;
class toDocklet;
class toEditMenu;
class toFileMenu;
class toEditWidget;
class toLineChart;
class toMessage;
class toTool;
class toToolWidget;
class toToolWidget;
class toTreeWidget;
class toTreeWidgetItem;
class toWorkSpace;
class QProgressBar;

/**
 * This class defines the main window for TOra application
 *
 * NOTE: the abstract class toMainWindow defines an interface have to implement.
 */

/** The main toolbar's schema box: a drop-down the mouse wheel does not turn */
class toMainSchemaBox : public QComboBox
{
    public:
        using QComboBox::QComboBox;
    protected:
        void wheelEvent(QWheelEvent *event) override;
};

class toMain : public toMainWindow
{
        Q_OBJECT;

        /**
         * enable or disable buttons that need an active connection
         */
        //    void enableConnectionActions(bool enabled);

        void createActions();
        void createMenus();
        void createToolbars();
        void createStatusbar();
        void createDocklets();
        void createDockbars();

        /** The tools toolbar is the short one (QSettings Look/ToolsToolbar) */
        static bool compactTools();

        /** Shows the panels of a new profile and of the compact layout */
        void showStartPanels();

        /** A panel a new profile and the compact layout show */
        static bool startsShown(const toDocklet *let);

    public:

        /**
         * Create main window. Always NULL as parent.
         */
        toMain();

        /**
         * Get the current database connection
         * @return Reference to current connection.
         */
        //toConnection &currentConnection(void);

#ifdef TORA3_SESSION
        /** Export data to a map.
         * @param data A map that can be used to recreate the session.
         * @param prefix Prefix to add to the map.
         */
        virtual void exportData(std::map < QString,
                                QString > &data,
                                const QString &prefix);
        /** Import data
         * @param data Data to read from a map.
         * @param prefix Prefix to read data from.
         */
        virtual void importData(std::map < QString,
                                QString > &data,
                                const QString &prefix);
#endif


        /** Virtual methods inherited from toEditWidget */

        /** Handle events from toEditWidget subclasses */
        virtual void receivedFocus(toEditWidget *widget);

        /** Handle events from toEditWidget subclasses */
        virtual void lostFocus(toEditWidget *widget);

    signals:
        /** Invoked to start editing an SQL identifier.
         * @param str Identifier to start editing.
         */
        //void sqlEditor(const QString &str);

#ifdef TORA3_CHART
        /** Invoked when a new chart is created.
         */
        void chartAdded(toLineChart *chart);
        /** Invoked before a chart is destroyed.
         */
        void chartSetup(toLineChart *chart);
        /** Invoked before a chart is destroyed.
         */
        void chartRemoved(toLineChart *chart);
#endif

        /**
         * emitted when widgets related to editing.
         */
        void editEnabled(bool en);

    protected slots:
        /**
         * Close window
         * @param del If user interaction is allowed.
         * @return True if close was allowed, otherwise false.
         */
        //bool close();

        /** Used to enable/disable entries in the windows menu */
        void updateWindowsMenu();

        void updateConnectionsMenu();

        /** Check if object caching is done. */
        void checkCaching(void);

#ifdef TORA3_SESSION
        /** Save the current TOra session
         */
        void saveSession(void);
        /** Load a session (Merge with current)
         */
        void loadSession(void);
        /** Close all windows and connections.
         */
        void closeSession(void);
#endif

        /** Change current connection
         */
        void connectionSelectionChanged(void);
        void connectionsAdded();
        void showLocalIndex();


        /** Open a file in sql worksheet */
        void editOpenFile(const QString &file);

        /** Receive signal from toEditMenu */
        void openPreferences();

        /**
         * Return the toDockbar that manages the docklet. If none
         * currently manages the docklet, returns what will if the docklet
         * is shown.
         */
        virtual toDockbar* dockbar(toDocklet *let);

        /** Handles moving docklet to new dockbar */
        void moveDocklet(toDocklet *let, Qt::DockWidgetArea area);

        /** Show a panel at the side where it belongs, or take it away */
        void setDockletShown(toDocklet *let, bool shown);
        void showDocklet(toDocklet *let, bool shown) override
        {
            setDockletShown(let, shown);
        }

        /** Whether a panel is in the window: on screen, or a tab at a side */
        bool dockletShown(toDocklet *let) const;

        /** Set if a connection needs to be committed. Also updates visual feedback in interface.
         */
        void setNeedCommit(toToolWidget *tool, bool needCommit = true);
        /** Commit or roll back the work of the tool that holds it */
        void endTransactions(bool commit);

        /**
         * Set coordinates in the statusbar.
         *
         * Used to indicate current cursor position by child widgets.
         */
        void setCoordinates(int, int);

        /**
         * Create the default tool for the current connection.
         *
         * This is the tool with the highest priority, usually the SQL worksheet.
         */
        void createDefault(void);

        /**
         * allow tools to add custom menus (ie. File, Edit, Sql Editor)
         * without giving away public access to menubars.
         */
        void addCustomMenu(QMenu *);

        /** Add a connection */
        void addConnection(void);

        /** Remove a connection */
        bool delCurrentConnection(void);

        /** Handles menu selections
         * @param cmd Menu entry ID selected
         */
        void commandCallback(QAction *);

        /** handles callbacks for recent files menu */
        void recentCallback(QAction *);

        /** handles callbacks for the status bar */
        void statusCallback(QAction *action);

        /** handles callbacks for the status bar */
        void windowCallback(QAction *action);

        /** handles callbacks for the view menu */
        void viewCallback(QAction *action);

        /** View, Reset Layout: toolbars and panels as a new profile has them
         * (compact), or as TOra has had them (classic) */
        void resetLayout(bool compact);

        /** Flow leads the row with the connection, the others with the editing
         * icons: swapped only while the two stand as made, side by side */
        void lookChanged() override;

        void updateStatusMenu(void);

        /** Display status message */
        void displayMessage(void);

        /** Internal slot for handling status bar messages  */
        void showMessageImpl(QString, bool save, bool log);

        void slotActiveToolChaged(toToolWidget*);

        void newVersionAvalable();

        void updateMemory();

#ifdef QT_DEBUG
        // This function should diagnose focus "stealing"
        void reportFocus();
#endif

    protected:
        /** intercept close event from parent */
        void closeEvent(QCloseEvent *event);

    private:
        /** Exit waits, on the main event loop, for closed connections that
         *  are still in use; see docs/CONNECTION-OWNERSHIP.md. */
        enum ExitState { Running, Draining, Drained };
        ExitState m_exit = Running;
        QTimer *m_exitWatch = nullptr;
        QElapsedTimer m_exitWaited;
        QPointer<QMessageBox> m_exitQuestion;
        void watchExit();

    private:
        toWorkSpace &Workspace;

        /** The connections that have been opened in TOra. */
        toConnectionRegistry &Connections;

        /**
         * Handles available connections list in toolbar.
         */
        QComboBox *ConnectionSelection;
        // the schema of the tab in front (bindSchema), and what it follows
        class toMainSchemaBox *SchemaSelection = nullptr;
        QPointer<class toResultSchema> m_boundSchema;
        QList<QMetaObject::Connection> m_schemaFollow;
        void bindSchema(toToolWidget *tool);
        /**
         * The ID of the tool providing the SQL editor.
         */
        // QString SQLEditor;

        /**
         * A reference to the error dialog.
         */
        toMessage * Message;

        /**
         * Status message storage for status bar
         */
        QList<QString> StatusMessages;

        /** Toolbars, Edit, Tools, Connection */
        QToolBar *editToolbar, *toolsToolbar, *connectionToolbar;

        /** Toolbars for minimizing docklets*/
        toDockbar *leftDockbar = nullptr, *rightDockbar = nullptr, *bottomDockbar = nullptr;

        /** File menu, Recent files menu (child of fileMenu) - reference to a value held in singleton*/
        toFileMenu &fileMenu;

        /** Edit menu - reference to a value held in singleton*/
        toEditMenu &editMenu;

        /** View, Tools, Window, Help, Status menu. */
        QAction *resetCompactAct = nullptr, *resetClassicAct = nullptr;
        QMenu *viewMenu, *databaseMenu, *utilitiesMenu, *windowsMenu, *connectionsMenu, *helpMenu, *statusMenu;

        /** Current column/row label - diplayed in bottom right,  updated by worksheet widget*/
        QLabel *ColumnLabel, *RowLabel, *MemoryLabel;

        // the Flow workspace arranges the window when it is chosen (src/flow)
        void applyFrame();
        class toFlowShell *Shell = nullptr;
        // Shown while the session of the current tool has a transaction open
        QLabel *PendingLabel;
        // the tools that said they hold uncommitted work
        QList<QPointer<toToolWidget>> m_pending;
        // shown while the local index of a connection is read
        QProgressBar *IndexProgress;

        //! \brief Display current type of text edit selection (normal/block)
        QLabel * SelectionLabel;

        toBackground Poll;

        toBackgroundLabel* BackgroundLabel;

        QAction *helpCurrentAct, *helpContentsAct, *reportBugAct, *checkUpdatesAct, *aboutAct, *aboutQtAct;
        QAction *windowCloseAct, *windowCloseAllAct;

        QPlainTextEdit &loggingWidget;

        toToolWidget *lastToolWidget;
        QHash<const toConnection*, QPointer<toToolWidget>> m_lastOf;

#ifdef QT_DEBUG
        QTimer *reportTimer;
#endif
};
