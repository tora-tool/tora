# Database settings

**Preferences > Database Settings** has the settings for all connections;
each database provider has a page of its own after it.

![Preferences, Database Settings](images/preferences-database_settings.png)

## All databases {#all}
<!-- index: autocommit; rows to fetch; object cache; NULL display -->

At the top, how TOra reads the list of database objects it uses for
completion and the Schema Browser: when it is first needed, on connect (at
first), only when it must, or never (some features then don't work).

| Setting | At first | Does |
|---|---|---|
| **Autocommit changes** | off | Commits after every statement in the SQL Editor. |
| **Firewall Mode** | off | Keeps connections alive through firewalls that drop idle ones. |
| **Connection test interval** | 900 s | How often idle connections are checked. |
| **Cached Connections** | 4 | How many database sessions TOra keeps open per connection for its tools. |
| **Initial rows to fetch in query** | 50 | Rows a grid fetches at first; **All** fetches every row. |
| **Initially read in content editor** | 100 | Rows read into the Data tab at first. |
| **Maximum size display** | 300 | The widest a column of results is made at first. |
| **Indicate empty values as '' instead of NULL as {null}** | on | How NULL is shown; **NULL text color** sets its color. |
| **Number format**, **Decimals** | Default, 2 | How numbers are shown. |

**Extractor options** set what the DDL TOra writes includes: a header,
prompts, code specifications and parallel settings.

## Oracle {#oracle}
<!-- index: date format; plan table; DBMS_METADATA; LOB length -->

![Preferences, the Oracle page](images/preferences-oracle.png)

| Setting | At first | Does |
|---|---|---|
| **Default date format** | `YYYY-MM-DD HH24:MI:SS` | How dates are shown and read. |
| **Default timestamp format** | `YYYY-MM-DD HH24:MI:SSXFF` | The same for timestamps. |
| **Max long and LOB data length** | 30000 | How much of a LONG or LOB value is read; or **Unlimited**. |
| **Explain plan table** | PLAN_TABLE | See [The plan table](explainplan.html#plantable); **Create Table** creates it. |
| **Use DBMS_METADATA** | on | Writes DDL with Oracle's `DBMS_METADATA` instead of TOra's own code. |

The other **Extractor options** choose what the DDL includes: segment
attributes, storage, tablespace, constraints and foreign keys (or
constraints as separate `ALTER` statements), partitions.

Changed date formats apply to connections opened afterwards.

## MySQL {#qsql}

- **When calling create routine statement in worksheet**: what to do when
  you run `CREATE PROCEDURE` for a routine that exists: nothing, drop it
  first, or ask.
- **Use bind variables**: send bind variables to MySQL as such.

## PostgreSQL {#QPSQL}

**PgSQL home** is where the PostgreSQL client is (Windows only).
