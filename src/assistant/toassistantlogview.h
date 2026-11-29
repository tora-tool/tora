// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams

#pragma once

#include <QtWidgets/QWidget>

class QCheckBox;
class QPlainTextEdit;
class QSortFilterProxyModel;
class QTableView;

/** The window that shows what agents did through TOra's tools: the table of
 * toAssistantLog, the newest at the end, with the whole of a call below it.
 */
class toAssistantLogView : public QWidget
{
        Q_OBJECT;
    public:
        explicit toAssistantLogView(QWidget *parent = nullptr);

    private:
        void showDetail();

        QTableView *m_table;
        QPlainTextEdit *m_detail;
        QCheckBox *m_onlyActs;
        QSortFilterProxyModel *m_shown;
};
