# SQL Output

PL/SQL writes text with `DBMS_OUTPUT.PUT_LINE`. The SQL Editor shows it in
its **Output** tab.

## Showing output {#enable}
<!-- index: DBMS_OUTPUT; output; PUT_LINE -->

1. Press **Enable output** on the SQL Editor's toolbar. TOra keeps the
   editor on one database session and switches `DBMS_OUTPUT` on for it.
2. Run your PL/SQL. The SQL Editor switches to the **Output** tab.
3. The output appears when TOra next reads it: every 10 seconds, or at
   once with **Poll for output now**.

The Output tab's own toolbar has **Poll for output now**, **Clear output**
(Ctrl+Backspace) and a **Refresh** list to read output more or less often,
or never by itself.

```
begin
  for e in (select last_name from employees where department_id = 60) loop
    dbms_output.put_line(e.last_name);
  end loop;
end;
```
