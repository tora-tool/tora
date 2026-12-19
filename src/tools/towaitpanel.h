// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
#pragma once

#include <QSplitter>

class toResultTableView;
class toWaitFlow;

// The existing Lock Waits grid remains the source of truth in every theme.
class toWaitPanel final : public QSplitter
{
public:
    explicit toWaitPanel(QWidget *parent);
    toResultTableView *grid() const { return m_grid; }
    void showSession(const QString &id, const QString &user);
    void clearSession();

protected:
    void changeEvent(QEvent *event) override;

private:
    void schedule();
    void updateChain();

    toWaitFlow *m_flow;
    toResultTableView *m_grid;
    QString m_id;
    QString m_user;
    bool m_queued = false;
};
