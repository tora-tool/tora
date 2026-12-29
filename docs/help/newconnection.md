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
| **Schema** | Oracle only, optional: a schema to switch to after logging in, so that names without a schema refer to it. A name the database does not have is kept as it is: a statement then fails with Oracle's own message until you choose another schema in the toolbar's schema box. |
| **Database** | For **Oracle (Instant Client)** the service name; for **Oracle (TNS)** an alias from `tnsnames.ora`. |
| **Options** | Settings of the provider; see [Options](#options). |
| **Name** | Optional: what to call the connection; see [Names](#names). |
| **This database is** | Development, Test or Production: what TOra asks you before the assistant changes something there; see [Connection types](assistant.html#types). Until you choose, it is **Not set** and treated as Production. |
| **Color** | A color that marks the connection, e.g. red for production; see [Colors](#colors). |

**Test** opens a connection only to try the details, and says whether it
worked or shows the database's error. **Connect** saves the connection to the
list and opens it; **Enter** does the same.

## Providers {#providers}
<!-- index: provider; Oracle (Instant Client); Oracle (TNS); PostgreSQL; MySQL; ODBC -->

| Provider | Use it to |
|---|---|
| **Oracle (Instant Client)** | Connect by host, port and service name, without `tnsnames.ora`. TOra connects to `//host:port/service`. |
| **Oracle (TNS)** | Connect by an alias of `tnsnames.ora`. Host and Port are hidden; **Database** lists the aliases. |
| **PgSQL (QSql)**, **MySQL (QSql)** | Connect to PostgreSQL, or to MySQL or MariaDB, through Qt's drivers. |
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

For MySQL and MariaDB: **SSL**, **Compress**, **Ignore Space** and **No
Schema**, the connection flags of the MySQL client.

For PostgreSQL: **sslmode**, whether the session is encrypted and whether
the server's certificate is checked: **disable**, **prefer** (the default:
encrypted when the server offers it), **require**, or **verify-full**, which
also checks the certificate and the server's name and needs the root
certificate where PostgreSQL's client looks for it
(`~/.postgresql/root.crt`).

A PostgreSQL session runs in the time zone the server gives the login, or
in the one the `PGTZ` variable of the computer names, as a session of psql
does. A time you type without a zone is taken in that zone, and a time
with a zone is shown in it; `set time zone` changes it for the session.

## Saved connections {#saved}
<!-- index: saved connections; passwords, saving; import connections -->

Every connection you open is added to the top of **Previous connections**;
**Save** saves the current details without connecting. When you picked an
entry from the list and changed it, **Save** changes that entry, whether you
changed its name, its color or its address (host, port, database, user or
schema); its saved password goes with it. **Save as New** keeps the entry
you picked as it is and adds the changed details as another one. Details
typed without picking an entry are added; an entry with the same provider,
user, host, port, database and schema is replaced rather than added twice.

- Click an entry to fill in the fields; double-click it to connect.
- Type in **Search** to find entries; it matches any column. The Down arrow
  key moves from Search into the list.
- Click a column header to sort.
- Right-click an entry and choose **Delete** to remove it.

### Saved passwords {#passwords}
<!-- index: passwords, saved; keychain; Credential Manager; KWallet; GNOME Keyring -->

With **Remember passwords** checked (the same setting as **Save
passwords** in Preferences, off at first), TOra keeps the password of each
connection you open or save in the keychain of your system: Credential
Manager on Windows, the login keychain on macOS, and on Linux GNOME
Keyring, KWallet or another Secret Service provider such as KeePassXC.
Passwords are never written to TOra's settings file.

- Choosing a saved connection reads its password from the keychain. The
  **Password** field says so until the keychain answers; the system may ask
  you to unlock the keychain first.
- A password is saved after a login that worked, or by **Save**. **Test**
  saves nothing, and a password the database refused is not kept.
- When your Oracle password has expired, TOra asks for a new one, at the
  login or later when it needs another session. A saved password is
  replaced by the new one then, also after **Test**. What needed the
  session may have to be done again; TOra says so, and rows you were
  editing stay as they are.
- Deleting a saved connection removes its password from the keychain.
- With **Remember passwords** unchecked, the password of the login you make
  is not saved. Passwords already in the keychain stay there.
- Where no keychain is running (a session over ssh, a container) the box is
  greyed and its tooltip says why. TOra saves no passwords then; it never
  falls back to a file.
- Passwords that an earlier version of TOra kept in its settings are moved
  to the keychain the first time this version starts, and one message says
  how many.
- On macOS the keychain asks once for each saved password whether TOra may
  read it; choose **Always Allow**.

An administrator can switch the saving of passwords off for everyone on a
computer; the box is greyed then, and its tooltip says so. See
[For administrators](administrators.html#passwords).

### To another computer {#export}
<!-- index: export connections; import connections; primary password -->

**Export Connections** (in the dialog, and under **File**) writes the saved
connections to a file that TOra on another computer imports. The file
holds no passwords unless you check **Include the passwords, protected by
a primary password** and type a primary password twice: the passwords are
then encrypted with it. TOra does not keep the primary password; without
it the passwords in the file cannot be read.

The file holds what the connection dialog saves. What you have set for the
assistant on a connection, Development, Test or Production, stays on the
computer it was set on: on the other computer an imported connection is
**Not set**, treated as Production, until you choose the type there.

**Import Connections** (in the dialog, and under **File**) reads:

- a **TOra connections file** written by Export Connections. When the file
  holds passwords TOra asks for the primary password; leave it empty to
  import the connections without them. A file that was changed after it
  was written is refused.
- connections saved by TOra 1.3, Oracle SQL Developer 1.5 (without
  passwords) or SquirrelSQL 2.6.

Connections already in the list are skipped.

## Names {#names}
<!-- index: connection name; naming a connection; alias -->

**Name** is a label of your own for a connection, for instance
"HR test server". Where you give one it is shown in place of the user
and database: in the Connections list, on the tabs of the tools when more
than one connection is open, in the connection selector on the toolbar and
in the **Session** menu. The tooltip still shows the address.

The name is only a label. Saved passwords, the local index and the
assistant's connection type are kept under the address, so naming or
renaming a connection loses nothing, and two saved connections may bear the
same name. An exported file of connections carries the names. To change a
name, choose the connection in the list, edit **Name** and connect or save.

## Colors {#colors}
<!-- index: connection colors; production, marking -->

**Color** marks a connection with a color, shown in the
list of saved connections, in the connection selector on the toolbar and in
the icons on the tabs of the tools that use the connection. The colors are those set
under **Preferences > Global Settings**, **Use Colors in Connections**; at
first they are Production (red), Development (green) and Testing (blue).

## The Oracle client {#client}
<!-- index: Oracle client; Instant Client; ORACLE_HOME; LD_LIBRARY_PATH -->

TOra needs an Oracle client of version 19c or later: a full client or an
Instant Client. It loads one when it starts, taking the first it finds,
looking in this order:

1. A client that came with TOra, in its own folder.
2. The folder set under **Preferences > Global Settings**, **ORACLE_HOME**.
3. The folder in the `ORACLE_HOME` environment variable, whether it holds
   a full client or an Instant Client. As with Oracle's own tools, it goes
   before the clients registered on the computer.
4. Full clients: on Windows, those registered by Oracle's installer.
5. Instant Clients in the folders of `LD_LIBRARY_PATH` (on Windows, `PATH`).
6. Instant Clients in the usual places: on Linux `~/oracle/instantclient*`,
   `/opt/oracle/instantclient*`, `/opt/instantclient*` and
   `/usr/lib/oracle/*/client64/lib` (where Oracle's packages install it); on Windows `C:\instantclient*` and
   `C:\oracle\instantclient*` (also on drives D and E); on macOS `~/oracle/instantclient*`,
   `~/Downloads/instantclient*` and `/opt/oracle/instantclient*`.

The Logging pane (**View | Logging**) names the client that was loaded and
which of these rules chose it.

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
database, is refused: "This connection is already open: *user*@*database*.
Use its tab, or connect as another user or to another schema."
