create or replace package body pkg is
  procedure p(a in number) is
    type t is table of number;
    cursor c is select 1 from dual;
  begin
    for i in 1..10 loop
      if a > i then
        null;
      elsif a = i then exit when a > 5;
      end if;
      case a when 1 then null; else null; end case;
    end loop;
    execute immediate 'select 1 from dual';
  exception when others then raise;
  end p;
  function f return number as begin return 1; end;
begin
  null;
end pkg;
/
