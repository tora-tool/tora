// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.


#include "core/toquestion.h"
#include "core/toeditortheme.h"
#include "tools/topgsecurity.h"

#include "core/toconnectionsubloan.h"
#include "core/toconnectionsub.h"
#include "core/toglobalevent.h"
#include "core/toicons.h"
#include "core/topgpassword.h"
#include "core/toquery.h"
#include "core/utils.h"
#include "parsing/topgnames.h"
#include "tools/toresulttableview.h"

#include <QtCore/QCoreApplication>
#include <QtGui/QFontDatabase>
#include <QCheckBox>
#include <QComboBox>
#include <QDateTimeEdit>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLayout>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QRadioButton>
#include <QSplitter>
#include <QTabWidget>
#include <QToolBar>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <functional>

// TOra's binds go through a lexer that takes "::" for a bind: the
// statements here have no casts written that way.

namespace
{

// standard_conforming_strings, read once: off, a backslash in a string escapes
bool BackslashEscapes = false;

QString literal(QString text)
{
    if (BackslashEscapes)
        text.replace("\\", "\\\\");
    return '\'' + text.replace("'", "''") + '\'';
}

QString name(const QString &text)
{
    return toPgNames::quote(text);
}

// What can be granted, by the kind of object
struct Target
{
    const char *title;
    const char *on;        // after ON; %1 the schema, %2 the name
    bool needsSchema;
    bool needsName;
    const char *privileges;
};

const Target Targets[] =
{
    { QT_TRANSLATE_NOOP("toPgSecurity", "Table or view"), "TABLE %1.%2", true, true,
      "ALL PRIVILEGES,SELECT,INSERT,UPDATE,DELETE,TRUNCATE,REFERENCES,TRIGGER" },
    { QT_TRANSLATE_NOOP("toPgSecurity", "All tables and views in a schema"), "ALL TABLES IN SCHEMA %1", true, false,
      "ALL PRIVILEGES,SELECT,INSERT,UPDATE,DELETE,TRUNCATE,REFERENCES,TRIGGER" },
    { QT_TRANSLATE_NOOP("toPgSecurity", "Sequence"), "SEQUENCE %1.%2", true, true, "ALL PRIVILEGES,USAGE,SELECT,UPDATE" },
    { QT_TRANSLATE_NOOP("toPgSecurity", "All sequences in a schema"), "ALL SEQUENCES IN SCHEMA %1", true, false,
      "ALL PRIVILEGES,USAGE,SELECT,UPDATE" },
    { QT_TRANSLATE_NOOP("toPgSecurity", "All functions and procedures in a schema"), "ALL ROUTINES IN SCHEMA %1", true, false,
      "ALL PRIVILEGES,EXECUTE" },
    { QT_TRANSLATE_NOOP("toPgSecurity", "Schema"), "SCHEMA %1", true, false, "ALL PRIVILEGES,USAGE,CREATE" },
    { QT_TRANSLATE_NOOP("toPgSecurity", "Database"), "DATABASE %2", false, true, "ALL PRIVILEGES,CONNECT,CREATE,TEMPORARY" },
};

// Privileges and ownership of the role on the objects of this database, and
// on the databases (shared). Built-in schemas are left out.
const char *const PrivilegesSql =
    "SELECT x.kind AS \"Kind\", x.object AS \"Object\", x.privilege AS \"Privilege\",\n"
    "       CASE WHEN x.grantable THEN 'Yes' ELSE '' END AS \"Grant option\",\n"
    "       pg_get_userbyid(x.grantor) AS \"Granted by\"\n"
    "  FROM (SELECT 'Database' AS kind, quote_ident(d.datname) AS object, a.privilege_type AS privilege,\n"
    "               a.is_grantable AS grantable, a.grantor, a.grantee\n"
    "          FROM pg_database d CROSS JOIN LATERAL aclexplode(d.datacl) a\n"
    "        UNION ALL\n"
    "        SELECT 'Database', quote_ident(d.datname), 'OWNER', true, d.datdba, d.datdba FROM pg_database d\n"
    "        UNION ALL\n"
    "        SELECT 'Schema', quote_ident(n.nspname), a.privilege_type, a.is_grantable, a.grantor, a.grantee\n"
    "          FROM pg_namespace n CROSS JOIN LATERAL aclexplode(n.nspacl) a\n"
    "         WHERE left(n.nspname, 3) <> 'pg_' AND n.nspname <> 'information_schema'\n"
    "        UNION ALL\n"
    "        SELECT 'Schema', quote_ident(n.nspname), 'OWNER', true, n.nspowner, n.nspowner FROM pg_namespace n\n"
    "         WHERE left(n.nspname, 3) <> 'pg_' AND n.nspname <> 'information_schema'\n"
    "        UNION ALL\n"
    "        SELECT CASE c.relkind WHEN 'S' THEN 'Sequence' WHEN 'v' THEN 'View' WHEN 'm' THEN 'Materialized view'\n"
    "                              WHEN 'f' THEN 'Foreign table' ELSE 'Table' END,\n"
    "               quote_ident(n.nspname) || '.' || quote_ident(c.relname), p.privilege, p.grantable, p.grantor, p.grantee\n"
    "          FROM pg_class c JOIN pg_namespace n ON n.oid = c.relnamespace\n"
    "         CROSS JOIN LATERAL (SELECT a.privilege_type AS privilege, a.is_grantable AS grantable, a.grantor, a.grantee\n"
    "                               FROM aclexplode(c.relacl) a\n"
    "                             UNION ALL\n"
    "                             SELECT 'OWNER', true, c.relowner, c.relowner) p\n"
    "         WHERE c.relkind IN ('r', 'p', 'v', 'm', 'S', 'f')\n"
    "           AND left(n.nspname, 3) <> 'pg_' AND n.nspname <> 'information_schema'\n"
    "        UNION ALL\n"
    "        SELECT CASE f.prokind WHEN 'p' THEN 'Procedure' ELSE 'Function' END,\n"
    "               quote_ident(n.nspname) || '.' || quote_ident(f.proname) || '(' || pg_get_function_identity_arguments(f.oid) || ')',\n"
    "               p.privilege, p.grantable, p.grantor, p.grantee\n"
    "          FROM pg_proc f JOIN pg_namespace n ON n.oid = f.pronamespace\n"
    "         CROSS JOIN LATERAL (SELECT a.privilege_type AS privilege, a.is_grantable AS grantable, a.grantor, a.grantee\n"
    "                               FROM aclexplode(f.proacl) a\n"
    "                             UNION ALL\n"
    "                             SELECT 'OWNER', true, f.proowner, f.proowner) p\n"
    "         WHERE left(n.nspname, 3) <> 'pg_' AND n.nspname <> 'information_schema') x\n"
    " WHERE x.grantee = (SELECT r.oid FROM pg_roles r WHERE r.rolname = :role<char[200]>)\n"
    " ORDER BY 1, 2, 3";

}

