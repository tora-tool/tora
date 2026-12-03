# Extending TOra

TOra is built from tools: each one is a class that registers itself, and
TOra puts it in the menus, the toolbar and Preferences. This page is for
developers who want to add one.

## A new tool {#tool}
<!-- index: toTool; new tool; developing TOra -->

1. Write a class derived from `toTool` (`src/core/totool.h`), constructed
   as `toTool(priority, "Name")`. The priority orders the menus and the
   pages of Preferences.
2. Override `menuItem()` (the menu text; no menu entry without it),
   `toolWindow(parent, connection)`, which returns the tool's widget, and
   `closeWindow(connection)`. Optionally: `canHandle(connection)` (by
   default Oracle only), `iconName()`, `configurationTab()` for a page in
   Preferences, and `needsDiagnosticsPack()`.
3. Declare one instance of the class at file scope,
   `static toFooTool FooTool;`: that registers it.
4. The tool's widget derives from `toToolWidget(tool, "page.html", parent,
   connection)`, where `page.html` is its page in this manual. Result
   widgets inside it (`toResult` and its kin) use its connection.
5. Add the `.cpp`, `.h` and `.ui` files to the lists in `src/sources.cmake`.
6. Give it an icon: `src/icons/classic/<name>.svg`, listed in
   `src/icons.qrc`; see `src/icons/classic/README.md`.

A Preferences page is a widget that also derives from
`toSettingTab("page.html#anchor")`; widgets named after an option are read
and saved by themselves.

## This manual {#manual}
<!-- index: manual, writing; help pages -->

The manual's pages are Markdown files in `docs/help`, listed in
`docs/help/contents.txt`; `utils/help/md2help.py` makes the HTML pages in
`src/help`. It also checks that every page and section the code opens
for F1 exists. A new page is also listed in `src/tora.qrc`.

The code's documentation can be generated with Doxygen from
`doc/devel/Doxyfile.in`.
