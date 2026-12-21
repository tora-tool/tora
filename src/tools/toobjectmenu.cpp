// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
#include "tools/toobjectmenu.h"

#include "core/toconnection.h"
#include "core/toconnectiontraits.h"
#include "core/toquery.h"
#include "core/toquestion.h"
#include "core/utils.h"
#include "tools/toobjectchange.h"

#include <QtWidgets/QCheckBox>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QMenu>
#include <QtWidgets/QSpinBox>

#include <QtCore/QHash>
#include <QtCore/QSignalBlocker>

#include <memory>

toObjectMenu::toObjectMenu(toConnection &connection, const QString &schema, const QString &table, QWidget *window, QObject *parent)
    : QObject(parent)
    , Connection(connection)
    , Schema(schema)
    , Name(table)
    , Parent(window)
    , Oracle(connection.providerIs("Oracle"))
    , MySql(connection.providerIs("QMYSQL"))
    , Postgres(connection.providerIs("QPSQL"))
    , Dialect(Oracle ? toSqlLiteral::Oracle : MySql ? toSqlLiteral::MySql : toSqlLiteral::PostgreSql)
{
    Owner = quoted(Schema) + QLatin1Char('.');
    Full = Owner + quoted(Name);
}

QString toObjectMenu::quoted(const QString &bare) const
{
    return Connection.getTraits().quote(bare);
}

QString toObjectMenu::quotedList(const QString &typed) const
{
    QStringList names;
    for (const QString &one : typed.split(QLatin1Char(','), Qt::SkipEmptyParts))
        if (!one.trimmed().isEmpty())
            names << quoted(one.trimmed());
    return names.join(QLatin1String(", "));
}

bool toObjectMenu::ask(toObjectChange &window, bool list, const QString &done)
{
    window.setTarget(Full);
    if (toQuestion::exec(&window) != QDialog::Accepted)
        return false;
    Utils::toStatusMessage(done.isEmpty() ? tr("Done: %1").arg(window.statements().join("; ").simplified().left(200)) : done, false, false);
    if (list)
        emit listChanged();
    return true;
}

QString toObjectMenu::columnsSql() const
{
    return Oracle
           ? QStringLiteral("select column_name from sys.all_tab_columns where owner = :o<char[128]> and table_name = :t<char[128]> order by column_id")
           : QStringLiteral("select column_name from information_schema.columns where table_schema = :o<char[128]> and table_name = :t<char[128]> order by ordinal_position");
}

QString toObjectMenu::constraintsSql() const
{
    return Oracle
           ? QStringLiteral("select constraint_name, constraint_type, status from sys.all_constraints"
                            " where owner = :o<char[128]> and table_name = :t<char[128]> and constraint_type in ('P', 'U', 'R', 'C')"
                            " order by decode(constraint_type, 'P', 1, 'U', 2, 'R', 3, 4), constraint_name")
           : Postgres
           ? QStringLiteral("select c.conname, upper(cast(c.contype as text)), 'ENABLED' from pg_catalog.pg_constraint c"
                            " join pg_catalog.pg_class r on r.oid = c.conrelid join pg_catalog.pg_namespace n on n.oid = r.relnamespace"
                            " where n.nspname = :o<char[128]> and r.relname = :t<char[128]> and c.contype in ('p', 'u', 'f', 'c')"
                            " order by c.contype <> 'p', c.conname")
           : QStringLiteral("select constraint_name, constraint_type, 'ENABLED' from information_schema.table_constraints"
                            " where table_schema = :o<char[128]> and table_name = :t<char[128]> order by constraint_name");
}

QString toObjectMenu::indexesSql() const
{
    return Oracle
           ? QStringLiteral("select index_name from sys.all_indexes where table_owner = :o<char[128]> and table_name = :t<char[128]> order by index_name")
           : Postgres
           ? QStringLiteral("select indexname from pg_catalog.pg_indexes where schemaname = :o<char[128]> and tablename = :t<char[128]> order by indexname")
           : QStringLiteral("select distinct index_name from information_schema.statistics where table_schema = :o<char[128]> and table_name = :t<char[128]> order by index_name");
}

QString toObjectMenu::kindWord(const QString &kind)
{
    return kind.startsWith('P') ? tr("primary key") : kind.startsWith('U') ? tr("unique")
           : (kind.startsWith('R') || kind.startsWith('F')) ? tr("foreign key") : tr("check");
}

QComboBox *toObjectMenu::choice(toObjectChange &window, const QString &label, const QString &sql, const QString &none) const
{
    // the box is there at once and filled when the dictionary has answered
    QComboBox *which = window.addChoice(label, QStringList());
    toObjectChange *shown = &window;
    window.read(sql, toQueryParams() << Schema << Name, 1, [which, shown, none](const QList<QStringList> &all)
    {
        for (const QStringList &row : all)
            which->addItem(row.first(), row.first());
        if (all.isEmpty())
            shown->say(none);
    });
    return which;
}

QComboBox *toObjectMenu::constraintChoice(toObjectChange &window) const
{
    QComboBox *which = window.addChoice(tr("Constraint"), QStringList());
    toObjectChange *shown = &window;
    const bool oracle = Oracle;
    const QString none = tr("%1 has no constraints").arg(Name);
    window.read(constraintsSql(), toQueryParams() << Schema << Name, 3, [which, shown, oracle, none](const QList<QStringList> &all)
    {
        // "NAME (unique)" in the box, the name alone as its data
        for (const QStringList &row : all)
            which->addItem(oracle ? tr("%1 (%2, %3)").arg(row[0], kindWord(row[1]), row[2].toLower()) : tr("%1 (%2)").arg(row[0], kindWord(row[1])), row[0]);
        if (all.isEmpty())
            shown->say(none);
    });
    return which;
}