toPgSecurity::toPgSecurity(toTool &tool, QWidget *parent, toConnection &connection)
    : toToolWidget(tool, "security.html", parent, connection, "toPgSecurity")
{
    try
    {
        toConnectionSubLoan conn(connection);
        toQuery mode(conn, QString::fromLatin1("SELECT current_setting('standard_conforming_strings')"), toQueryParams());
        BackslashEscapes = !mode.eof() && (QString)mode.readValue() == "off";
    }
    TOCATCH

    QToolBar *toolbar = Utils::toAllocBar(this, tr("Security"));
    layout()->addWidget(toolbar);
    RefreshAct = toolbar->addAction(toIcons::icon("refresh"), tr("Read the roles again"), this, &toPgSecurity::refresh);
    RefreshAct->setShortcut(QKeySequence::Refresh);
    RefreshAct->setIconText(tr("Refresh"));
    toolbar->addSeparator();
    NewRoleAct = toolbar->addAction(toIcons::icon("adduser"), tr("New user or role..."), this, &toPgSecurity::newRole);
    NewRoleAct->setIconText(tr("New role"));
    NewRoleAct->setProperty("barLabel", true);
    // the words on the button when the toolbar shows text: the icons are
    // borrowed, and their own labels would mislead
    const auto roleAction = [this, toolbar](const char *icon, const QString &text, const QString &words, auto slot)
    {
        QAction *action = toolbar->addAction(toIcons::icon(icon), text, this, slot);
        action->setIconText(words);
        // no picture says lock, expire or drop for itself
        action->setProperty("barLabel", true);
        RoleActions << action;
        return action;
    };
    roleAction("trash", tr("Drop the role..."), tr("Drop role"), &toPgSecurity::dropRole);
    toolbar->addSeparator();
    roleAction("offline", tr("Lock: the role may not log in (NOLOGIN)"), tr("Lock"), [this] { lock(true); });
    roleAction("online", tr("Unlock: the role may log in (LOGIN)"), tr("Unlock"), [this] { lock(false); });
    roleAction("clock", tr("When the password expires (VALID UNTIL)..."), tr("Expiry"), &toPgSecurity::expiry);
    roleAction("tosecurity", tr("Set the password..."), tr("Set password"), &toPgSecurity::setPassword);
    toolbar->addSeparator();
    roleAction("addrole", tr("Grant or revoke privileges and role membership..."), tr("Privileges"), &toPgSecurity::grant);
    toolbar->addSeparator();
    BuiltIn = new QCheckBox(tr("Built-in roles"), toolbar);
    BuiltIn->setToolTip(tr("Show the roles PostgreSQL defines itself (pg_read_all_data, pg_monitor, ...)"));
    connect(BuiltIn, &QCheckBox::toggled, this, &toPgSecurity::refresh);
    toolbar->addWidget(BuiltIn);
    toolbar->addWidget(new Utils::toSpacer());

    QSplitter *splitter = new QSplitter(Qt::Horizontal, this);
    layout()->addWidget(splitter);

    Roles = new QTreeWidget(splitter);
    Roles->setHeaderLabels({ tr("Role"), tr("Kind"), tr("Can log in"), tr("Superuser"), tr("Create DB"), tr("Create role"),
                             tr("Replication"), tr("Bypass RLS"), tr("Password valid until"), tr("Connection limit"),
                             tr("Member of") });
    Roles->setRootIsDecorated(false);
    Roles->setAlternatingRowColors(true);
    Roles->setSortingEnabled(true);
    Roles->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
    Roles->header()->setStretchLastSection(false);
    connect(Roles, &QTreeWidget::currentItemChanged, this, &toPgSecurity::showRole);

    QTabWidget *tabs = new QTabWidget(splitter);
    Definition = new QPlainTextEdit(tabs);
    Definition->setReadOnly(true);
    Definition->setLineWrapMode(QPlainTextEdit::WidgetWidth);
    Definition->setFont(toEditorTheme::fixedFont());
    tabs->addTab(Definition, tr("Definition"));
    Privileges = new toResultTableView(true, false, tabs);
    Privileges->setSQL(QString::fromLatin1(PrivilegesSql));
    tabs->addTab(Privileges, tr("Privileges"));
    tabs->setTabToolTip(1, tr("What the role may do and owns in this database, and in the databases (shared); "
                              "the built-in schemas are left out"));
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 1);

    connect(this, qOverload<>(&toToolWidget::connectionChange), this, &toPgSecurity::refresh);
    setFocusProxy(Roles);
    refresh();
}

