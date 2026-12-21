// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "tools/toimportpending.h"

#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QSet>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QHeaderView>
#include <QtWidgets/QLabel>
#include <QtWidgets/QPlainTextEdit>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QSplitter>
#include <QtWidgets/QTreeWidget>
#include <QtWidgets/QVBoxLayout>

#include <memory>

namespace
{
enum { StepRole = Qt::UserRole, ItemRole, ClassRole, StateRole, DeclinedRole };

QString stateText(toImportSession::State state)
{
    switch (state)
    {
        case toImportSession::Pending: return toImportPending::tr("Pending");
        case toImportSession::ApprovedElsewhere: return toImportPending::tr("Pending (approved elsewhere, not here)");
        case toImportSession::Approved: return toImportPending::tr("Approved");
        case toImportSession::Applied: return toImportPending::tr("Applied");
    }
    return QString();
}

bool waits(toImportSession::State state)
{
    return state == toImportSession::Pending || state == toImportSession::ApprovedElsewhere;
}

// The numbers of an evidence in a line: rows_in 309, rows_changed 12
QString numbers(const QJsonObject &evidence)
{
    QStringList parts;
    for (auto it = evidence.begin(); it != evidence.end() && parts.size() < 6; ++it)
        if (it.value().isDouble())
            parts << QStringLiteral("%1 %2").arg(it.key()).arg(qint64(it.value().toDouble()));
    return parts.join(QStringLiteral(", "));
}

// What a result of the recomputation said, when it is not what was expected
QString told(const QList<toImportSession::Result> &results)
{
    QStringList lines;
    for (const toImportSession::Result &result : results)
    {
        if (result.lostApproval)
            lines << toImportPending::tr("Step %1 was changed by an earlier step and waits again.").arg(result.step);
        else if (!result.outcome.error.isEmpty())
            lines << toImportPending::tr("Step %1: %2").arg(result.step, result.outcome.error);
        else if (result.differsFromTest)
            lines << toImportPending::tr("Step %1 measured other numbers than when it was proposed.").arg(result.step);
    }
    return lines.join(QLatin1Char('\n'));
}
}

toImportPending::toImportPending(toImportAssist *assist, QWidget *parent)
    : QWidget(parent)
    , Assist(assist)
{
    setObjectName("importPendingPane");
    setProperty("assistantGate", true);     // the user's to answer, never the agent's
    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    Note = new QLabel(this);
    Note->setObjectName("importPendingNote");
    Note->setWordWrap(true);
    layout->addWidget(Note);

    QSplitter *splitter = new QSplitter(Qt::Horizontal, this);
    Tree = new QTreeWidget(splitter);
    Tree->setObjectName("importPending");
    Tree->setHeaderLabels({ tr("Change"), tr("Kind"), tr("State"), tr("Measured by TOra") });
    Tree->setRootIsDecorated(true);
    Tree->setUniformRowHeights(true);
    Tree->header()->setStretchLastSection(true);
    Detail = new QPlainTextEdit(splitter);
    Detail->setObjectName("importPendingDetail");
    Detail->setReadOnly(true);
    splitter->setStretchFactor(0, 3);
    splitter->setStretchFactor(1, 2);
    layout->addWidget(splitter, 1);

    QHBoxLayout *buttons = new QHBoxLayout;
    ApproveButton = new QPushButton(tr("Approve Ticked"), this);
    ApproveButton->setObjectName("importPendingApprove");
    ApproveButton->setToolTip(tr("Approve the changes that are ticked and apply them to the work copy. The original files are never changed."));
    TickButton = new QPushButton(tr("Tick Mechanical"), this);
    TickButton->setObjectName("importPendingTickMechanical");
    TickButton->setToolTip(tr("Tick the pending changes that follow from a rule alone, such as spaces at the ends. Those that need judgment are ticked one by one."));
    DeclineButton = new QPushButton(tr("Decline"), this);
    DeclineButton->setObjectName("importPendingDecline");
    DeclineButton->setToolTip(tr("Decline the highlighted change (a tick highlights its row). Nothing of it is applied."));
    TakeBackButton = new QPushButton(tr("Take Back"), this);
    TakeBackButton->setObjectName("importPendingTakeBack");
    TakeBackButton->setToolTip(tr("Take the approval of the highlighted change back: the work copy is made again without it."));
    buttons->addWidget(ApproveButton);
    buttons->addWidget(TickButton);
    buttons->addSpacing(16);
    buttons->addWidget(DeclineButton);
    buttons->addWidget(TakeBackButton);
    buttons->addStretch(1);
    layout->addLayout(buttons);

    connect(ApproveButton, &QPushButton::clicked, this, &toImportPending::approveTicked);
    connect(TickButton, &QPushButton::clicked, this, &toImportPending::tickMechanical);
    connect(DeclineButton, &QPushButton::clicked, this, &toImportPending::declineSelected);
    connect(TakeBackButton, &QPushButton::clicked, this, &toImportPending::takeBackSelected);
    connect(Tree, &QTreeWidget::currentItemChanged, this, &toImportPending::showDetail);
    // Decline and Take Back act on the row chosen: a tick chooses its row too
    connect(Tree, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem *item, int column)
    {
        if (!Filling && column == 0 && (item->flags() & Qt::ItemIsUserCheckable) && item->checkState(0) == Qt::Checked)
            Tree->setCurrentItem(item);
    });
    connect(Assist, &toImportAssist::changed, this, &toImportPending::refresh);
    refresh();
}

