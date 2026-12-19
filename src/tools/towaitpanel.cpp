// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
#include "tools/towaitpanel.h"

#include "core/tolook.h"
#include "tools/toresulttableview.h"
#include "tools/towaitflow.h"

#include <QEvent>
#include <QSet>
#include <QTimer>

toWaitPanel::toWaitPanel(QWidget *parent)
    : QSplitter(Qt::Vertical, parent)
    , m_flow(new toWaitFlow(this))
    , m_grid(new toResultTableView(false, false, this))
{
    addWidget(m_flow);
    addWidget(m_grid);
    setCollapsible(1, false);
    setStretchFactor(1, 1);
    setFocusProxy(m_grid);
    m_flow->hide();
    connect(m_grid, &toResultTableView::modelChanged, this, [this](toResultModel *model) {
        m_flow->hide();
        if (!model)
            return;
        connect(model, &QAbstractItemModel::rowsInserted, this, &toWaitPanel::schedule);
        connect(model, &QAbstractItemModel::modelReset, this, &toWaitPanel::schedule);
        connect(model, &QAbstractItemModel::layoutChanged, this, &toWaitPanel::schedule);
        connect(model, &toResultModel::done, this, &toWaitPanel::schedule);
        schedule();
    });
}

void toWaitPanel::showSession(const QString &id, const QString &user)
{
    m_id = id;
    m_user = user;
    m_grid->refreshWithParams(toQueryParams() << id);
}

void toWaitPanel::clearSession()
{
    m_id.clear();
    m_flow->hide();
}

void toWaitPanel::changeEvent(QEvent *event)
{
    QSplitter::changeEvent(event);
    if (event->type() == QEvent::StyleChange)
        schedule();
}

void toWaitPanel::schedule()
{
    if (m_queued)
        return;
    m_queued = true;
    QTimer::singleShot(0, this, [this] {
        m_queued = false;
        updateChain();
    });
}

void toWaitPanel::updateChain()
{
    const auto *model = m_grid->model();
    if (toLook::theme() != toLook::Theme::Flow || !model || m_id.isEmpty()
        || !model->failure().isEmpty() || model->rowCount() == 0
        || m_grid->params().isEmpty() || QString(m_grid->params().first()) != m_id)
    {
        m_flow->hide();
        return;
    }

    // Match the aliases in SQLLockWaitsPg and SQLLockWaitsMySQL. Never use
    // a statement, a transaction's age or a process state to infer a wait.
    QStringList fields;
    for (const auto &header : model->headers())
        fields.append(header.name_orig);
    const int session = fields.indexOf("Session");
    const int relation = fields.indexOf("Relation");
    const int user = fields.indexOf("User");
    const int blocker = fields.indexOf("Blocking session");
    const int waiter = fields.indexOf("Waiting session");
    const int age = fields.indexOf("Waiting for");
    QList<toWaitFlow::Node> blockers, waiters;
    QSet<QString> before, after;
    for (int row = 0; row < model->rowCount(); ++row)
    {
        const auto cell = [model, row](int column) {
            return column < 1 ? QString() : model->index(row, column).data(Qt::UserRole).toString().simplified();
        };
        const auto append = [&](bool incoming, const QString &id, const QString &label, const QString &detail) {
            auto &seen = incoming ? before : after;
            if (id.isEmpty() || id == m_id || seen.contains(id))
                return;
            seen.insert(id);
            (incoming ? blockers : waiters).append(toWaitFlow::Node{id, label, detail});
        };
        if (session > 0 && relation > 0)
        {
            const QString direction = cell(relation);
            if (direction == "blocks it" || direction == "waits for it")
                append(direction == "blocks it", cell(session), cell(user), {});
        }
        else if (blocker > 0 && waiter > 0)
        {
            if (cell(blocker) == m_id)
                append(false, cell(waiter), {}, cell(age));
            if (cell(waiter) == m_id)
                append(true, cell(blocker), {}, {});
        }
    }
    if (blockers.isEmpty() && waiters.isEmpty())
    {
        m_flow->hide();
        return;
    }
    m_flow->setChain({m_id, m_user, {}}, blockers, waiters);
    m_flow->show();
}