void toPgSecurity::refresh()
{
    const QString had = chosen();
    Roles->clear();
    Definition->clear();
    try
    {
        toConnectionSubLoan conn(connection());
        toQuery query(conn, QString::fromLatin1(
                          "SELECT r.rolname,\n"
                          "       CASE WHEN left(r.rolname, 3) = 'pg_' THEN 'Built-in' WHEN r.rolcanlogin THEN 'User' ELSE 'Role' END,\n"
                          "       CASE WHEN r.rolcanlogin THEN 'Yes' ELSE '' END,\n"
                          "       CASE WHEN r.rolsuper THEN 'Yes' ELSE '' END,\n"
                          "       CASE WHEN r.rolcreatedb THEN 'Yes' ELSE '' END,\n"
                          "       CASE WHEN r.rolcreaterole THEN 'Yes' ELSE '' END,\n"
                          "       CASE WHEN r.rolreplication THEN 'Yes' ELSE '' END,\n"
                          "       CASE WHEN r.rolbypassrls THEN 'Yes' ELSE '' END,\n"
                          "       CASE WHEN r.rolvaliduntil = 'infinity' THEN 'infinity'\n"
                          "            ELSE to_char(r.rolvaliduntil, 'YYYY-MM-DD HH24:MI:SSOF') END,\n"
                          "       CASE WHEN r.rolconnlimit >= 0 THEN CAST(r.rolconnlimit AS text) ELSE '' END,\n"
                          "       (SELECT string_agg(g.rolname, ', ' ORDER BY g.rolname)\n"
                          "          FROM pg_auth_members m JOIN pg_roles g ON g.oid = m.roleid WHERE m.member = r.oid)\n"
                          "  FROM pg_roles r\n"
                          " ORDER BY r.rolname"), toQueryParams());
        while (!query.eof())
        {
            QStringList row;
            for (int i = 0; i < 11; ++i)
                row << (QString)query.readValue();
            if (row.at(1) == "Built-in" && !BuiltIn->isChecked())
                continue;
            new QTreeWidgetItem(Roles, row);
        }
    }
    TOCATCH
    Roles->sortByColumn(0, Qt::AscendingOrder);
    // the role chosen before, else the login's own, else the first
    QTreeWidgetItem *current = Roles->topLevelItemCount() ? Roles->topLevelItem(0) : nullptr;
    const QString wanted = had.isEmpty() ? connection().user() : had;
    for (int i = 0; i < Roles->topLevelItemCount(); ++i)
        if (Roles->topLevelItem(i)->text(0) == wanted)
            current = Roles->topLevelItem(i);
    {
        // shown once, below: twice, the second reading of the privileges would stop the first
        const QSignalBlocker once(Roles);
        Roles->setCurrentItem(current);
    }
    showRole();
}

