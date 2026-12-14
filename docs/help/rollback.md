# Rollback Segments

The Rollback Segments tool managed rollback segments: the storage for undo
in databases that do not use automatic undo management. Current databases
manage undo themselves, and the tool is not offered in this version of TOra:
it has no entry on the menus and no page in Preferences.

<!-- index: rollback segments; undo -->

To look at undo, query `V$UNDOSTAT` and `DBA_UNDO_EXTENTS` in a SQL
Editor.

## Options {#options}

The tool's page in Preferences is not shown while the tool is not offered.
