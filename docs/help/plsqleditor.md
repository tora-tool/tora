# PL/SQL Editor

The PL/SQL Editor is for stored code: packages, procedures, functions,
types and triggers. Open it with **Database > PL/SQL Editor**, or from the
[Schema Browser](browser.html): choose an object in the code list and press
**Load in PL/SQL Editor**, or double-click it. It works with Oracle only.

## Layout {#layout}
<!-- index: PL/SQL Editor; packages, editing; stored code -->

On the left is a tree of the schema's code, under the headings Package,
Procedure, Function and Type. Double-click an object to open it; a package
(or a type with a body) opens as two tabs, its specification and its body,
named `SCHEMA.NAME` and `SCHEMA.NAME body`. **New Sheet** opens an empty
tab; **Ctrl+W** closes the tab in front. Code typed into an empty tab is
compiled into the schema the box in the toolbar shows, unless it names one
itself; the tab then carries the name of the object and stays with it.

Under each editor, a list of **Errors** and **Warnings** shows the
compiler's messages with their line numbers; it hides itself when there
are none. Click a message to go to its line. Lines with errors are marked
in the margin, and the status bar shows the error of the line the cursor
is on.

## The toolbar {#toolbar}

| Button | Keys | Does |
|---|---|---|
| **Refresh** | F5 | Reads the list of code again. |
| **New Sheet** | | An empty editor tab. |
| **Compile** | F9 | Compiles the code in the editor into the database. When the unit was read from the database and somebody has compiled or dropped it since the tab last looked, TOra asks before it replaces that version: Oracle keeps no earlier source. It asks as well when it could not read what the database holds. |
| **Compile with Warnings** | | Compiles it with all PL/SQL warnings switched on. |
| **Next Error**, **Previous Error** | Ctrl+N, Ctrl+P | Go to the next or previous error. |
| **Describe under cursor** | F4 | Describes the object under the cursor; see [Object description](objectdescription.html). |
| **Debug** | | Opens the [PL/SQL Debugger](debugger.html) at the routine the cursor is in. Shown when the debugger is switched on in Preferences. |

The same entries are in the **PL/SQL Editor** menu, with **Close** and
**Close All** for the tabs.

## The assistant {#assistant}
<!-- index: Ask the assistant to fix this -->

Right-click an error and choose **Ask the assistant to fix this**: the
[AI Assistant](window.html#assistant) gets the object, the line and the
message, and is asked to fix the code and compile it again. In the editor
itself, **Send the selection to the assistant** sends any text.

## Saving to a file {#files}
<!-- index: .pls files; save package to file -->

**File > Save As** can write a package's specification and body together
into one file: choose the type **Spec & Body (*.pls)**. Both halves must be
open in the editor.

## Known problems in this alpha {#knownproblems}
<!-- index: known problems -->

- A `.pls` file takes both halves of a package and needs both open; any
  other file takes only the tab in front.
- Right after **Load in PL/SQL Editor**, **Save File** and **Save As** are
  greyed out until you click into the code.
