create or replace package body billing as
  g_count number := 0;
  e_missing exception;
  type t_ids is table of varchar2(10);
  cursor c_open(p_div varchar2) is select account_id from accounts where division = p_div;

  procedure log_it(p_msg in varchar2) is
  begin
    dbms_output.put_line(p_msg);
  end log_it;

  function total(p_acct in varchar2) return number is
    v_total number;
  begin
    select sum(amount) into v_total from transactions where agreement_id = p_acct;
    return v_total;
  exception
    when no_data_found then
      raise e_missing;
  end total;

begin
  g_count := 1;
end billing;
