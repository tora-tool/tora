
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

#pragma once

#include "ts_log/ts_log_utils.h"

#include <QTableView>
#include <QFont>
#include <QHeaderView>

class QAbstractItemModel;
class QContextMenuEvent;

namespace Views
{

void setCompactTableRows(QTableView &view);

class toTableView : public QTableView
{
    Q_OBJECT;
    typedef QTableView super;
public:
    explicit toTableView(QWidget *parent = 0);

public slots:
    virtual void applyColumnRules();

    /** Controls height of all table views in TOra. Will use standart Qt function to
        calculate a row height and will control that it is not larger than a predefined
        size. Note: this height is only used in QTableView when resizeRowsToContents
        is called. */
    int sizeHintForRow(int row) const override;

    /* Controls width of all table views in TOra. Will use standart Qt function to
       calculate a columns width and will control that it is not larger than a predefined
       size. Note: this height is only used in QTableView when resizeColumnsToContents
       is called. Column width is also adjusted when calculating width of column headers! */
    int sizeHintForColumn(int row) const override;

    void setModel(QAbstractItemModel *model) override;

protected:
    /* Unless contextMenuPolicy is set to: Qt::CustomContextMenu, which is usual when toBaseEditor is used, this is called to populate menu
     *  calls to static toContextMenuHandler::traverse(this, popup);
     *  to traverse QWidget hierarchy and populate context menu from parent QWidgets
     */
    void contextMenuEvent(QContextMenuEvent *) override;

    /* Populate ContextMenu for this Widget
     *  override this if needed to extend ContextMenu
     */
    virtual void populateContextMenu(QMenu *);

    // Handle copy operator, TODO subclasses toEditWidget
    void editCopy();

    void columnWasResized();

    void resizeEvent(QResizeEvent *event) override;

private:
    QModelIndex contextMenuIndex;
};

template<typename _T>
class DefaultTableViewPolicy
{
private:
    typedef _T Traits;
    typedef typename Traits::View View;
public:
    void setup(View* pView);
};

template<typename Traits>
void DefaultTableViewPolicy<Traits>::setup(View* pView)
{
    pView->setSelectionBehavior( (QAbstractItemView::SelectionBehavior) Traits::SelectionBehavior);
    pView->setSelectionMode( (QAbstractItemView::SelectionMode) Traits::SelectionMode);
    pView->setAlternatingRowColors( Traits::AlternatingRowColorsEnabled);
    pView->setContextMenuPolicy( (Qt::ContextMenuPolicy) Traits::ContextMenuPolicy);
    pView->setSortingEnabled(Traits::SortingEnabled);

    if ( Traits::ShowRowNumber != Traits::BuiltInRowNumber )
        pView->verticalHeader()->hide();
    pView->setWordWrap(false);

#if 0 // Preserve the Qt 5 layout code while tuning Qt 6.
#if 1

    //QFont smallest = QFontDatabase::systemFont(QFontDatabase::SmallestReadableFont);
    QFont font;
    //QFont font("Segoe UI");        // Should be default ClearCase font in Windows
    //QFont font("MS Shell Dlg 2");  // Is be default ClearCase font in Windows (Qt 5.12)
    font.setPointSize(9);
    pView->setFont(font);

    // Note since Qt 5.12 this is totally broken. QTBUG-73721
    // Row height when displaying QTableView differs from row height when resizing it
    pView->verticalHeader()->setMinimumSectionSize(QFontMetrics(font).height() + 4); // QT 5.12. QTBUG-69431 minimumSectionSize <= defaultSectionSize
    pView->verticalHeader()->setDefaultSectionSize(QFontMetrics(font).height() + 4);
    pView->verticalHeader()->setMaximumSectionSize(QFontMetrics(font).height() + 4);
    pView->verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);
    auto d1 = pView->verticalHeader()->defaultSectionSize();

    pView->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
#endif
#endif

#if 0
    auto h = pView->fontMetrics().height();
    auto n = pView->fontMetrics().capHeight();
    auto a = pView->fontMetrics().ascent();

    auto f  = pView->fontInfo().family();
    auto p1 = pView->fontInfo().pixelSize();
    auto p2 = pView->fontInfo().pointSize();

    auto d = pView->verticalHeader()->defaultSectionSize();

	OK on Qt 5.11.
		a	12	int
		f	Segoe UI	QString
		h	15	int
		n	8	int
		p1	12	int
		p2	9	int
		d       19      int
#endif
    setCompactTableRows(*pView);
    pView->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
#if 1
    switch (Traits::ColumnResize)
    {
        case Traits::NoColumnResize:
            break;
        case Traits::HeaderColumnResize:
            Q_ASSERT_X(false, qPrintable(__QHERE__), "Not implemented yet");
            break;
        case Traits::RowColumResize:
            {
                typedef typename Traits::Model Model;
                Model *model = dynamic_cast<Model*>(pView->model());
                Q_ASSERT_X(model, qPrintable(__QHERE__), "The view has no model of the kind its traits name");
                if (model)
                    QObject::connect(model, &Model::firstResultReceived, pView, &View::applyColumnRules);
            }
            break;
        case Traits::CustomColumnResize:
            Q_ASSERT_X(false, qPrintable(__QHERE__), "Not implemented yet");
            break;
    }
#endif
}

}
