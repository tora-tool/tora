# Alpha.14 · PostgreSQL display fixes

These items are in scope for alpha.14 across Flow, Modern and System.
Keep statement splitting, execution and editing behavior unchanged.

## SQL Editor

- [x] Highlight both words in `GENERATED ALWAYS AS IDENTITY`, recognize
  `jsonb` as a type and highlight `COMMENT` in `COMMENT ON`. Check lowercase
  and uppercase forms. Preserve quoted names, strings and comments.
- [x] Style each opening and closing `$function$` as one delimiter, including
  both dollar signs. The word inside the tag must not get keyword styling.
  Check `$$`, a custom tag and a differently tagged string inside a function.

The worksheet normally uses QsciSQL for PostgreSQL. Exercise that actual
editor path with a style check at each affected character. Verify that
disabling highlighting still works. Review light and dark appearances.

## Schema Browser → Code → Body

- [x] Place the appended semicolon directly after the closing dollar quote.
  Trim only trailing line endings from each definition returned by
  `pg_get_functiondef` before appending the terminator. Preserve body text
  and the spacing between overloads. Cover both PostgreSQL query variants
  in `src/tools/tobrowsercodewidget.cpp`.
- [x] Correct the nearby “for Compile” comment. PostgreSQL displays definitions
  for inspection and copying. The browser's Compile action is Oracle-only.

## Verification

With the PostgreSQL test login configured, run
`TORA_SMOKE_ONLY=pgdisplay utils/smoke-test.sh postgres build/bin/tora`.
It creates three functions in a temporary schema, compares the displayed
and copied definitions with the server text, and checks the SQL Editor
without executing its sample. The query variant for servers before 11
gets the same line-ending trim but has no live coverage in this check.

The editor keeps its existing 2 MiB limit for the extra coloring pass
that marks binds and dollar tags. The keyword list applies at any size.
The dollar tags use the selected theme's string color, including in the
Schema Browser's Body tab. Desktop appearance still needs human review.

## Regression examples

Use the DDL below as editor text. For the Body tab, check a test function
and an overloaded pair in a dedicated test schema. Verify both the displayed
and copied definitions end in `$function$;` when that is the returned tag.

```sql
CREATE TABLE items (
    id bigint GENERATED ALWAYS AS IDENTITY,
    metadata jsonb
);
COMMENT ON TABLE items IS 'Example items';

CREATE FUNCTION example_label() RETURNS text
LANGUAGE sql AS $function$
    SELECT $label$Example$label$;
$function$;
```
