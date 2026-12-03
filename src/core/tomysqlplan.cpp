// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "core/tomysqlplan.h"

#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QObject>

namespace
{

// MySQL's JSON plan: a query block holds one of the operations below or a
// table; an operation holds the next one down, a nested loop of tables, or
// a table. Tables may be made from a subquery, and subqueries hang on
// blocks and tables under several names.
class Walker
{
    public:
        QList<QStringList> rows;

        void block(const QJsonObject &block, const QString &parent, const QString &kind)
        {
            QStringList row = make(parent);
            row[toMySqlPlan::Operation] = kind;
            if (block.contains("select_id"))
                row[toMySqlPlan::Options] = QString("#%1").arg(block.value("select_id").toInt());
            row[toMySqlPlan::Cost] = text(block.value("cost_info").toObject().value("query_cost"));
            row[toMySqlPlan::FilterPredicates] = block.value("message").toString();
            const QString id = add(row);
            inner(block, id);
            subqueries(block, id);
        }

    private:
        int m_next = 0;

        QStringList make(const QString &parent)
        {
            QStringList row;
            for (int i = 0; i < toMySqlPlan::ColumnCount; ++i)
                row << QString();
            row[toMySqlPlan::Id] = QString::number(m_next);
            row[toMySqlPlan::ParentId] = parent.isEmpty() ? QString("0") : parent;
            return row;
        }

        QString add(const QStringList &row)
        {
            rows << row;
            ++m_next;
            return row[toMySqlPlan::Id];
        }

        static QString text(const QJsonValue &value)
        {
            if (value.isString())
                return value.toString();
            if (value.isDouble())
                return QString::number(value.toDouble());
            if (value.isBool())
                return value.toBool() ? QString("true") : QString();
            return QString();
        }

        static QString list(const QJsonValue &value)
        {
            QStringList all;
            for (const QJsonValue &each : value.toArray())
                all << text(each);
            return all.join(", ");
        }

        // what a block or an operation holds: the next operation, a nested
        // loop, a table, a union
        void inner(const QJsonObject &node, const QString &parent)
        {
            static const struct { const char *key; const char *operation; } operations[] =
            {
                { "ordering_operation", "ORDER BY" },
                { "grouping_operation", "GROUP BY" },
                { "duplicates_removal", "DISTINCT" },
                { "windowing", "WINDOW" },
            };
            for (const auto &operation : operations)
                if (node.contains(operation.key))
                {
                    const QJsonObject inside = node.value(operation.key).toObject();
                    QStringList row = make(parent);
                    row[toMySqlPlan::Operation] = operation.operation;
                    QStringList options;
                    if (inside.value("using_filesort").toBool())
                        options << "filesort";
                    if (inside.value("using_temporary_table").toBool())
                        options << "temporary table";
                    row[toMySqlPlan::Options] = options.join(", ");
                    const QJsonObject cost = inside.value("cost_info").toObject();
                    row[toMySqlPlan::Cost] = text(cost.value("sort_cost"));
                    if (inside.contains("windows"))
                    {
                        QStringList names;
                        for (const QJsonValue &window : inside.value("windows").toArray())
                            names << window.toObject().value("name").toString();
                        row[toMySqlPlan::Object] = names.join(", ");
                    }
                    const QString id = add(row);
                    inner(inside, id);
                    subqueries(inside, id);
                }
            if (node.contains("nested_loop"))
            {
                const QJsonArray loop = node.value("nested_loop").toArray();
                QString under = parent;
                if (loop.size() > 1)
                {
                    QStringList row = make(parent);
                    row[toMySqlPlan::Operation] = "NESTED LOOP";
                    under = add(row);
                }
                for (const QJsonValue &each : loop)
                    table(each.toObject().value("table").toObject(), under);
            }
            if (node.contains("table"))
                table(node.value("table").toObject(), parent);
            if (node.contains("union_result"))
            {
                const QJsonObject result = node.value("union_result").toObject();
                QStringList row = make(parent);
                row[toMySqlPlan::Operation] = "UNION";
                row[toMySqlPlan::Options] = result.value("using_temporary_table").toBool() ? QString("temporary table") : QString();
                row[toMySqlPlan::Object] = result.value("table_name").toString();
                const QString id = add(row);
                for (const QJsonValue &each : result.value("query_specifications").toArray())
                    block(each.toObject().value("query_block").toObject(), id, "QUERY BLOCK");
            }
        }

