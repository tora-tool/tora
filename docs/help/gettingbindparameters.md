# Getting bind parameters

A statement can hold bind variables, names starting with a colon:

```
select * from employees where department_id = :dept
```

When you run such a statement in the SQL Editor, TOra asks for their
values first, in the **Define binding variables** window.

## The window {#window}
<!-- index: bind variables; Define binding variables -->

Each variable has a row, in the order the statement first uses them:

- its name;
- a field for its value, whose list holds the values you gave it before;
- **NULL**, to bind no value;
- **Edit**, to write a long value in the [Memo editor](memoeditor.html).

**OK** runs the statement with these values; **Cancel** does not run it.
TOra remembers the values per variable name until it ends, so the next
statement using `:dept` offers the value you gave last.

## Types {#types}
<!-- index: bind variable types -->

Values are bound as text and converted by Oracle where the statement needs
a number or a date, the way Oracle converts a literal in quotes. To give a
variable a type, write it after the name in angle brackets, for example
`:id<int>`; TOra knows `int`, `number`, `float`, `double`, `date`,
`char`, `varchar`, `clob` and `blob`.

Bind variables are asked for when you run single statements: queries and
INSERT, UPDATE, DELETE and MERGE. They are not asked for in PL/SQL blocks
or in a script run with Run Script.
