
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

#include <QtCore/QAbstractTableModel>
#include <QtCore/QDateTime>
#include <QtCore/QJsonObject>
#include <QtCore/QList>
#include <QtCore/QString>

/** What agents did through TOra's tools, as it happens: every call with
 * what it was given and what came of it. The answer to "what did it just
 * do?", on screen (it is a table model) and, for later, in a file of the
 * day under the folder given with setFolder(): one line of JSON for each
 * call.
 */
class toAssistantLog : public QAbstractTableModel
{
        Q_OBJECT;
    public:
        enum State { Running, Done, Failed, Declined };
        enum Column { Time, Connection, What, Result, Columns };

        struct Entry
        {
            QDateTime when;
            QString connection, tool, what, result, detail;
            /** not a lookup: it ran a statement, compiled, wrote a file, chose an action, answered a dialog */
            bool acts = false;
            State state = Running;
        };

        explicit toAssistantLog(QObject *parent = nullptr);

        /** The one of the program */
        static toAssistantLog &instance();

        /** Where the files of the days go; none are written before this is set */
        void setFolder(const QString &folder);
        QString folder() const { return m_folder; }

        /** A call starts. @return what end() is given */
        int begin(const QString &connection, const QString &tool, const QJsonObject &input);
        void end(int call, const QJsonObject &result, bool failed);

        const Entry &entry(int row) const { return m_entries.at(row); }

        /** A tool and what it was given, in a line: `run_query  select ...` */
        static QString summary(const QString &tool, const QJsonObject &input);
        /** What came of it, in a few words */
        static QString outcome(const QJsonObject &result, bool failed, State &state);
        /** Whether a tool does something, as against looking something up */
        static bool acts(const QString &tool);

        int rowCount(const QModelIndex &parent = QModelIndex()) const override;
        int columnCount(const QModelIndex &parent = QModelIndex()) const override;
        QVariant data(const QModelIndex &index, int role) const override;
        QVariant headerData(int section, Qt::Orientation orientation, int role) const override;

    private:
        static constexpr int Most = 2000;   // entries kept on screen; the files keep all

        QList<Entry> m_entries;
        QList<int> m_ids;                   // of the entries, in their order
        int m_nextId = 1;
        QString m_folder;
};