QString toPgSecurity::chosen() const
{
    const QTreeWidgetItem *item = Roles->currentItem();
    return item ? item->text(0) : QString();
}

QStringList toPgSecurity::roles(bool builtIn)
{
    QStringList all;
    try
    {
        toConnectionSubLoan conn(connection());
        toQuery query(conn, QString::fromLatin1("SELECT rolname FROM pg_roles ORDER BY rolname"), toQueryParams());
        while (!query.eof())
        {
            const QString role = (QString)query.readValue();
            if (builtIn || !role.startsWith("pg_"))
                all << role;
        }
    }
    TOCATCH
    return all;
}

// The role as pg_dumpall -r writes it, with its memberships and settings
void toPgSecurity::showRole()
{
    const QString role = chosen();
    for (QAction *action : std::as_const(RoleActions))
        action->setEnabled(!role.isEmpty());
    Definition->clear();
    if (role.isEmpty())
    {
        Privileges->clearData();
        return;
    }
    QStringList text;
    try
    {
        toConnectionSubLoan conn(connection());
        {
            toQuery query(conn, QString::fromLatin1(
                              "SELECT concat_ws(' ',\n"
                              "         CASE WHEN rolsuper THEN 'SUPERUSER' ELSE 'NOSUPERUSER' END,\n"
                              "         CASE WHEN rolinherit THEN 'INHERIT' ELSE 'NOINHERIT' END,\n"
                              "         CASE WHEN rolcreaterole THEN 'CREATEROLE' ELSE 'NOCREATEROLE' END,\n"
                              "         CASE WHEN rolcreatedb THEN 'CREATEDB' ELSE 'NOCREATEDB' END,\n"
                              "         CASE WHEN rolcanlogin THEN 'LOGIN' ELSE 'NOLOGIN' END,\n"
                              "         CASE WHEN rolreplication THEN 'REPLICATION' ELSE 'NOREPLICATION' END,\n"
                              "         CASE WHEN rolbypassrls THEN 'BYPASSRLS' ELSE 'NOBYPASSRLS' END),\n"
                              "       rolconnlimit,\n"
                              "       CASE WHEN rolvaliduntil = 'infinity' THEN 'infinity'\n"
                              "            ELSE to_char(rolvaliduntil, 'YYYY-MM-DD HH24:MI:SSOF') END,\n"
                              "       shobj_description(oid, 'pg_authid')\n"
                              "  FROM pg_roles WHERE rolname = :role<char[200]>"),
                          toQueryParams() << role);
            if (!query.eof())
            {
                QString create = QString::fromLatin1("CREATE ROLE %1 WITH %2").arg(name(role), (QString)query.readValue());
                const int limit = query.readValue().toInt();
                if (limit >= 0)
                    create += QString::fromLatin1(" CONNECTION LIMIT %1").arg(limit);
                const QString until = (QString)query.readValue();
                if (!until.isEmpty())
                    create += QString::fromLatin1(" VALID UNTIL %1").arg(literal(until));
                text << create + ';';
                const QString comment = (QString)query.readValue();
                if (!comment.isEmpty())
                    text << QString::fromLatin1("COMMENT ON ROLE %1 IS %2;").arg(name(role), literal(comment));
            }
        }
        {
            toQuery query(conn, QString::fromLatin1(
                              "SELECT g.rolname, CASE WHEN m.admin_option THEN 'Yes' ELSE '' END\n"
                              "  FROM pg_auth_members m\n"
                              "  JOIN pg_roles g ON g.oid = m.roleid\n"
                              "  JOIN pg_roles r ON r.oid = m.member\n"
                              " WHERE r.rolname = :role<char[200]>\n"
                              " ORDER BY g.rolname"),
                          toQueryParams() << role);
            while (!query.eof())
            {
                const QString group = (QString)query.readValue();
                const bool admin = (QString)query.readValue() == "Yes";
                text << QString::fromLatin1("GRANT %1 TO %2%3;").arg(name(group), name(role),
                                                                       admin ? QString(" WITH ADMIN OPTION") : QString());
            }
        }
        {
            // settings of the role, everywhere or in one database
            toQuery query(conn, QString::fromLatin1(
                              "SELECT d.datname, c.setting\n"
                              "  FROM pg_db_role_setting s\n"
                              "  JOIN pg_roles r ON r.oid = s.setrole\n"
                              "  LEFT JOIN pg_database d ON d.oid = s.setdatabase\n"
                              " CROSS JOIN LATERAL unnest(s.setconfig) AS c(setting)\n"
                              " WHERE r.rolname = :role<char[200]>\n"
                              " ORDER BY 1 NULLS FIRST, 2"),
                          toQueryParams() << role);
            while (!query.eof())
            {
                const QString database = (QString)query.readValue();
                const QString setting = (QString)query.readValue();
                const qsizetype equals = setting.indexOf('=');
                if (equals <= 0)
                    continue;
                text << QString::fromLatin1("ALTER ROLE %1%2 SET %3 TO %4;")
                        .arg(name(role), database.isEmpty() ? QString() : " IN DATABASE " + name(database),
                             setting.left(equals), literal(setting.mid(equals + 1)));
            }
        }
    }
    catch (const QString &error)
    {
        text << tr("-- The server did not give the role: %1").arg(error);
    }
    Definition->setPlainText(text.join('\n'));
    Privileges->refreshWithParams(toQueryParams() << role);
}

