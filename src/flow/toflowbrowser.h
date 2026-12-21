// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
#pragma once

#include <QtCore/QHash>
#include <QtCore/QList>
#include <QtCore/QObject>
#include <QtCore/QPointer>

class QAction;
class QHBoxLayout;
class QLabel;
class QLineEdit;
class QSplitter;
class QTabWidget;
class QTableView;
class QToolBar;
class QToolButton;
class QWidget;
class toBrowser;

/** The Schema Browser as the Flow workspace shows it: the kind of object and
 * Refresh over the list of names, the filter right above the names, the
 * object's name and what can be done with it over its tabs. Nothing of the
 * browser changes but where its parts stand: every control here triggers the
 * browser's own action, and undo() puts all back. */
class toFlowBrowser : public QObject
{
        Q_OBJECT;
    public:
        explicit toFlowBrowser(toBrowser *browser);

        /** What the browser shows now, taken over into the head and the feet */
        void sync();
        /** Colors of the appearance in effect */
        void restyle();
        /** The browser as it was */
        void undo();

    private:
        struct Side
        {
            QPointer<QSplitter> page;
            QPointer<QWidget> wrap, old;
            QPointer<QLineEdit> names;
            QPointer<QToolButton> funnel;
            QPointer<QLabel> count;
            QList<QPointer<QToolBar>> bars;
        };
        void dressPage(QSplitter *page);
        void fillActions(const Side &side);
        const Side *front() const;
        /** Names beside the head's pictures while there is room for them */
        void fitActions();
        bool eventFilter(QObject *watched, QEvent *event) override;

        QPointer<toBrowser> Browser;
        QPointer<QTabWidget> Main;
        QPointer<QToolBar> OwnBar;
        QPointer<QWidget> Head, Left;
        QPointer<QToolButton> Kind, Refresh, Copy;
        QPointer<QLabel> Mark, Name;
        QHBoxLayout *Acts = nullptr;
        QList<QPointer<QToolButton>> ActButtons;
        QPointer<QSplitter> ActsOf;
        QPointer<QAction> FilterAct, ClearAct;
        QPointer<QLineEdit> Quick;
        QList<Side> Sides;
        QString Shown;
        int ShownWidth = -1;
        bool Undone = false;
};
