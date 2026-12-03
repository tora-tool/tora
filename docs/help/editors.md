# Using editors

The SQL Editor, the PL/SQL Editor and other tools share one kind of text
editor. This page describes what they have in common.

## Colors and font {#colors}
<!-- index: syntax colors; color scheme; dark scheme; font -->

The editor colors SQL as you type: keywords, names, text in quotes,
numbers, comments and bind variables each in their own color. Under
**Preferences > Editor Settings**, **Color scheme** offers **Follow the
desktop** (the default: light or dark as your desktop is), **Light**,
**Dark**, or your own colors.

The same page sets the code font, extra space between lines, whether
matching parentheses are highlighted, and how strongly the line with the
cursor is tinted.

## Editing {#editing}
<!-- index: editing; multiple selections -->

- **Undo**, **Redo**, **Cut**, **Copy** and **Paste** work as usual, from
  the Edit menu, the toolbar or the right-click menu.
- **Ctrl**+drag adds another selection; type to change them all at once.
- **Ctrl+F** opens [Search and replace](searchreplace.html).

## The right-click menu {#menu}
<!-- index: context menu, editor; send to the assistant -->

Besides the commands of the tool (running, describing, explaining, saved
statements) the editor's right-click menu has:

- **Wrap**: wrap long lines at the window's edge, or not.
- **Indent**: lay out the statement anew; see
  [Formatting](worksheet.html#formatting).
- **Send the selection to the assistant** (or **Send this text to the
  assistant**): put the text into the AI Assistant's chat.
- **Undo**, **Redo**, **Cut**, **Copy**, **Paste**, **Select All**.

## Completion and shortcuts {#completion}
<!-- index: completion; abbreviations; TAB replacement -->

**Ctrl+Space** completes names of tables, columns and code; see
[Completion](worksheet.html#completion) in the SQL Editor.

With **Editor shortcuts (TAB replacement)** turned on under Preferences,
Editor Settings, an abbreviation followed by **Tab** is replaced by what it
stands for, for example `se` by `SELECT`, `fr` by `FROM` and `wh` by
`WHERE`. It is off at first.

## Files {#files}
<!-- index: open file; save file -->

**File > Open File** loads a file into the editor in front, **Save File**
and **Save As** write it. The [Directory panel](window.html#panels) lists
the SQL files of a folder: double-click one to open it.
