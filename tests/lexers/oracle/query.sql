select e.ename, d.dname, count(*) cnt
  from emp e join dept d on d.deptno = e.deptno
 where e.sal >= :min_sal and e.job in ('CLERK', 'it''s')
   and e.hiredate > to_date('2020-01-01', 'YYYY-MM-DD')
 group by e.ename, d.dname -- trailing comment
 order by 1 desc;
