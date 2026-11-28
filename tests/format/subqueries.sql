-- width 70
with high as (select deptno, max(sal) top from emp group by deptno), low as (select deptno, min(sal) bottom from emp group by deptno) select d.dname, h.top, l.bottom from dept d join high h on h.deptno = d.deptno join low l on l.deptno = d.deptno;

select ename from emp where deptno in (select deptno from dept where loc = 'DALLAS') and exists (select null from bonus b where b.ename = emp.ename and b.amount > 0) and sal > (select avg(sal) from emp);

select v.deptno, v.total from (select deptno, sum(sal) total from emp group by deptno) v where v.total > 5000;

select empno, (select dname from dept d where d.deptno = e.deptno) dname from emp e;

select ename from emp where deptno = 10 union all select ename from emp where deptno = 20 minus select ename from retired intersect (select ename from emp where job = 'CLERK') order by 1;

select level, lpad(' ', 2 * level) || ename tree, sys_connect_by_path(ename, '/') path from emp start with mgr is null connect by nocycle prior empno = mgr and level < 5 order siblings by ename;
