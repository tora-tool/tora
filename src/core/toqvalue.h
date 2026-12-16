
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

#include "core/tovalueorder.h"
#include "core/tora_export.h"

#include <QtCore/QString>
#include <QtCore/QVariant>
#include <QtCore/QList>

#include <list>

enum toRowStatus {EXISTED = 1, ADDED, MODIFIED, REMOVED};
struct toRowDesc
{
    int key;
    toRowStatus status;
};
Q_DECLARE_METATYPE(toRowDesc);

/**
 * This is now a wrapper around QVariant to avoid a lot of memory
 * copies. Choosing not to subclass QVariant though -- it's a
 * complicated class and it'd be easy to screw it up.
 *
 */
class TORA_EXPORT toQValue
{
        QVariant Value;
    public:
        /**
         * This is helper class for visualization of complex types
         * like: CLOB, BLOB, XML, vector of strings, image...
         * This class should be subclassed in tooracleconnection and other
         * connection providers. Subclasses then will be registered
         * into QT's metatype system using Q_DECLARE_METATYPE and stored inside QVariant
         */
        class complexType
        {
            public:
                virtual bool isBinary() const = 0;
                virtual bool isLarge() const = 0;

                virtual QString const& displayData() const throw()  = 0;
                virtual QString editData() const throw()  = 0;
                virtual QString userData() const throw()  = 0;
                virtual QString const& tooltipData() const throw()  = 0;

                virtual QString const& dataTypeName() const = 0;

                virtual QByteArray read(unsigned offset) const = 0;

                /** The piece of the value at `position`, which is moved
                 * past it: a text LOB counts characters there, its pieces
                 * are UTF-8. Empty at the end. Throws as read() does. */
                virtual QByteArray readNext(quint64 &position) const
                {
                    const QByteArray piece = read(unsigned(position));
                    position += piece.size();
                    return piece;
                }

                /** Where readNext() ends when all of the value was given, in
                 * the units of its position; below 0 when that is not known. */
                virtual qint64 wholeSize() const
                {
                    return -1;
                }

                /** Whether readNext() gives the value: a collection does not. */
                virtual bool readable() const
                {
                    return true;
                }

                /** The whole value, a text as UTF-8. False, with the reason,
                 * when it cannot be read or holds more than `most` bytes
                 * (below 0: any size). */
                bool readWhole(QByteArray &bytes, QString &problem, qint64 most = -1) const
                {
                    bytes.clear();
                    if (!readable())
                    {
                        problem = QStringLiteral("a value of type %1 is not read as text or bytes").arg(dataTypeName());
                        return false;
                    }
                    try
                    {
                        quint64 position = 0;
                        while (true)
                        {
                            const QByteArray piece = readNext(position);
                            if (piece.isEmpty())
                            {
                                const qint64 all = wholeSize();
                                if (all < 0 || quint64(all) == position)
                                    return true;
                                problem = QStringLiteral("it ended after %L1 of %L2").arg(position).arg(all);
                                bytes.clear();
                                return false;
                            }
                            bytes += piece;
                            if (most >= 0 && bytes.size() > most)
                            {
                                problem = QStringLiteral("it holds more than %L1 bytes").arg(most);
                                bytes.clear();
                                return false;
                            }
                        }
                    }
                    catch (const QString &error)
                    {
                        problem = error.simplified();
                    }
                    catch (...)
                    {
                        problem = QStringLiteral("it could not be read");
                    }
                    bytes.clear();
                    return false;
                }
                virtual void write(QByteArray const &) = 0;
                virtual ~complexType() {};
        };

        /** Create null value.
         */
        toQValue(void);

        /** Create integer value.
         * @param i Value.
         */
        toQValue(int i);
        /** Create unsigned integer value.
         * @param i Value.
         */
        toQValue(unsigned int i);
        /** Create string value.
         * @param str Value.
         */
        toQValue(const QString &str);
        /** Create double value.
         * @param d Value.
         */
        toQValue(double d);
        /** Create qlonglong value.
         * @param d Value.
         */
        toQValue(qlonglong d);
        /** Create qulonglong value.
         * @param d Value.
         */
        toQValue(qulonglong d);
        /** Create row
         * @param
         */
        toQValue(toRowDesc d);
        /** Destruct query.
         */
        ~toQValue();

