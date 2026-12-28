// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "result/toresultrecord.h"

#include "editor/tomodeleditor.h"
#include "tools/toresultoneline.h"
#include "tools/toresulttableviewedit.h"

#include <QtGui/QClipboard>
#include <QtGui/QContextMenuEvent>
#include <QtGui/QGuiApplication>
#include <QtGui/QKeyEvent>
#include <QtGui/QPainter>
#include <QtWidgets/QHeaderView>
#include <QtWidgets/QMenu>

toRecordModel::toRecordModel(QObject *parent)
    : QAbstractTableModel(parent)
{
}

void toRecordModel::setSource(toResultModelEdit *source, const QList<int> &columns)
{
    beginResetModel();
    if (Source)
        Source->disconnect(this);
    Source = source;
    Columns = columns;
    Row = QPersistentModelIndex();
    Standing = false;
    endResetModel();
    if (!Source)
        return;

    connect(Source.data(), &QAbstractItemModel::dataChanged, this, [this](const QModelIndex &topLeft, const QModelIndex &bottomRight)
    {
        if (Row.isValid() && topLeft.row() <= Row.row() && Row.row() <= bottomRight.row())
            all();
    });
    connect(Source.data(), &QAbstractItemModel::headerDataChanged, this, [this](Qt::Orientation orientation, int, int)
    {
        if (orientation == Qt::Horizontal && !Columns.isEmpty())
            emit headerDataChanged(Qt::Vertical, 0, Columns.size() - 1);
    });
    // The row is kept as an index that follows it when others come and go.
    // Taken out itself, it is no row any more.
    connect(Source.data(), &QAbstractItemModel::rowsRemoved, this, [this]()
    {
        if (Standing && !Row.isValid())
        {
            beginResetModel();
            Standing = false;
            endResetModel();
            emit rowGone();
        }
        else
            emit moved();
    });
    connect(Source.data(), &QAbstractItemModel::rowsInserted, this, &toRecordModel::moved);
    connect(Source.data(), &QAbstractItemModel::layoutChanged, this, [this]()
    {
        all();
        emit moved();
    });
    connect(Source.data(), &QAbstractItemModel::modelAboutToBeReset, this, [this]() { beginResetModel(); });
    connect(Source.data(), &QAbstractItemModel::modelReset, this, [this]()
    {
        Row = QPersistentModelIndex();
        const bool stood = Standing;
        Standing = false;
        endResetModel();
        if (stood)
            emit rowGone();
    });
    // other columns: which of them are the table's own is asked again (show())
    const auto columnsChanged = [this]()
    {
        beginResetModel();
        Columns.clear();
        Row = QPersistentModelIndex();
        const bool stood = Standing;
        Standing = false;
        endResetModel();
        if (stood)
            emit rowGone();
    };
    connect(Source.data(), &QAbstractItemModel::columnsInserted, this, columnsChanged);
    connect(Source.data(), &QAbstractItemModel::columnsRemoved, this, columnsChanged);
    connect(Source.data(), &QObject::destroyed, this, [this]()
    {
        beginResetModel();
        Source = nullptr;
        Columns.clear();
        Row = QPersistentModelIndex();
        Standing = false;
        endResetModel();
    });
}

void toRecordModel::setRow(int row)
{
    const QPersistentModelIndex on = Source && row >= 0 && row < Source->rowCount() ? QPersistentModelIndex(Source->index(row, 0)) : QPersistentModelIndex();
    // (the same row again changes nothing: what is being typed into it stays as typed)
    if (on == Row && on.isValid() == Standing)
        return;
    if (on.isValid() == Standing)
    {
        Row = on;
        all();
        return;
    }
    // from a row to none, or from none to a row: the lines go or come
    beginResetModel();
    Row = on;
    Standing = Row.isValid();
    endResetModel();
}

int toRecordModel::row() const
{
    return Row.isValid() ? Row.row() : -1;
}

void toRecordModel::all()
{
    if (!Columns.isEmpty())
        emit dataChanged(index(0, 0), index(Columns.size() - 1, 0));
}

