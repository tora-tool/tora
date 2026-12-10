// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include "tools/toimportassist.h"

#include <QtWidgets/QWidget>

class QLabel;
class QPlainTextEdit;
class QPushButton;
class QTreeWidget;
class QTreeWidgetItem;

// Pending Changes: what was proposed for the files of an assisted import,
// with what TOra measured, and the only place a change is approved
// (docs/ASSISTED-IMPORT-PLAN.md, the second rule). A step waits here until
// the user ticks it and presses Approve; nothing is ticked to begin with.
// Mechanical steps may be approved together; of a judgment step each item
// is shown and ticked by itself.
//
// This class is the user's hand: it alone makes a toImportUser, and it
// makes one only in the handlers of its own buttons. The assistant's tools
// cannot press them: the widget is marked "assistantGate" and the control
// tools pass it over.
class toImportPending : public QWidget
{
        Q_OBJECT;
    public:
        toImportPending(toImportAssist *assist, QWidget *parent);

        // What waits for the user
        int pending() const;
        // The last thing an approval, a refusal or a taking back answered
        QString lastMessage() const { return Message; }

    public slots:
        void approveTicked();
        void tickMechanical();
        void declineSelected();
        void takeBackSelected();

    private slots:
        void refresh();
        void showDetail();

    private:
        QString selectedStep() const;
        void answered(const QString &error, const QString &done);

        toImportAssist *Assist;
        QLabel *Note;
        QTreeWidget *Tree;
        QPlainTextEdit *Detail;
        QPushButton *ApproveButton, *TickButton, *DeclineButton, *TakeBackButton;
        QString Message;
};
