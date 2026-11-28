select e.empno, e.ename, d.dname from emp e join dept d on d.deptno = e.deptno where e.sal > 1000 and d.loc = :loc order by e.ename;
