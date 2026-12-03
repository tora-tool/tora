-- Syntax added by extlibs/plsql-grammar/tora-changes.cmake
alter system flush shared_pool;
alter system set open_cursors = 500 scope = both sid = '*';
alter system kill session '12,345' immediate;
alter system switch logfile;
alter system checkpoint;
alter system set events 'immediate trace name flush_cache';
alter session set ddl_lock_timeout = 30;
alter session set statistics_level = all;
alter session set events '10046 trace name context forever, level 12';
alter package scott.pkg compile body;
declare v varchar2(ora_max_name_len); w raw(c_size * 2 + 3); begin null; end;
create or replace type t as object (a number, member function f(x number default 1) return number deterministic);
create or replace type body t as member function f(x number default 1) return number deterministic is begin return x; end; end;
declare type tt is table of boolean index by varchar2(10); t tt := tt('a' => true, 'b' => false); begin null; end;