QModelIndex toRecordModel::toSource(const QModelIndex &index) const
{
    if (!Source || !Row.isValid() || !index.isValid() || index.row() >= Columns.size())
        return QModelIndex();
    return Source->index(Row.row(), Columns.at(index.row()));
}

int toRecordModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() || !Source || !Standing ? 0 : Columns.size();
}

int toRecordModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : 1;
}

QVariant toRecordModel::data(const QModelIndex &index, int role) const
{
    const QModelIndex cell = toSource(index);
    if (!cell.isValid())
        return QVariant();
    // (a number at the right end of a line as wide as the window is far from its name)
    if (role == Qt::TextAlignmentRole)
        return int(Qt::AlignLeft | Qt::AlignVCenter);
    return Source->data(cell, role);
}

bool toRecordModel::setData(const QModelIndex &index, const QVariant &value, int role)
{
    const QModelIndex cell = toSource(index);
    return cell.isValid() && Source->setData(cell, value, role);
}

Qt::ItemFlags toRecordModel::flags(const QModelIndex &index) const
{
    const QModelIndex cell = toSource(index);
    if (!cell.isValid())
        return Qt::NoItemFlags;
    return Source->flags(cell) & ~(Qt::ItemIsDragEnabled | Qt::ItemIsDropEnabled);
}

QVariant toRecordModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Vertical || !Source || section < 0 || section >= Columns.size())
        return QVariant();
    // (the names stand below each other: a number's is not put to the right, as it is over its column)
    if (role == Qt::TextAlignmentRole)
        return QVariant(Qt::AlignLeft | Qt::AlignVCenter);
    return Source->headerData(Columns.at(section), Qt::Horizontal, role);
}

// The grid's delegate, given the grid's model and cell: what an emptied
// field means, and what a field entered and left writes, is the grid's rule
class toRecordDelegate : public toResultOneLine
{
    public:
        toRecordDelegate(toRecordModel *lines, QObject *parent)
            : toResultOneLine(parent)
            , Lines(lines)
        {
        }
        void setEditorData(QWidget *editor, const QModelIndex &index) const override
        {
            toResultOneLine::setEditorData(editor, Lines->toSource(index));
        }
        void setModelData(QWidget *editor, QAbstractItemModel *, const QModelIndex &index) const override
        {
            const QModelIndex cell = Lines->toSource(index);
            if (cell.isValid())
                toResultOneLine::setModelData(editor, Lines->source(), cell);
        }
    private:
        toRecordModel *Lines;
};

toResultRecord::toResultRecord(QWidget *parent)
    : QTableView(parent)
    , Lines(new toRecordModel(this))
    , Delegate(new toRecordDelegate(Lines, this))
{
    setObjectName("singleRecord");
    setModel(Lines);
    setItemDelegate(Delegate);
    horizontalHeader()->setVisible(false);
    horizontalHeader()->setStretchLastSection(true);
    verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);
    verticalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    verticalHeader()->setHighlightSections(false);
    verticalHeader()->setSectionsClickable(false);
    setSelectionMode(QAbstractItemView::SingleSelection);
    setCornerButtonEnabled(false);
    setWordWrap(false);
    setTabKeyNavigation(true);
    connect(Lines, &toRecordModel::rowGone, this, &toResultRecord::rowGone);
    connect(Lines, &toRecordModel::moved, this, &toResultRecord::moved);
}

void toResultRecord::attach(toResultTableViewEdit *grid)
{
    Grid = grid;
    if (!Grid)
        return;
    verticalHeader()->setDefaultSectionSize(Grid->verticalHeader()->defaultSectionSize());
    setAlternatingRowColors(Grid->alternatingRowColors());
}

