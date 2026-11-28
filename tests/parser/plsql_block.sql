declare
  v number := 0;
  cursor c is select ename from emp e where e.deptno = 10;
  e_bad exception;
  type t_tab is table of number;
  procedure p(a number) is begin null; end;
  function f return number is begin return 1; end;
begin
  for r in c loop
    v := v + 1;
  end loop;
end;
