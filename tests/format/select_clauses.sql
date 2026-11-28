-- width 70
select e.empno, e.ename, e.job, d.dname, d.loc from emp e, dept d where e.deptno = d.deptno;

select distinct e.empno, e.ename, e.job, d.dname from emp e join dept d on d.deptno = e.deptno where e.sal > 1000 order by e.ename;

select d.dname, count(*) headcount, sum(e.sal) total, avg(nvl(e.comm, 0)) average_commission from emp e inner join dept d on d.deptno = e.deptno left outer join salgrade s on e.sal between s.losal and s.hisal cross join dual group by d.dname, d.loc having count(*) > 3 and sum(e.sal) > 10000 order by total desc nulls last, 1;

select /*+ full(e) parallel(e, 4) */ e.* from scott.emp e where e.hiredate >= date '2020-01-01' and (e.job = 'CLERK' or e.job = 'ANALYST' and e.sal < 3000 or e.comm is not null) and e.deptno not in (10, 20);

select * from emp order by 1 offset 10 rows fetch next 5 rows only;
select empno from emp where deptno = 10 for update of sal nowait;