void toObjectMenu::table(QMenu *menu)
{
    if (!Oracle && !MySql && !Postgres)
    {
        menu->menuAction()->setVisible(false);
        return;
    }
    menu->setObjectName("flowTreeTable");
        if (!Oracle && !MySql && !Postgres)
    {
        menu->menuAction()->setVisible(false);
        return;
    }
    menu->addAction(tr("&Rename..."), this, [this]()
    {
        toObjectChange window(Connection, tr("Rename table %1").arg(Name), tr("Rename table"), Parent);
        QLineEdit *to = window.addText(tr("New name"), Name);
        to->selectAll();
        window.setStatements([=, this]() -> QStringList
        {
            const QString wanted = to->text().trimmed();
            if (wanted.isEmpty() || wanted == Name)
                return {};
            if (MySql)
                return { QStringLiteral("RENAME TABLE %1 TO %2%3").arg(Full, Owner, quoted(wanted)) };
            return { QStringLiteral("ALTER TABLE %1 RENAME TO %2").arg(Full, quoted(wanted)) };
        });
        ask(window, true);
    })->setObjectName("flowTableRename");

    menu->addAction(tr("&Copy..."), this, [this]()
    {
        toObjectChange window(Connection, tr("Copy table %1").arg(Name), tr("Copy table"), Parent);
        QLineEdit *to = window.addText(tr("Name of the copy"), Name + (Oracle ? "_COPY" : "_copy"));
        QCheckBox *rows = window.addCheck(tr("Include rows"), true);
        window.setNote(tr("The copy gets the columns and, if chosen, the rows. Keys, indexes, triggers and grants are not copied."));
        window.setStatements([=, this]() -> QStringList
        {
            const QString wanted = to->text().trimmed();
            if (wanted.isEmpty() || wanted == Name)
                return {};
            return { QStringLiteral("CREATE TABLE %1%2 AS SELECT * FROM %3%4")
                     .arg(Owner, quoted(wanted), Full, rows->isChecked() ? QString() : QStringLiteral(" WHERE 1 = 0")) };
        });
        ask(window, true);
    })->setObjectName("flowTableCopy");

    menu->addAction(tr("C&omment..."), this, [this]()
    {
        toObjectChange window(Connection, tr("Comment on table %1").arg(Name), tr("Set Comment"), Parent);
        QLineEdit *text = window.addText(tr("Comment"));
        QCheckBox *none = window.addCheck(tr("Remove the comment"));
        // the comment there is now: the start of the new one, and what "unchanged" is measured by
        auto had = std::make_shared<QString>();
        toObjectChange *shown = &window;
        window.read(Oracle ? QStringLiteral("select comments from sys.all_tab_comments where owner = :o<char[128]> and table_name = :t<char[128]>")
                    : MySql ? QStringLiteral("select table_comment from information_schema.tables where table_schema = :o<char[128]> and table_name = :t<char[128]>")
                    : QStringLiteral("select obj_description(c.oid) from pg_catalog.pg_class c join pg_catalog.pg_namespace n on n.oid = c.relnamespace where n.nspname = :o<char[128]> and c.relname = :t<char[128]>"),
                    toQueryParams() << Schema << Name, 1, [text, had](const QList<QStringList> &all)
        {
            if (!all.isEmpty())
                *had = all.first().first();
            if (!text->isModified())
                text->setText(*had);
        });
        window.setStatements([=, this]() -> QStringList
        {
            text->setEnabled(!none->isChecked());
            const QString wanted = none->isChecked() ? QString() : text->text();
            // nothing to send for the comment as it is; an empty one only by the box
            if (wanted == *had || (wanted.isEmpty() && !none->isChecked()))
                return {};
            if (MySql)
                return { QStringLiteral("ALTER TABLE %1 COMMENT = %2").arg(Full, toSqlLiteral::text(Dialect, wanted)) };
            return { QStringLiteral("COMMENT ON TABLE %1 IS %2").arg(Full, toSqlLiteral::text(Dialect, wanted)) };
        });
        Q_UNUSED(shown);
        ask(window, false);
    })->setObjectName("flowTableComment");

    if (Oracle)
    {
        menu->addAction(tr("&Parallel..."), this, [this]()
        {
            toObjectChange window(Connection, tr("Parallel degree of table %1").arg(Name), tr("Set"), Parent);
            QComboBox *how = window.addChoice(tr("Queries on it run"), { tr("One process (NOPARALLEL)"), tr("In parallel, the degree left to the database"), tr("In parallel, with this degree") });
            QSpinBox *degree = window.addNumber(tr("Degree"), 2, 512, 4);
            window.setStatements([=, this]() -> QStringList
            {
                degree->setEnabled(how->currentIndex() == 2);
                return { QStringLiteral("ALTER TABLE %1 %2").arg(Full, how->currentIndex() == 0 ? QStringLiteral("NOPARALLEL")
                         : how->currentIndex() == 1 ? QStringLiteral("PARALLEL") : QStringLiteral("PARALLEL %1").arg(degree->value())) };
            });
            ask(window, false);
        })->setObjectName("flowTableParallel");

        menu->addAction(tr("Lo&gging..."), this, [this]()
        {
            toObjectChange window(Connection, tr("Logging of table %1").arg(Name), tr("Set"), Parent);
            QComboBox *how = window.addChoice(tr("Changes to it are"), { tr("Written to the redo log (LOGGING)"), tr("Not logged where the database allows (NOLOGGING)") });
            window.setStatements([=, this]() -> QStringList
            {
                return { QStringLiteral("ALTER TABLE %1 %2").arg(Full, how->currentIndex() ? QStringLiteral("NOLOGGING") : QStringLiteral("LOGGING")) };
            });
            ask(window, false);
        })->setObjectName("flowTableLogging");
    }

    menu->addSeparator();
    menu->addAction(tr("&Truncate..."), this, [this]()
    {
        toObjectChange window(Connection, tr("Truncate table %1").arg(Name), tr("Truncate table"), Parent);
        window.setDestructive();
        QCheckBox *keep = Oracle ? window.addCheck(tr("Keep the space for the table (REUSE STORAGE)")) : nullptr;
        QCheckBox *cascade = Postgres ? window.addCheck(tr("Also the tables whose foreign keys point here (CASCADE)")) : nullptr;
        window.setCaution(tr("Every row of %1 is removed. This cannot be rolled back%2.").arg(Name, Postgres ? tr(" once it is sent: it is committed at once") : QString()));
        window.setStatements([=, this]() -> QStringList
        {
            return { QStringLiteral("TRUNCATE TABLE %1%2%3").arg(Full, keep && keep->isChecked() ? QStringLiteral(" REUSE STORAGE") : QString(),
                     cascade && cascade->isChecked() ? QStringLiteral(" CASCADE") : QString()) };
        });
        ask(window, false);
    })->setObjectName("flowTableTruncate");

    menu->addAction(tr("&Drop..."), this, [this]()
    {
        toObjectChange window(Connection, tr("Drop table %1").arg(Name), tr("Drop table"), Parent);
        window.setDestructive();
        QCheckBox *cascade = MySql ? nullptr : window.addCheck(Oracle ? tr("Also drop the foreign keys that point here (CASCADE CONSTRAINTS)")
                                                               : tr("Also drop dependent objects (CASCADE)"));
        QCheckBox *purge = Oracle ? window.addCheck(tr("Skip the recycle bin (PURGE)")) : nullptr;
        window.setCaution(tr("The table %1 and its rows are removed.").arg(Name));
        window.setStatements([=, this]() -> QStringList
        {
            return { QStringLiteral("DROP TABLE %1%2%3").arg(Full,
                     cascade && cascade->isChecked() ? (Oracle ? QStringLiteral(" CASCADE CONSTRAINTS") : QStringLiteral(" CASCADE")) : QString(),
                     purge && purge->isChecked() ? QStringLiteral(" PURGE") : QString()) };
        });
        ask(window, true);
    })->setObjectName("flowTableDrop");
}

