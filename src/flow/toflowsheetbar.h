// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
#pragma once

#include <QtCore/QPointer>
#include <QtWidgets/QToolButton>
#include <QtWidgets/QWidget>

class QAction;
class QLabel;
class QMenu;
class QToolBar;

/** A button of the editor's row in the Flow workspace: an outline icon, the
 * name, and the key in a quieter tone. It shows and triggers an action of the
 * tool and follows what the action allows. */
class toFlowBarButton : public QToolButton
{
        Q_OBJECT;
    public:
        enum Kind { Plain, Primary, Outlined };
        toFlowBarButton(QAction *action, const QString &icon, const QString &name, Kind kind, QWidget *parent);

        QSize sizeHint() const override;
        QSize minimumSizeHint() const override { return sizeHint(); }

    protected:
        void paintEvent(QPaintEvent *event) override;

    private:
        void follow();

        QPointer<QAction> Action;
        QString Icon, Name, Key;
        Kind Sort;
};

/** The row above the editor of a SQL Editor tab in the Flow workspace.
 *
 * It stands in for the tab's own toolbar, which stays as it is, out of sight:
 * every button here triggers one of that toolbar's actions, found by the role
 * the tool gave it, and everything else of the toolbar is in the "..." menu. */
class toFlowSheetBar : public QWidget
{
        Q_OBJECT;
    public:
        /** @param toolbar the tool's own row of actions */
        toFlowSheetBar(QToolBar *toolbar, QWidget *parent);

        /** Colors of the appearance in effect */
        void restyle();
        /** The tool's own row that this one stands for */
        QToolBar *bar() const { return Bar; }

    protected:
        void paintEvent(QPaintEvent *event) override;
        void resizeEvent(QResizeEvent *event) override;
        /** Narrow enough for a small window: what does not fit goes under More */
        QSize minimumSizeHint() const override { return QSize(300, sizeHint().height()); }

    private:
        void fillMore();
        /** Show what the width has room for, the rest under More */
        void fit();

        struct Part
        {
            QPointer<QWidget> button;
            QAction *action;
            QString role;
            bool plain;
        };
        QList<Part> Parts;
        QList<QAction*> Dropped;
        bool TabWord = false;

        QPointer<QToolBar> Bar;
        QList<QAction*> Placed;
        QToolButton *More;
        QMenu *MoreMenu;
        QLabel *ThisTab = nullptr, *Keeps = nullptr;
};
