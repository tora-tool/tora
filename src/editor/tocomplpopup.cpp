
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
 * as published by the Free Software Foundation;  only version 2 of
 * the License is valid for this program.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program as the file COPYING.txt; if not, please see
 * http://www.gnu.org/licenses/old-licenses/gpl-2.0.txt.
 *
 *      As a special exception, you have permission to link this program
 *      with the Oracle Client libraries and distribute executables, as long
 *      as you follow the requirements of the GNU GPL in regard to all of the
 *      software in the executable aside from Oracle client libraries.
 *
 * All trademarks belong to their respective owners.
 *
 * END_COMMON_COPYRIGHT_HEADER */

#include "editor/tocomplpopup.h"
#include "editor/toworksheettext.h"

#include "core/toicons.h"

#include <QApplication>
#include <QPainter>
#include <QScreen>
#include <QScrollBar>
#include <QStyledItemDelegate>
#include <QVBoxLayout>
#include <QListWidget>

namespace
{
    enum Roles { DetailRole = Qt::UserRole + 1, KeyRole, TypedRole };

    const int IconExtent = 16, Gap = 6, DetailGap = 24, MaxDetailWidth = 420;

    // The icon that TOra shows for an object of the kind; none for kinds it has no icon for
    QString iconName(toCompletionItem::Kind kind)
    {
        switch (kind)
        {
            case toCompletionItem::Column:    return "column";
            case toCompletionItem::Table:     return "table";
            case toCompletionItem::View:      return "view";
            case toCompletionItem::Package:   return "package";
            case toCompletionItem::Procedure: return "procedure";
            case toCompletionItem::Function:  return "function";
            case toCompletionItem::Synonym:   return "synonym";
            case toCompletionItem::Sequence:  return "sequence";
            case toCompletionItem::Type:      return "type";
            case toCompletionItem::Alias:     return "alias";
            case toCompletionItem::Parameter: return "argument";
            default:                          return QString();
        }
    }

    // Where in a name the part typed so far stands: at its start, behind an
    // opening quote, or behind the dot of "alias.column"
    int typedAt(const QString &name, const QString &typed)
    {
        if (typed.isEmpty())
            return -1;
        const int starts[] = { 0, 1, int(name.lastIndexOf('.')) + 1 };
        for (int start : starts)
            if (start < name.size() && name.mid(start).startsWith(typed, Qt::CaseInsensitive))
                return start;
        return -1;
    }

    /** Draws a row of the popup */
    class Delegate : public QStyledItemDelegate
    {
        public:
            using QStyledItemDelegate::QStyledItemDelegate;

            // The widths of the parts of a row: icon and name, and detail
            static int nameWidth(const QFontMetrics &metrics, const QString &name, bool key)
            {
                // the part typed is drawn bold; allow for all of the name being wider that way
                Q_UNUSED(key); // the key is drawn where the icon would be
                return IconExtent + Gap + int(metrics.horizontalAdvance(name) * 1.08) + 2;
            }

            QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override
            {
                const QFontMetrics metrics(option.font);
                const QString detail = index.data(DetailRole).toString();
                int width = 2 * Gap + nameWidth(metrics, index.data(Qt::DisplayRole).toString(), index.data(KeyRole).toBool());
                if (!detail.isEmpty())
                    width += DetailGap + qMin(MaxDetailWidth, metrics.horizontalAdvance(detail));
                return QSize(width, qMax(IconExtent, metrics.height()) + 2);
            }

