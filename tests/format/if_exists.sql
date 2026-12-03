-- IF [NOT] EXISTS (23ai), added by extlibs/plsql-grammar/tora-changes.cmake
drop table if exists t;
drop sequence if exists s;
drop package body if exists scott.p;
create table if not exists t (a number);
create or replace procedure if not exists p is begin null; end;
create index if not exists i on t(a);
create view if not exists v as select 1 x from dual;
create public synonym if not exists s for t;
drop view if exists v;
drop index if exists i;
drop user if exists u cascade;
drop synonym if exists s;
drop type if exists t force;
drop procedure if exists p;
drop function if exists f;
drop trigger if exists tr;
drop materialized view if exists mv;
create user if not exists u identified by x;
create or replace synonym if not exists s for t;
create or replace package if not exists p is procedure x; end;
/
create or replace function if not exists f return number is begin return 1; end;
/
create or replace trigger if not exists tr before insert on t begin null; end;
/
create or replace type if not exists ty as object (a number);
/
