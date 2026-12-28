// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include "widgets/totoolwidget.h"

class QAction;
class QLabel;
class QMenu;
class QPlainTextEdit;
class QTreeWidget;

/** Security Manager on a MySQL connection: accounts and their privileges.
 *
 * The accounts come from mysql.user, which needs SELECT on it; without that
 * the login sees its own account alone. For the account chosen: its details
 * (limits, password rules, TLS; never the password's hash) and SHOW GRANTS.
 * New user, drop, lock and unlock, expire and set the password, grant and
 * revoke: each shows its statements and runs them only when the user says
 * so; a password is shown as asterisks.
 */
class toMySqlSecurity : public toToolWidget
{
        Q_OBJECT;
    public:
        toMySqlSecurity(toTool &tool, QWidget *parent, toConnection &connection);

        /** 'user'@'host', quoted as MySQL takes it */
        static QString account(const QString &user, const QString &host);

    public slots:
        void refresh();
        void slotWindowActivated(toToolWidget *widget) override;

    private:
        // account() for statements: a MariaDB role is named without a host
        QString who(const QString &user, const QString &host) const;
        void showAccount();
        bool chosen(QString *user, QString *host) const;
        // runs the statements after showing them; shown may hide a password
        bool run(const QString &title, const QStringList &statements, const QStringList &shown = QStringList(), bool destroys = false);
        void newUser();
        void dropUser();
        void lock(bool locked);
        void expirePassword();
        void setPassword();
        void grant();

        QTreeWidget *Accounts;
        QTreeWidget *Details;
        QPlainTextEdit *Grants;
        QLabel *Note;
        QList<QAction*> AccountActions; // those that need an account chosen
        QAction *RefreshAct;
        QAction *NewUserAct;
        QMenu *ToolMenu = nullptr;
        bool AllAccounts = false; // the login may read mysql.user
};
