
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

#pragma once

#include <QtCore/QStringList>
#include <QtWidgets/QDialog>

class QCheckBox;
class QComboBox;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;

/** Filter and sort the rows of a table in the Data tab, put together from
 * its columns: a column, a comparison and a value, joined to what is there
 * with AND or OR; and the columns to sort by, each ascending or descending.
 * What results is the text after WHERE and after ORDER BY, which can be
 * written by hand as well.
 */
class toDataFilterDialog : public QDialog
{
        Q_OBJECT;
    public:
        /** @param columns the columns of the table, in their order
         * @param types their types as declared, in the same order; may be empty */
        toDataFilterDialog(const QString &table, const QStringList &columns, const QStringList &types, QWidget *parent);

        /** The columns, when they are known only after the dialog is open */
        void setColumns(const QStringList &columns, const QStringList &types);

        void setCriteria(const QString &where);
        void setOrder(const QString &orderBy);
        void setAllTables(bool all);
        QString criteria() const;
        QString order() const;
        bool allTables() const;

        /** The filters saved under a name for a table (QSettings, DataFilters/<table>/<name>):
         * the names; what one holds; keep one; forget one. */
        static QStringList savedNames(const QString &table);
        static bool saved(const QString &table, const QString &name, QString &where, QString &orderBy);
        static void keep(const QString &table, const QString &name, const QString &where, const QString &orderBy);
        static void forget(const QString &table, const QString &name);

        /** One condition as SQL. The value is written as the type of the
         * column wants it: a number as it is, a date given as 2026-11-28 as
         * a DATE literal, anything else in quotes; what is already SQL - in
         * quotes, a call, a bind - is left as it is. */
        static QString condition(const QString &column, const QString &comparison, const QString &value, const QString &type);

    private:
        void addCondition(const QString &joiner);
        void fillColumns();
        void addSort(bool descending);

        void accept() override;

        QString m_table;
        QComboBox *m_name;
        QStringList m_columns, m_types;
        QComboBox *m_column, *m_comparison;
        QLineEdit *m_value;
        QPlainTextEdit *m_where;
        QListWidget *m_available, *m_sorted;
        QCheckBox *m_alphabetical, *m_allTables;
};
