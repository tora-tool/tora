-- width 70
insert into emp (empno, ename) values (1, 'A');
insert into emp (empno, ename, job, mgr, hiredate, sal, comm, deptno) values (emp_seq.nextval, :ename, 'CLERK', 7902, sysdate, 800, null, 20) returning empno into :new_id;
insert into bonus select ename, job, sal, comm from emp where comm is not null;
insert /*+ append */ into archive (id, payload) select id, payload from live where created < add_months(sysdate, -12) and status = 'CLOSED';
insert all into a (x) values (1) into b (y) values (2) select * from dual;

update emp set sal = sal * 1.1;
update emp e set e.sal = e.sal * 1.1, e.comm = nvl(e.comm, 0) + 100, (e.job, e.mgr) = (select job, mgr from emp where empno = 7788) where e.deptno = 10 and e.hiredate < date '1982-01-01' returning e.empno, e.sal bulk collect into :ids, :sals;

delete emp;
delete from emp e where e.deptno = 40 or not exists (select null from dept d where d.deptno = e.deptno);

merge into bonus b using (select ename, sal from emp where deptno = 10) e on (b.ename = e.ename) when matched then update set b.sal = e.sal, b.comm = 0 where e.sal > 0 delete where b.sal > 9000 when not matched then insert (b.ename, b.sal) values (e.ename, e.sal) where e.sal > 100;

lock table emp in exclusive mode nowait;