void toObjectMenu::columns(QMenu *menu)
{
    menu->setObjectName("flowTreeColumn");
    if (!Oracle && !MySql && !Postgres)
    {
        menu->menuAction()->setVisible(false);
        return;
    }
    const QString none = tr("%1 has no columns to choose from").arg(Name);

    menu->addAction(tr("&Add..."), this, [this]()
    {
        toObjectChange window(Connection, tr("Add a column to %1").arg(Name), tr("Add column"), Parent);
        QLineEdit *name = window.addText(tr("Name"));
        QLineEdit *type = window.addText(tr("Type"), Oracle ? QStringLiteral("VARCHAR2(30)") : QStringLiteral("varchar(30)"));
        QLineEdit *start = window.addText(tr("Default (as written in SQL)"));
        QCheckBox *needed = window.addCheck(tr("A value is required (NOT NULL)"));
        window.setStatements([=, this]() -> QStringList
        {
            if (name->text().trimmed().isEmpty() || type->text().trimmed().isEmpty())
                return {};
            QString column = quoted(name->text().trimmed()) + QLatin1Char(' ') + type->text().trimmed();
            if (!start->text().trimmed().isEmpty())
                column += QLatin1String(" DEFAULT ") + start->text().trimmed();
            if (needed->isChecked())
                column += QLatin1String(" NOT NULL");
            return { Oracle ? QStringLiteral("ALTER TABLE %1 ADD (%2)").arg(Full, column)
                            : QStringLiteral("ALTER TABLE %1 ADD COLUMN %2").arg(Full, column) };
        });
        ask(window, false);
    })->setObjectName("flowColumnAdd");

    menu->addAction(tr("&Rename..."), this, [this, none]()
    {
        toObjectChange window(Connection, tr("Rename a column of %1").arg(Name), tr("Rename column"), Parent);
        QComboBox *which = choice(window, tr("Column"), columnsSql(), none);
        QLineEdit *to = window.addText(tr("New name"));
        window.setStatements([=, this]() -> QStringList
        {
            if (which->currentIndex() < 0)
                return {};
            const QString wanted = to->text().trimmed();
            if (wanted.isEmpty() || wanted == which->currentData().toString())
                return {};
            return { QStringLiteral("ALTER TABLE %1 RENAME COLUMN %2 TO %3").arg(Full, quoted(which->currentData().toString()), quoted(wanted)) };
        });
        ask(window, false);
    })->setObjectName("flowColumnRename");

    if (!MySql)
    {
        // MySQL changes these only by writing the whole column again
        menu->addAction(tr("&Comment..."), this, [this, none]()
        {
            toObjectChange window(Connection, tr("Comment on a column of %1").arg(Name), tr("Set Comment"), Parent);
            QComboBox *which = window.addChoice(tr("Column"), QStringList());
            QLineEdit *text = window.addText(tr("Comment"));
            QCheckBox *remove = window.addCheck(tr("Remove the comment"));
            // what each column has now, and what was typed for each: a draft belongs to its column
            struct Drafts
            {
                QHash<QString, QString> had, typed;
                QString shown;
            };
            auto drafts = std::make_shared<Drafts>();
            toObjectChange *form = &window;
            const auto show = [=]()
            {
                const QString column = which->currentData().toString();
                if (column == drafts->shown)
                    return;
                drafts->shown = column;
                // removal was chosen for the column before, not for this one
                const QSignalBlocker quiet(text), still(remove);
                remove->setChecked(false);
                text->setText(drafts->typed.contains(column) ? drafts->typed.value(column) : drafts->had.value(column));
                text->setModified(false);
            };
            connect(text, &QLineEdit::textEdited, &window, [=](const QString &now) { drafts->typed[drafts->shown] = now; });
            window.read(Oracle ? QStringLiteral("select column_name, comments from sys.all_col_comments where owner = :o<char[128]> and table_name = :t<char[128]> order by column_name")
                        : QStringLiteral("select a.attname, col_description(a.attrelid, a.attnum) from pg_catalog.pg_attribute a"
                                         " join pg_catalog.pg_class c on c.oid = a.attrelid join pg_catalog.pg_namespace n on n.oid = c.relnamespace"
                                         " where n.nspname = :o<char[128]> and c.relname = :t<char[128]> and a.attnum > 0 and not a.attisdropped order by a.attnum"),
                        toQueryParams() << Schema << Name, 2, [=](const QList<QStringList> &all)
            {
                for (const QStringList &row : all)
                {
                    drafts->had[row[0]] = row[1];
                    which->addItem(row[0], row[0]);
                }
                if (all.isEmpty())
                    form->say(none);
                show();
            });
            window.setStatements([=, this]() -> QStringList
            {
                if (which->currentIndex() < 0)
                    return {};
                show();
                text->setEnabled(!remove->isChecked());
                const QString column = which->currentData().toString();
                const QString wanted = remove->isChecked() ? QString() : text->text();
                if (wanted == drafts->had.value(column) || (wanted.isEmpty() && !remove->isChecked()))
                    return {};
                return { QStringLiteral("COMMENT ON COLUMN %1.%2 IS %3").arg(Full, quoted(column), toSqlLiteral::text(Dialect, wanted)) };
            });
            ask(window, false);
        })->setObjectName("flowColumnComment");

        menu->addAction(tr("Required or &Not..."), this, [this, none]()
        {
            toObjectChange window(Connection, tr("Whether a column of %1 needs a value").arg(Name), tr("Set"), Parent);
            QComboBox *which = choice(window, tr("Column"), columnsSql(), none);
            QComboBox *how = window.addChoice(tr("A value is"), { tr("Required (NOT NULL)"), tr("Not required") });
            window.setStatements([=, this]() -> QStringList
            {
                if (which->currentIndex() < 0)
                    return {};
                const QString column = quoted(which->currentData().toString());
                if (Oracle)
                    return { QStringLiteral("ALTER TABLE %1 MODIFY (%2 %3)").arg(Full, column, how->currentIndex() ? QStringLiteral("NULL") : QStringLiteral("NOT NULL")) };
                return { QStringLiteral("ALTER TABLE %1 ALTER COLUMN %2 %3 NOT NULL").arg(Full, column, how->currentIndex() ? QStringLiteral("DROP") : QStringLiteral("SET")) };
            });
            ask(window, false);
        })->setObjectName("flowColumnRequired");
    }

    menu->addSeparator();
    menu->addAction(tr("&Drop..."), this, [this, none]()
    {
        toObjectChange window(Connection, tr("Drop a column of %1").arg(Name), tr("Drop column"), Parent);
        window.setDestructive();
        QComboBox *which = choice(window, tr("Column"), columnsSql(), none);
        QCheckBox *cascade = MySql ? nullptr : window.addCheck(Oracle ? tr("Also the constraints that use it (CASCADE CONSTRAINTS)") : tr("Also drop dependent objects (CASCADE)"));
        window.setCaution(tr("The column and its values are removed from every row."));
        window.setStatements([=, this]() -> QStringList
        {
            if (which->currentIndex() < 0)
                return {};
            return { QStringLiteral("ALTER TABLE %1 DROP COLUMN %2%3").arg(Full, quoted(which->currentData().toString()),
                     cascade && cascade->isChecked() ? (Oracle ? QStringLiteral(" CASCADE CONSTRAINTS") : QStringLiteral(" CASCADE")) : QString()) };
        });
        ask(window, false);
    })->setObjectName("flowColumnDrop");
}