bool toPgSecurity::run(const QString &title, const QStringList &statements, const QStringList &shown, bool destroys)
{
    const QStringList show = shown.isEmpty() ? statements : shown;
    if (toQuestion::ask(this, QMessageBox::Question, title, tr("Run this?\n\n%1").arg(show.join(";\n") + ';'),
                        QMessageBox::Yes | QMessageBox::No, QMessageBox::No, destroys ? toQuestion::Destroys : toQuestion::Plain) != QMessageBox::Yes)
        return false;
    try
    {
        // all of them or none: a session of the pool rolls back when it is
        // given back, so what ran before a failure goes with it
        toConnectionSubLoan conn(connection());
        for (const QString &statement : statements)
            conn.execute(statement);
        conn->commit();
    }
    catch (const QString &error)
    {
        QString said = error;
        // DROP ROLE refuses a role that owns objects or holds privileges
        if (error.contains("depend on it"))
            said += tr("\n\nIn each database where it owns objects or holds privileges, first run as a superuser or the "
                       "owner:\nREASSIGN OWNED BY <role> TO <another role>;\nDROP OWNED BY <role>;");
        QMessageBox::warning(this, title, said);
        refresh();
        return false;
    }
    refresh();
    return true;
}

namespace
{
    // The password for a statement: its verifier where it can be made here
    QString passwordValue(const QString &password)
    {
        return literal(toPgPassword::hashable(password) ? toPgPassword::scramSha256(password) : password);
    }

