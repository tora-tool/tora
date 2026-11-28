select e.ename, (select max(x.sal) from emp x where x.deptno = e.deptno) mx
  from emp e, (select deptno from dept where loc = 'X') d
 where e.deptno = d.deptno and e.job in (select job from jobs j where j.active = 1)
   and exists (select 1 from dual)