void toObjectMenu::constraints(QMenu *menu)
{
    menu->setObjectName("flowTreeConstraint");
    if (!Oracle && !MySql && !Postgres)
    {
        menu->menuAction()->setVisible(false);
        return;
    }
    // one entry for each kind that is added by naming columns
    const auto keyed = [this, menu](const QString &entry, const QString &title, const QString &words, const char *id)
    {
        menu->addAction(entry, this, [this, title, words]()
        {
            toObjectChange window(Connection, title.arg(Name), tr("Add"), Parent);
            QLineEdit *name = window.addText(tr("Name (may be left empty)"));
            QLineEdit *cols = window.addText(tr("Columns, with commas between"));
            window.setStatements([=, this]() -> QStringList
            {
                const QString list = quotedList(cols->text());
                if (list.isEmpty())
                    return {};
                const QString named = name->text().trimmed().isEmpty() ? QString() : QStringLiteral("CONSTRAINT %1 ").arg(quoted(name->text().trimmed()));
                return { QStringLiteral("ALTER TABLE %1 ADD %2%3 (%4)").arg(Full, named, words, list) };
            });
            ask(window, false);
        })->setObjectName(id);
    };
    keyed(tr("Add &Primary Key..."), tr("Add a primary key to %1"), QStringLiteral("PRIMARY KEY"), "flowConstraintPrimary");
    keyed(tr("Add &Unique..."), tr("Add a unique constraint to %1"), QStringLiteral("UNIQUE"), "flowConstraintUnique");

    menu->addAction(tr("Add &Foreign Key..."), this, [this]()
    {
        toObjectChange window(Connection, tr("Add a foreign key to %1").arg(Name), tr("Add"), Parent);
        QLineEdit *name = window.addText(tr("Name (may be left empty)"));
        QLineEdit *cols = window.addText(tr("Columns, with commas between"));
        QLineEdit *other = window.addText(tr("Refers to the table"));
        QLineEdit *theirs = window.addText(tr("Its columns (empty: its primary key)"));
        QComboBox *gone = window.addChoice(tr("When the row referred to is deleted"), { tr("Refuse the delete"), tr("Delete these rows too (CASCADE)"), tr("Empty these columns (SET NULL)") });
        window.setStatements([=, this]() -> QStringList
        {
            const QString list = quotedList(cols->text());
            QString table = other->text().trimmed();
            if (list.isEmpty() || table.isEmpty())
                return {};
            // a table named without a schema is one of this schema
            table = table.contains(QLatin1Char('.')) ? table : Owner + quoted(table);
            const QString named = name->text().trimmed().isEmpty() ? QString() : QStringLiteral("CONSTRAINT %1 ").arg(quoted(name->text().trimmed()));
            const QString their = quotedList(theirs->text());
            return { QStringLiteral("ALTER TABLE %1 ADD %2FOREIGN KEY (%3) REFERENCES %4%5%6").arg(Full, named, list, table,
                     their.isEmpty() ? QString() : QStringLiteral(" (%1)").arg(their),
                     gone->currentIndex() == 1 ? QStringLiteral(" ON DELETE CASCADE") : gone->currentIndex() == 2 ? QStringLiteral(" ON DELETE SET NULL") : QString()) };
        });
        ask(window, false);
    })->setObjectName("flowConstraintForeign");

    menu->addAction(tr("Add &Check..."), this, [this]()
    {
        toObjectChange window(Connection, tr("Add a check to %1").arg(Name), tr("Add"), Parent);
        QLineEdit *name = window.addText(tr("Name (may be left empty)"));
        QLineEdit *rule = window.addText(tr("Condition every row must meet"));
        window.setStatements([=, this]() -> QStringList
        {
            if (rule->text().trimmed().isEmpty())
                return {};
            const QString named = name->text().trimmed().isEmpty() ? QString() : QStringLiteral("CONSTRAINT %1 ").arg(quoted(name->text().trimmed()));
            return { QStringLiteral("ALTER TABLE %1 ADD %2CHECK (%3)").arg(Full, named, rule->text().trimmed()) };
        });
        ask(window, false);
    })->setObjectName("flowConstraintCheck");

    if (Oracle)
    {
        menu->addSeparator();
        menu->addAction(tr("&Enable or Disable..."), this, [this]()
        {
            toObjectChange window(Connection, tr("Enable or disable a constraint of %1").arg(Name), tr("Set"), Parent);
            QComboBox *which = constraintChoice(window);
            QComboBox *how = window.addChoice(tr("It is to be"), { tr("Enabled"), tr("Disabled") });
            window.setStatements([=, this]() -> QStringList
            {
                if (which->currentIndex() < 0)
                    return {};
                return { QStringLiteral("ALTER TABLE %1 %2 CONSTRAINT %3").arg(Full, how->currentIndex() ? QStringLiteral("DISABLE") : QStringLiteral("ENABLE"),
                         quoted(which->currentData().toString())) };
            });
            ask(window, false);
        })->setObjectName("flowConstraintEnable");

        // all of them, in the order that works: foreign keys go first and come back last
        const auto every = [this, menu](const QString &entry, bool enable, const char *id)
        {
            menu->addAction(entry, this, [this, enable]()
            {
                toObjectChange window(Connection, enable ? tr("Enable every constraint of %1").arg(Name) : tr("Disable every constraint of %1").arg(Name),
                                      enable ? tr("Enable all") : tr("Disable all"), Parent);
                auto made = std::make_shared<QStringList>();
                toObjectChange *shown = &window;
                const QString full = Full, name = Name;
                const auto quote = [this](const QString &bare) { return quoted(bare); };
                window.read(constraintsSql(), toQueryParams() << Schema << Name, 3, [=](const QList<QStringList> &all)
                {
                    for (int pass = 0; pass < 2; pass++)
                        for (const QStringList &row : all)
                        {
                            const bool foreign = row[1].startsWith('R');
                            if (foreign == (enable ? pass == 1 : pass == 0) && (row[2] == QLatin1String("ENABLED")) != enable)
                                *made << QStringLiteral("ALTER TABLE %1 %2 CONSTRAINT %3").arg(full, enable ? QStringLiteral("ENABLE") : QStringLiteral("DISABLE"), quote(row[0]));
                        }
                    if (made->isEmpty())
                        shown->say(enable ? tr("No constraint of %1 is disabled").arg(name) : tr("No constraint of %1 is enabled").arg(name));
                });
                window.setStatements([made]() { return *made; });
                ask(window, false);
            })->setObjectName(id);
        };
        every(tr("Enable &All..."), true, "flowConstraintEnableAll");
        every(tr("Disable A&ll..."), false, "flowConstraintDisableAll");
    }

    menu->addSeparator();
    menu->addAction(tr("&Drop..."), this, [this]()
    {
        toObjectChange window(Connection, tr("Drop a constraint of %1").arg(Name), tr("Drop constraint"), Parent);
        window.setDestructive();
        QComboBox *which = constraintChoice(window);
        QCheckBox *cascade = MySql ? nullptr : window.addCheck(Oracle ? tr("Also the foreign keys that rely on it (CASCADE)") : tr("Also drop dependent objects (CASCADE)"));
        window.setStatements([=, this]() -> QStringList
        {
            if (which->currentIndex() < 0)
                return {};
            return { QStringLiteral("ALTER TABLE %1 DROP CONSTRAINT %2%3").arg(Full, quoted(which->currentData().toString()),
                     cascade && cascade->isChecked() ? QStringLiteral(" CASCADE") : QString()) };
        });
        ask(window, false);
    })->setObjectName("flowConstraintDrop");
}

