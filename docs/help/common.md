# Other common elements

Some windows appear in many tools. They are described here, or on a page
of their own.

## Bind variables {#param}
<!-- index: bind variables -->

Running a statement with bind variables (`:name`) first asks for their
values in the **Define binding variables** window. See
[Getting bind parameters](gettingbindparameters.html).

## Long values {#memo}

The [Memo editor](memoeditor.html) shows and edits a long value, such as a
long text column, in a window of its own.

On Oracle an XMLTYPE column shows the text of its document, written out by
the Oracle client with line breaks and indents, and a JSON or VECTOR column
shows its text; each is read whole. An Oracle client older than 21 is given
a JSON column as a BLOB that holds the text: TOra shows the text all the
same. Such a client cannot tell a BLOB column under an `IS JSON` constraint
from a JSON column, so that one shows its text too; and it is given a VECTOR
as a CLOB, which opens like any other CLOB. A column of an object type or a
collection TOra has no reader for shows the name of its type in braces,
`{SYS.AQ$_AGENT}`, and the rest of the row as usual. A cell never holds
part of a value without saying so: where the end was left out the cell
ends with `{cut: the first ... characters}`.

## Searching {#search}

**Ctrl+F** opens [Search and replace](searchreplace.html) for the editor in
front.
