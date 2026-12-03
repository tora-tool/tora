# Welcome to TOra

TOra is a toolkit for Oracle developers and DBAs: a SQL Editor to write and
run statements, a Schema Browser to look at and change what is in a
schema, a PL/SQL Editor, and tools for sessions, security, storage and
tuning. It can also reach PostgreSQL and MySQL databases through Qt.

This manual describes TOra 4.0. Press **F1** in any tool or dialog to open
the page about it.

> **TOra 4.0 is an alpha version.** It works for daily SQL work, but some
> features are unfinished. Don't use it against production databases yet.

## Where to begin {#begin}

- New to TOra: read [Getting started](gettingstarted.html), then
  [Connecting to a database](newconnection.html).
- To find your way around the window: [The main window](window.html).
- To see every tool: [Available tools](tools.html).

## New in TOra 4.0 {#new}
<!-- index: new in 4.0; what's new -->

TOra 4.0 is a modernized TOra: built on Qt 6, with a new SQL parser, and
with these changes you see when you use it.

- **SQL Editor:** the keys of Toad (F9, F5, F4, Ctrl+E, Ctrl+Enter) are the
  default, line numbers count from the start of each statement the way
  Oracle's error messages do, and Run Script splits a script as SQL*Plus
  does.
- **Schema Browser:** object kinds in a drop-down list, a toolbar to compile
  code and load it in the PL/SQL Editor, and indexes shown as in Toad.
- **Data tab:** edit table data and Post, Commit or Roll back the changes,
  in a session of its own; filters can be kept under a name.
- **Export** of result grids to Excel workbooks (.xlsx).
- **Oracle client:** TOra finds an Instant Client in the usual places, or
  the one that comes with it, and shows which `tnsnames.ora` it uses.
- **AI Assistant:** a panel where an AI agent can read your schema and
  help with SQL, within limits you set for each connection.
- **Local index:** a local copy of a schema's structure (never its data)
  for faster completion.
- **Icons** redrawn to be sharp at every size, in two sets to choose from.

## About this manual {#about}

The manual was rewritten for TOra 4.0. Pages not yet rewritten are those of
the earlier manual and may show older screens. The pages are built from
Markdown files in the TOra source, `docs/help`.
