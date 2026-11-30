# Connecting to a database

The **New connection** dialog opens by itself when TOra starts without a
connection. Open it at any time with **File > New Connection**
(**Ctrl+G**) or the **New Connection** button on the toolbar. You can have
several connections open at once; each tool works with the connection it
was opened for.

## The dialog {#dialog}
<!-- index: New connection dialog -->

On the left is the list of **Previous connections**; on the right, the
details of the connection to open.

![The New connection dialog, filled in to connect as HR](images/new-connection.png)

| Field | What to enter |
|---|---|
| **Connection provider** | The kind of database and how to reach it; see [Providers](#providers). |
| **Username**, **Password** | Your database login. |
| **Host**, **Port** | The database server and its listener port, usually 1521 for Oracle. |
| **Schema** | Oracle only, optional: a schema to switch to after logging in, so that names without a schema refer to it. |
| **Database** | For **Oracle (Instant Client)** the service name; for **Oracle (TNS)** an alias from `tnsnames.ora`. |
| **Options** | Settings of the provider; see [Options](#options). |
| **Color Session Identifier** | A color that marks the connection, e.g. red for production; see [Colors](#colors). |

**Test** opens a connection only to try the details, and says whether it
worked or shows the database's error. **OK** saves the connection to the
list and opens it; **Enter** does the same.

## Providers {#providers}
<!-- index: provider; Oracle (Instant Client); Oracle (TNS); PostgreSQL; MySQL; ODBC -->

| Provider | Use it to |
|---|---|
| **Oracle (Instant Client)** | Connect by host, port and service name, without `tnsnames.ora`. TOra connects to `//host:port/service`. |
| **Oracle (TNS)** | Connect by an alias of `tnsnames.ora`. Host and Port are hidden; **Database** lists the aliases. |
| **PgSQL (QSql)**, **MySQL (QSql)** | Connect to PostgreSQL or MySQL through Qt's drivers. |
| **ODBC (QSql)** | Connect through an ODBC data source, named in **Database**. |

A provider is listed only if TOra could load what it needs: the Oracle
ones only when an Oracle client was found (see [The Oracle client](#client)),
the others only when Qt's driver for them is installed. When you change
the provider, the login and server fields are cleared.

## Options {#options}

For Oracle:

- **SYS_DBA**, **SYS_OPER**, **SYS_ASM** log in with that administrative
  privilege, as `AS SYSDBA` and so on do in SQL*Plus.
- **SQL*Net** is on by default and should stay on.

For MySQL: **SSL**, **Compress**, **Ignore Space** and **No Schema**, the
connection flags of the MySQL client.

## Saved connections {#saved}
<!-- index: saved connections; passwords, saving; import connections -->

Every connection you open is added to the top of **Previous connections**;
**Save** adds the current details without connecting. An entry with the
same provider, user, host, port, database and schema is replaced rather
than added twice.

- Click an entry to fill in the fields; double-click it to connect.
- Type in **Search** to find entries; it matches any column. The Down arrow
  key moves from Search into the list.
- Click a column header to sort.
- Right-click an entry and choose **Delete** to remove it.

Passwords are saved only when **Remember passwords** is checked (the same
setting as **Save passwords** in Preferences, off at first).

> **Saved passwords are not encrypted.** TOra stores them only scrambled,
> in its settings file (`~/.config/TOra/TOra3.conf` on Linux). Anyone who
> can read that file can recover them. Don't save passwords of databases
> that matter.

**Import Connections** reads connections saved by TOra 1.3, Oracle SQL
Developer 1.5 (without passwords) or SquirrelSQL 2.6. Connections already
in the list are skipped.

## Colors {#colors}
<!-- index: connection colors; production, marking -->

**Color Session Identifier** marks a connection with a color, shown in the
list of saved connections, in the connection selector on the toolbar and in
the icons on the tabs of the tools that use the connection. The colors are those set
under **Preferences > Global Settings**, **Use Colors in Connections**; at
first they are Production (red), Development (green) and Testing (blue).

## The Oracle client {#client}
<!-- index: Oracle client; Instant Client; ORACLE_HOME; LD_LIBRARY_PATH -->

TOra loads one Oracle client when it starts. It takes the first it finds,
looking in this order:

1. A client that came with TOra, in its own folder.
2. The folder set under **Preferences > Global Settings**, **ORACLE_HOME**.
3. The folder in the `ORACLE_HOME` environment variable.
4. The folders in `LD_LIBRARY_PATH` (on Windows, `PATH`).
5. The usual places: on Linux `~/oracle/instantclient*`,
   `/opt/oracle/instantclient*`, `/opt/instantclient*` and
   `/usr/lib/oracle/*/client64/lib` (where Oracle's packages install it); on Windows `C:\instantclient*` and
   `C:\oracle\instantclient*` (also on drives D and E) and the clients
   registered by Oracle's installer; on macOS `~/oracle/instantclient*`,
   `~/Downloads/instantclient*` and `/opt/oracle/instantclient*`.

If TOra finds no client, the Oracle providers are missing from the list.
Set **ORACLE_HOME** in Preferences to the client's folder and start TOra
again.

## tnsnames.ora {#tnsnames}
<!-- index: tnsnames.ora; TNS_ADMIN -->

The line at the bottom of the dialog says which `tnsnames.ora` TOra uses
and how it found it, or where it looked when it found none. TOra looks
for the folder of `tnsnames.ora` in this order:

1. The folder set under **Preferences > Global Settings**, **TNS_ADMIN**.
2. The `TNS_ADMIN` environment variable.
3. `network/admin` of the Oracle client in use.
4. `network/admin` of Instant Clients in `~/oracle`, your home folder,
   `/opt/oracle` and `/opt`, the newest first.
5. `~/oracle/network/admin`, then `~/.oracle`.

TOra then tells the Oracle client to use that folder. With no
`tnsnames.ora` at all, use **Oracle (Instant Client)** and connect by
host, port and service name.

## After connecting {#after}

TOra opens a **SQL Editor** for the new connection, and the first time
offers to build a [local index](gettingstarted.html#localindex) of the
schema. The connection selector on the toolbar now shows it: new tools
open for the connection chosen there.

Opening a connection that is already open, with the same user and
database, is refused with the message "Duplicit connection".