bool toResultRecord::show(toResultModelEdit *model, int row)
{
    // a model that is reading has no row to show, and no columns yet
    const bool ready = model && model->state() == toResultModelEdit::Ready;
    const QList<int> columns = ready ? model->ownColumns() : QList<int>();
    if (ready && editing() && Lines->source() == model && Lines->columns() == columns && Lines->row() >= 0 && Lines->row() != row)
        return false;
    if (Lines->source() != model || Lines->columns() != columns)
        Lines->setSource(model, columns);
    Lines->setRow(ready ? row : -1);
    if (!currentIndex().isValid() && Lines->rowCount() > 0)
    {
        // on the column it stood on, found by its name: the rows may have been read again
        int line = 0;
        for (int i = 0; i < columns.size(); ++i)
            if (model->headerData(columns.at(i), Qt::Horizontal, Qt::DisplayRole).toString() == StoodOn)
                line = i;
        setCurrentIndex(Lines->index(line, 0));
    }
    return true;
}

void toResultRecord::clear()
{
    Lines->setRow(-1);
}

void toResultRecord::setNote(const QString &note)
{
    if (Note == note)
        return;
    Note = note;
    viewport()->update();
}

void toResultRecord::paintEvent(QPaintEvent *event)
{
    QTableView::paintEvent(event);
    if (Note.isEmpty() || Lines->rowCount() > 0)
        return;
    QPainter painter(viewport());
    painter.setPen(palette().color(QPalette::Disabled, QPalette::Text));
    painter.drawText(viewport()->rect().adjusted(12, 10, -12, -10), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, Note);
}

int toResultRecord::column() const
{
    const QModelIndex cell = Lines->toSource(currentIndex());
    return cell.isValid() ? cell.column() : Lines->columns().value(0, 1);
}

void toResultRecord::endEdit()
{
    if (state() != QAbstractItemView::EditingState)
        return;
    if (QWidget *editor = Delegate->editor())
    {
        commitData(editor);
        closeEditor(editor, QAbstractItemDelegate::NoHint);
    }
}

bool toResultRecord::edit(const QModelIndex &index, EditTrigger trigger, QEvent *event)
{
    const QModelIndex cell = Lines->toSource(index);
    if (cell.isValid() && toResultTableViewEdit::largeEditorFor(Lines->source(), cell, trigger, columnWidth(0), this))
        return false;
    return QTableView::edit(index, trigger, event);
}

void toResultRecord::keyPressEvent(QKeyEvent *event)
{
    // Not while the Data tab is switched to Read Only.
    if (event->matches(QKeySequence::Delete) && editTriggers() != QAbstractItemView::NoEditTriggers)
    {
        if (Lines->row() >= 0)
            emit deleteAsked();
        return;
    }
    QTableView::keyPressEvent(event);
}

void toResultRecord::contextMenuEvent(QContextMenuEvent *event)
{
    const QModelIndex line = indexAt(event->pos());
    const QModelIndex cell = Lines->toSource(line);
    if (!cell.isValid())
        return;
    endEdit();
    setCurrentIndex(line);
    QMenu menu(this);
    QAction *display = menu.addAction(tr("&Display in editor..."));
    QAction *copy = menu.addAction(tr("&Copy"));
    QAction *chosen = menu.exec(event->globalPos());
    // (the row may have gone while the menu was open)
    const QModelIndex now = Lines->toSource(line);
    if (!chosen || !now.isValid())
        return;
    if (chosen == display)
    {
        toModelEditor *editor = new toModelEditor(this, Lines->source(), now);
        editor->setAttribute(Qt::WA_DeleteOnClose);
        editor->exec();
    }
    else if (chosen == copy)
        QGuiApplication::clipboard()->setText(Lines->source()->data(now, Qt::DisplayRole).toString());
}

// The grid's cursor is on the cell shown here: what the Data tab does to
// "the current row" is done to the row that is seen
void toResultRecord::currentChanged(const QModelIndex &current, const QModelIndex &previous)
{
    QTableView::currentChanged(current, previous);
    if (current.isValid())
        StoodOn = Lines->headerData(current.row(), Qt::Vertical, Qt::DisplayRole).toString();
    const QModelIndex cell = Lines->toSource(current);
    if (Grid && cell.isValid() && Grid->currentIndex() != cell)
        Grid->setCurrentIndex(cell);
}