    // A password asked for twice; false if the dialog was canceled.
    // optional: an empty password is allowed (a role that does not log in)
    bool askPassword(QFormLayout *form, QDialog &dialog, QString *result, const std::function<bool()> &optional)
    {
        QLineEdit *password = new QLineEdit(&dialog), *again = new QLineEdit(&dialog);
        password->setEchoMode(QLineEdit::Password);
        again->setEchoMode(QLineEdit::Password);
        form->addRow(QCoreApplication::translate("toPgSecurity", "Password"), password);
        form->addRow(QCoreApplication::translate("toPgSecurity", "Again"), again);
        QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
        form->addRow(buttons);
        QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, [&dialog, password, again, optional]
        {
            if (password->text() != again->text())
                QMessageBox::warning(&dialog, QCoreApplication::translate("toPgSecurity", "Password"),
                                     QCoreApplication::translate("toPgSecurity", "The two passwords differ."));
            else if (password->text().isEmpty() && !optional())
                QMessageBox::warning(&dialog, QCoreApplication::translate("toPgSecurity", "Password"),
                                     QCoreApplication::translate("toPgSecurity", "The password is empty."));
            else
                dialog.accept();
        });
        if (dialog.exec() != QDialog::Accepted)
            return false;
        *result = password->text();
        return true;
    }
}

void toPgSecurity::newRole()
{
    QDialog dialog(this);
    dialog.setWindowTitle(tr("New user or role"));
    QFormLayout *form = new QFormLayout(&dialog);
    QLineEdit *role = new QLineEdit(&dialog);
    form->addRow(tr("Name"), role);
    QCheckBox *login = new QCheckBox(tr("Can log in (a user)"), &dialog);
    login->setChecked(true);
    form->addRow(login);
    QCheckBox *createDb = new QCheckBox(tr("May create databases"), &dialog);
    QCheckBox *createRole = new QCheckBox(tr("May create roles"), &dialog);
    QCheckBox *super = new QCheckBox(tr("Superuser: every check is skipped"), &dialog);
    form->addRow(createDb);
    form->addRow(createRole);
    form->addRow(super);
    QListWidget *memberOf = new QListWidget(&dialog);
    for (const QString &each : roles(true))
    {
        QListWidgetItem *item = new QListWidgetItem(each, memberOf);
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(Qt::Unchecked);
    }
    memberOf->setMaximumHeight(140);
    form->addRow(tr("Member of"), memberOf);
    QString password;
    if (!askPassword(form, dialog, &password, [login] { return !login->isChecked(); }) || role->text().trimmed().isEmpty())
        return;

    const QString target = name(role->text().trimmed());
    QString options = login->isChecked() ? QString("LOGIN") : QString("NOLOGIN");
    if (createDb->isChecked())
        options += " CREATEDB";
    if (createRole->isChecked())
        options += " CREATEROLE";
    if (super->isChecked())
        options += " SUPERUSER";
    QStringList statements, shown;
    const QString create = QString::fromLatin1("CREATE ROLE %1 WITH %2").arg(target, options);
    statements << create + (password.isEmpty() ? QString() : " PASSWORD " + passwordValue(password));
    shown << create + (password.isEmpty() ? QString() : QString(" PASSWORD '********'"));
    for (int i = 0; i < memberOf->count(); ++i)
        if (memberOf->item(i)->checkState() == Qt::Checked)
        {
            const QString grant = QString::fromLatin1("GRANT %1 TO %2").arg(name(memberOf->item(i)->text()), target);
            statements << grant;
            shown << grant;
        }
    if (run(tr("New role"), statements, shown))
        for (int i = 0; i < Roles->topLevelItemCount(); ++i)
            if (Roles->topLevelItem(i)->text(0) == role->text().trimmed())
                Roles->setCurrentItem(Roles->topLevelItem(i));
}

void toPgSecurity::dropRole()
{
    const QString role = chosen();
    if (!role.isEmpty())
        run(tr("Drop the role"), { QString::fromLatin1("DROP ROLE %1").arg(name(role)) }, {}, true);
}

void toPgSecurity::lock(bool locked)
{
    const QString role = chosen();
    if (!role.isEmpty())
        run(locked ? tr("Lock the role") : tr("Unlock the role"),
            { QString::fromLatin1(locked ? "ALTER ROLE %1 NOLOGIN" : "ALTER ROLE %1 LOGIN").arg(name(role)) });
}

