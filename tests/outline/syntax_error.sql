declare
  cursor c_first is select 1 from dual;
  procedure before_error is
  begin
    null;
  end;
  procedure broken(p_text varchar2 character set any_cs) is
  begin
    null;
  end;
  function after_error return number is
  begin
    return 1;
  end;
begin
  null;
end;