void toObjectMenu::indexes(QMenu *menu)
{
    menu->setObjectName("flowTreeIndex");
    if (!Oracle && !MySql && !Postgres)
    {
        menu->menuAction()->setVisible(false);
        return;
    }
    const QString none = tr("%1 has no indexes").arg(Name);
    // MySQL names an index within its table; the others within the schema
    const auto indexed = [this](const QString &index) { return MySql ? quoted(index) : Owner + quoted(index); };
    // a new index: PostgreSQL puts it in the table's schema and takes no schema here
    const auto fresh = [this, indexed](const QString &index) { return Postgres ? quoted(index) : indexed(index); };

    menu->addAction(tr("&Create..."), this, [this, fresh]()
    {
        toObjectChange window(Connection, tr("Create an index on %1").arg(Name), tr("Create index"), Parent);
        QLineEdit *name = window.addText(tr("Name"));
        QLineEdit *cols = window.addText(tr("Columns, with commas between"));
        QCheckBox *unique = window.addCheck(tr("No two rows with the same values (UNIQUE)"));
        window.setStatements([=, this]() -> QStringList
        {
            const QString list = quotedList(cols->text());
            if (list.isEmpty() || name->text().trimmed().isEmpty())
                return {};
            return { QStringLiteral("CREATE %1INDEX %2 ON %3 (%4)").arg(unique->isChecked() ? QStringLiteral("UNIQUE ") : QString(),
                     fresh(name->text().trimmed()), Full, list) };
        });
        ask(window, false);
    })->setObjectName("flowIndexCreate");

    if (!MySql)
        menu->addAction(tr("&Rebuild..."), this, [this, none, indexed]()
        {
            toObjectChange window(Connection, tr("Rebuild an index of %1").arg(Name), tr("Rebuild index"), Parent);
            QComboBox *which = choice(window, tr("Index"), indexesSql(), none);
            QCheckBox *online = Oracle ? window.addCheck(tr("While the table stays in use (ONLINE)")) : nullptr;
            window.setStatements([=, this]() -> QStringList
            {
                if (which->currentIndex() < 0)
                    return {};
                if (Oracle)
                    return { QStringLiteral("ALTER INDEX %1 REBUILD%2").arg(indexed(which->currentData().toString()), online->isChecked() ? QStringLiteral(" ONLINE") : QString()) };
                return { QStringLiteral("REINDEX INDEX %1").arg(indexed(which->currentData().toString())) };
            });
            ask(window, false);
        })->setObjectName("flowIndexRebuild");

    menu->addSeparator();
    menu->addAction(tr("&Drop..."), this, [this, none, indexed]()
    {
        toObjectChange window(Connection, tr("Drop an index of %1").arg(Name), tr("Drop index"), Parent);
        window.setDestructive();
        QComboBox *which = choice(window, tr("Index"), indexesSql(), none);
        window.setNote(tr("An index that a primary key or a unique constraint uses is dropped with that constraint, not here."));
        window.setStatements([=, this]() -> QStringList
        {
            if (which->currentIndex() < 0)
                return {};
            if (MySql)
                return { QStringLiteral("DROP INDEX %1 ON %2").arg(indexed(which->currentData().toString()), Full) };
            return { QStringLiteral("DROP INDEX %1").arg(indexed(which->currentData().toString())) };
        });
        ask(window, false);
    })->setObjectName("flowIndexDrop");
}

