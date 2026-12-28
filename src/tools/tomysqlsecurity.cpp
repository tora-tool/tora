// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "core/toquestion.h"
#include "core/toeditortheme.h"
#include "tools/tomysqlsecurity.h"

#include "core/toconnectionsubloan.h"
#include "core/toglobalevent.h"
#include "core/toicons.h"
#include "core/toquery.h"
#include "core/utils.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QRegularExpression>
#include <QtGui/QFontDatabase>
#include <QCheckBox>
#include <QComboBox>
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
#include <QPushButton>
#include <QRadioButton>
#include <QSplitter>
#include <QTabWidget>
#include <QToolBar>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace
{

// How strings are written depends on NO_BACKSLASH_ESCAPES; it is read once
bool BackslashEscapes = true;

QString literal(QString text)
{
    if (BackslashEscapes)
        text.replace("\\", "\\\\");
    return '\'' + text.replace("'", "''") + '\'';
}

QString name(QString text)
{
    return '`' + text.replace('`', "``") + '`';
}

// The privileges MySQL grants by name, the common ones first
const char *const Privileges[] =
{
    "ALL PRIVILEGES", "SELECT", "INSERT", "UPDATE", "DELETE", "EXECUTE", "SHOW VIEW",
    "CREATE", "ALTER", "DROP", "INDEX", "REFERENCES", "CREATE VIEW", "CREATE ROUTINE", "ALTER ROUTINE",
    "TRIGGER", "EVENT", "CREATE TEMPORARY TABLES", "LOCK TABLES",
    "PROCESS", "RELOAD", "SHOW DATABASES", "FILE", "CREATE USER", "CREATE ROLE", "DROP ROLE",
    "REPLICATION CLIENT", "REPLICATION SLAVE", "CREATE TABLESPACE", "SHUTDOWN"
};

// A password asked for twice; empty if the dialog was canceled
QString askPassword(QWidget *parent, QFormLayout *form, QDialog &dialog)
{
    QLineEdit *password = new QLineEdit(&dialog), *again = new QLineEdit(&dialog);
    password->setEchoMode(QLineEdit::Password);
    again->setEchoMode(QLineEdit::Password);
    form->addRow(QCoreApplication::translate("toMySqlSecurity", "Password"), password);
    form->addRow(QCoreApplication::translate("toMySqlSecurity", "Again"), again);
    QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    form->addRow(buttons);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, [&dialog, password, again, parent]
    {
        if (password->text() != again->text())
            QMessageBox::warning(&dialog, QCoreApplication::translate("toMySqlSecurity", "Password"),
                                 QCoreApplication::translate("toMySqlSecurity", "The two passwords differ."));
        else if (password->text().isEmpty())
            QMessageBox::warning(&dialog, QCoreApplication::translate("toMySqlSecurity", "Password"),
                                 QCoreApplication::translate("toMySqlSecurity", "The password is empty."));
        else
            dialog.accept();
    });
    if (dialog.exec() != QDialog::Accepted)
        return QString();
    return password->text();
}

}

QString toMySqlSecurity::account(const QString &user, const QString &host)
{
    return literal(user) + '@' + literal(host);
}

QString toMySqlSecurity::who(const QString &user, const QString &host) const
{
    // a MariaDB role has no host and is named alone
    if (host.isEmpty() && connection().mariaDb())
        return literal(user);
    return account(user, host);
}

