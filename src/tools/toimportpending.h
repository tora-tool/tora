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

// Only Pending Changes can approve assisted import steps. Start with nothing
// selected. Mechanical steps allow batch approval, while judgment calls require
// individual selection (docs/ASSISTED-IMPORT-PLAN.md).
//
// Issue toImportUser only from button handlers. The assistantGate property
// excludes this widget from assistant controls.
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
        bool Filling = false;
};
