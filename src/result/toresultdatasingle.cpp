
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

#include "result/toresultdatasingle.h"

#include "core/utils.h"
#include "editor/tomodeleditor.h"

#include <QScrollArea>
#include <QCheckBox>
#include <QLineEdit>
#include <QAction>
#include <QVBoxLayout>
#include <QGridLayout>
#include <QLabel>
#include <QProgressBar>
#include <limits>
#include <QtCore/QScopedValueRollback>
#include "tools/toparamget.h"

toResultDataSingle::toResultDataSingle(QWidget *parent)
    : QWidget(parent)
    , Row(-1)
    , Container(NULL)
    , Model(NULL)
{
    setBackgroundRole(QPalette::Window);

    // fscking qscrollarea won't resize this is added
    QVBoxLayout *h = new QVBoxLayout;
    h->setContentsMargins(0, 0, 0, 0);
    h->setSpacing(0);
    if (ViewOnly)
    {
        QLabel *note = new QLabel(tr("This view shows the row. To change it, close the view and edit the row in the grid."), this);
        note->setObjectName("singleViewOnly");
        note->setWordWrap(true);
        note->setContentsMargins(6, 4, 6, 4);
        h->addWidget(note);
    }
    ProgressBar = new QProgressBar(this);
    ProgressBar->setFormat("%v / %m");
    h->addWidget(ProgressBar);
    setLayout(h);

    setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
}


void toResultDataSingle::changeSource(toResultModelEdit *model, int _row)
{
    delete Container;
    Container = new QScrollArea(this);
    layout()->addWidget(Container);

    Model = model;
    ProgressBar->setMaximum(Model->rowCount());
    ProgressBar->setValue(_row);

    QWidget *ext = new QWidget(Container);
    Container->setWidget(ext);
    Container->setWidgetResizable(true);

    QGridLayout *grid = new QGridLayout;
    ext->setLayout(grid);

    Value.clear();
    Null.clear();
    Before.clear();

    const toResultModel::HeaderList Headers = Model->headers();

    int row = 1 + Model->getPriKeys().size();
    int col = 0;

    for (; row < Headers.size(); row++, col = 0)
    {
        QLabel *name = new QLabel(Headers[row].name, this);
        grid->addWidget(name, row, col++);

        QLineEdit *edit = new QLineEdit(this);
        // (a line takes 32767 characters unless told otherwise and cuts the rest, of a text pasted too)
        edit->setMaxLength(std::numeric_limits<int>::max());
        edit->setObjectName(QString::number(row));
        edit->setReadOnly(ViewOnly);
        edit->setSizePolicy(QSizePolicy(QSizePolicy::MinimumExpanding,
                                        QSizePolicy::Minimum));
        grid->addWidget(edit, row, col);
        // edit widget should get the most space
        grid->setColumnStretch(col++, 1);

        QCheckBox *box = new QCheckBox(("NULL"), this);
        box->setEnabled(!ViewOnly);
        connect(box, &QAbstractButton::toggled, edit, &QWidget::setDisabled);
        grid->addWidget(box, row, col++);

        toParamGetButton *btn = new toParamGetButton(row, this);
        btn->setText(tr("Edit"));
        btn->setSizePolicy(QSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed));
        connect(btn, &toParamGetButton::clicked, this, &toResultDataSingle::showMemo);
        connect(box, &QAbstractButton::toggled, btn, &QWidget::setDisabled);
        connect(box, &QAbstractButton::toggled, this, &toResultDataSingle::saveRow);
        // (after saveRow, which stores what the other fields hold first)
        connect(box, &QAbstractButton::toggled, this, [this, row](bool ticked)
        {
            if (!ticked)
                bringBack(row);
        });
        connect(edit, &QLineEdit::editingFinished, this, &toResultDataSingle::saveRow);
        grid->addWidget(btn, row, col++);
        // (its editor would change the row)
        btn->setVisible(!ViewOnly);

        Value.append(edit);
        Null.append(box);
    }

    // add widget at bottom of grid so it can resize
    grid->addWidget(new QLabel(this), row, 0);
    grid->setRowStretch(row, 1);

    changeRow(Row);

    connect(Model.data(),
            &QAbstractItemModel::dataChanged,
            this,
            &toResultDataSingle::dataChanged);
}


void toResultDataSingle::dataChanged(const QModelIndex &topLeft,
                                     const QModelIndex &bottomRight)
{
    if (topLeft.row() >= Row && bottomRight.row() <= Row)
        changeRow(Row);         // update
}


