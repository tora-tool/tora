// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
#pragma once

#include <QtCore/QList>
#include <QtCore/QObject>
#include <QtCore/QPointer>

class QTabBar;
class QTimer;
#include <functional>

class QAction;
class QButtonGroup;
class QComboBox;
class QDockWidget;
class QLabel;
class QMainWindow;
class QMenu;
class QStackedWidget;
class QToolBar;
class QToolButton;
class QWidget;
class toDockbar;
class toDocklet;
class toFlowChip;
class toFlowConnectionTree;

/** The Flow workspace: another arrangement of the main window around the
 * functions that are there. It owns none: each control triggers the QAction,
 * reads the model or shows the widget the classic window uses. Nothing
 * outside the look asks whether it is in effect.
 *
 * In effect: one command row in place of the icon rows, a column at the left
 * whose tool is chosen by rows at its bottom, the connection in the status
 * bar. Leaving gives back the arrangement that was there. */
class toFlowShell : public QObject
{
        Q_OBJECT;
    public:
        struct Parts
        {
            QMainWindow *window = nullptr;
            QList<QToolBar*> classicBars;       // hidden while Flow is in effect
            QList<toDockbar*> sideBars;         // the strips of vertical tabs
            QComboBox *connection = nullptr, *schema = nullptr;
            QAction *commit = nullptr, *rollback = nullptr, *newConnection = nullptr;
            QAction *open = nullptr, *save = nullptr, *search = nullptr;
            QAction *browser = nullptr;         // opens the Schema Browser tool
            QLabel *memory = nullptr;           // a diagnostic: not shown in Flow
            std::function<void(toDocklet*, bool)> showDocklet;
            std::function<void()> showStartPanels;
        };
        toFlowShell(const Parts &parts, QObject *parent);

        /** Brings the window in line with the workspace and appearance chosen */
        void apply();
        /** What has no signal of its own: the schema of the tab in front, auto commit */
        void refresh();

    public:
        // puts the "+" of the tab row where it belongs
        void placeNewTab();
        /** View menu entries for the other looks: the column shown, or the panels apart */
        QAction *columnAction() const { return ColumnAct; }
        /** View > Reset Layout: under the other looks the column is the
         * compact layout's, with the connections in front; the classic layout has no panels. */
        void resetColumn(bool shown);
        QAction *separateAction() const { return SeparateAct; }

    protected:
        bool eventFilter(QObject *watched, QEvent *event) override;

    private:
        void enter();
        void leave();
        void build();
        void restyle();
        /** The column at the left in the other looks: the panels as its pages, the rest of the window theirs */
        void enterColumn();
        void leaveColumn();
        void restyleColumn();
        void fillPages();
        void emptyPages();
        void choosePage(int index);
        // the panels that are pages of the column: the outline only outside the workspace look
        QList<toDocklet*> columnLets() const;
        /** The tabs of the tools and the rows of the SQL editors, as this workspace draws them */
        void dress();
        void undress();
        /** The Assistant's column under one header row, as the column at the left has; or as its panel came */
        void frameAssistant(bool on);
        QToolButton *barButton(QWidget *parent, const QString &icon, const QString &text, QAction *action);

        Parts P;
        bool Built = false, In = false, ColumnIn = false;
        QAction *ColumnAct = nullptr, *SeparateAct = nullptr;
        bool TopInRow = false;   // the appearance and column buttons stand in the command row
        // top row
        QWidget *Brand = nullptr, *TopRight = nullptr;
        QLabel *BrandMark = nullptr;
        QToolButton *Look = nullptr, *LeftToggle = nullptr, *RightToggle = nullptr;
        // command row
        QToolBar *Bar = nullptr;
        toFlowChip *ConnectionChip = nullptr, *SchemaChip = nullptr;
        // the column at the left
        QDockWidget *Side = nullptr;
        QLabel *SideName = nullptr;
        QToolButton *SideAdd = nullptr, *SideRefresh = nullptr;
        toFlowConnectionTree *Schema = nullptr;
        QStackedWidget *Pages = nullptr;
        QButtonGroup *Rows = nullptr;
        QPointer<toDocklet> ConnectionsLet, ModelLet, AssistantLet, FilesLet, OutlineLet;
        QPointer<QWidget> ModelPage, FilesPage, OutlinePage;
        QPointer<QWidget> AssistantBar;   // stands where the Assistant panel's title bar was
        // the tabs of the tools
        QPointer<QTabBar> Tabs;
        QPointer<QToolButton> NewTab;
        QTimer *Tick = nullptr;
        // the appearance the tabs' marks were drawn for
        QString Tone;
        // status bar
        QWidget *Status = nullptr;
        QLabel *State = nullptr, *StatusConnection = nullptr, *Commit = nullptr, *Message = nullptr;
        // (icon name, button): tinted again when the appearance changes
        struct Tinted { QPointer<QToolButton> button; QString icon; int role; };
        QList<Tinted> Icons;
};