int toImportPending::pending() const
{
    int count = 0;
    for (const toImportAssist::Row &row : Assist->snapshot().steps)
    {
        if (row.items.isEmpty())
            count += waits(row.state) ? 1 : 0;
        else
            for (const toImportAssist::Item &item : row.items)
                count += waits(item.state) ? 1 : 0;
    }
    return count;
}

void toImportPending::refresh()
{
    // what was ticked stays ticked while it still waits: a proposal that arrives must not undo the user's choices
    QSet<QString> ticked;
    for (int i = 0; i < Tree->topLevelItemCount(); ++i)
    {
        QTreeWidgetItem *top = Tree->topLevelItem(i);
        if (top->checkState(0) == Qt::Checked && top->childCount() == 0)
            ticked << top->data(0, StepRole).toString();
        for (int c = 0; c < top->childCount(); ++c)
            if (top->child(c)->checkState(0) == Qt::Checked)
                ticked << top->data(0, StepRole).toString() + QLatin1Char('/') + top->child(c)->data(0, ItemRole).toString();
    }
    const QString selected = selectedStep();
    const toImportAssist::Snapshot &now = Assist->snapshot();
    Filling = true;
    Tree->clear();
    int waiting = 0, approved = 0, applied = 0;
    QTreeWidgetItem *again = nullptr;
    for (const toImportAssist::Row &row : now.steps)
    {
        QTreeWidgetItem *top = new QTreeWidgetItem(Tree);
        top->setText(0, QStringLiteral("%1  %2").arg(row.id, row.summary));
        top->setToolTip(0, row.summary);
        top->setText(1, row.cls == QLatin1String("mechanical") ? tr("Mechanical") : tr("Judgment"));
        top->setText(2, row.reason.isEmpty() ? stateText(row.state) : QStringLiteral("%1: %2").arg(stateText(row.state), row.reason));
        top->setText(3, numbers(row.evidence));
        top->setData(0, StepRole, row.id);
        top->setData(0, ClassRole, row.cls);
        top->setData(0, StateRole, int(row.state));
        if (row.id == selected)
            again = top;
        if (row.items.isEmpty())
        {
            if (waits(row.state))
            {
                top->setFlags(top->flags() | Qt::ItemIsUserCheckable);
                top->setCheckState(0, ticked.contains(row.id) ? Qt::Checked : Qt::Unchecked);
                ++waiting;
            }
            else
                ++(row.state == toImportSession::Applied ? applied : approved);
            continue;
        }
        for (int i = 0; i < row.items.size(); ++i)
        {
            const toImportAssist::Item &item = row.items.at(i);
            QTreeWidgetItem *child = new QTreeWidgetItem(top);
            child->setText(0, item.label);
            child->setText(1, tr("Judgment"));
            child->setText(2, stateText(item.state));
            child->setData(0, StepRole, row.id);
            child->setData(0, ItemRole, i);
            child->setData(0, StateRole, int(item.state));
            if (waits(item.state))
            {
                child->setFlags(child->flags() | Qt::ItemIsUserCheckable);
                child->setCheckState(0, ticked.contains(row.id + QLatin1Char('/') + QString::number(i)) ? Qt::Checked : Qt::Unchecked);
                ++waiting;
            }
            else
                ++(item.state == toImportSession::Applied ? applied : approved);
        }
        top->setExpanded(true);
    }
    // what the user declined stays on the list, as the assistant is told it
    for (qsizetype d = 0; d < now.declined.size(); ++d)
    {
        const QString &gone = now.declined.at(d);
        QTreeWidgetItem *top = new QTreeWidgetItem(Tree);
        top->setData(0, DeclinedRole, int(d) + 1);
        top->setText(0, gone);
        top->setText(2, tr("Declined"));
        top->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
        top->setToolTip(0, tr("Declined by you: it is not part of the import, and the assistant is told so"));
        for (int c = 0; c < 4; ++c)
            top->setForeground(c, Tree->palette().brush(QPalette::Disabled, QPalette::Text));
    }
    for (int c = 0; c < 3; ++c)
        Tree->resizeColumnToContents(c);
    // the change gives way first: Kind and State stay whole in a narrow pane
    const int room = Tree->viewport()->width() - Tree->columnWidth(1) - Tree->columnWidth(2) - 120;
    const int most = qMax(160, qMin(520, room));
    if (Tree->columnWidth(0) > most)
        Tree->setColumnWidth(0, most);
    Filling = false;
    if (again)
        Tree->setCurrentItem(again);

    if (!now.stopped.isEmpty())
        Note->setText(QStringLiteral("<b>%1</b>").arg(now.stopped.toHtmlEscaped()));
    else if (now.steps.isEmpty() && now.declined.isEmpty())
        Note->setText(tr("Nothing has been proposed. Changes to the files of this import are listed here with what TOra measured, and wait "
                         "for your approval. The original files are never changed."));
    else
        Note->setText(tr("%1 waiting for you, %2 applied to the work copy%3. Nothing is ticked until you tick it.")
                      .arg(waiting).arg(applied).arg(approved ? tr(", %1 approved and not applied yet").arg(approved) : QString())
                      + (now.declined.isEmpty() ? QString() : QLatin1Char(' ') + tr("%1 declined.").arg(now.declined.size())));
    ApproveButton->setEnabled(waiting > 0 && now.stopped.isEmpty());
    TickButton->setEnabled(waiting > 0 && now.stopped.isEmpty());
    showDetail();
}

