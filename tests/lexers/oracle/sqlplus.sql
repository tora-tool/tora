set lines 200
select 1 from dual
/
SET serveroutput on
update t set a = 1 where set(b) is not null;
  show errors
column x format a10
exit
exit when done;
exit;
@@script.sql
@other
execute proc(1)
exec proc(1)
select level from dual connect by level < 3;
connect scott/tiger
prompt hello
select prompt, host, list from t
 desc emp
define x = 1
var n number
