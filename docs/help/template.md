# Templates

**Utilities > Project Manager** shows or hides two panels of ready-made
text: **Template** on the left, a tree of entries, and **Template result**
at the bottom, which shows the entry you choose.

## The template tree {#tree}
<!-- index: templates; optimizer hints; Log4PL/SQL; SQL Dictionary -->

The tree holds:

- **Optimizer Hints**: Oracle's hints, each with what it does.
- **PL/SQL Functions**: Oracle's built-in functions, with descriptions.
- **Log4PL/SQL**: the calls of the Log4PL/SQL logging package.
- **SQL Dictionary**: the queries TOra uses to read the database, shown for
  the current connection (see [SQL Dictionary Editor](sqledit.html)).
- your own template files, added in Preferences.

Choose an entry to see its text in **Template result**; copy it from there
into an editor.

## Your own templates {#setup}
<!-- index: template files -->

Under **Preferences > Project Manager** you list template files, each with
the **Root** under which it appears in the tree. **Add File** adds one;
**Remove File** takes it out of the list; **Edit File** opens it in the
template editor.

![Preferences, Project Manager](images/preferences-project_manager.png)

## The template editor {#editor}

The template editor shows a file's entries in a tree. For each entry you
set a **Name** (a `:` in the name makes a level of the tree, as in
`Hints:Joins:USE_HASH`) and a **Description**, which may be HTML.
**Preview** shows the description as it will look. **Add** and **Remove**
add and delete entries; **Ok** saves the file.
