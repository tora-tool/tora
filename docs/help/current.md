# Current Session

**Database > Monitor > Current Session** shows your own session. It works
with Oracle only; **Refresh** reads everything again.

<!-- index: current session; privileges, my; database version; parameters -->

| Tab | Shows |
|---|---|
| **Privileges** | Your system privileges, object privileges and roles, with the roles' own privileges. |
| **Version** | The database's version (`V$VERSION`). |
| **Parameters** | The database's parameters; see below. |
| **Statistics** | Your session's statistics. |
| **Resource Limits** | The database's resource limits and how much of each is used. |

## Changing parameters {#parameters}
<!-- index: ALTER SYSTEM; ALTER SESSION; parameters, changing -->

On the **Parameters** tab you can edit values and then:

- **Apply changes to session**: `ALTER SESSION SET` for your session only.
- **Apply changes to system**: `ALTER SYSTEM SET` for the whole database.
- **Drop current changes**: forget your edits.
- **Generate configuration file**: write the parameters as an `init.ora`.

**Apply changes to system** shows the `ALTER SYSTEM` statements and asks
before running them: they change the database for everyone, and need the
`ALTER SYSTEM` privilege.

The hidden parameters (those starting with `_`) are shown only to SYS.
