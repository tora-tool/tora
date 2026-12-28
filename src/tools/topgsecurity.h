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
class QCheckBox;
class QLabel;
class QMenu;
class QPlainTextEdit;
class QTreeWidget;
class toResultTableView;

/** Security Manager on a PostgreSQL connection: roles and their privileges.
 *
 * Any login may read pg_roles: every role is listed, the built-in pg_ ones
 * on request. For the role chosen: its definition as SQL (CREATE ROLE, its
 * memberships, its settings; never the password), and the privileges it
 * holds or owns on the objects of this database. New role, drop, lock and
 * unlock (LOGIN), when the password expires (VALID UNTIL), the password,
 * membership and privileges: each shows its statements and runs them only
 * when the user says so. A password is sent as its SCRAM-SHA-256 verifier
 * and shown as asterisks.
 */
class toPgSecurity : public toToolWidget
{
        Q_OBJECT;
    public:
        toPgSecurity(toTool &tool, QWidget *parent, toConnection &connection);

    public slots:
        void refresh();
        void slotWindowActivated(toToolWidget *widget) override;

    private:
        void showRole();
        QString chosen() const;
        QStringList roles(bool builtIn);
        // runs the statements after showing them; shown may hide a password
        bool run(const QString &title, const QStringList &statements, const QStringList &shown = QStringList(), bool destroys = false);
        void newRole();
        void dropRole();
        void lock(bool locked);
        void expiry();
        void setPassword();
        void grant();

        QTreeWidget *Roles;
        QPlainTextEdit *Definition;
        toResultTableView *Privileges;
        QCheckBox *BuiltIn;
        QList<QAction*> RoleActions; // those that need a role chosen
        QAction *RefreshAct;
        QAction *NewRoleAct;
        QMenu *ToolMenu = nullptr;
};
