// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
#pragma once

#include "widgets/toresultmodeledit.h"

#include <QtCore/QPointer>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QStyledItemDelegate>

#include <limits>

// A row is one line high: of a value of several lines the first is shown, with a mark that
// there is more. The value itself, and what is copied, exported or edited, stays whole.
class toResultOneLine : public QStyledItemDelegate
{
    public:
        using QStyledItemDelegate::QStyledItemDelegate;
        // What is being typed into, for the view to end it (endEdit)
        QWidget *createEditor(QWidget *parent, const QStyleOptionViewItem &option, const QModelIndex &index) const override
        {
            Editor = QStyledItemDelegate::createEditor(parent, option, index);
            return Editor;
        }
        QWidget *editor() const { return Editor; }
        QString displayText(const QVariant &value, const QLocale &locale) const override
        {
            const QString text = QStyledItemDelegate::displayText(value, locale);
            qsizetype end = 0;
            // Qt has turned line ends into line separators by now
            while (end < text.size() && text.at(end) != QChar('\n') && text.at(end) != QChar('\r')
                    && text.at(end) != QChar::LineSeparator && text.at(end) != QChar::ParagraphSeparator)
                ++end;
            if (end == text.size())
                return text;
            return text.left(end) + QChar(0x2026);
        }
        // A line editor takes 32767 characters unless told otherwise and cuts
        // the rest, of the text it is given and of one pasted into it: the
        // value would be written shorter than it is.
        void setEditorData(QWidget *editor, const QModelIndex &index) const override
        {
            if (QLineEdit *line = qobject_cast<QLineEdit*>(editor))
                line->setMaxLength(std::numeric_limits<int>::max());
            QStyledItemDelegate::setEditorData(editor, index);
        }
        // A cell the user emptied in place is NULL where the column takes one: an
        // empty text there is seldom what was meant, and a date or a number
        // cannot hold it. A column that refuses NULL keeps the empty text.
        void setModelData(QWidget *editor, QAbstractItemModel *model, const QModelIndex &index) const override
        {
            const QLineEdit *line = qobject_cast<QLineEdit*>(editor);
            const toResultModelEdit *rows = qobject_cast<toResultModelEdit*>(model);
            // entered and left: nothing was typed, so nothing is written (the
            // editor's empty text would replace a NULL otherwise)
            if (line && rows && !line->isModified())
                return;
            if (line && rows && line->text().isEmpty() && index.column() < rows->headers().size()
                    && rows->headers().at(index.column()).nullAllowed)
            {
                const QVariant held = model->data(index, Qt::UserRole);
                if (held.isValid() && !held.isNull())     // NULL already: nothing changes
                    model->setData(index, QVariant(), Qt::EditRole);
                return;
            }
            QStyledItemDelegate::setModelData(editor, model, index);
        }
    private:
        mutable QPointer<QWidget> Editor;
};
