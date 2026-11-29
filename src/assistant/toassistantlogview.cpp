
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
 * as published by the Free Software Foundation;  only version 2 of
 * the License is valid for this program.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program as the file COPYING.txt; if not, please see
 * http://www.gnu.org/licenses/old-licenses/gpl-2.0.txt.
 *
 *      As a special exception, you have permission to link this program
 *      with the Oracle Client libraries and distribute executables, as long
 *      as you follow the requirements of the GNU GPL in regard to all of the
 *      software in the executable aside from Oracle client libraries.
 *
 * All trademarks belong to their respective owners.
 *
 * END_COMMON_COPYRIGHT_HEADER */

#include "assistant/toassistantlogview.h"
#include "assistant/toassistantlog.h"

#include <QtCore/QSortFilterProxyModel>
#include <QtCore/QUrl>
#include <QtGui/QDesktopServices>
#include <QtGui/QFontDatabase>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QHeaderView>
#include <QtWidgets/QLabel>
#include <QtWidgets/QPlainTextEdit>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QScrollBar>
#include <QtWidgets/QSplitter>
#include <QtWidgets/QTableView>
#include <QtWidgets/QVBoxLayout>

namespace
{
    // Only what did something, if asked; and the colors of failing and declining
    class Shown : public QSortFilterProxyModel
    {
        public:
            using QSortFilterProxyModel::QSortFilterProxyModel;
            bool onlyActs = false;

            void setOnlyActs(bool only)
            {
                onlyActs = only;
                invalidateFilter();
            }

        protected:
            bool filterAcceptsRow(int row, const QModelIndex &parent) const override
            {
                return !onlyActs || sourceModel()->index(row, 0, parent).data(Qt::UserRole).toBool();
            }
    };
}

toAssistantLogView::toAssistantLogView(QWidget *parent)
    : QWidget(parent, Qt::Window)
{
    setWindowTitle(tr("What the assistant did"));
    resize(900, 560);
    QVBoxLayout *layout = new QVBoxLayout(this);

    QHBoxLayout *top = new QHBoxLayout;
    QLabel *about = new QLabel(tr("Every call an agent made to TOra's tools in this run of TOra, the newest last. "
                                  "What it ran or changed is also kept in a file for each day."), this);
    about->setWordWrap(true);
    top->addWidget(about, 1);
    m_onlyActs = new QCheckBox(tr("Only what &did something"), this);
    m_onlyActs->setToolTip(tr("Leave out the lookups: show statements, scripts, compiles, actions, files written and dialogs answered"));
    top->addWidget(m_onlyActs);
    layout->addLayout(top);

    Shown *shown = new Shown(this);
    shown->setSourceModel(&toAssistantLog::instance());
    m_shown = shown;

    QSplitter *split = new QSplitter(Qt::Vertical, this);
    m_table = new QTableView(split);
    m_table->setModel(m_shown);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setAlternatingRowColors(true);
    m_table->setShowGrid(false);
    m_table->verticalHeader()->hide();
    m_table->verticalHeader()->setDefaultSectionSize(m_table->fontMetrics().height() + 8);
    m_table->horizontalHeader()->setStretchLastSection(true);
    m_table->setColumnWidth(toAssistantLog::Time, 80);
    m_table->setColumnWidth(toAssistantLog::Connection, 190);
    m_table->setColumnWidth(toAssistantLog::What, 420);
    m_detail = new QPlainTextEdit(split);
    m_detail->setReadOnly(true);
    m_detail->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    m_detail->setPlaceholderText(tr("Choose a line above to see the whole call: what the agent gave the tool, and the answer."));
    split->setStretchFactor(0, 3);
    split->setStretchFactor(1, 2);
    layout->addWidget(split, 1);

    QHBoxLayout *bottom = new QHBoxLayout;
    QPushButton *folder = new QPushButton(tr("Open the &folder of the daily files"), this);
    folder->setEnabled(!toAssistantLog::instance().folder().isEmpty());
    connect(folder, &QPushButton::clicked, this, []()
    {
        QDesktopServices::openUrl(QUrl::fromLocalFile(toAssistantLog::instance().folder()));
    });
    bottom->addWidget(folder);
    bottom->addStretch();
    QPushButton *close = new QPushButton(tr("&Close"), this);
    connect(close, &QPushButton::clicked, this, &QWidget::close);
    bottom->addWidget(close);
    layout->addLayout(bottom);

    connect(m_onlyActs, &QCheckBox::toggled, this, [shown](bool only) { shown->setOnlyActs(only); });
    connect(m_table->selectionModel(), &QItemSelectionModel::currentRowChanged, this, [this]() { showDetail(); });
    connect(m_shown, &QAbstractItemModel::dataChanged, this, [this]() { showDetail(); });
    // the newest in sight, unless the user is reading further up
    connect(m_shown, &QAbstractItemModel::rowsInserted, this, [this]()
    {
        QScrollBar *bar = m_table->verticalScrollBar();
        if (bar->value() >= bar->maximum() - 2)
            m_table->scrollToBottom();
    });
    m_table->scrollToBottom();
}

void toAssistantLogView::showDetail()
{
    const QModelIndex current = m_shown->mapToSource(m_table->currentIndex());
    if (!current.isValid())
    {
        m_detail->clear();
        return;
    }
    const QString detail = toAssistantLog::instance().entry(current.row()).detail;
    if (m_detail->toPlainText() != detail)
        m_detail->setPlainText(detail);
}
