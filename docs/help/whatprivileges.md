# What privileges TOra needs

Any user who may log in can use the SQL Editor, the PL/SQL Editor and the
Schema Browser on what that user owns or may see: TOra reads the database's
dictionary through the `ALL_` views, which show each user what is theirs
or granted to them.

The administrative tools read more of the dictionary. Without the
privileges below a tool still opens, but shows the database's error (such
as ORA-00942, table or view does not exist) where it cannot read.

## The short answer {#short}
<!-- index: privileges; SELECT_CATALOG_ROLE; SELECT ANY DICTIONARY -->

For read-only use of every tool, grant the user the role
`SELECT_CATALOG_ROLE`, or the privilege `SELECT ANY DICTIONARY`:

```
grant select_catalog_role to scott;
```

Changing things with a tool (creating users, resizing a tablespace,
killing a session) takes the matching system privilege, as it would in
SQL*Plus.

## By tool {#bytool}

| Tool | Reads |
|---|---|
| SQL Editor, PL/SQL Editor, Schema Browser | `ALL_` views: what the user owns or may see. |
| Security Manager | `DBA_USERS`, `DBA_ROLES`, `DBA_PROFILES`, `DBA_SYS_PRIVS`, `DBA_ROLE_PRIVS`, `DBA_TS_QUOTAS` |
| Storage Manager | `DBA_TABLESPACES`, `DBA_DATA_FILES`, `DBA_TEMP_FILES`, `DBA_FREE_SPACE`, `DBA_EXTENTS` |
| Rollback Segments | `DBA_ROLLBACK_SEGS` |
| Backup Manager | `V$BACKUP_DATAFILE`, `V$LOG_HISTORY`, `DBA_EXTENTS` |
| Sessions, Current Session, Server Tuning, SGA Trace, Temporary Objects | `V$` views such as `V$SESSION`, `V$SQL`, `V$SQL_PLAN` |
| AWR Report | `DBA_HIST_` views and the `DBMS_WORKLOAD_REPOSITORY` package |
| Schema extraction of users and tablespaces | also `SYS.USER$`, `SYS.LINK$`, `SYS.COL$` |
| DDL of directories | `SELECT_CATALOG_ROLE`, for `DBMS_METADATA` |

## Licensed features {#licensed}
<!-- index: Diagnostics Pack; AWR -->

The AWR Report and the plan history use Oracle's Diagnostics Pack, which
is licensed separately from the database. TOra shows them only when
**Licensed for Oracle Diagnostics Pack** is checked in Preferences.

## Tables TOra may offer to create {#tables}
<!-- index: PLAN_TABLE; profiler tables -->

- **Explain plan** needs a `PLAN_TABLE`. Oracle provides a shared one;
  if TOra gets ORA-02404 it offers to create one in your schema.
- The **PL/SQL Profiler** offers to create its tables in your schema the
  first time it opens.

When it connects, TOra also sets a few session settings with
`ALTER SESSION` and names itself with `DBMS_APPLICATION_INFO`; every user
may do both.
