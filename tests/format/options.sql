-- width 60 indent 2 keywords lower names upper
Select e.EmpNo, e."Mixed Case", Count(*) n, case when e.sal > 1000 and e.comm is not null or e.job = 'CLERK' then 'A value that is long enough to break' else 'b' end grade from Emp e where e.DeptNo in (Select d.deptno From dept d where d.loc = :Loc) group by e.empno, e."Mixed Case";