QString toImportPending::selectedStep() const
{
    QTreeWidgetItem *item = Tree->currentItem();
    return item ? item->data(0, StepRole).toString() : QString();
}

void toImportPending::showDetail()
{
    const QString id = selectedStep();
    bool chosen = false;
    QString text;
    toImportSession::State state = toImportSession::Pending;
    for (const toImportAssist::Row &row : Assist->snapshot().steps)
        if (row.id == id)
        {
            chosen = true;
            state = row.state;
            text = row.summary + QStringLiteral("\n\n");
            if (!row.reason.isEmpty())
                text += tr("Waits again: %1").arg(row.reason) + QStringLiteral("\n\n");
            if (!row.note.isEmpty())
                text += tr("Said by the proposer (not checked by TOra):") + QLatin1Char('\n') + row.note + QStringLiteral("\n\n");
            text += tr("Measured by TOra:") + QLatin1Char('\n')
                    + QString::fromUtf8(QJsonDocument(row.evidence).toJson(QJsonDocument::Indented));
        }
    const int declined = Tree->currentItem() ? Tree->currentItem()->data(0, DeclinedRole).toInt() : 0;
    const toImportAssist::Snapshot &all = Assist->snapshot();
    if (!chosen && declined > 0 && declined <= all.declined.size())
    {
        text = all.declined.at(declined - 1) + QStringLiteral("\n\n")
               + tr("Declined by you. It is not part of the import and was not applied; the assistant is told so and can propose it again.")
               + QStringLiteral("\n\n");
        if (!all.declinedNote.value(declined - 1).isEmpty())
            text += tr("Said by the proposer (not checked by TOra):") + QLatin1Char('\n') + all.declinedNote.value(declined - 1) + QStringLiteral("\n\n");
        text += tr("What it would have done:") + QLatin1Char('\n')
                + QString::fromUtf8(QJsonDocument(all.declinedKeys.value(declined - 1)).toJson(QJsonDocument::Indented));
    }
    Detail->setPlainText(text);
    DeclineButton->setEnabled(chosen && state != toImportSession::Applied && state != toImportSession::Approved);
    TakeBackButton->setEnabled(chosen && (state == toImportSession::Applied || state == toImportSession::Approved));
}