void toPgSecurity::expiry()
{
    const QString role = chosen();
    if (role.isEmpty())
        return;
    QDialog dialog(this);
    dialog.setWindowTitle(tr("When the password of %1 expires").arg(role));
    QFormLayout *form = new QFormLayout(&dialog);
    QRadioButton *never = new QRadioButton(tr("Never"), &dialog), *at = new QRadioButton(tr("At"), &dialog);
    QDateTimeEdit *when = new QDateTimeEdit(QDateTime::currentDateTime().addDays(90), &dialog);
    when->setCalendarPopup(true);
    when->setDisplayFormat("yyyy-MM-dd HH:mm");
    const QTreeWidgetItem *item = Roles->currentItem();
    const QString until = item ? item->text(8) : QString();
    const QDateTime current = QDateTime::fromString(until.left(19), "yyyy-MM-dd HH:mm:ss");
    if (current.isValid())
        when->setDateTime(current);
    (until.isEmpty() || until == "infinity" ? never : at)->setChecked(true);
    form->addRow(never);
    form->addRow(at, when);
    QLabel *note = new QLabel(tr("After that moment the role cannot log in with its password; other ways of logging "
                                 "in are not affected."), &dialog);
    note->setWordWrap(true);
    form->addRow(note);
    QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    form->addRow(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted)
        return;
    // the time as the user's clock reads it, with its offset
    const QString value = never->isChecked() ? QString("infinity") : when->dateTime().toOffsetFromUtc(when->dateTime().offsetFromUtc())
                                                                     .toString(Qt::ISODate);
    run(tr("Password expiry"), { QString::fromLatin1("ALTER ROLE %1 VALID UNTIL %2").arg(name(role), literal(value)) });
}

void toPgSecurity::setPassword()
{
    const QString role = chosen();
    if (role.isEmpty())
        return;
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Set the password of %1").arg(role));
    QFormLayout *form = new QFormLayout(&dialog);
    QString password;
    if (!askPassword(form, dialog, &password, [] { return false; }))
        return;
    run(tr("Set the password"), { QString::fromLatin1("ALTER ROLE %1 PASSWORD %2").arg(name(role), passwordValue(password)) },
        { QString::fromLatin1("ALTER ROLE %1 PASSWORD '********'").arg(name(role)) });
}