        /** Create a copy of a value.
         */
        toQValue(const toQValue &copy);
        /** Assign this value from another value.
         */
        const toQValue &operator = (const toQValue &copy);

        /** Take a value over: nothing is copied, and the other one is left
         * empty. What a query hands on to the grid moves this way.
         */
        toQValue(toQValue &&other) noexcept;
        toQValue &operator = (toQValue &&other) noexcept;

        /** Less than operator
         */
        bool operator<(const toQValue &other) const;

        /** greater than operator
         */
        bool operator>(const toQValue &other) const;

        /** Less than operator
         */
        bool operator<=(const toQValue &other) const;

        /** greater than operator
         */
        bool operator>=(const toQValue &other) const;

        /** Check a value for equality. Requires same type and same value. NULL is equal to other NULL values.
         */
        bool operator == (const toQValue &) const;

        /** Check if this is an int value.
         */
        bool isInt(void) const;
        /** Check if this is a double value.
         */
        bool isDouble(void) const;
        /** Check if this is a string value.
         */
        bool isString(void) const;
        /** Check if this value is null.
         */
        bool isNull(void) const;
        /** Check if this value is one of the number types. Returns true for NULL.
         */
        bool isNumber(void) const;
        /** Check if this value is binary.
         */
        bool isBinary(void) const;
        /** Check if this value holds "custom" user type
         */
        bool isComplexType(void) const;

        /** Get integer representation of this value.
         */
        int toInt(void) const;
        /** Get double representation of this value.
         */
        double toDouble(void) const;

        toRowDesc getRowDesc() const;

        /** Used for DisplayRole
         */
        QString displayData() const;
        /** Used for EditRole
         */
        // TODO add maxsixe parameter here
        QString editData() const;
        /** Used for UserRole(CSV export)
         */
        QString userData() const;

        /** Where a grid sorted on this value's column puts it. */
        toValueOrder::Key sortKey() const;

        /** Check if this value is long.
         */
        bool isLong(void) const;
        /** Get Long representation of this value
         */
        qlonglong toLong(void) const;

        /** Check if this value is ulong.
         */
        bool isuLong(void) const;
        /** Get Ulong representation of this value
         */
        qulonglong touLong(void) const;

        /** Convert value to a QVariant
         */
        QVariant const& toQVariant(void) const;

        /** Get binary representation of value. Can only be called when the data is actually binary.
         */
        const QByteArray toByteArray(void) const;

        /** Convert value to a string. If binary convert to hex.
         */
        /*explicit MSVC 2013 bug 811334*/ operator QString() const;

        QString toSIsize() const;

        bool updateNewValue(toQValue value);

        /** Set numberformat.
         * @param format 0 = Default, 1 = Scientific, 2 = Fixed Decimals
         * @param decimals Number on decimals for fixed decimals.
         */
        static void setNumberFormat(int format, int decimals);
        /** Format a number according to current settings.
         */
        static QString formatNumber(double number);
        /** Get number format.
         * @return Format 0 = Default, 1 = Scientific, 2 = Fixed Decimals
         */
        static int numberFormat(void);
        /** Get decimals if fixed decimals.
         */
        static int numberDecimals(void);
        /** Create a binary value
         */
        static toQValue createBinary(const QByteArray &arr);
        /** Create a binary value from it's hex representation.
         */
        static toQValue createFromHex(const QByteArray &hex);
        /** Create a binary value from it's hex representation.
         */
        static toQValue createFromHex(const QString &hex);
        /** Create value from qvariant
         */
        static toQValue fromVariant(const QVariant &);

        static toQValue createFromBigDecimal(const char* str);
};
Q_DECLARE_METATYPE(toQValue::complexType*)

/** A short representation of list<toQueryAbstr::queryValue>
 */
typedef std::list<toQValue> toQList;

typedef QList<toQValue> toQueryParams;

typedef QList<toQValue> ValuesList;
Q_DECLARE_METATYPE(ValuesList);
