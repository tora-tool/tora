# Preferences

**Edit > Preferences** sets how TOra looks and works. The list on the left
holds the pages: **Global Settings**, **Editor Settings**, **Database
Settings**, a page for each database provider (such as **Oracle**),
**Tools**, and a page for each tool that has settings. **Help** opens the
page about the settings shown; **Apply** applies them and keeps the window
open; **Ok** applies them and closes it.

Some settings take effect only at the next start; their labels say so.

![Preferences, Global Settings](images/preferences-global_settings.png)

## Global Settings {#global}
<!-- index: Global Settings; ORACLE_HOME; TNS_ADMIN; icon set; toolbar icons -->

### Paths {#paths}

| Setting | What it is |
|---|---|
| **Custom SQL** | The file of your changed [dictionary queries](sqledit.html). |
| **Help directory** | Where this manual is; leave it as it is. |
| **Cache directory** | Where TOra keeps its cache of database objects. |
| **ORACLE_HOME** | The Oracle client to use; see [The Oracle client](newconnection.html#client). |
| **TNS_ADMIN** | The folder of `tnsnames.ora`; see [tnsnames.ora](newconnection.html#tnsnames). Programs started from the desktop do not get your shell's variables, so set it here if TOra misses your `tnsnames.ora`. |
| **MySQL Path**, **PgSQL Path** | Where the MySQL and PostgreSQL client programs are. |
| **GraphViz Path** | The folder of the Graphviz that draws the Query Model and the diagrams. Set by itself: the one that comes with TOra on Windows and macOS, the system's on Linux. A change shows at the next start. |

### Options {#options}

| Setting | At first | Does |
|---|---|---|
| **Connection follows the active window** | on | The connection selector follows the tool in front. |
| **Save passwords** | off | Keeps the passwords of saved connections in the keychain of your system; see [Saved passwords](newconnection.html#passwords). |
| **Include DB in caption** | on | Shows the database in the window title. |
| **Use Disk Caching** | on | Keeps the list of database objects on disk between runs. |
| **Display gridlines in results** | on | Lines between the cells of grids. |
| **Multi-line results** | off | Shows line breaks inside cells. |
| **Display alerts in statusbar only** | off | Messages only in the status bar, not in a window. |
| **Use Colors in Connections** | on | [Connection colors](newconnection.html#colors); **Configure** sets them. |
| **Status message**, **Message history** | 5 s, 10 | How long a message stays, and how many are kept. |
| **Chart samples**, **Display samples** | 100, all | History of [charts](charts.html). |
| **Size Unit** | MB | The unit of sizes in the tools. |
| **Refresh** | None | The automatic refresh of tools that offer it. |
| **Default list format** | Text | The format of copied grid cells. |
| **Theme and style** | Flow | **Flow** is the workspace a new profile starts with, in **Dark**; choose **Light** or **System** beside it. **Modern** uses flat toolbars and thin panel dividers. It follows the desktop's light or dark appearance and uses Qt's Windows 11 style on Windows. **Classic** uses the style chosen beside it. **Flow** adds teal controls and an amber marker on the active tab, with light or dark panels, tables, forms, charts and assistant controls to match your desktop. The SQL Editor gains **Focus** and a separate **Flow** tab for results. A change of theme shows when TOra is started again, and TOra offers to restart at once; light or dark changes at once. Switching themes keeps your layout and editor colors. A profile from an earlier release keeps the theme it had until you choose another. |
| **Translation** | your language | TOra's language (next start). |
| **Toolbar icons** | Medium | Small icons are 16 pixels and Large icons are 32. Medium icons are 20 pixels in Modern and Flow, and 24 in System. |
| **Toolbar buttons** | Icons only | Icons only, or with text beside or under them. |
| **Icon set** | Modern | **Modern** or **Classic** icons (next start). |
| **Licensed for Oracle Diagnostics Pack** | off | Offers the [AWR Report](simplequery.html#awr) and plan history, which need Oracle's Diagnostics Pack license (next start). |
| **Assistant: allow web lookups** | off | Lets the [AI Assistant](assistant.html) look things up on the web. |
| **Assistant: allow shell commands** | off | Lets it run commands on your computer. |
| **Assistant chat text** | Automatic | The font of the assistant's chat window, and its size. |
| **Assistant: let Claude Code use a company or cloud provider setup** | off | Starts Claude Code the way it is set up on this computer for a company or a cloud provider, which is billed per use to that account. Off, TOra starts it only on a claude.ai login. |
| **Enable PL/SQL debugger** | on | Offers the [PL/SQL Debugger](debugger.html) and its **Debug** buttons (next start). |
| **Check for a newer version at start** | on | Once a day, asks GitHub for TOra's releases and says in the status bar when there is a newer one; see [Updates](window.html#updates). |
| **Include test versions (alpha, beta) in the check** | on in a test version | Whether a newer alpha or beta counts as newer. |

## The other pages {#pages}

- [Editor settings](fonts.html): fonts, colors, completion, the layout of SQL.
- [Database settings](database.html): fetching rows, autocommit, the
  object cache, and the pages of the Oracle, MySQL and PostgreSQL providers.
- [Tool settings](toolsetting.html): which tools are offered.
- The pages of the tools: [SQL Editor](worksheet.html#preferences),
  [Server Tuning](tuning.html#preferences), [Storage Manager](storage.html),
  Sessions, [PL/SQL Debugger](debugger.html#preferences),
  [SGA Trace](trace.html), [Project Manager](template.html#setup) and
  [Additional Help](additionalhelp.html).

## The settings file {#file}
<!-- index: settings file; TOra3.conf -->

TOra keeps its settings in `~/.config/TOra/TOra3.conf` on Linux. A few
settings have no place in the window and can be set in that file while
TOra is not running, under `[Main]`: `Encoding` (of files you open and
save) and `LineEnd` (`Default`, `Linux`, `Windows` or `Mac`, the line ends
of files you save).
