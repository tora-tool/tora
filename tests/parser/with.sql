with dept_tot as (select deptno, sum(sal) tot from emp group by deptno)
select e.ename, t.tot from emp e join dept_tot t on t.deptno = e.deptno