void toImportPending::answered(const QString &error, const QString &done)
{
    Message = error.isEmpty() ? done : error;
    if (!Message.isEmpty() && Assist->snapshot().stopped.isEmpty())
        Note->setText(error.isEmpty() ? Message.toHtmlEscaped().replace(QLatin1Char('\n'), QStringLiteral("<br>"))
                      : QStringLiteral("<b>%1</b>").arg(Message.toHtmlEscaped()));
}

void toImportPending::tickMechanical()
{
    for (int i = 0; i < Tree->topLevelItemCount(); ++i)
    {
        QTreeWidgetItem *top = Tree->topLevelItem(i);
        if ((top->flags() & Qt::ItemIsUserCheckable) && top->childCount() == 0 && top->data(0, ClassRole).toString() == QLatin1String("mechanical"))
            top->setCheckState(0, Qt::Checked);
    }
}

void toImportPending::approveTicked()
{
    QStringList together, alone;
    QList<QPair<QString, QList<int>>> items;
    for (int i = 0; i < Tree->topLevelItemCount(); ++i)
    {
        QTreeWidgetItem *top = Tree->topLevelItem(i);
        const QString id = top->data(0, StepRole).toString();
        if (top->childCount() == 0)
        {
            if (top->checkState(0) == Qt::Checked && (top->flags() & Qt::ItemIsUserCheckable))
                (top->data(0, ClassRole).toString() == QLatin1String("mechanical") ? together : alone) << id;
            continue;
        }
        QList<int> chosen;
        for (int c = 0; c < top->childCount(); ++c)
            if (top->child(c)->checkState(0) == Qt::Checked && (top->child(c)->flags() & Qt::ItemIsUserCheckable))
                chosen << top->child(c)->data(0, ItemRole).toInt();
        if (!chosen.isEmpty())
            items << qMakePair(id, chosen);
    }
    if (together.isEmpty() && alone.isEmpty() && items.isEmpty())
    {
        answered(tr("Nothing is ticked."), QString());
        return;
    }
    // the user's hand: made here, by this press of the button, and nowhere else
    const toImportUser user;
    const std::shared_ptr<QString> said = std::make_shared<QString>();
    Assist->run([user, together, alone, items, said](toImportSession &session)
    {
        QString error;
        if (!together.isEmpty())
            error = session.approve(user, together);
        for (const QString &id : alone)
            if (error.isEmpty())
                error = session.approve(user, QStringList(id));
        for (const auto &each : items)
            if (error.isEmpty())
                error = session.approveItems(user, each.first, each.second);
        // what was approved before the refusal is the user's all the same: the work copy follows
        QList<toImportSession::Result> results;
        const QString applying = session.apply(results);
        *said = told(results);
        return error.isEmpty() ? applying : error;
    }, this, [this, said](const QString &error)
    {
        answered(error, *said);
    });
}

void toImportPending::declineSelected()
{
    const QString id = selectedStep();
    if (id.isEmpty())
        return;
    const toImportUser user;
    const std::shared_ptr<QString> said = std::make_shared<QString>();
    Assist->run([user, id, said](toImportSession &session)
    {
        const QString error = session.decline(user, id);
        if (!error.isEmpty())
            return error;
        QList<toImportSession::Result> results;
        const QString applying = session.apply(results);
        *said = told(results);
        return applying;
    }, this, [this, said](const QString &error)
    {
        answered(error, *said);
    });
}

void toImportPending::takeBackSelected()
{
    const QString id = selectedStep();
    if (id.isEmpty())
        return;
    const toImportUser user;
    const std::shared_ptr<QString> said = std::make_shared<QString>();
    Assist->run([user, id, said](toImportSession &session)
    {
        const QString error = session.takeBack(user, id);
        if (!error.isEmpty())
            return error;
        QList<toImportSession::Result> results;
        const QString applying = session.apply(results);
        *said = told(results);
        return applying;
    }, this, [this, said](const QString &error)
    {
        answered(error, *said);
    });
}