QString toObjectMenu::triggersSql() const
{
    // a trigger of Oracle has an owner of its own; the others are named within the table or its schema
    return Oracle
           ? QStringLiteral("select trigger_name, status, owner from sys.all_triggers where table_owner = :o<char[128]> and table_name = :t<char[128]> order by trigger_name")
           : Postgres
           ? QStringLiteral("select g.tgname, case g.tgenabled when 'D' then 'DISABLED' when 'R' then 'REPLICA' when 'A' then 'ALWAYS' else 'ENABLED' end, '' from pg_catalog.pg_trigger g"
                            " join pg_catalog.pg_class c on c.oid = g.tgrelid join pg_catalog.pg_namespace n on n.oid = c.relnamespace"
                            " where n.nspname = :o<char[128]> and c.relname = :t<char[128]> and not g.tgisinternal order by g.tgname")
           : QStringLiteral("select trigger_name, 'ENABLED', trigger_schema from information_schema.triggers"
                            " where event_object_schema = :o<char[128]> and event_object_table = :t<char[128]> order by trigger_name");
}

QString toObjectMenu::stateWord(const QString &state)
{
    // PostgreSQL has two more than on and off
    return state == QLatin1String("REPLICA") ? tr("fires on a replica only") : state == QLatin1String("ALWAYS") ? tr("fires always, also on a replica")
           : state == QLatin1String("DISABLED") ? tr("disabled") : tr("enabled");
}

QComboBox *toObjectMenu::triggerChoice(toObjectChange &window) const
{
    QComboBox *which = window.addChoice(tr("Trigger"), QStringList());
    toObjectChange *shown = &window;
    const bool states = !MySql;
    const QString none = tr("%1 has no triggers").arg(Name);
    window.read(triggersSql(), toQueryParams() << Schema << Name, 3, [which, shown, states, none](const QList<QStringList> &all)
    {
        // the name as its data, its owner beside it, whether it is enabled in the third place
        for (const QStringList &row : all)
        {
            which->addItem(states ? tr("%1 (%2)").arg(row[0], stateWord(row[1])) : row[0], row[0]);
            which->setItemData(which->count() - 1, row[2], Qt::UserRole + 1);
            which->setItemData(which->count() - 1, row[1], Qt::UserRole + 2);
        }
        if (all.isEmpty())
            shown->say(none);
    });
    return which;
}

