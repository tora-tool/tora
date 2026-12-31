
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
 * as published by the Free Software Foundation;  only version 3 of
 * the License is valid for this program.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program as the file COPYING.txt; if not, please see
 * https://www.gnu.org/licenses/.
 *
 *      As a special exception, you have permission to link this program
 *      with the Oracle Client libraries and distribute executables, as long
 *      as you follow the requirements of the GNU GPL in regard to all of the
 *      software in the executable aside from Oracle client libraries.
 *
 * All trademarks belong to their respective owners.
 *
 * END_COMMON_COPYRIGHT_HEADER */

#include <QtWidgets/QMessageBox>
#include <QtWidgets/QHeaderView>
#include "core/toquestion.h"
#include "tools/toresulttableviewedit.h"
#include "tools/toresultoneline.h"

#include "widgets/toresultmodeledit.h"
#include "core/utils.h"
#include "core/toqvalue.h"
#include "editor/tomodeleditor.h"
#include "core/toconnectiontraits.h"
#include "core/toconnectionsub.h"
#include "core/toglobalevent.h"

#include <QApplication>
#include <QtGui/QClipboard>
#include <QtGui/QKeyEvent>
#include <QtGui/QMouseEvent>
#include <QScrollBar>

#include <algorithm>
#include <functional>
#include <QItemDelegate>
#include <QtCore/QSize>
#include <QtGui/QFont>
#include <QtGui/QFontMetrics>
#include <QProgressDialog>

toResultTableViewEdit::toResultTableViewEdit(QWidget *parent, const char *name)
    : toResultTableView(false, false, parent, name, true)
{
    setSelectionBehavior(QAbstractItemView::SelectItems);
    setSelectionMode(QAbstractItemView::ContiguousSelection);
    // The mouse dragged over cells marks them, as in Toad: nothing is dragged
    // out of the grid and nothing can be dropped into it.
    setDragDropMode(QAbstractItemView::NoDragDrop);
    toEditWidget::FlagSet.ReadAll = true;
    // a press on a row's number, or the pointer drawn over the numbers: the
    // view has moved the cursor and marked that row by now
    // (once: the header stays when a query brings another model)
    const auto numberTaken = [this](int row)
    {
        if (SentBack && selectionModel() && currentIndex().isValid() && currentIndex().row() != row)
            selectionModel()->select(currentIndex(), QItemSelectionModel::ClearAndSelect);
        SentBack = false;
    };
    connect(verticalHeader(), &QHeaderView::sectionPressed, this, numberTaken);
    connect(verticalHeader(), &QHeaderView::sectionEntered, this, numberTaken);
}


toResultTableViewEdit::~toResultTableViewEdit()
{
}

void toResultTableViewEdit::query(const QString &SQL, toQueryParams const& params)
{
    QSharedPointer<toConnectionSubLoan> none;
    queryIn(none, SQL, params);
}

void toResultTableViewEdit::queryIn(QSharedPointer<toConnectionSubLoan> &session, const QString &SQL, toQueryParams const& params)
{
    revertChanges();

    setSqlAndParams(SQL, params);

    if (params.size() == 2)
    {
        toQueryParams::const_iterator par = params.begin();
        Owner = (QString)*par;
        par++;
        Table = (QString)*par;
    }

    InSession = !session.isNull();
    if (session)
        toResultTableView::querySub(session, SQL, toQueryParams());
    else
        toResultTableView::query(SQL, toQueryParams());
    if (!Model)
        return;                 // error

    // must be reconnected after every query
    toResultModelEdit *model = editModel();

    connect(model,
            &QAbstractItemModel::rowsInserted,
            this,
            &toResultTableViewEdit::handleNewRows);

    connect(model,
            &QAbstractItemModel::modelReset,
            this,
            &toResultTableViewEdit::revertChanges);

    verticalHeader()->setVisible(true);
}

toResultModel* toResultTableViewEdit::allocModel(toEventQuery *query)
{
    // what the rows are compared with when a long value of theirs is written
    ReadMark.clear();
    MarkOf = query;
    if (const QString now = connection().getTraits().markNow(); !now.isEmpty())
    {
        query->setFirst(now);
        // (a query that was replaced may still answer: its moment is not that of these rows)
        connect(query, &toEventQuery::firstRead, this, [this, query](const QString &mark)
        {
            if (MarkOf == query)
                ReadMark = mark;
        });
    }
    toResultModelEdit *retval = new toResultModelEdit(query, PriKeys, this, ReadableColumns);
    retval->setInitialRows(visibleRows());
    return retval;
}

