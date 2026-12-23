# Storage Manager

**Database > Administer > Storage Manager** shows the tablespaces and data
files of the database, how full they are, and what is stored where. It
works with Oracle only and needs DBA rights.

## What it shows {#view}
<!-- index: tablespaces; data files; free space; extents -->

The tree lists the tablespaces, with their data files under them, and how
much space each has and uses. The **Used/Free** bar is of the size
allocated now; **Autoextend** tells how far the files may still grow.
**Show extent view** adds, below, the objects
of the chosen tablespace or file and a map of their extents. **Show
tablespaces or just datafiles** switches between the two lists. **Refresh**
(F5) reads it all again.

## Changing storage {#changes}
<!-- index: tablespace online; read only; add datafile -->

These buttons run `ALTER TABLESPACE` **at once, without asking**:

- **Take tablespace online**; **Set tablespace default to logging** or
  **no logging**; **Allow read write access** or **Set tablespace to read
  only**; **Coalesce tablespace**.

**Take tablespace offline** asks how (**Normal** or **Temporary**).
**Move datafile** asks for the new file name and renames the file.

The buttons are enabled according to the tablespace's state.

**Create new tablespace**, **Modify tablespace**, **Add datafile to
tablespace** and **Modify file** open a window with the details to fill in,
with a button to see the SQL before you press **Ok**.

**Drop tablespace** offers to drop it even if it holds objects, to delete
its data files too, and to drop foreign keys of other tables that point
into it. Before it runs, TOra shows the statement and asks once more.

The settings of the Storage Manager under Preferences are labeled wrongly
in this version.
