// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#ifndef TOEXPORTVALUE_H
#define TOEXPORTVALUE_H

#include "core/toqvalue.h"

#include <QtCore/QAbstractItemModel>
#include <QtCore/QString>
#include <QtCore/QVariant>

namespace toExportValue
{
    /** What an export in a text format writes for a cell: the value, where
     * the grid shows a description of it instead. A LOB is read whole, a text
     * as its text and bytes in hexadecimal; a NULL stays a null variant.
     * `notWritten` gets the first value that could not be read: the export
     * is refused then. */
    inline QVariant of(const QAbstractItemModel *model, const QModelIndex &index, QString &notWritten)
    {
        if (index.column() == 0)
            return model->data(index, Qt::DisplayRole);
        const QVariant raw = model->data(index, Qt::UserRole);
        if (raw.typeId() == QMetaType::QByteArray)
            return QString::fromLatin1(raw.toByteArray().toHex().toUpper());
        if (raw.canConvert<toQValue::complexType*>() && raw.value<toQValue::complexType*>())
        {
            const toQValue::complexType *lob = raw.value<toQValue::complexType*>();
            if (!lob->readable())
                return lob->userData();
            QByteArray bytes;
            QString why;
            if (!lob->readWhole(bytes, why) && notWritten.isEmpty())
                notWritten = QString::fromLatin1("row %1, column %2: a LOB that could not be read")
                             .arg(index.row() + 1).arg(model->headerData(index.column(), Qt::Horizontal).toString());
            return lob->isBinary() ? QString::fromLatin1(bytes.toHex().toUpper()) : QString::fromUtf8(bytes);
        }
        return model->data(index, Qt::EditRole);
    }
}

#endif
