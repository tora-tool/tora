# Other common elements

Some windows appear in many tools. They are described here, or on a page
of their own.

## Bind variables {#param}
<!-- index: bind variables -->

Running a statement with bind variables (`:name`) first asks for their
values in the **Define binding variables** window. See
[Getting bind parameters](gettingbindparameters.html).

## Questions {#questions}
<!-- index: questions; confirmation; message boxes -->

A question of TOra's can come up while you are typing, for example when
the assistant wants to run something. So that what you type cannot answer
it, a question that your own key or click did not call for is held back:

- It takes no key and no click until a second after it came up and a second
  after the last key you typed. Its buttons are dim for that time. It is
  given the keyboard when you have stopped typing.
- A button that does something (**Yes**, **Run it**) takes a click, or its
  own key with Alt (the underlined letter). Tab and the space bar never
  reach it, and Return never presses it.
- Return, the space bar and Esc press only the button that leaves things as
  they are (**No**, **Cancel**, **Don't run**).

A window that asks for values (bind variables, substitution variables, a
change from the object menu) is held back in the same way when the
assistant brought it up, and is yours to type into at once when you did.

A question that comes straight from your own key or click takes nothing for
half a second, with its buttons dim, and then answers to the keys as usual,
Return included. One exception: a button after which something is gone for
good (a drop, a truncate, deleted rows, a rollback, an ended session,
discarded text, a file written over) always waits the full second and takes
a click or its own key with Alt, whoever asked.

A question that follows your key or click only later, after the database
has answered, counts as one you did not call for. On macOS buttons have no
keys of their own: there such a button takes a click. A message with a
single button is closed by Return.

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