void toResultDataSingle::changeRow(int row)
{
    // (the rows are being read again: the old ones are gone, the new ones not here yet)
    if (!Model)
        return;
    // The boxes and fields say so when they change. While they are filled
    // that is no edit of the user's: the form holds part of one row and
    // part of another then.
    const QScopedValueRollback<bool> filling(Filling, true);
    bool any = false;
    if (row != Row)
        Before.clear();

    ProgressBar->setValue(row+1);

    QList<QCheckBox *>::iterator chk = Null.begin();
    QList<QLineEdit *>::iterator val = Value.begin();

    for (int i = 1 + Model->getPriKeys().size();
            i < Model->columnCount() && chk != Null.end() && val != Value.end();
            i++, chk++, val++)
    {
        QVariant str = Model->data(row, i);
        // (the text of a NULL is as empty as an empty text: the value says which of the two it is)
        const bool null = Model->data(row, i, Qt::UserRole).isNull();
        if (!null)
        {
            any = true;
            Before.remove(i);
        }
        (*chk)->setChecked(null);
        // Bytes are shown as the grid shows them, in hexadecimal digits, and
        // cannot be typed over: as a text they are another value
        const bool bytes = Model->data(row, i, Qt::UserRole).typeId() == QMetaType::QByteArray;
        (*val)->setReadOnly(ViewOnly || bytes);
        (*chk)->setEnabled(!ViewOnly && !bytes);
        (*val)->setText(bytes ? Model->data(row, i, Qt::DisplayRole).toString() : str.toString());
    }

    // A row just added that holds nothing yet is there to be typed into: its
    // boxes are open, but for one the user ticked. A row of the table shows
    // every NULL as one.
    if (!ViewOnly && !any && Model->rowAdded(row))
    {
        int i = 1 + Model->getPriKeys().size();
        for (chk = Null.begin(); chk != Null.end(); chk++, i++)
            if (!Before.contains(i))
                (*chk)->setChecked(false);
    }

    Row = row;
}


void toResultDataSingle::saveRow()
{
    if (ViewOnly || Row < 0 || Filling || !Model)
        return;

    // Every field is read before any is stored: a value stored puts the row
    // into the form again, over what the fields not yet read hold
    struct Change
    {
        int column;
        QVariant value;
    };
    QList<Change> changes;
    QList<QLineEdit *>::iterator val = Value.begin();
    for (int i = 1 + Model->getPriKeys().size() ; i < Model->columnCount() && val != Value.end(); i++, val++)
    {
        // (bytes: the field only shows them)
        if ((*val)->isReadOnly())
            continue;
        const bool wasNull = Model->data(Row, i, Qt::UserRole).isNull();
        if (!(*val)->isEnabled())
        {
            // NULL is ticked: no value at all, which a variant that holds an empty text is not
            if (!wasNull)
            {
                // (kept for the box being unticked again; a LOB or the like is not a value to keep)
                const QVariant value = Model->data(Row, i, Qt::UserRole);
                if (value.typeId() < QMetaType::User)
                    Before.insert(i, value);
                changes << Change { i, QVariant() };
            }
            continue;
        }
        const QString v = (*val)->text();
        // An empty field where NULL is stays NULL: a row just added shows
        // its boxes unticked, to be typed into
        if (wasNull ? !v.isEmpty() : v != Model->data(Row, i).toString())
            changes << Change { i, v };
    }
    const int row = Row;
    for (const Change &change : std::as_const(changes))
    {
        if (!Model || Row != row)
            break;
        Model->setData(Model->createIndex(row, change.column), change.value);
    }
}

// The user unticked a NULL box: the value that box took away is back. Only
// then: a box the form sets while it shows a row says nothing of what is wanted.
void toResultDataSingle::bringBack(int column)
{
    if (ViewOnly || Row < 0 || Filling || !Model || !Before.contains(column))
        return;
    const QVariant value = Before.take(column);
    if (Model->data(Row, column, Qt::UserRole).isNull())
        Model->setData(Model->createIndex(Row, column), value);
}


void toResultDataSingle::showMemo(int col)
{
    if (ViewOnly || !Model)
        return;
    QModelIndex index = Model->index(Row, col);
    if (index.isValid())
    {
        toModelEditor *memo = new toModelEditor(
            this,
            Model,
            index,
            false,
            true);

        memo->setAttribute(Qt::WA_DeleteOnClose); // freed when closed, not with the form
        memo->exec();
    }
}