toMySqlSecurity::toMySqlSecurity(toTool &tool, QWidget *parent, toConnection &connection)
    : toToolWidget(tool, "security.html", parent, connection, "toMySqlSecurity")
{
    try
    {
        toConnectionSubLoan conn(connection);
        toQuery mode(conn, QString::fromLatin1("SELECT @@SESSION.sql_mode"), toQueryParams());
        BackslashEscapes = mode.eof() || !((QString)mode.readValue()).contains("NO_BACKSLASH_ESCAPES");
    }
    TOCATCH

    QToolBar *toolbar = Utils::toAllocBar(this, tr("Security"));
    layout()->addWidget(toolbar);
    RefreshAct = toolbar->addAction(toIcons::icon("refresh"), tr("Read the accounts again"), this, &toMySqlSecurity::refresh);
    RefreshAct->setShortcut(QKeySequence::Refresh);
    RefreshAct->setIconText(tr("Refresh"));
    toolbar->addSeparator();
    NewUserAct = toolbar->addAction(toIcons::icon("adduser"), tr("New user..."), this, &toMySqlSecurity::newUser);
    NewUserAct->setIconText(tr("New user"));
    NewUserAct->setProperty("barLabel", true);
    // the words on the button when the toolbar shows text: the icons are
    // borrowed, and their own labels ("Timing on") would mislead
    const auto accountAction = [this, toolbar](const char *icon, const QString &text, const QString &words, auto slot)
    {
        QAction *action = toolbar->addAction(toIcons::icon(icon), text, this, slot);
        action->setIconText(words);
        // no picture says lock, expire or drop for itself
        action->setProperty("barLabel", true);
        AccountActions << action;
        return action;
    };
    accountAction("trash", tr("Drop the user..."), tr("Drop user"), &toMySqlSecurity::dropUser);
    toolbar->addSeparator();
    accountAction("offline", tr("Lock the account: no one can log in with it"), tr("Lock"), [this] { lock(true); });
    accountAction("online", tr("Unlock the account"), tr("Unlock"), [this] { lock(false); });
    accountAction("clock", tr("Expire the password: a new one at the next login"), tr("Expire password"), &toMySqlSecurity::expirePassword);
    accountAction("tosecurity", tr("Set the password..."), tr("Set password"), &toMySqlSecurity::setPassword);
    toolbar->addSeparator();
    accountAction("addrole", tr("Grant or revoke privileges..."), tr("Privileges"), &toMySqlSecurity::grant);
    toolbar->addWidget(new Utils::toSpacer());

    QSplitter *splitter = new QSplitter(Qt::Horizontal, this);
    layout()->addWidget(splitter);

    QWidget *left = new QWidget(splitter);
    QVBoxLayout *leftLayout = new QVBoxLayout(left);
    leftLayout->setContentsMargins(0, 0, 0, 0);
    Accounts = new QTreeWidget(left);
    Accounts->setHeaderLabels({ tr("User"), tr("Host"), tr("Kind"), tr("Locked"), tr("Password expired"), tr("Password set"), tr("Plugin") });
    Accounts->setRootIsDecorated(false);
    Accounts->setAlternatingRowColors(true);
    Accounts->setSortingEnabled(true);
    Accounts->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
    // the last column as wide as what it holds too: stretched into what room is left, it was cut
    Accounts->header()->setStretchLastSection(false);
    leftLayout->addWidget(Accounts);
    Note = new QLabel(left);
    Note->setWordWrap(true);
    Note->hide();
    leftLayout->addWidget(Note);
    connect(Accounts, &QTreeWidget::currentItemChanged, this, &toMySqlSecurity::showAccount);

    QTabWidget *tabs = new QTabWidget(splitter);
    Grants = new QPlainTextEdit(tabs);
    Grants->setReadOnly(true);
    Grants->setLineWrapMode(QPlainTextEdit::WidgetWidth);
    Grants->setFont(toEditorTheme::fixedFont());
    tabs->addTab(Grants, tr("Grants"));
    Details = new QTreeWidget(tabs);
    Details->setHeaderLabels({ tr("Setting"), tr("Value") });
    Details->setRootIsDecorated(false);
    Details->setAlternatingRowColors(true);
    Details->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
    tabs->addTab(Details, tr("Details"));
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 1);

    connect(this, qOverload<>(&toToolWidget::connectionChange), this, &toMySqlSecurity::refresh);
    setFocusProxy(Accounts);
    refresh();
}