        void table(const QJsonObject &table, const QString &parent)
        {
            QStringList row = make(parent);
            QString operation = "TABLE";
            if (table.value("update").toBool())
                operation = "UPDATE TABLE";
            else if (table.value("delete").toBool())
                operation = "DELETE FROM TABLE";
            else if (table.value("insert").toBool())
                operation = "INSERT INTO TABLE";
            row[toMySqlPlan::Operation] = operation;
            QStringList options;
            options << table.value("access_type").toString();
            if (table.value("using_index").toBool())
                options << "using index";
            if (table.value("using_join_buffer").isString())
                options << "join buffer: " + table.value("using_join_buffer").toString();
            if (table.contains("first_match"))
                options << "first match: " + table.value("first_match").toString();
            if (table.value("using_MRR").toBool())
                options << "MRR";
            options.removeAll(QString());
            row[toMySqlPlan::Options] = options.join(", ");
            QString object = table.value("table_name").toString();
            if (table.contains("key"))
                object += " (" + table.value("key").toString() + ")";
            row[toMySqlPlan::Object] = object;
            if (table.contains("partitions"))
                row[toMySqlPlan::PartitionStart] = list(table.value("partitions"));

            // this table's own cost: reading it, and evaluating its rows
            const QJsonObject cost = table.value("cost_info").toObject();
            const double read = text(cost.value("read_cost")).toDouble(), evaluate = text(cost.value("eval_cost")).toDouble();
            if (cost.contains("read_cost") || cost.contains("eval_cost"))
            {
                row[toMySqlPlan::Cost] = QString::number(read + evaluate, 'f', 2);
                row[toMySqlPlan::IoCost] = QString::number(read, 'f', 2);
            }
            row[toMySqlPlan::Bytes] = text(cost.value("data_read_per_join"));
            row[toMySqlPlan::Cardinality] = text(table.value("rows_produced_per_join"));

            // how it is found: by which key parts, compared with what
            QStringList access;
            if (table.contains("used_key_parts"))
                access << list(table.value("used_key_parts"));
            if (table.contains("ref"))
                access << "= " + list(table.value("ref"));
            row[toMySqlPlan::AccessPredicates] = access.join(" ");
            row[toMySqlPlan::FilterPredicates] = table.value("attached_condition").toString();
            if (row[toMySqlPlan::FilterPredicates].isEmpty() && table.contains("message"))
                row[toMySqlPlan::FilterPredicates] = table.value("message").toString();
            const QString id = add(row);

            if (table.contains("materialized_from_subquery"))
            {
                const QJsonObject from = table.value("materialized_from_subquery").toObject();
                block(from.value("query_block").toObject(), id, from.value("dependent").toBool() ? "DEPENDENT DERIVED" : "DERIVED");
            }
            subqueries(table, id);
        }

        // the subqueries a block, an operation or a table has
        void subqueries(const QJsonObject &node, const QString &parent)
        {
            static const char *const lists[] =
            {
                "attached_subqueries", "select_list_subqueries", "having_subqueries", "order_by_subqueries",
                "group_by_subqueries", "optimized_away_subqueries", "update_value_subqueries"
            };
            for (const char *key : lists)
                for (const QJsonValue &each : node.value(key).toArray())
                {
                    const QJsonObject subquery = each.toObject();
                    block(subquery.value("query_block").toObject(), parent,
                          subquery.value("dependent").toBool() ? "DEPENDENT SUBQUERY" : "SUBQUERY");
                }
        }
};

}

namespace toMySqlPlan
{

QList<QStringList> rows(const QByteArray &json, QString *error)
{
    QJsonParseError parsed;
    const QJsonDocument document = QJsonDocument::fromJson(json, &parsed);
    const QJsonObject top = document.object().value("query_block").toObject();
    if (parsed.error != QJsonParseError::NoError || top.isEmpty())
    {
        if (error)
            *error = parsed.error != QJsonParseError::NoError ? parsed.errorString()
                     : QObject::tr("The plan has no query block");
        return QList<QStringList>();
    }
    Walker walker;
    walker.block(top, QString(), "QUERY BLOCK");
    return walker.rows;
}

}