void toObjectMenu::triggers(QMenu *menu)
{
    menu->setObjectName("flowTreeTrigger");
    if (!Oracle && !MySql && !Postgres)
    {
        menu->menuAction()->setVisible(false);
        return;
    }
    // a trigger as a statement names it: with its own owner on Oracle
    const auto named = [this](const QComboBox *which)
    {
        const QString owner = which->currentData(Qt::UserRole + 1).toString();
        return (owner.isEmpty() ? Owner : quoted(owner) + QLatin1Char('.')) + quoted(which->currentData().toString());
    };

    menu->addAction(tr("&Create in an Editor Tab"), this, [this]()
    {
        // a trigger is code: written in an editor, where it is seen whole and sent by the user
        const QString name = Oracle ? Name + "_TRG" : Name + "_trg";
        QString text;
        if (Oracle)
            text = QStringLiteral("CREATE OR REPLACE TRIGGER %1%2\n  BEFORE INSERT OR UPDATE ON %3\n  FOR EACH ROW\nBEGIN\n  NULL; -- :new and :old hold the row\nEND;\n/\n")
                   .arg(Owner, quoted(name), Full);
        else if (Postgres)
            text = QStringLiteral("CREATE OR REPLACE FUNCTION %1%2() RETURNS trigger AS $$\nBEGIN\n  -- NEW and OLD hold the row\n  RETURN NEW;\nEND;\n$$ LANGUAGE plpgsql;\n\n"
                                  "CREATE TRIGGER %2\n  BEFORE INSERT OR UPDATE ON %3\n  FOR EACH ROW EXECUTE FUNCTION %1%2();\n")
                   .arg(Owner, quoted(name), Full);
        else
            text = QStringLiteral("CREATE TRIGGER %1%2\n  BEFORE INSERT ON %3\n  FOR EACH ROW\n  SET NEW.some_column = NEW.some_column;\n")
                   .arg(Owner, quoted(name), Full);
        emit scriptWanted(text);
    })->setObjectName("flowTriggerCreate");

    if (Oracle)
        menu->addAction(tr("Create, Key from a &Sequence..."), this, [this]()
        {
            toObjectChange window(Connection, tr("Create a trigger that fills a key of %1").arg(Name), tr("Create trigger"), Parent);
            QComboBox *which = choice(window, tr("Column to fill when it is empty"), columnsSql(), tr("%1 has no columns to choose from").arg(Name));
            QLineEdit *sequence = window.addText(tr("Sequence (it must exist)"), Name + "_SEQ");
            QLineEdit *name = window.addText(tr("Name of the trigger"), Name + "_BI");
            window.setNote(tr("An insert that leaves the column empty gets the next value of the sequence."));
            window.setStatements([=, this]() -> QStringList
            {
                if (which->currentIndex() < 0 || sequence->text().trimmed().isEmpty() || name->text().trimmed().isEmpty())
                    return {};
                const QString column = quoted(which->currentData().toString());
                QString from = sequence->text().trimmed();
                from = from.contains(QLatin1Char('.')) ? from : Owner + quoted(from);
                return { QStringLiteral("CREATE OR REPLACE TRIGGER %1%2\n  BEFORE INSERT ON %3\n  FOR EACH ROW\n  WHEN (new.%4 IS NULL)\nBEGIN\n  :new.%4 := %5.NEXTVAL;\nEND;")
                         .arg(Owner, quoted(name->text().trimmed()), Full, column, from) };
            });
            ask(window, false);
        })->setObjectName("flowTriggerSequence");

    if (!MySql)
    {
        menu->addSeparator();
        menu->addAction(tr("&Enable or Disable..."), this, [this, named]()
        {
            toObjectChange window(Connection, tr("Enable or disable a trigger of %1").arg(Name), tr("Set"), Parent);
            QComboBox *which = triggerChoice(window);
            QComboBox *how = window.addChoice(tr("It is to be"), { tr("Enabled"), tr("Disabled") });
            toObjectChange *shown = &window;
            window.setStatements([=, this]() -> QStringList
            {
                if (which->currentIndex() < 0)
                    return {};
                const bool off = how->currentIndex() == 1;
                const QString state = which->currentData(Qt::UserRole + 2).toString();
                // enabling or disabling here would end a special mode for good: that is written by hand
                if (state == QLatin1String("REPLICA") || state == QLatin1String("ALWAYS"))
                {
                    shown->setNote(tr("%1 %2. Enabling or disabling it here would lose that; change it in an editor (ALTER TABLE ... ENABLE REPLICA TRIGGER / ENABLE ALWAYS TRIGGER).")
                                   .arg(which->currentData().toString(), stateWord(state)));
                    return {};
                }
                shown->setNote(QString());
                // as it is already: nothing to send
                if ((state == QLatin1String("DISABLED")) == off)
                    return {};
                if (Oracle)
                    return { QStringLiteral("ALTER TRIGGER %1 %2").arg(named(which), off ? QStringLiteral("DISABLE") : QStringLiteral("ENABLE")) };
                return { QStringLiteral("ALTER TABLE %1 %2 TRIGGER %3").arg(Full, off ? QStringLiteral("DISABLE") : QStringLiteral("ENABLE"), quoted(which->currentData().toString())) };
            });
            ask(window, false);
        })->setObjectName("flowTriggerEnable");

        // every trigger of the table in one statement; the window names them and counts them first
        const auto every = [this, menu](const QString &entry, bool enable, const char *id)
        {
            menu->addAction(entry, this, [this, enable]()
            {
                toObjectChange window(Connection, enable ? tr("Enable every trigger of %1").arg(Name) : tr("Disable every trigger of %1").arg(Name),
                                      enable ? tr("Enable all triggers") : tr("Disable all triggers"), Parent);
                auto made = std::make_shared<QStringList>();
                toObjectChange *shown = &window;
                const QString name = Name, full = Full;
                const bool oracle = Oracle;
                const auto quote = [this](const QString &bare) { return quoted(bare); };
                window.read(triggersSql(), toQueryParams() << Schema << Name, 3, [=](const QList<QStringList> &all)
                {
                    QStringList names, special;
                    for (const QStringList &row : all)
                    {
                        if (row[1] == QLatin1String("REPLICA") || row[1] == QLatin1String("ALWAYS"))
                            special << tr("%1 (%2)").arg(row[0], stateWord(row[1]));
                        else if ((row[1] == QLatin1String("ENABLED")) != enable)
                            names << row[0];
                    }
                    if (names.isEmpty())
                        shown->say(all.isEmpty() ? tr("%1 has no triggers").arg(name)
                                   : enable ? tr("No trigger of %1 is disabled").arg(name) : tr("No trigger of %1 is enabled").arg(name));
                    else if (oracle)
                        // one statement reaches them all, and Oracle has no other state to lose
                        *made << QStringLiteral("ALTER TABLE %1 %2 ALL TRIGGERS").arg(full, enable ? QStringLiteral("ENABLE") : QStringLiteral("DISABLE"));
                    else
                        // by name: only the ones that change, so that a special mode is never rewritten
                        for (const QString &one : std::as_const(names))
                            *made << QStringLiteral("ALTER TABLE %1 %2 TRIGGER %3").arg(full, enable ? QStringLiteral("ENABLE") : QStringLiteral("DISABLE"), quote(one));
                    QString note;
                    if (!names.isEmpty())
                    {
                        const QString what = names.size() == 1 ? tr("1 trigger of %1").arg(name) : tr("%1 triggers of %2").arg(names.size()).arg(name);
                        note = (enable ? tr("%1 will be enabled: %2.") : tr("%1 will be disabled: %2.")).arg(what, names.join(QLatin1String(", ")));
                    }
                    if (!special.isEmpty())
                        note += (note.isEmpty() ? QString() : QStringLiteral(" ")) + tr("Left as they are: %1.").arg(special.join(QLatin1String(", ")));
                    shown->setNote(note);
                });
                window.setStatements([made]() { return *made; });
                ask(window, false);
            })->setObjectName(id);
        };
        every(tr("Enable &All..."), true, "flowTriggerEnableAll");
        every(tr("Disable A&ll..."), false, "flowTriggerDisableAll");
    }

    menu->addSeparator();
    menu->addAction(tr("&Drop..."), this, [this, named]()
    {
        toObjectChange window(Connection, tr("Drop a trigger of %1").arg(Name), tr("Drop trigger"), Parent);
        window.setDestructive();
        QComboBox *which = triggerChoice(window);
        window.setStatements([=, this]() -> QStringList
        {
            if (which->currentIndex() < 0)
                return {};
            if (Postgres)
                return { QStringLiteral("DROP TRIGGER %1 ON %2").arg(quoted(which->currentData().toString()), Full) };
            return { QStringLiteral("DROP TRIGGER %1").arg(named(which)) };
        });
        ask(window, false);
    })->setObjectName("flowTriggerDrop");
}

