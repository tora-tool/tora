# Getting started

This page takes you from the first start of TOra to the result of your
first query. The examples use Oracle's HR sample schema; any schema you
can log in to will do.

## What TOra needs {#needs}
<!-- index: Oracle client; Instant Client; installing -->

To work with an Oracle database, TOra needs an Oracle client on the same
computer: Oracle Instant Client (Basic or Basic Light) or a full client
installation. A copy of TOra made for testers may come with an Instant
Client inside; then there is nothing more to install.
[Connecting to a database](newconnection.html#client) explains where TOra
looks for the client.

PostgreSQL, MySQL and ODBC connections use the database drivers of Qt
instead, if they are installed.

## The first start {#first}
<!-- index: first start; license notice -->

On the first start of each new version TOra shows a short notice: TOra is
free software under the GNU General Public License, with no warranty.
**Help > About** has the authors and the full license.

While TOra starts, the splash screen shows it looking for Oracle clients
and loading them. Then, when no connection is open, the
**New connection** dialog opens by itself.

## Connecting {#connect}
<!-- index: connecting; service name -->

To connect to an Oracle database by its host, port and service name:

1. In **Connection provider**, choose **Oracle (Instant Client)**.
2. Enter your **Username** and **Password**.
3. Enter the **Host** of the database server and its **Port**,
   usually 1521.
4. In **Database**, enter the service name, for example `FREEPDB1`.
5. Click **OK**.

TOra saves the connection in the list on the left, so next time you
double-click it instead. Every field and option is described in
[Connecting to a database](newconnection.html).

## Your first query {#query}
<!-- index: first query; running a statement -->

When the connection opens, TOra opens a **SQL Editor** for it. Type a
statement, for example

```
select * from employees
```

and press **F9**. TOra runs the statement the cursor is in and shows its
rows in the grid below the editor. **F5** runs the whole text as a script,
and **Ctrl+E** shows the statement's execution plan. These are the keys of
Toad, which TOra uses unless you choose its own keys in the preferences of
the SQL Editor.

## The local index {#localindex}
<!-- index: local index; completion -->

The first time you connect to a schema, TOra asks whether to build a
**local index**: a copy of the schema's structure (tables, columns, code;
never its data) kept on your computer. It makes completion in the editors
faster and lets the AI Assistant look things up without querying the
database each time.

- **Yes** builds it now, in the background; the status bar shows the progress.
- **Not now** asks again next time.
- **Never for this connection** does not ask again for this connection.

**File > Local Index** shows the state of the index for the current
connection. There you can build, rebuild or delete it, add other schemas
you may read, and tell TOra not to ask again.

## Where TOra keeps its settings {#settings}
<!-- index: settings file; TOra3.conf -->

On Linux, TOra's preferences and saved connections are in
`~/.config/TOra/TOra3.conf`, and local indexes are in
`~/.local/share/TOra/TOra3/index`. Connections saved by TOra 2.x are taken
over the first time TOra 4.0 starts.

## Next steps {#next}

- [The main window](window.html): menus, toolbars and panels.
- [Available tools](tools.html): what each tool does.
- [Preferences](preferences.html): fonts, keys, icons and more.