void toMySqlSecurity::refresh()
{
    QString user, host;
    const bool had = chosen(&user, &host);
    Accounts->clear();
    Grants->clear();
    Details->clear();
    try
    {
        toConnectionSubLoan conn(connection());
        try
        {
            // MySQL roles look like locked accounts with expired, empty
            // passwords. MariaDB records roles explicitly and stores lock and
            // password metadata in mysql.global_priv.
            const QString sql = connection().mariaDb()
                                ? QString::fromLatin1(
                                      "SELECT u.user, u.host,\n"
                                      "       CASE WHEN u.is_role = 'Y' THEN 'Role' ELSE 'User' END,\n"
                                      "       CASE WHEN JSON_VALUE(g.priv, '$.account_locked') IN ('1', 'true') THEN 'Y' ELSE 'N' END,\n"
                                      "       u.password_expired,\n"
                                      "       CASE WHEN JSON_VALUE(g.priv, '$.password_last_changed') > 0\n"
                                      "            THEN FROM_UNIXTIME(JSON_VALUE(g.priv, '$.password_last_changed')) END,\n"
                                      "       u.plugin\n"
                                      "  FROM mysql.user u\n"
                                      "  LEFT JOIN mysql.global_priv g ON g.user = u.user AND g.host = u.host\n"
                                      " ORDER BY u.user, u.host")
                                : QString::fromLatin1(
                                      "SELECT user, host,\n"
                                      "       CASE WHEN account_locked = 'Y' AND password_expired = 'Y'\n"
                                      "                 AND authentication_string = '' THEN 'Role' ELSE 'User' END,\n"
                                      "       account_locked, password_expired, password_last_changed, plugin\n"
                                      "  FROM mysql.user\n"
                                      " ORDER BY user, host");
            toQuery query(conn, sql, toQueryParams());
            while (!query.eof())
            {
                QStringList row;
                for (int i = 0; i < 7; ++i)
                    row << (QString)query.readValue();
                row[3] = row[3] == "Y" ? tr("Yes") : QString();
                row[4] = row[4] == "Y" ? tr("Yes") : QString();
                new QTreeWidgetItem(Accounts, row);
            }
            AllAccounts = true;
            Note->hide();
        }
        catch (const QString &)
        {
            // the login's own account: CURRENT_USER() is 'user@host'
            toQuery query(conn, QString::fromLatin1("SELECT CURRENT_USER()"), toQueryParams());
            const QString current = query.eof() ? QString() : (QString)query.readValue();
            const qsizetype at = current.lastIndexOf('@');
            if (at > 0)
                new QTreeWidgetItem(Accounts, { current.left(at), current.mid(at + 1), tr("User") });
            AllAccounts = false;
            Note->setText(tr("Your login may not read mysql.user, so only its own account is shown."));
            Note->show();
        }
    }
    TOCATCH
    Accounts->sortByColumn(0, Qt::AscendingOrder);
    // the account chosen before, else the first
    QTreeWidgetItem *current = Accounts->topLevelItemCount() ? Accounts->topLevelItem(0) : nullptr;
    for (int i = 0; had && i < Accounts->topLevelItemCount(); ++i)
        if (Accounts->topLevelItem(i)->text(0) == user && Accounts->topLevelItem(i)->text(1) == host)
            current = Accounts->topLevelItem(i);
    Accounts->setCurrentItem(current);
    showAccount();
}

bool toMySqlSecurity::chosen(QString *user, QString *host) const
{
    const QTreeWidgetItem *item = Accounts->currentItem();
    if (!item)
        return false;
    *user = item->text(0);
    *host = item->text(1);
    return true;
}