toResultModelEdit* toResultTableViewEdit::editModel()
{
    return dynamic_cast<toResultModelEdit *>(Model.data());
}

void toResultTableViewEdit::slotHandleDoubleClick(const QModelIndex &)
{
    // do nothing, when editable toResultTableView was clicked
}

bool toResultTableViewEdit::largeEditorFor(QAbstractItemModel *model, const QModelIndex &index, EditTrigger trigger, int width, QWidget *over)
{
    const bool twice = trigger == QAbstractItemView::DoubleClicked;
    if ((!twice && trigger != QAbstractItemView::EditKeyPressed) || !index.isValid())
        return false;
    // bytes are looked at in the large editor, which does not change them
    bool large = model->data(index, Qt::UserRole).typeId() == QMetaType::QByteArray;
    if (!large && (model->flags(index) & Qt::ItemIsEditable))
    {
        const toQValue value = model->data(index, Qt::UserRole).value<toQValue>();
        const QString text = model->data(index, Qt::EditRole).toString();
        // a LOB, text of several lines, or more than the cell can show; by the
        // key, a text longer than a line editor is made for
        const bool fits = over->fontMetrics().horizontalAdvance(text.left(2000)) <= qMax(60, width - 8);
        large = twice ? value.isComplexType() || text.contains(QLatin1Char('\n')) || !fits : text.size() > 32767;
    }
    if (!large)
        return false;
    toModelEditor *ed = new toModelEditor(over, model, index);
    ed->setAttribute(Qt::WA_DeleteOnClose); // freed when closed, not with the grid
    ed->exec();
    return true;
}

bool toResultTableViewEdit::edit(const QModelIndex &index, EditTrigger trigger, QEvent *event)
{
    if (largeEditorFor(model(), index, trigger, index.isValid() ? columnWidth(index.column()) : 0, this))
        return false;
    return toResultTableView::edit(index, trigger, event);
}

void toResultTableViewEdit::endEdit()
{
    if (state() != QAbstractItemView::EditingState)
        return;
    if (const toResultOneLine *lines = dynamic_cast<toResultOneLine*>(itemDelegate()))
        if (QWidget *editor = lines->editor())
        {
            commitData(editor);
            closeEditor(editor, QAbstractItemDelegate::NoHint);
        }
}

void toResultTableViewEdit::slotApplyColumnRules()
{
    Q_ASSERT_X(!model()->headers().empty(), qPrintable(__QHERE__), "Headers were not received yet");
    // Hide all "additional" PriKeys
    for (int i = 1; i <= PriKeys.size(); i++)
    {
        hideColumn(i);
    }
    toResultTableView::slotApplyColumnRules();
}

void toResultTableViewEdit::revertChanges()
{
    if (editModel())
        editModel()->revertChanges();
}

void toResultTableViewEdit::handleNewRows(const QModelIndex &parent,
        int start,
        int end)
{
    // mrj: this was a work around for a scrolling bug. Don't think we
    // need this anymore.

    // int col = selectionModel()->currentIndex().column();
    // if (col < 1)
    //     col = 1;
    // QModelIndex index = Model->index(start - 1, col);

    // selectionModel()->select(QItemSelection(index, index),
    //                          QItemSelectionModel::ClearAndSelect);
    // setCurrentIndex(index);
}

void toResultTableViewEdit::keyPressEvent(QKeyEvent * event)
{
    // Not while the Data tab is switched to Read Only.
    if (event->matches(QKeySequence::Delete) && editModel() && editModel()->mayChange())
    {
        deleteAsked();
        return;
    }
    markAfter([&] { toResultTableView::keyPressEvent(event); });
}

void toResultTableViewEdit::sendBack(const QModelIndex &cell)
{
    SentBack = true;
    if (selectionModel())
        selectionModel()->setCurrentIndex(cell, QItemSelectionModel::ClearAndSelect);
}

// The view moves the cursor first and marks afterwards, for a key as for a
// press: the mark it makes after the cursor was sent back is of the row
// that was not entered.
bool toResultTableViewEdit::markAfter(const std::function<void()> &handled)
{
    SentBack = false;
    handled();
    const bool was = SentBack;
    SentBack = false;
    if (was && selectionModel() && currentIndex().isValid())
        selectionModel()->select(currentIndex(), QItemSelectionModel::ClearAndSelect);
    return was;
}

