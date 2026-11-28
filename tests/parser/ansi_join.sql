select e.ename, d.dname
  from emp e
  join dept d on d.deptno = e.deptno
  left outer join loc l on l.id = d.loc
 where e.job in ('A', 'B')