# PL/SQL Unit Tester

The PL/SQL Unit Tester writes a block that calls a procedure or function
for you to try it, with a variable for every parameter. Open it with
**Utilities > PL/SQL Unit Tester**. It works with Oracle only.

## Using it {#using}
<!-- index: unit test; test a procedure; call block -->

1. Choose a schema; the tree lists its code.
2. Double-click a procedure or function, or choose a package and then one
   of its **Package Members**.
3. TOra writes a block below: a variable for each parameter (and `ret` for
   a function's result), the parameters set to NULL, the call with named
   parameters, and `DBMS_OUTPUT.PUT_LINE` of each value afterwards.

The Unit Tester does not run the block. Fill in the values, copy the block
into a SQL Editor, switch on [output](output.html) and run it.