void toMySqlSecurity::showAccount()
{
    QString user, host;
    const bool any = chosen(&user, &host);
    for (QAction *action : std::as_const(AccountActions))
        action->setEnabled(any);
    Grants->clear();
    Details->clear();
    if (!any)
        return;
    try
    {
        toConnectionSubLoan conn(connection());
        QStringList grants;
        try
        {
            toQuery query(conn, QString::fromLatin1("SHOW GRANTS FOR %1").arg(who(user, host)), toQueryParams());
            while (!query.eof())
            {
                // MariaDB shows the password's hash in the grants: nobody's business
                QString grant = (QString)query.readValue();
                grant.replace(QRegularExpression("(IDENTIFIED (BY PASSWORD|VIA \\w+ (USING|AS))) '[^']*'",
                                                 QRegularExpression::CaseInsensitiveOption),
                              "\\1 '********'");
                grants << grant + ';';
            }
        }
        catch (const QString &error)
        {
            grants << tr("-- The server did not show the grants: %1").arg(error);
        }
        Grants->setPlainText(grants.join('\n'));

        if (!AllAccounts)
            return;
        toQuery query(conn, QString::fromLatin1("SELECT * FROM mysql.user WHERE user = :u<char[100]> AND host = :h<char[300]>"),
                      toQueryParams() << user << host);
        const toQColumnDescriptionList columns = query.describe();
        if (query.eof())
            return;
        for (const toCache::ColumnDescription &column : columns)
        {
            const QString value = (QString)query.readValue();
            // the privilege columns are in the grants; the hash is nobody's business
            if (column.Name.endsWith("_priv", Qt::CaseInsensitive) || column.Name.compare("authentication_string", Qt::CaseInsensitive) == 0
                    || column.Name.compare("Password", Qt::CaseInsensitive) == 0
                    || column.Name.compare("User", Qt::CaseInsensitive) == 0 || column.Name.compare("Host", Qt::CaseInsensitive) == 0)
                continue;
            new QTreeWidgetItem(Details, { column.Name, value });
        }
    }
    TOCATCH
}

bool toMySqlSecurity::run(const QString &title, const QStringList &statements, const QStringList &shown, bool destroys)
{
    const QStringList show = shown.isEmpty() ? statements : shown;
    if (toQuestion::ask(this, QMessageBox::Question, title, tr("Run this?\n\n%1").arg(show.join(";\n") + ';'),
                        QMessageBox::Yes | QMessageBox::No, QMessageBox::No, destroys ? toQuestion::Destroys : toQuestion::Plain) != QMessageBox::Yes)
        return false;
    try
    {
        toConnectionSubLoan conn(connection());
        for (const QString &statement : statements)
            conn.execute(statement);
    }
    catch (const QString &error)
    {
        QMessageBox::warning(this, title, error);
        refresh();
        return false;
    }
    refresh();
    return true;
}

void toMySqlSecurity::newUser()
{
    QDialog dialog(this);
    dialog.setWindowTitle(tr("New user"));
    QFormLayout *form = new QFormLayout(&dialog);
    QLineEdit *user = new QLineEdit(&dialog), *host = new QLineEdit("%", &dialog);
    host->setToolTip(tr("Where the user may log in from: % for anywhere, localhost, an address or a name"));
    form->addRow(tr("User"), user);
    form->addRow(tr("Host"), host);
    const QString password = askPassword(this, form, dialog);
    if (password.isEmpty() || user->text().isEmpty())
        return;
    const QString target = account(user->text(), host->text().isEmpty() ? QString("%") : host->text());
    run(tr("New user"), { QString::fromLatin1("CREATE USER %1 IDENTIFIED BY %2").arg(target, literal(password)) },
        { QString::fromLatin1("CREATE USER %1 IDENTIFIED BY '********'").arg(target) });
}

void toMySqlSecurity::dropUser()
{
    QString user, host;
    if (chosen(&user, &host))
    {
        const bool role = host.isEmpty() && connection().mariaDb();
        run(role ? tr("Drop the role") : tr("Drop the user"),
            { QString::fromLatin1(role ? "DROP ROLE %1" : "DROP USER %1").arg(who(user, host)) }, {}, true);
    }
}

void toMySqlSecurity::lock(bool locked)
{
    QString user, host;
    if (chosen(&user, &host))
        run(locked ? tr("Lock the account") : tr("Unlock the account"),
            { QString::fromLatin1(locked ? "ALTER USER %1 ACCOUNT LOCK" : "ALTER USER %1 ACCOUNT UNLOCK").arg(who(user, host)) });
}

void toMySqlSecurity::expirePassword()
{
    QString user, host;
    if (chosen(&user, &host))
        run(tr("Expire the password"), { QString::fromLatin1("ALTER USER %1 PASSWORD EXPIRE").arg(who(user, host)) });
}

