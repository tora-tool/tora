// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
#pragma once

#include <QList>
#include <QString>
#include <QWidget>

class toWaitFlow : public QWidget
{
public:
    explicit toWaitFlow(QWidget *parent = nullptr);

    struct Node
    {
        QString id;
        QString label;
        QString detail;
    };

    void setChain(const Node &center, const QList<Node> &blockers, const QList<Node> &waiters);
    QSize sizeHint() const override { return QSize(640, 204); }

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    Node m_center;
    QList<Node> m_blockers;
    QList<Node> m_waiters;
};