            void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
            {
                const bool selected = option.state & QStyle::State_Selected;
                const QPalette &palette = option.palette;
                painter->save();
                painter->fillRect(option.rect, selected ? palette.highlight() : palette.base());
                const QColor ink = selected ? palette.highlightedText().color() : palette.text().color();
                QColor dim = ink;
                dim.setAlphaF(0.6);

                QRect row = option.rect.adjusted(Gap, 0, -Gap, 0);
                painter->setFont(option.font);
                const QFontMetrics metrics(option.font);
                const QString name = index.data(Qt::DisplayRole).toString();
                const QRect slot(row.left(), row.top() + (row.height() - IconExtent) / 2, IconExtent, IconExtent);
                if (index.data(KeyRole).toBool())
                {
                    // a column of the primary key: a small key in place of the icon
                    const qreal cy = slot.center().y() + 0.5;
                    const QRectF bow(slot.left() + 1, cy - 3.5, 7, 7);
                    painter->setRenderHint(QPainter::Antialiasing);
                    painter->setPen(QPen(QColor(0xc8, 0x96, 0x14), 1.6));
                    painter->drawEllipse(bow);
                    painter->drawLine(QPointF(bow.right(), cy), QPointF(slot.right(), cy));
                    painter->drawLine(QPointF(slot.right() - 2.5, cy), QPointF(slot.right() - 2.5, cy + 3));
                }
                else
                {
                    const QIcon icon = index.data(Qt::DecorationRole).value<QIcon>();
                    if (!icon.isNull())
                        icon.paint(painter, slot);
                }
                row.setLeft(row.left() + IconExtent + Gap);

                // The detail, dimmed, at the right. The name comes first: the
                // detail has what room is left, and is cut short to fit it.
                const QString detail = index.data(DetailRole).toString();
                const int room = row.width() - int(metrics.horizontalAdvance(name) * 1.08) - DetailGap / 2;
                if (!detail.isEmpty() && room > 3 * metrics.averageCharWidth())
                {
                    const int width = qMin(room, qMin(MaxDetailWidth, metrics.horizontalAdvance(detail)));
                    painter->setPen(dim);
                    painter->drawText(QRect(row.right() - width, row.top(), width, row.height()), Qt::AlignVCenter | Qt::AlignRight,
                                      metrics.elidedText(detail, Qt::ElideRight, width));
                    row.setRight(row.right() - width - Gap);
                }

                // the name; what is typed of it so far in bold
                const QString typed = index.data(TypedRole).toString();
                const int at = typedAt(name, typed);
                const QString parts[] = { at < 0 ? name : name.left(at), at < 0 ? QString() : name.mid(at, typed.size()),
                                          at < 0 ? QString() : name.mid(at + typed.size()) };
                int x = row.left();
                for (int i = 0; i < 3; ++i)
                {
                    if (parts[i].isEmpty())
                        continue;
                    QFont font = option.font;
                    font.setBold(i == 1);
                    painter->setFont(font);
                    painter->setPen(ink);
                    const int width = QFontMetrics(font).horizontalAdvance(parts[i]);
                    painter->drawText(QRect(x, row.top(), row.right() - x, row.height()), Qt::AlignVCenter | Qt::AlignLeft, parts[i]);
                    x += width;
                }
                painter->restore();
            }
    };
}


toComplPopup::toComplPopup(toWorksheetText* editor)
    : QWidget(editor, Qt::Popup)
{
    List   = new QListWidget(this);
    List->setItemDelegate(new Delegate(List));
    List->setUniformItemSizes(true);
    List->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    Editor = editor;

    QVBoxLayout *vbox = new QVBoxLayout;
    vbox->setSpacing(0);
    vbox->setContentsMargins(0, 0, 0, 0);

    vbox->addWidget(List);
    setLayout(vbox);
    setFocusProxy(List);
}

toComplPopup::~toComplPopup()
{
}

void toComplPopup::setItems(const QList<toCompletionItem> &items, const QString &typed, const QFont &font)
{
    List->clear();
    List->setFont(font);
    const QFontMetrics metrics(font);
    int nameWidth = 0, detailWidth = 0;
    for (const toCompletionItem &item : items)
    {
        QListWidgetItem *row = new QListWidgetItem(item.text, List);
        row->setData(DetailRole, item.detail);
        row->setData(KeyRole, item.key);
        row->setData(TypedRole, typed);
        const QString icon = iconName(item.kind);
        if (!icon.isEmpty())
            row->setIcon(toIcons::icon(icon));
        nameWidth = qMax(nameWidth, Delegate::nameWidth(metrics, item.text, item.key));
        detailWidth = qMax(detailWidth, qMin(MaxDetailWidth, metrics.horizontalAdvance(item.detail)));
    }

    // As wide as the widest name and the widest detail need, as high as its
    // rows up to fourteen of them, and no larger than the screen allows
    const int rowHeight = qMax(IconExtent, metrics.height()) + 2;
    const int rows = qMin(14, int(items.size()));
    const bool scrolls = items.size() > rows;
    int width = 2 * Gap + nameWidth + (detailWidth ? DetailGap + detailWidth : 0) + 2 * List->frameWidth()
                + (scrolls ? List->verticalScrollBar()->sizeHint().width() : 0);
    if (const QScreen *screen = this->screen())
        width = qMin(width, screen->availableGeometry().width() * 2 / 3);
    setFixedSize(qMax(width, 120), rows * rowHeight + 2 * List->frameWidth());
}

void toComplPopup::hide()
{
    if (parentWidget())
        parentWidget()->setFocus();
    QWidget::hide();
}

void toComplPopup::keyPressEvent(QKeyEvent * e)
{
    if (e->key() == Qt::Key_Escape)
    {
        hide();
        return;
    }

    if ((!e->text().isNull() && e->text().length() > 0 && e->key() != Qt::Key_Return
            && e->text() != " ") || e->key() == Qt::Key_Backspace)
    {
        this->Editor->keyPressEvent(e);
        this->Editor->autoCompleteFromAPIs();
    }
    else if (!e->text().isNull() && e->text().length() > 0 && e->text() == " ")
    {
        this->Editor->keyPressEvent(e);
        this->hide();
    }
    else
        QWidget::keyPressEvent(e);

}