void toMySqlSecurity::setPassword()
{
    QString user, host;
    if (!chosen(&user, &host))
        return;
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Set the password of %1").arg(who(user, host)));
    QFormLayout *form = new QFormLayout(&dialog);
    const QString password = askPassword(this, form, dialog);
    if (password.isEmpty())
        return;
    run(tr("Set the password"), { QString::fromLatin1("ALTER USER %1 IDENTIFIED BY %2").arg(who(user, host), literal(password)) },
        { QString::fromLatin1("ALTER USER %1 IDENTIFIED BY '********'").arg(who(user, host)) });
}

// GRANT or REVOKE privileges on everything, a database or a table
void toMySqlSecurity::grant()
{
    QString user, host;
    if (!chosen(&user, &host))
        return;
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Privileges of %1").arg(who(user, host)));
    QFormLayout *form = new QFormLayout(&dialog);
    QRadioButton *granting = new QRadioButton(tr("Grant"), &dialog), *revoking = new QRadioButton(tr("Revoke"), &dialog);
    granting->setChecked(true);
    QHBoxLayout *what = new QHBoxLayout;
    what->addWidget(granting);
    what->addWidget(revoking);
    what->addStretch();
    form->addRow(what);
    QListWidget *privileges = new QListWidget(&dialog);
    for (const char *privilege : Privileges)
    {
        // MariaDB has no privileges of their own for roles: CREATE USER covers them
        if (connection().mariaDb() && QByteArray(privilege).endsWith(" ROLE"))
            continue;
        QListWidgetItem *item = new QListWidgetItem(QString::fromLatin1(privilege), privileges);
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(Qt::Unchecked);
    }
    form->addRow(tr("Privileges"), privileges);
    QComboBox *database = new QComboBox(&dialog);
    database->addItem(tr("All databases (*.*)"));
    try
    {
        toConnectionSubLoan conn(connection());
        toQuery query(conn, QString::fromLatin1("SHOW DATABASES"), toQueryParams());
        while (!query.eof())
            database->addItem((QString)query.readValue());
    }
    TOCATCH
    form->addRow(tr("On"), database);
    QLineEdit *table = new QLineEdit(&dialog);
    table->setPlaceholderText(tr("all of the database"));
    form->addRow(tr("Table"), table);
    QCheckBox *option = new QCheckBox(tr("With grant option: may grant them to others"), &dialog);
    form->addRow(option);
    QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    form->addRow(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(database, &QComboBox::currentIndexChanged, table, [table](int index) { table->setEnabled(index > 0); });
    table->setEnabled(false);
    if (dialog.exec() != QDialog::Accepted)
        return;

    QStringList chosenPrivileges;
    for (int i = 0; i < privileges->count(); ++i)
        if (privileges->item(i)->checkState() == Qt::Checked)
            chosenPrivileges << privileges->item(i)->text();
    if (chosenPrivileges.isEmpty())
        return;
    QString level = QString::fromLatin1("*.*");
    if (database->currentIndex() > 0)
        level = name(database->currentText()) + '.' + (table->text().trimmed().isEmpty() ? QString("*") : name(table->text().trimmed()));
    const QString statement = granting->isChecked()
                              ? QString::fromLatin1("GRANT %1 ON %2 TO %3%4").arg(chosenPrivileges.join(", "), level, who(user, host),
                                                                                   option->isChecked() ? QString(" WITH GRANT OPTION") : QString())
                              : QString::fromLatin1("REVOKE %1%4 ON %2 FROM %3").arg(chosenPrivileges.join(", "), level, who(user, host),
                                                                                      option->isChecked() ? QString(", GRANT OPTION") : QString());
    run(granting->isChecked() ? tr("Grant") : tr("Revoke"), { statement });
}

void toMySqlSecurity::slotWindowActivated(toToolWidget *widget)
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
            ToolMenu->addAction(NewUserAct);
            for (QAction *action : std::as_const(AccountActions))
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
