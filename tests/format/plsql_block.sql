-- width 78
declare
  cursor c_acct(p_min number) is select account_id, bal from accounts where bal > p_min order by account_id;
  v_count pls_integer := 0; v_name varchar2(100);
  e_too_many exception;

  -- a local procedure
  procedure show(p_text in varchar2, p_level in number default 1) is begin dbms_output.put_line(lpad(' ', p_level) || p_text); end show;
  function cnt return number is n number; begin select count(*) into n from accounts; return n; exception when no_data_found then return 0; end;
begin
  for r in c_acct(100) loop
    v_count := v_count + 1;
    if r.bal > 1000 and v_count < 10 then show('big ' || r.account_id, 2); elsif r.bal > 500 then show('medium'); else null; end if;
  end loop;

  while v_count > 0 loop v_count := v_count - 1; exit when v_count = 5; end loop;
  case v_count when 0 then show('none'); when 1 then show('one'); else show('many'); end case;
  update accounts set bal = 0 where account_id = :id returning bal into v_count;
  forall i in 1..10 insert into t values (i);
  execute immediate 'truncate table t';
  begin select name into v_name from dual; exception when no_data_found then v_name := null; when others then raise; end;
  if v_count > 100 then raise e_too_many; end if;
exception
  when e_too_many or too_many_rows then show('too many'); rollback;
  when others then raise_application_error(-20001, 'failed: ' || sqlerrm);
end;
/
