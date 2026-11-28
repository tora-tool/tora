-- width 70
select case when sal > 3000 then 'high' when sal > 1000 then 'middle' else 'low' end band, case job when 'CLERK' then 1 else 2 end, decode(deptno, 10, 'ten', 20, 'twenty', 'other') from emp;

select case when e.sal > 3000 and e.comm is not null then 'high earner with a commission' when e.sal > 1000 then 'middle of the range' else 'low' end as salary_band from emp e;

select -1, +2, a - -b, 2 * -x, -(a + b), 1.5e3, .5, 3., a||b || 'c', mod(a, 2), a ** 2 from t where a != b and c <> d and e ^= f and g <= h and i >= j;

select t."Mixed Case", t.name, t.type, t.date_created, "TABLE".id, scott.emp.ename, e.sal@remote, emp.rowid, t.x(+) from "My Table" t, emp@remote e where t.id (+) = e.id and :bind1 = :b2 and e.c = :1;

select to_char(sysdate, 'YYYY-MM-DD'), substr(ename, 1, 3), count(distinct job), cast(sal as number(10,2)), extract(year from hiredate), trim(both 'x' from name), q'[it's]', n'text', timestamp '2020-01-01 00:00:00', interval '1' day from emp;

select deptno, sum(sal) over (partition by deptno order by hiredate rows between unbounded preceding and current row) running, row_number() over (order by sal desc) rn, listagg(ename, ', ') within group (order by ename) names, dbms_random.value(low => 1, high => 10) from emp;

select some_package.some_function(first_argument_name => 'a fairly long value', second_argument_name => another_function(1, 2, 3), third => 4) + another_package.other_function(x) * 100 from dual;

select ename from emp where empno in (7369, 7499, 7521, 7566, 7654, 7698, 7782, 7788, 7839, 7844, 7876, 7900, 7902, 7934, 8000, 8001) or ename in ('SMITH', 'ALLEN', nvl(:name, 'WARD'));

select 'a string
over two lines' s, x from t;
