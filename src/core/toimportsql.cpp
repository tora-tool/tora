// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "core/toimportsql.h"
#include "core/tosqlliteral.h"

namespace toImport
{

namespace
{
toSqlLiteral::Dialect literalDialect(Dialect d)
{
    return d == Oracle ? toSqlLiteral::Oracle : d == PostgreSql ? toSqlLiteral::PostgreSql : toSqlLiteral::MySql;
}

// A bind takes 4,000 bytes at most: 1,000 characters are that in any
// character set. A longer text goes as pieces joined in the statement.
const int Piece = 1000;

// Reuse one TO_NUMBER format for common values so statements share SQL text.
// Size longer formats individually within Oracle's format limit.
QString numberMask(const QString &plain)
{
    const QString digits = plain.startsWith(QLatin1Char('-')) ? plain.mid(1) : plain;
    const int point = int(digits.indexOf(QLatin1Char('.')));
    const int whole = point < 0 ? int(digits.size()) : point;
    const int fraction = point < 0 ? 0 : int(digits.size()) - point - 1;
    if (whole <= 20 && fraction <= 20)
        return QString(20, QLatin1Char('9')) + QLatin1Char('D') + QString(20, QLatin1Char('9'));
    return QString(whole, QLatin1Char('9')) + (fraction ? QLatin1Char('D') + QString(fraction, QLatin1Char('9')) : QString());
}

QStringList pieces(const QString &text)
{
    QStringList result;
    int at = 0;
    while (at < text.size())
    {
        int end = int(qMin<qsizetype>(at + Piece, text.size()));
        // never between the halves of one character
        if (end < text.size() && text.at(end - 1).isHighSurrogate())
            --end;
        result << text.mid(at, end - at);
        at = end;
    }
    return result;
}
}

Statements::Statements(const Table &table, const Mapping &mapping, Mode mode)
    : T(table), M(mapping), Mode_(mode)
{
}

QString Statements::quoted(Dialect dialect, const QString &name)
{
    if (dialect == MySql || dialect == MariaDb)
        return QLatin1Char('`') + QString(name).replace(QLatin1Char('`'), QLatin1String("``")) + QLatin1Char('`');
    return QLatin1Char('"') + QString(name).replace(QLatin1Char('"'), QLatin1String("\"\"")) + QLatin1Char('"');
}

QString Statements::tableName() const
{
    return T.schema.isEmpty() ? quoted(T.dialect, T.name) : quoted(T.dialect, T.schema) + QLatin1Char('.') + quoted(T.dialect, T.name);
}

QString Statements::sequence(const QString &name) const
{
    const QStringList parts = name.split(QLatin1Char('.'));
    QStringList q;
    for (const QString &part : parts)
        q << quoted(T.dialect, part);
    if (T.dialect == PostgreSql)
        return QStringLiteral("nextval(%1)").arg(toSqlLiteral::text(toSqlLiteral::PostgreSql, q.join(QLatin1Char('.'))));
    return q.join(QLatin1Char('.')) + QStringLiteral(".NEXTVAL");
}

QString Statements::expression(const Column &column, const Converted &value, QStringList *binds, toSqlLiteral::Use use) const
{
    if (value.null)
        // a column that may not be null and has a default takes the default
        return !column.nullable && column.hasDefault ? QStringLiteral("DEFAULT") : QStringLiteral("NULL");
    const auto bind = [&](const QString &text)
    {
        *binds << text;
        return T.dialect == Oracle ? QStringLiteral(":b%1<char[4000],in>").arg(binds->size())
                                   : QStringLiteral(":b%1<char[4000]>").arg(binds->size());
    };
    const bool characters = column.kind == Column::Text || column.kind == Column::Other || column.kind == Column::Enum || column.kind == Column::Set;
    if (T.dialect == Oracle)
    {
        if (characters)
        {
            if (!binds)
                // a literal takes 4,000 bytes; past that, pieces joined as a CLOB
                return value.text.toUtf8().size() <= 4000 ? toSqlLiteral::text(toSqlLiteral::Oracle, value.text)
                                                          : toSqlLiteral::longText(toSqlLiteral::Oracle, value.text);
            if (value.text.size() <= Piece)
                return toSqlLiteral::typed(toSqlLiteral::Oracle, column.type, bind(value.text), use, true, value.text);
            QStringList parts;
            for (const QString &piece : pieces(value.text))
                parts << QStringLiteral("TO_CLOB(%1)").arg(bind(piece));
            return parts.join(QStringLiteral(" || "));
        }
        const QString v = binds ? bind(value.text) : toSqlLiteral::text(toSqlLiteral::Oracle, value.text);
        switch (column.kind)
        {
            case Column::Number:
                // the session's decimal sign has no say
                return binds ? QStringLiteral("TO_NUMBER(%1, '%2', 'NLS_NUMERIC_CHARACTERS=''.,''')").arg(v, numberMask(value.text)) : value.text;
            case Column::Date:
                return QStringLiteral("TO_DATE(%1, 'YYYY-MM-DD')").arg(v);
            case Column::DateTime:
                if (!column.type.startsWith(QLatin1String("TIMESTAMP"), Qt::CaseInsensitive))
                    return QStringLiteral("TO_DATE(%1, 'YYYY-MM-DD HH24:MI:SS')").arg(v);
                return column.fraction > 0 ? QStringLiteral("TO_TIMESTAMP(%1, 'YYYY-MM-DD HH24:MI:SS.FF')").arg(v)
                                           : QStringLiteral("TO_TIMESTAMP(%1, 'YYYY-MM-DD HH24:MI:SS')").arg(v);
            case Column::Boolean:
                return binds ? QStringLiteral("TO_BOOLEAN(%1)").arg(v) : value.text.toUpper();
            default:
                return v;
        }
    }
    // MySQL, MariaDB, PostgreSQL: the text in its fixed form is read by the
    // column's own type, but for the types that read a text as something else
    if (binds)
        return toSqlLiteral::typed(literalDialect(T.dialect), column.type, bind(value.text), use, true, value.text);
    if (column.kind == Column::Number)
        return value.text;
    if (column.kind == Column::Boolean)
        return value.text.toUpper();
    return toSqlLiteral::typed(literalDialect(T.dialect), column.type, toSqlLiteral::text(literalDialect(T.dialect), value.text), use, false, value.text);
}

QString Statements::build(const QList<Converted> &values, QStringList *binds, QString *then, QStringList *thenBinds) const
{
    const auto name = [&](int i) { return quoted(T.dialect, T.columns.at(i).name); };
    QList<int> keys, others, sequences;
    for (int i = 0; i < T.columns.size(); ++i)
    {
        const Source::Kind kind = M.sources.value(i).kind;
        if (kind == Source::Sequence)
            sequences << i;
        else if (kind == Source::File || kind == Source::Constant)
            (M.keys.value(i) && Mode_ != Insert ? keys : others) << i;
    }
    const auto value = [&](int i) { return expression(T.columns.at(i), values.value(i), binds); };
    const auto conditions = [&](const QString &prefix)
    {
        QStringList where;
        for (int i : std::as_const(keys))
            where << prefix + name(i) + QStringLiteral(" = ") + expression(T.columns.at(i), values.value(i), binds, toSqlLiteral::Find);
        return where.join(QStringLiteral(" AND "));
    };

    if (Mode_ == Delete)
        return QStringLiteral("DELETE FROM %1 WHERE %2").arg(tableName(), conditions(QString()));
    if (Mode_ == Update)
    {
        QStringList set;
        for (int i : std::as_const(others))
            set << name(i) + QStringLiteral(" = ") + value(i);
        const QString assignments = set.join(QStringLiteral(", "));
        return QStringLiteral("UPDATE %1 SET %2 WHERE %3").arg(tableName(), assignments, conditions(QString()));
    }

    if (Mode_ == Merge && T.dialect == Oracle)
    {
        // The row as a one-row query, so every value is bound once. A value
        // that stands for the column's default is left out: the new row
        // gets the default, the row found keeps what it has.
        QStringList source, on, set, columns, inserted;
        for (int i : keys + others)
        {
            const QString e = value(i);
            if (e == QLatin1String("DEFAULT"))
                continue;
            source << e + QStringLiteral(" AS ") + name(i);
            columns << name(i);
            inserted << QStringLiteral("s.") + name(i);
            if (keys.contains(i))
                // (the row's value under its name is what a bind is: found by as one)
                on << QStringLiteral("t.%1 = %2").arg(name(i), toSqlLiteral::typed(toSqlLiteral::Oracle, T.columns.at(i).type, QStringLiteral("s.") + name(i),
                                                                                    toSqlLiteral::Find, binds != nullptr, values.value(i).text));
            else
                set << QStringLiteral("t.%1 = s.%1").arg(name(i));
        }
        for (int i : std::as_const(sequences))
        {
            columns << name(i);
            inserted << sequence(M.sources.at(i).text);
        }
        QString sql = QStringLiteral("MERGE INTO %1 t USING (SELECT %2 FROM dual) s ON (%3)").arg(tableName(), source.join(QStringLiteral(", ")), on.join(QStringLiteral(" AND ")));
        if (!set.isEmpty())
            sql += QStringLiteral(" WHEN MATCHED THEN UPDATE SET ") + set.join(QStringLiteral(", "));
        sql += QStringLiteral(" WHEN NOT MATCHED THEN INSERT (%1) VALUES (%2)").arg(columns.join(QStringLiteral(", ")), inserted.join(QStringLiteral(", ")));
        return sql;
    }

    if (Mode_ == Merge && (T.dialect == MySql || T.dialect == MariaDb))
    {
        // By the ticked key, as everywhere: INSERT ... ON DUPLICATE KEY
        // UPDATE goes by whichever unique key of the table the row meets
        // first, and changes a row the ticked key does not name. So the
        // row that has the key is updated, then the row is inserted where
        // no row has it. A value that stands for the column's default is
        // left out, as in Oracle's merge.
        const QString absent = QStringLiteral("DEFAULT");
        QStringList set, columns, selected, missing;
        for (int i : std::as_const(others))
            if (const QString e = value(i); e != absent)
                set << name(i) + QStringLiteral(" = ") + e;
        const QString update = set.isEmpty() ? QString() : QStringLiteral("UPDATE %1 SET %2 WHERE %3").arg(tableName(), set.join(QStringLiteral(", ")), conditions(QString()));
        QStringList *into = set.isEmpty() ? binds : thenBinds;
        const auto second = [&](int i) { return expression(T.columns.at(i), values.value(i), into); };
        for (int i = 0; i < T.columns.size(); ++i)
        {
            if (!keys.contains(i) && !others.contains(i))
                continue;
            const QString e = second(i);
            if (e == absent)
                continue;
            columns << name(i);
            selected << e;
        }
        for (int i : std::as_const(keys))
            missing << name(i) + QStringLiteral(" = ") + expression(T.columns.at(i), values.value(i), into, toSqlLiteral::Find);
        const QString insert = QStringLiteral("INSERT INTO %1 (%2) SELECT %3 FROM DUAL WHERE NOT EXISTS (SELECT 1 FROM %1 WHERE %4)")
                               .arg(tableName(), columns.join(QStringLiteral(", ")), selected.join(QStringLiteral(", ")), missing.join(QStringLiteral(" AND ")));
        if (update.isEmpty())
            return insert;
        *then = insert;
        return update;
    }

    // INSERT, and the merge of PostgreSQL, which is an INSERT with a rule for a row that is there
    QStringList columns, expressions;
    for (int i = 0; i < T.columns.size(); ++i)
    {
        const Source::Kind kind = M.sources.value(i).kind;
        if (kind == Source::Nothing)
            continue;
        columns << name(i);
        expressions << (kind == Source::Sequence ? sequence(M.sources.at(i).text) : value(i));
    }
    QString sql = QStringLiteral("INSERT INTO %1 (%2) VALUES (%3)").arg(tableName(), columns.join(QStringLiteral(", ")), expressions.join(QStringLiteral(", ")));
    if (Mode_ == Merge && T.dialect == PostgreSql)
    {
        QStringList conflict, set;
        for (int i : std::as_const(keys))
            conflict << name(i);
        for (int i : std::as_const(others))
            set << QStringLiteral("%1 = EXCLUDED.%1").arg(name(i));
        sql += QStringLiteral(" ON CONFLICT (%1) ").arg(conflict.join(QStringLiteral(", ")));
        sql += set.isEmpty() ? QStringLiteral("DO NOTHING") : QStringLiteral("DO UPDATE SET ") + set.join(QStringLiteral(", "));
    }
    return sql;
}

bool Statements::batchable(const QList<Converted> &values) const
{
    if (Mode_ != Insert)
        return false;
    bool fromFile = false;
    for (int i = 0; i < T.columns.size(); ++i)
    {
        const Source::Kind kind = M.sources.value(i).kind;
        if (kind != Source::File && kind != Source::Constant)
            continue;
        fromFile = true;
        if (T.dialect != Oracle)
            continue;
        // a query has no DEFAULT, and a CLOB made of pieces does not sit in a column of a UNION ALL beside plain texts
        const Converted &value = values.at(i);
        const Column &column = T.columns.at(i);
        if (value.null && !column.nullable && column.hasDefault)
            return false;
        const bool characters = column.kind == Column::Text || column.kind == Column::Other || column.kind == Column::Enum || column.kind == Column::Set;
        if (!value.null && characters && value.text.size() > Piece)
            return false;
    }
    return fromFile;
}

Statement Statements::boundBatch(const QList<QList<Converted>> &rows) const
{
    Statement s;
    const auto name = [&](int i) { return quoted(T.dialect, T.columns.at(i).name); };
    QStringList columns;
    QList<int> fed;         // the columns a row gives a value for
    for (int i = 0; i < T.columns.size(); ++i)
    {
        const Source::Kind kind = M.sources.value(i).kind;
        if (kind == Source::Nothing)
            continue;
        columns << name(i);
        if (kind != Source::Sequence)
            fed << i;
    }
    if (T.dialect == Oracle)
    {
        // INSERT INTO t (a, b, id) SELECT x.c1, x.c2, seq.NEXTVAL FROM (SELECT :b1 AS c1, :b2 AS c2 FROM dual UNION ALL SELECT ...) x
        QStringList outer, branches;
        for (int i = 0; i < T.columns.size(); ++i)
        {
            const Source::Kind kind = M.sources.value(i).kind;
            if (kind == Source::Sequence)
                outer << sequence(M.sources.at(i).text);
            else if (kind != Source::Nothing)
                outer << QStringLiteral("x.c%1").arg(fed.indexOf(i) + 1);
        }
        for (const QList<Converted> &row : rows)
        {
            QStringList items;
            for (qsizetype k = 0; k < fed.size(); ++k)
            {
                const QString e = expression(T.columns.at(fed.at(k)), row.value(fed.at(k)), &s.values);
                items << (branches.isEmpty() ? e + QStringLiteral(" AS c%1").arg(k + 1) : e);
            }
            branches << QStringLiteral("SELECT ") + items.join(QStringLiteral(", ")) + QStringLiteral(" FROM dual");
        }
        s.sql = QStringLiteral("INSERT INTO %1 (%2) SELECT %3 FROM (%4) x").arg(tableName(), columns.join(QStringLiteral(", ")), outer.join(QStringLiteral(", ")),
                                                                              branches.join(QStringLiteral(" UNION ALL ")));
        return s;
    }
    QStringList tuples;
    for (const QList<Converted> &row : rows)
    {
        QStringList items;
        for (int i = 0; i < T.columns.size(); ++i)
        {
            const Source::Kind kind = M.sources.value(i).kind;
            if (kind == Source::Nothing)
                continue;
            items << (kind == Source::Sequence ? sequence(M.sources.at(i).text) : expression(T.columns.at(i), row.value(i), &s.values));
        }
        tuples << QLatin1Char('(') + items.join(QStringLiteral(", ")) + QLatin1Char(')');
    }
    s.sql = QStringLiteral("INSERT INTO %1 (%2) VALUES %3").arg(tableName(), columns.join(QStringLiteral(", ")), tuples.join(QStringLiteral(", ")));
    return s;
}

Statement Statements::bound(const QList<Converted> &values) const
{
    Statement s;
    s.sql = build(values, &s.values, &s.then, &s.thenValues);
    return s;
}

QString Statements::literal(const QList<Converted> &values) const
{
    QString then;
    const QString first = build(values, nullptr, &then, nullptr);
    return then.isEmpty() ? first : first + QStringLiteral(";\n") + then;
}

QString Statements::sessionMode() const
{
    if (T.dialect != MySql && T.dialect != MariaDb)
        return QString();
    // A value the column cannot hold as given is refused, never changed on
    // the way in, and a 0 for an AUTO_INCREMENT column is the number 0, not
    // "the next one". What else the session's mode asks for stays.
    return QStringLiteral("SET SESSION sql_mode = CONCAT_WS(',', NULLIF(@@SESSION.sql_mode, ''), 'STRICT_ALL_TABLES', 'NO_AUTO_VALUE_ON_ZERO')");
}

QString Statements::emptyTable(bool truncate, bool reuseStorage) const
{
    if (!truncate)
        return QStringLiteral("DELETE FROM ") + tableName();
    QString sql = QStringLiteral("TRUNCATE TABLE ") + tableName();
    if (T.dialect == Oracle)
        sql += reuseStorage ? QStringLiteral(" REUSE STORAGE") : QStringLiteral(" DROP STORAGE");
    return sql;
}

QString Statements::countRows() const
{
    return QStringLiteral("SELECT COUNT(*) FROM ") + tableName();
}

}   // namespace toImport
