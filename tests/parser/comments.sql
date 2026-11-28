select /*+ full(e) */ e.ename -- name
  from emp e /* the table */
 where e.sal > 10 -- rich
