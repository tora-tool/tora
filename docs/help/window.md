# The main window

TOra has one main window. The tools you open (SQL Editor, Schema Browser
and the others) are tabs in its middle; panels such as Directory and the
AI Assistant sit at its sides; the toolbars are at the top and the status
bar at the bottom.

![TOra's main window with a SQL Editor in front](images/sql-editor.png)

## Menus {#menus}
<!-- index: menus -->

The menu bar holds, in order: **File**, **Edit**, a menu of the tool in
front (for example **Browser** while a Schema Browser is in front),
**Session**, **Database**, **View**, **Utilities**, **Window** and **Help**.

### File {#file}

| Entry | Does |
|---|---|
| **New Connection** (Ctrl+G) | Opens the [New connection](newconnection.html) dialog. |
| **Close Connection** | Closes the current connection and its tools; the entry names the connection. In the workspace, a right-click on a connection's row offers **Disconnect** for that connection, whichever tab is in front. |
| **Local Index** | The [local index](gettingstarted.html#localindex) of the current connection. |
| **Import Connections**, **Export Connections** | Read saved connections from a file, or write them to one for another computer; see [To another computer](newconnection.html#export). |
| **Commit Connection** (Ctrl+Shift+C), **Rollback Connection** | Commits or rolls back what the tab in front holds. If only other tabs of the connection hold uncommitted work, TOra names them and asks first. |
| **Current Connection** (Ctrl+Shift+U) | Moves to the connection selector, to choose the connection new tools open for. |
| **Stop All Queries** (Ctrl+J) | Stops the queries running on the current connection. |
| **Reread Object Cache** | Reads the list of database objects again, after changes made outside TOra. |
| **Open File**, **Recent Files**, **Save File**, **Save As** | Open and save files in the editor in front. |
| **Quit** | Ends TOra. |

### Edit {#edit}

**Undo**, **Redo**, **Cut**, **Copy**, **Paste**, **Search & Replace**,
**Search Next**, **Select All**, **Read All Items** (fetch
every row of the result in front, not just the first ones), **Edit SQL**
(the [SQL Dictionary Editor](sqledit.html)) and **Preferences**.

### Session {#session}

The open connections: **New Connection**, **Close Connection**, **End All
Connections**, **Commit** and **Rollback**, **Go to connection** and
**Disconnect** (a list of the open connections each), and **Database
sessions of this connection**.

### Database {#database}
<!-- index: Database menu; tools, opening -->

The tools: **Schema Browser**, **SQL Editor** and **PL/SQL Editor** at the
top, then the others grouped by purpose:

| Submenu | Tools |
|---|---|
| **Administer** | Security Manager, Storage Manager, Backup Manager |
| **Compare** | DB Extraction/Compare/Search |
| **Diagnose** | Invalid Objects, Temporary Objects |
| **Monitor** | Sessions, Current Session, Server Tuning, SGA Trace, AWR Report |
| **Optimize** | Statistics Manager, PL/SQL Profiler |
| **Report** | ER Schema |

A tool opens for the connection chosen in the connection selector on the
toolbar. [Available tools](tools.html) describes each one.

### View, Utilities, Window, Help {#others}

- **View** lists the panels; a check mark shows those that are open. See
  [Panels](#panels). **Reset Layout** puts the toolbars and panels back as
  a [layout](#layouts) has them.
- **Utilities**: Project Manager, SQL Dictionary Editor and PL/SQL Unit
  Tester.
- **Window**: **Close** and **Close All** for the tools, and the open tools,
  the first nine with **Ctrl+1** to **Ctrl+9**.
- **Help**: **Current Context** (F1) opens the page about the tool in front,
  **Contents** this manual, then **About** TOra and **About Qt**.

## Toolbars {#toolbars}
<!-- index: toolbars; connection selector -->

- **Application**: Open, Save, Undo, Redo, Cut, Copy, Paste and Find.
- **Connections**: New and Close Connection, Commit and Rollback, Stop, the
  **connection selector**, the connection new tools open for, and the
  **schema box**, the schema of the tab in front. A choice there changes
  that tab alone. When a statement of yours moves the session to another
  schema (`USE`, `SET search_path`, `ALTER SESSION SET CURRENT_SCHEMA`), the
  box shows the schema the session is in after it.
- **Tools**: the tools used most (SQL Editor, Schema Browser, PL/SQL
  Editor, Sessions, Import Table Data, and the PL/SQL Debugger when it is
  enabled) and a **Tools** button with all of them, in the groups of the
  **Database** menu. In the Classic layout: a button for each tool, on a row
  of its own.

Under **Preferences > Global Settings** you choose the theme, the size of
the toolbar icons (Small, Medium or Large) and whether buttons show icons,
text or both.

## Layouts {#layouts}
<!-- index: layout; Reset Layout; Compact layout; Classic layout -->

**View > Reset Layout** puts the toolbars back at the top and the panels at
their own sides, in one of two layouts:

| Layout | Toolbars | Panels |
|---|---|---|
| **Compact** | One row: the tools used most and the **Tools** button beside the other toolbars. | **Connections** at the left, the **Assistant** at the right. **QueryModel** opens by itself for a query that joins tables. |
| **Classic (Toad-like)** | A button for every tool in a second row. | The left column (outside Flow); an **Assistant** that is open stays. No other panel. |

A new TOra starts in the Compact layout. A TOra that was in use before
these layouts came keeps what it had until you choose one here. Nothing is
taken away by either: every tool is in the **Database** and **Utilities**
menus, every panel in the **View** menu.

## Panels {#panels}
<!-- index: panels; Directory panel; Outline; Assistant; Connections panel -->

Panels are small windows docked at the sides. Open and close them from the
**View** menu; a new TOra starts with **Connections** and the **Assistant**
open.

| Panel | Shows |
|---|---|
| **Assistant** | The [AI Assistant](#assistant), on the right. |
| **Connections** | The open connections. |
| **Directory** | A folder's SQL files, to open them in an editor. The folder button chooses the folder; a toggle shows all files instead of only SQL files. |
| **Outline** | The procedures, functions, cursors, types and exceptions of the code in the editor in front, to jump to them. |
| **QueryModel** | A diagram of the tables of the statement in the editor and how they are joined. In the Compact layout it opens by itself when the statement at the cursor joins tables; once you close it, it stays closed until you open it again. It needs Graphviz. |

Drag a panel by its title to dock it elsewhere or let it float as its own
window. [Your workspace](workspace.html) says more about arranging tools
and panels.

## The status bar {#statusbar}
<!-- index: status bar; uncommitted changes -->

From left to right: the last message (the arrow button at the right lists
the earlier ones), the memory TOra uses, an orange **Uncommitted changes**
badge while a connection has changes not yet committed, the progress of a
local index being built, how the editor colors its text (**Highlighting**;
a click changes it), the editor's position (**Row**, **Col**), and an
indicator that turns while queries run in the background.

## The AI Assistant {#assistant}
<!-- index: AI Assistant -->

The **Assistant** panel lets an AI agent, such as Claude Code, work with
TOra: it can look up tables and code, run queries, write into your editor
and compile code, within limits set by the connection's type (DEV, TEST or
PROD). It has its own pages in this manual.

## Updates and bug reports {#updates}
<!-- index: Check for Updates; updates; Report a Bug; bug reports -->

**Help > Check for Updates** asks GitHub for the list of TOra's releases
and says whether there is a newer one than yours, with a link to it. TOra
downloads and installs nothing by itself. Once a day at its start TOra
asks the same and tells you in the status bar; **Preferences > Global
Settings** switches that off, and chooses whether test versions (alpha,
beta) count.

**Help > Report a Bug** opens a new bug report on TOra's GitHub page in
your browser, filled in with your TOra version, system and database
client. Nothing is sent before you submit the form there.

## About TOra {#about}
<!-- index: About; license; version -->

**Help > About** shows TOra's version, its authors, its license (the GNU
General Public License), the news of this version and the memory in use.

![The License tab of About TOra](images/about-license.png)
