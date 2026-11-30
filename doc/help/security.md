# Security Manager

**Database > Administer > Security Manager** creates and changes users and
roles and what they may do. It works with Oracle only, and needs DBA
rights: reading `DBA_USERS`, `DBA_ROLES` and the like, and the privileges
to create, alter and drop users and roles.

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
