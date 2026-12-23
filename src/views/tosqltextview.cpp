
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

#include "views/tosqltextview.h"

#include <QtGui/QFocusEvent>
#include <QtGui/QTextDocument>

#include "editor/tosqltext.h"
#include "widgets/tosearchreplace.h"

using namespace Views;

toSqlTextView::toSqlTextView(QWidget *parent /* = 0*/, const char *name /* = 0*/)
    : QAbstractItemView(parent)
    , m_model(NULL)
    , m_model_column(0)
{
    if (name)
        setObjectName(name);

    m_view = new toSqlText(this);
    m_view->setSizePolicy(QSizePolicy::MinimumExpanding, QSizePolicy::MinimumExpanding);

    setContentsMargins(0, 0, 0, 0);

    QWidget *w = new QWidget(this);
    w->setContentsMargins(0, 0, 0, 0);
    QVBoxLayout *l = new QVBoxLayout();
    l->setSpacing(0);
    l->setContentsMargins(0, 0, 0, 0);
    l->addWidget(m_view);
    w->setLayout(l);

    setViewport(w);
}

void toSqlTextView::setPostgreSqlHighlighting(bool enabled)
{
    m_view->setPostgreSqlHighlighting(enabled);
}

void toSqlTextView::setReadOnly(bool ro)
{
    m_view->setReadOnly(ro);
}

void toSqlTextView::setText(const QString &t)
{
    m_view->setText(t);
}

void toSqlTextView::setFilename(const QString &f)
{
    m_filename = f;
}

void toSqlTextView::focusInEvent (QFocusEvent *e)
{
    QWidget::focusInEvent(e);
}

void toSqlTextView::setModel(QAbstractItemModel *model)
{
    m_model = model;
    QAbstractItemView::setModel(model);
    modelReset();
    connect(model, &QAbstractItemModel::modelReset, this, &toSqlTextView::modelReset);
    connect(model, &QAbstractItemModel::rowsInserted, this, &Views::toSqlTextView::rowsInserted);
    connect(model, &QAbstractItemModel::rowsRemoved, this, &toSqlTextView::rowsRemoved);
    setReadOnly(true);
}

void toSqlTextView::setContextMenuPolicy(Qt::ContextMenuPolicy policy)
{
    QWidget::setContextMenuPolicy(policy);
    m_view->setContextMenuPolicy(policy);
}

void toSqlTextView::modelReset()
{
    m_lines.clear();
    m_view->clear();
    // One append for all of it: the editor works through its whole text at
    // each change, which made a source of some thousand lines take seconds
    QString text;
    for(int row = 0; row < m_model->rowCount(); row++)
    {
        QModelIndex index = m_model->index(row, column());
        text += m_model->data(index).toString();
        // new line
        switch (m_view->eolMode())
        {
//            case QsciScintilla::EolWindows:
//                m_view->append("\n\r");
//                break;
//            case QsciScintilla::EolMac:
//                m_view->append("\n");
//                break;
            default:
                // Unix is default one
                text += QLatin1Char('\r');
                break;
        }
    }
    if (!text.isEmpty())
        m_view->append(text);
}

int toSqlTextView::column() const
{
    if (!m_model_heading.isEmpty())
        for (int i = 0; i < m_model->columnCount(); i++)
            if (m_model->headerData(i, Qt::Horizontal).toString().startsWith(m_model_heading, Qt::CaseInsensitive))
                return i;
    return int(m_model_column);
}

void toSqlTextView::rowsInserted(const QModelIndex &parent, int first, int last)
{
    if (!m_lines.contains(first))
    {
        QString text;
        for(int row = first; row <= last; row++)
        {
            m_lines.insert(row);
            QModelIndex index = m_model->index(row, column());
            text += m_model->data(index).toString();
        }
        if (!text.isEmpty())
            m_view->append(text);
    }
}

void toSqlTextView::rowsRemoved(const QModelIndex &parent, int first, int last)
{
    for (int row = first; row <= last; row++)
    {
        m_lines.remove(row);
    }
}
