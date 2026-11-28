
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

#include "core/tometadataindexrows.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QMap>
#include <QtCore/QSet>

#include <functional>

namespace toMetadataIndexRows
{

QString title(Step step)
{
    static const char *const titles[] =
    {
        QT_TRANSLATE_NOOP("toMetadataIndexer", "objects"), QT_TRANSLATE_NOOP("toMetadataIndexer", "row counts"),
        QT_TRANSLATE_NOOP("toMetadataIndexer", "table comments"), QT_TRANSLATE_NOOP("toMetadataIndexer", "columns"),
        QT_TRANSLATE_NOOP("toMetadataIndexer", "column comments"), QT_TRANSLATE_NOOP("toMetadataIndexer", "keys"),
        QT_TRANSLATE_NOOP("toMetadataIndexer", "foreign keys"), QT_TRANSLATE_NOOP("toMetadataIndexer", "indexes"),
        QT_TRANSLATE_NOOP("toMetadataIndexer", "procedures and functions"), QT_TRANSLATE_NOOP("toMetadataIndexer", "synonyms"),
    };
    return step < StepCount ? QCoreApplication::translate("toMetadataIndexer", titles[step]) : QString();
}

namespace
{
    // Rows that belong together follow each other: call "each" for every
    // run of rows that agree in their first "width" columns.
    void groups(const Rows &rows, int width, const std::function<void(const Rows &)> &each)
    {
        Rows group;
        for (const QStringList &row : rows)
        {
            if (!group.isEmpty() && row.mid(0, width) != group.first().mid(0, width))
            {
                each(group);
                group.clear();
            }
            group << row;
        }
        if (!group.isEmpty())
            each(group);
    }
}

void apply(toMetadataIndex &index, Step step, const QString &schema, const Rows &rows)
{
    switch (step)
    {
        case Objects:
            for (const QStringList &row : rows)
            {
                toMetadataIndex::Object object;
                object.name = row.value(0);
                object.type = row.value(1);
                object.lastDdl = row.value(2);
                object.status = row.value(3);
                index.addObject(schema, object);
            }
            break;
        case NumRows:
            for (const QStringList &row : rows)
            {
                bool ok = false;
                const qint64 count = row.value(1).toLongLong(&ok);
                index.setNumRows(schema, row.value(0), ok ? count : -1);
            }
            break;
        case TabComments:
            for (const QStringList &row : rows)
                index.setComment(schema, row.value(0), row.value(1));
            break;
        case Columns:
            groups(rows, 1, [&](const Rows &table)
            {
                int position = 0;
                for (const QStringList &row : table)
                {
                    toMetadataIndex::Column column;
                    column.name = row.value(1);
                    column.type = row.value(2);
                    column.nullable = !row.value(3).startsWith('N');
                    index.addColumn(schema, row.value(0), ++position, column);
                }
            });
            break;
        case ColComments:
            for (const QStringList &row : rows)
                index.setColumnComment(schema, row.value(0), row.value(1), row.value(2));
            break;
        case Keys:
            groups(rows, 2, [&](const Rows &key)
            {
                toMetadataIndex::Constraint constraint;
                constraint.name = key.first().value(1);
                constraint.type = key.first().value(2).isEmpty() ? QChar('U') : key.first().value(2).at(0);
                for (const QStringList &row : key)
                    constraint.columns << row.value(3);
                index.addConstraint(schema, key.first().value(0), constraint);
            });
            break;
        case KeyRefs:
            // completes the foreign keys the Keys step has put in
            groups(rows, 2, [&](const Rows &key)
            {
                const QString table = key.first().value(0), name = key.first().value(1);
                for (toMetadataIndex::Constraint constraint : index.constraints(schema, table))
                    if (constraint.name == name)
                    {
                        constraint.refSchema = key.first().value(2);
                        constraint.refTable = key.first().value(3);
                        constraint.refColumns.clear();
                        for (const QStringList &row : key)
                            constraint.refColumns << row.value(4);
                        index.addConstraint(schema, table, constraint);
                    }
            });
            break;
        case Indexes:
            groups(rows, 2, [&](const Rows &each)
            {
                toMetadataIndex::Index found;
                found.name = each.first().value(1);
                found.unique = each.first().value(2) == "UNIQUE";
                for (const QStringList &row : each)
                    found.columns << row.value(3);
                index.addIndex(schema, each.first().value(0), found);
            });
            break;
        case Routines:
            groups(rows, 3, [&](const Rows &each)
            {
                const QStringList &first = each.first();
                const bool standsAlone = first.value(1).isEmpty();
                toCompletionSchema::Routine routine;
                routine.name = standsAlone ? first.value(0) : first.value(1);
                for (const QStringList &row : each)
                {
                    // no arguments: a row without a position or, before Oracle 18, one without a type
                    if (row.value(3).isEmpty() || row.value(6).isEmpty())
                        continue;
                    if (row.value(3) == "0")
                    {
                        routine.returns = row.value(6);
                        continue;
                    }
                    toCompletionSchema::Parameter parameter;
                    parameter.name = row.value(4);
                    parameter.mode = row.value(5);
                    parameter.mode.replace('/', ' ');
                    parameter.type = row.value(6);
                    parameter.hasDefault = row.value(7).startsWith('Y');
                    routine.parameters << parameter;
                }
                index.addRoutine(schema, standsAlone ? QString() : first.value(0), first.value(2).toInt(), routine);
            });
            break;
        case Synonyms:
            for (const QStringList &row : rows)
            {
                toMetadataIndex::Synonym synonym;
                synonym.name = row.value(0);
                synonym.targetSchema = row.value(1);
                synonym.targetName = row.value(2);
                synonym.dbLink = row.value(3);
                index.addSynonym(schema, synonym);
            }
            break;
        case StepCount:
            break;
    }
}

Changes compare(const toMetadataIndex &index, const QString &schema, const Rows &objects)
{
    // name -> its types with the time of the last change of each
    typedef QMap<QString, QMap<QString, QString> > State;
    State was, is;
    for (const toMetadataIndex::Object &object : index.objects(schema))
        was[object.name][object.type] = object.lastDdl;
    for (const QStringList &row : objects)
        is[row.value(0)][row.value(1)] = row.value(2);

    static const QList<Step> tableSteps { NumRows, TabComments, Columns, ColComments, Keys, KeyRefs, Indexes };
    Changes changes;
    for (auto it = was.constBegin(); it != was.constEnd(); ++it)
        if (!is.contains(it.key()))
        {
            changes.dropped << it.key();
            if (it.value().contains("INDEX"))
                changes.indexes = true;
        }
    for (auto it = is.constBegin(); it != is.constEnd(); ++it)
    {
        if (was.value(it.key()) == it.value())
            continue;
        QList<Step> steps;
        const QMap<QString, QString> &types = it.value();
        if (types.contains("TABLE") || types.contains("VIEW") || types.contains("MATERIALIZED VIEW"))
            steps << tableSteps;
        if (types.contains("PACKAGE") || types.contains("PROCEDURE") || types.contains("FUNCTION") || types.contains("TYPE"))
            steps << Routines;
        if (types.contains("SYNONYM"))
            steps << Synonyms;
        // An index is filed under its table, which is not known from here.
        // If the table has changed with it, that covers it.
        if (types.contains("INDEX") || was.value(it.key()).contains("INDEX"))
            changes.indexes = true;
        changes.changed.insert(it.key(), steps);
    }
    return changes;
}

}
