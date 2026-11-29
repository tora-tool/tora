// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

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
