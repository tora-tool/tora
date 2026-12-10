# PL/SQL Profiler

The PL/SQL Profiler runs PL/SQL under Oracle's `DBMS_PROFILER` and shows
how often each line ran and how long it took, to find where code spends its
time. Open it with **Database > Optimize > PL/SQL Profiler**. It works with
Oracle only, and you need the right to execute `DBMS_PROFILER`.

## The profiler tables {#tables}
<!-- index: PLSQL_PROFILER tables; DBMS_PROFILER -->

The profiler stores its results in tables (`PLSQL_PROFILER_RUNS`,
`PLSQL_PROFILER_UNITS`, `PLSQL_PROFILER_DATA` and a sequence). If TOra
cannot find them, it asks whether to create them in your schema. If you
say no, the profiler cannot be used.

## Profiling {#running}
<!-- index: profiling; profile a procedure -->

1. On the **Script** tab, write the PL/SQL to profile, for example a call
   of the procedure: `my_package.my_procedure(42);`
2. Set **Repeat run** (how many times to run it, 5 at first) and a
   **Comment** to recognize the run by.
3. Press **Execute current profiling**.

## Reading the results {#results}

The **Result** tab shows a run, chosen in its list (`run number (owner):
comment [time]`):

- the run's details: owner, comment, total time;
- the program units it ran, with the time spent in each;
- for the unit you choose, its source lines with how often each ran
  (**Count**) and the total, longest and shortest time spent on it.

## Known problems in this alpha {#knownproblems}

The times of the units and of their lines (**Total**, **Max**, **Min**)
are shown in nanoseconds, without formatting; only the run's own total is
shown as a time.
