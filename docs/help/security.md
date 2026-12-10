# Security Manager

**Database > Administer > Security Manager** creates and changes users and
roles and what they may do. With Oracle it needs DBA rights: reading
`DBA_USERS`, `DBA_ROLES` and the like, and the privileges to create, alter
and drop users and roles. Most of this page is about Oracle; for the other
servers see [MySQL, MariaDB and PostgreSQL](#others).

On the left is a tree of **Users** and **Roles**; on the right, tabs about
the one chosen.

## The tabs {#tabs}
<!-- index: users; roles; grants; quotas; profiles -->

| Tab | Holds |
|---|---|
| **General** | For a user: name, password (with **Expire Password**), or **Global** or **External** login; default and temporary tablespace; **Profile**; **Account Locked**. For a role: no password, a password, global or external. |
| **Roles** | The roles granted, each with **Admin** (may grant it on) and **Default** (enabled at login). |
| **System Privileges** | System privileges, each with **Admin**. |
| **Object Privileges** | Privileges on other schemas' objects, with grant option. |
| **Quota** | How much of each tablespace a user may use: **None**, **Unlimited** or a **Value**. |
| **Script** | The SQL that makes your changes. |

## Making changes {#changes}
<!-- index: create user; drop user -->

| Button | Keys | Does |
|---|---|---|
| **Add new user** | Ctrl+Shift+U | Starts a new user. |
| **Add new role** | Ctrl+Shift+R | Starts a new role. |
| **Copy current user or role** | Ctrl+Shift+O | Starts a new one like the one chosen. |
| **Display SQL needed to make current changes** | F4 | Shows the SQL before you save. |
| **Save changes** | Ctrl+Enter | Runs that SQL. |
| **Remove user/role** | | Drops the chosen user or role, after asking. |
| **Update user and role list** | F5 | Reads the list again. |

Changes are made only when you save; choosing another user with unsaved
changes asks whether to save them. Saving does not ask again: look at the
SQL first with **F4**.

## Dropping users and roles {#drop}
<!-- index: drop user; CASCADE -->

**Remove user/role** asks first, naming the user or role. If Oracle refuses
to drop a user who still owns objects, TOra warns you and offers to drop
with CASCADE, which also drops everything the user owns.

## MySQL, MariaDB and PostgreSQL {#others}
<!-- index: MySQL users; MySQL grants; PostgreSQL roles; SCRAM-SHA-256; VALID UNTIL -->

The same menu entry opens a screen for the accounts of a MySQL, MariaDB or
PostgreSQL server. Each action shows the SQL and asks before it runs.

| Server | Tabs | Actions |
|---|---|---|
| MySQL, MariaDB | **Grants**, **Details** | **New user**, **Drop**, **Lock**, **Unlock**, **Expire password**, **Set password**, **Grant or revoke privileges** |
| PostgreSQL | **Definition** (the role as SQL), **Privileges** (what it may do and what it owns) | **New user or role**, **Drop role**, **Lock** (no login), **Set password**, **Password valid until**, **Grant or revoke privileges and role membership** |

With PostgreSQL a new password is not sent as you typed it: TOra makes the
SCRAM-SHA-256 verifier itself and sends that, so the statement, which the
server may log, does not hold the password. A password with characters
outside ASCII is sent as text.

The screen first finds out what your login may read (the `mysql` schema;
with MariaDB the passwords in `SHOW GRANTS` are masked), and says what is
missing.
