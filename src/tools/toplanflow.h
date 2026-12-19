// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
#pragma once

#include <QPointer>
#include <QWidget>

class QComboBox;
class QTreeView;
class QModelIndex;

// A second view of the last completed plan. Navigation changes the tree
// selection only. It never asks the worksheet to execute or explain SQL.
class toPlanFlow final : public QWidget
{
    Q_OBJECT
public:
    explicit toPlanFlow(QWidget *parent);
    void attach(QTreeView *tree);

protected:
    void paintEvent(QPaintEvent *) override;
    void showEvent(QShowEvent *) override;

private:
    void populate();
    void select(const QModelIndex &index);
    QComboBox *steps;
    QPointer<QTreeView> source;
    QMetaObject::Connection selectionChanged;
    QMetaObject::Connection modelGone;
};