void toObjectMenu::statistics(QMenu *menu)
{
    menu->setObjectName("flowTreeStatistics");
    if (!Oracle && !MySql && !Postgres)
    {
        menu->menuAction()->setVisible(false);
        return;
    }
    menu->addAction(tr("&Gather Optimizer Statistics..."), this, [this]()
    {
        toObjectChange window(Connection, tr("Gather optimizer statistics of %1").arg(Name), tr("Gather statistics"), Parent);
        QCheckBox *indexes = Oracle ? window.addCheck(tr("Also of its indexes"), true) : nullptr;
        QComboBox *sample = Oracle ? window.addChoice(tr("Rows looked at"), { tr("As many as the database chooses"), tr("Every row") }) : nullptr;
        window.setNote(tr("Covers this table%1. The statistics there are replaced; plans of statements that use the table may change.")
                       .arg(Oracle ? tr(" and, if chosen, its indexes") : Postgres ? QString() : tr(" and its indexes")));
        window.setPolicy(Oracle ? tr("DBMS_STATS commits what it writes, and anything else waiting in its session.") : tr("Committed as soon as it is done."));
        window.setStatements([=, this]() -> QStringList
        {
            if (Oracle)
                return { QStringLiteral("BEGIN\n  DBMS_STATS.GATHER_TABLE_STATS(ownname => %1, tabname => %2, cascade => %3%4);\nEND;")
                         .arg(toSqlLiteral::text(Dialect, Schema), toSqlLiteral::text(Dialect, Name), indexes->isChecked() ? QStringLiteral("TRUE") : QStringLiteral("FALSE"),
                              sample->currentIndex() ? QStringLiteral(", estimate_percent => 100") : QString()) };
            return { MySql ? QStringLiteral("ANALYZE TABLE %1").arg(Full) : QStringLiteral("ANALYZE %1").arg(Full) };
        });
        if (MySql)
            // rows of Table, Op, Msg_type, Msg_text: an error and a failed status come this way, not as an error
            window.setResultCheck([](const QList<QStringList> &all) -> QString
            {
                QStringList wrong, told;
                bool ok = false;
                for (const QStringList &row : all)
                {
                    if (row.size() < 4)
                        continue;
                    const QString kind = row[2].toLower();
                    told << row[3];
                    if (kind == QLatin1String("error"))
                        wrong << row[3];
                    else if (kind == QLatin1String("status"))
                    {
                        if (row[3].compare(QLatin1String("OK"), Qt::CaseInsensitive) == 0 || row[3].contains(QLatin1String("up to date"), Qt::CaseInsensitive))
                            ok = true;
                        else
                            wrong << row[3];
                    }
                }
                if (!wrong.isEmpty())
                    return tr("The server did not gather them: %1").arg(wrong.join(QLatin1String("; ")));
                // no row that says it went well is not a success either
                return ok ? QString() : tr("The server did not say that it gathered them%1").arg(told.isEmpty() ? QString() : QStringLiteral(": ") + told.join(QLatin1String("; ")));
            });
        if (ask(window, false, tr("Optimizer statistics of %1 gathered").arg(Name)) && MySql)
        {
            // what the server remarked beside its OK is kept in view
            QStringList remarks;
            for (const QStringList &row : window.results())
                if (row.size() >= 4 && (row[2].compare(QLatin1String("warning"), Qt::CaseInsensitive) == 0 || row[2].compare(QLatin1String("note"), Qt::CaseInsensitive) == 0))
                    remarks << row[3];
            if (!remarks.isEmpty())
                Utils::toStatusMessage(tr("Optimizer statistics of %1 gathered; the server remarked: %2").arg(Name, remarks.join(QLatin1String("; "))), true, false);
        }
    })->setObjectName("flowStatisticsGather");

    if (Oracle)
        menu->addAction(tr("&Validate Structure..."), this, [this]()
        {
            toObjectChange window(Connection, tr("Validate the structure of %1").arg(Name), tr("Validate"), Parent);
            QCheckBox *indexes = window.addCheck(tr("Also its indexes, against the table (CASCADE)"));
            QCheckBox *online = window.addCheck(tr("While the table stays in use (ONLINE)"), true);
            window.setNote(tr("A check of this table's blocks and rows. It answers with an error when something is wrong and with nothing when all is well. On a large table it takes long."));
            window.setPolicy(tr("Nothing of the table is changed."));
            window.setStatements([=, this]() -> QStringList
            {
                return { QStringLiteral("ANALYZE TABLE %1 VALIDATE STRUCTURE%2%3").arg(Full, indexes->isChecked() ? QStringLiteral(" CASCADE") : QString(),
                         online->isChecked() ? QStringLiteral(" ONLINE") : QString()) };
            });
            ask(window, false, tr("The structure of %1 is valid").arg(Name));
        })->setObjectName("flowStatisticsValidate");
}