void toResultTableViewEdit::mousePressEvent(QMouseEvent *event)
{
    // (a press on a row's number is finished by the base class)
    PressSentBack = markAfter([&] { toResultTableView::mousePressEvent(event); }) && !NumberPress;
}

void toResultTableViewEdit::mouseMoveEvent(QMouseEvent *event)
{
    // (no button: the release went by while the grid was disabled)
    if (PressSentBack && event->buttons() != Qt::NoButton)
    {
        event->accept();
        return;
    }
    // a drag out of the row: every further move would post the row again
    PressSentBack = markAfter([&] { toResultTableView::mouseMoveEvent(event); }) && event->buttons() != Qt::NoButton;
}

void toResultTableViewEdit::mouseReleaseEvent(QMouseEvent *event)
{
    if (PressSentBack)
    {
        PressSentBack = false;
        event->accept();
        return;
    }
    toResultTableView::mouseReleaseEvent(event);
}

// The rows the user marked, the last one first. A cell that is only the
// current one is nobody's choice: the grid takes one by itself when it gets
// the keyboard.
QList<int> toResultTableViewEdit::markedRows() const
{
    QSet<int> chosen;
    if (selectionModel())
    {
        const QItemSelection marked(selectionModel()->selection());
        for (const QItemSelectionRange &range : marked)
            for (int row = range.top(); row <= range.bottom(); ++row)
                chosen << row;
    }
    QList<int> rows(chosen.begin(), chosen.end());
    std::sort(rows.begin(), rows.end(), std::greater<int>());
    return rows;
}

void toResultTableViewEdit::deleteAsked()
{
    const QList<int> rows = markedRows();
    if (rows.isEmpty())
    {
        Utils::toStatusMessage(tr("No row is marked."), false, false);
        return;
    }
    // a key is pressed by mistake more easily than a button: asked, as Toad does
    if (toQuestion::ask(window(), QMessageBox::Question, tr("Delete rows"),
                        tr("Delete %n row(s)? They go when you post, and for good when you commit.", nullptr, int(rows.size())),
                        QMessageBox::Yes | QMessageBox::No, QMessageBox::No, toQuestion::Destroys) == QMessageBox::Yes)
        deleteRecord();
}

void toResultTableViewEdit::addRecord(void)
{
    // (the rows are being read again)
    if (!editModel())
        return;
    Q_ASSERT_X(editModel(), qPrintable(__QHERE__), "addRecord into NULL Model");
    moveToNew(editModel()->addRow(selectionModel()->currentIndex(), false));
}


void toResultTableViewEdit::duplicateRecord(void)
{
    // (the rows are being read again)
    if (!editModel())
        return;
    Q_ASSERT_X(editModel(), qPrintable(__QHERE__), "duplicateRecord into NULL Model");
    if (!rowToCopy())
    {
        Utils::toStatusMessage(tr("No row is marked."), false, false);
        return;
    }
    moveToNew(editModel()->addRow(selectionModel()->currentIndex(), true));
}

bool toResultTableViewEdit::rowToCopy() const
{
    const QModelIndex from = selectionModel() ? selectionModel()->currentIndex() : QModelIndex();
    return from.isValid() && markedRows().contains(from.row());
}

// The cursor goes into the new row, as Toad does: typing fills it. It stayed
// on the row above, and the click into the new row left that row, which
// posted the new row before anything was typed into it.
void toResultTableViewEdit::moveToNew(int row)
{
    if (row < 0 || !editModel())
        return;
    // the column of the cursor where that is one of the table's own, else
    // the first of those that shows. (The model says which they are: the
    // grid hides its copies of the key only after the first rows came.)
    const QList<int> own = editModel()->ownColumns();
    int column = selectionModel()->currentIndex().column();
    if (!own.contains(column) || isColumnHidden(column))
    {
        column = own.value(0, 1);
        for (const int each : own)
            if (!isColumnHidden(each))
            {
                column = each;
                break;
            }
    }
    setCurrentIndex(editModel()->index(row, column));
    scrollTo(currentIndex());
}


void toResultTableViewEdit::deleteRecord(void)
{
    if (!selectionModel() || !editModel())
        return;

    Q_ASSERT_X(editModel(), qPrintable(__QHERE__), "deleteRecord into NULL Model");

    const QList<int> rows = markedRows();
    if (rows.isEmpty())
    {
        Utils::toStatusMessage(tr("No row is marked."), false, false);
        return;
    }
    // from the last row up: a row that was only added is taken out of
    // the grid, which moves the rows below it
    for (const int row : rows)
        editModel()->deleteRow(editModel()->index(row, 0));
}
