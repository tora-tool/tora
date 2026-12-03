declare
  cursor c_acct is select account_id from accounts;
  procedure show(p_id varchar2) is
  begin
    dbms_output.put_line(p_id);
  end;
  function cnt return number is
    n number;
  begin
    select count(*) into n from accounts;
    return n;
  end;
begin
  for r in c_acct loop
    show(r.account_id);
  end loop;
end;
