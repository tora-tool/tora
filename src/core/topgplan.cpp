// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "core/topgplan.h"

#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QObject>

namespace
{

QString number(const QJsonValue &value)
{
    if (!value.isDouble())
        return value.toString();
    const double d = value.toDouble();
    return d == qint64(d) ? QString::number(qint64(d)) : QString::number(d, 'f', 2);
}

// a cost as PostgreSQL prints it
QString cost(const QJsonValue &value)
{
    return value.isDouble() ? QString::number(value.toDouble(), 'f', 2) : QString();
}

QString list(const QJsonValue &value)
{
    QStringList items;
    for (const QJsonValue &item : value.toArray())
        items << item.toString();
    return items.join(", ");
}

class Walker
{
    public:
        QList<QStringList> rows;

        void node(const QJsonObject &plan, const QString &parent)
        {
            QStringList row;
            for (int i = 0; i < toPgPlan::ColumnCount; ++i)
                row << QString();
            const QString id = QString::number(rows.size() + 1);
            row[toPgPlan::Id] = id;
            row[toPgPlan::ParentId] = parent.isEmpty() ? QString("0") : parent;

            const QString type = plan.value("Node Type").toString();
            // ModifyTable is shown as PostgreSQL's text does: "Update on t"
            row[toPgPlan::Operation] = type == "ModifyTable" && plan.contains("Operation")
                                       ? plan.value("Operation").toString() : type;
            // and an aggregate of a parallel plan: "Partial Aggregate", "Finalize Aggregate"
            const QString partial = plan.value("Partial Mode").toString();
            if (!partial.isEmpty() && partial != "Simple")
                row[toPgPlan::Operation] = partial + " " + type;

            QStringList options;
            if (plan.contains("Subplan Name"))
                options << plan.value("Subplan Name").toString();
            for (const char *key : { "Join Type", "Strategy", "Command" })
                if (plan.contains(key))
                    options << plan.value(key).toString();
            if (plan.value("Scan Direction").toString() == "Backward")
                options << "Backward";
            if (plan.contains("Index Name") && plan.contains("Relation Name"))
                options << "using " + plan.value("Index Name").toString();
            if (plan.contains("Sort Key"))
                options << "Sort Key: " + list(plan.value("Sort Key"));
            if (plan.contains("Presorted Key"))
                options << "Presorted Key: " + list(plan.value("Presorted Key"));
            if (plan.contains("Group Key"))
                options << "Group Key: " + list(plan.value("Group Key"));
            row[toPgPlan::Options] = options.join("; ");

            // what is read: a table with its alias, an index of a bitmap
            // scan, a CTE, a function, a subquery or VALUES by its alias
            QString object;
            if (plan.contains("Relation Name"))
            {
                object = plan.value("Relation Name").toString();
                if (plan.contains("Schema"))
                    object.prepend(plan.value("Schema").toString() + ".");
                const QString alias = plan.value("Alias").toString();
                if (!alias.isEmpty() && alias != plan.value("Relation Name").toString())
                    object += " " + alias;
            }
            else if (plan.contains("Index Name"))
                object = plan.value("Index Name").toString();
            else if (plan.contains("CTE Name"))
                object = plan.value("CTE Name").toString();
            else if (plan.contains("Function Name"))
                object = plan.value("Function Name").toString();
            else if (plan.contains("Alias"))
                object = plan.value("Alias").toString();
            row[toPgPlan::Object] = object;

            if (plan.contains("Workers Planned"))
                row[toPgPlan::Optimizer] = QObject::tr("Workers: %1").arg(number(plan.value("Workers Planned")));
            else if (plan.value("Parallel Aware").toBool())
                row[toPgPlan::Optimizer] = QObject::tr("Parallel");

            row[toPgPlan::Cost] = cost(plan.value("Total Cost"));
            row[toPgPlan::StartupCost] = cost(plan.value("Startup Cost"));
            if (plan.contains("Plan Rows"))
            {
                const double count = plan.value("Plan Rows").toDouble();
                row[toPgPlan::Cardinality] = number(plan.value("Plan Rows"));
                if (plan.contains("Plan Width"))
                    row[toPgPlan::Bytes] = QString::number(qint64(count * plan.value("Plan Width").toDouble()));
            }

            QStringList access, filter;
            for (const char *key : { "Index Cond", "Hash Cond", "Merge Cond", "Recheck Cond", "TID Cond" })
                if (plan.contains(key))
                    access << plan.value(key).toString();
            for (const char *key : { "Join Filter", "Filter", "One-Time Filter" })
                if (plan.contains(key))
                    filter << plan.value(key).toString();
            row[toPgPlan::AccessPredicates] = access.join(" AND ");
            row[toPgPlan::FilterPredicates] = filter.join(" AND ");

            rows << row;
            for (const QJsonValue &child : plan.value("Plans").toArray())
                node(child.toObject(), id);
        }
};

}

namespace toPgPlan
{

QList<QStringList> rows(const QByteArray &json, QString *error)
{
    QJsonParseError parsed;
    const QJsonDocument document = QJsonDocument::fromJson(json, &parsed);
    if (parsed.error != QJsonParseError::NoError)
    {
        if (error)
            *error = parsed.errorString();
        return {};
    }
    // [ { "Plan": { ... } } ]
    const QJsonObject top = document.isArray() ? document.array().first().toObject() : document.object();
    if (!top.value("Plan").isObject())
    {
        if (error)
            *error = QObject::tr("no \"Plan\" in it");
        return {};
    }
    Walker walker;
    walker.node(top.value("Plan").toObject(), QString());
    return walker.rows;
}

}
