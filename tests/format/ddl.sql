-- width 78
create table scott.emp (empno number(4) not null, ename varchar2(10 char) default 'x', hiredate date, sal number(7,2) check (sal > 0), deptno number(2) constraint emp_dept_fk references dept (deptno) on delete cascade, constraint emp_pk primary key (empno) using index tablespace users, constraint emp_uk unique (ename, hiredate)) tablespace users pctfree 10 nologging partition by range (empno) (partition p1 values less than (100), partition p2 values less than (maxvalue));
create global temporary table tt (a number) on commit delete rows;
create table c as select * from emp;
create unique index emp_i1 on emp (ename, upper(job)) tablespace users online;
create or replace force view v_emp (id, name) as select empno, ename from emp where deptno = 10 with read only;
create or replace view v_long as select e.empno, e.ename, d.dname, d.loc from emp e join dept d on d.deptno = e.deptno where e.sal > 1000;
alter table emp add (comm number(7,2), bonus number default 0 not null);
alter table emp modify ename varchar2(20);
grant select, insert, update on emp to scott, hr with grant option;
comment on column emp.ename is 'the name';
drop table emp cascade constraints purge;
create sequence s start with 1 increment by 1 nocache;
create or replace synonym e for scott.emp;
truncate table t;
