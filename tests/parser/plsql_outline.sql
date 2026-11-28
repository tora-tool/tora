declare
  cursor c_acct is select acct_id from ci_acct;
  procedure show(p_id varchar2) is
  begin
    dbms_output.put_line(p_id);
  end;
  function cnt return number is
    n number;
  begin
    select count(*) into n from ci_acct;
    return n;
  end;
begin
  for r in c_acct loop
    show(r.acct_id);
  end loop;
end;