// GRANT or REVOKE: membership of a role, or privileges on an object
void toPgSecurity::grant()
{
    const QString role = chosen();
    if (role.isEmpty())
        return;
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Privileges of %1").arg(role));
    QFormLayout *form = new QFormLayout(&dialog);
    QRadioButton *granting = new QRadioButton(tr("Grant"), &dialog), *revoking = new QRadioButton(tr("Revoke"), &dialog);
    granting->setChecked(true);
    QHBoxLayout *what = new QHBoxLayout;
    what->addWidget(granting);
    what->addWidget(revoking);
    what->addStretch();
    form->addRow(what);

    QComboBox *kind = new QComboBox(&dialog);
    kind->addItem(tr("Membership of a role"), -1);
    for (int i = 0; i < int(std::size(Targets)); ++i)
        kind->addItem(tr(Targets[i].title), i);
    form->addRow(tr("What"), kind);

    QComboBox *member = new QComboBox(&dialog);
    for (const QString &each : roles(true))
        if (each != role)
            member->addItem(each);
    form->addRow(tr("Role"), member);

    QComboBox *schema = new QComboBox(&dialog);
    QComboBox *database = new QComboBox(&dialog);
    try
    {
        toConnectionSubLoan conn(connection());
        toQuery schemas(conn, QString::fromLatin1(
                            "SELECT nspname FROM pg_namespace\n"
                            " WHERE left(nspname, 3) <> 'pg_' AND nspname <> 'information_schema' ORDER BY 1"), toQueryParams());
        while (!schemas.eof())
            schema->addItem((QString)schemas.readValue());
        toQuery databases(conn, QString::fromLatin1("SELECT datname FROM pg_database WHERE datallowconn ORDER BY 1"), toQueryParams());
        while (!databases.eof())
            database->addItem((QString)databases.readValue());
    }
    TOCATCH
    form->addRow(tr("Schema"), schema);
    QLineEdit *object = new QLineEdit(&dialog);
    object->setPlaceholderText(tr("its name, as stored"));
    form->addRow(tr("Name"), object);
    form->addRow(tr("Database"), database);

    QListWidget *privileges = new QListWidget(&dialog);
    form->addRow(tr("Privileges"), privileges);
    QCheckBox *option = new QCheckBox(&dialog);
    form->addRow(option);
    QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    form->addRow(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

    // show what the kind of grant needs
    const auto shape = [=]
    {
        const int index = kind->currentData().toInt();
        const bool membership = index < 0;
        const Target *target = membership ? nullptr : &Targets[index];
        form->setRowVisible(member, membership);
        form->setRowVisible(schema, target && target->needsSchema);
        form->setRowVisible(object, target && target->needsName && target->needsSchema);
        form->setRowVisible(database, target && !target->needsSchema);
        form->setRowVisible(privileges, !membership);
        option->setText(membership ? tr("With admin option: may grant the role to others")
                                   : tr("With grant option: may grant them to others"));
        privileges->clear();
        if (target)
            for (const QString &privilege : QString::fromLatin1(target->privileges).split(','))
            {
                QListWidgetItem *item = new QListWidgetItem(privilege, privileges);
                item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
                item->setCheckState(Qt::Unchecked);
            }
    };
    connect(kind, &QComboBox::currentIndexChanged, &dialog, shape);
    kind->setCurrentIndex(1);
    shape();
    if (dialog.exec() != QDialog::Accepted)
        return;

    const int index = kind->currentData().toInt();
    const bool give = granting->isChecked();
    QString statement;
    if (index < 0)
    {
        if (member->currentText().isEmpty())
            return;
        statement = give ? QString::fromLatin1("GRANT %1 TO %2%3").arg(name(member->currentText()), name(role),
                                                                          option->isChecked() ? QString(" WITH ADMIN OPTION") : QString())
                         : QString::fromLatin1("REVOKE %3%1 FROM %2").arg(name(member->currentText()), name(role),
                                                                            option->isChecked() ? QString("ADMIN OPTION FOR ") : QString());
    }
    else
    {
        const Target &target = Targets[index];
        QStringList chosenPrivileges;
        for (int i = 0; i < privileges->count(); ++i)
            if (privileges->item(i)->checkState() == Qt::Checked)
                chosenPrivileges << privileges->item(i)->text();
        if (chosenPrivileges.contains("ALL PRIVILEGES"))
            chosenPrivileges = QStringList { "ALL PRIVILEGES" };
        if (chosenPrivileges.isEmpty())
            return;
        const QString objectName = target.needsSchema ? object->text().trimmed() : database->currentText();
        if ((target.needsSchema && schema->currentText().isEmpty()) || (target.needsName && objectName.isEmpty()))
            return;
        QString on = QString::fromLatin1(target.on);
        if (target.needsSchema)
            on = on.arg(name(schema->currentText()));
        if (target.needsName)
            on = on.arg(name(objectName));
        statement = give ? QString::fromLatin1("GRANT %1 ON %2 TO %3%4").arg(chosenPrivileges.join(", "), on, name(role),
                                                                             option->isChecked() ? QString(" WITH GRANT OPTION") : QString())
                         : QString::fromLatin1("REVOKE %4%1 ON %2 FROM %3").arg(chosenPrivileges.join(", "), on, name(role),
                                                                                option->isChecked() ? QString("GRANT OPTION FOR ") : QString());
    }
    run(give ? tr("Grant") : tr("Revoke"), { statement });
}

void toPgSecurity::slotWindowActivated(toToolWidget *widget)
{
    if (!widget)
        return;
    if (widget == this)
    {
        if (!ToolMenu)
        {
            ToolMenu = new QMenu(tr("&Security"), this);
            ToolMenu->addAction(RefreshAct);
            ToolMenu->addSeparator();
            ToolMenu->addAction(NewRoleAct);
            for (QAction *action : std::as_const(RoleActions))
                ToolMenu->addAction(action);
            toGlobalEventSingle::Instance().addCustomMenu(ToolMenu);
        }
    }
    else
    {
        delete ToolMenu;
        ToolMenu = nullptr;
    }
}
