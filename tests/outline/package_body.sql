create or replace package body billing_util as

  type t_ids is table of number index by pls_integer;
  subtype t_code is varchar2(30);

  e_no_account exception;
  pragma exception_init(e_no_account, -20001);

  cursor c_open(p_acct varchar2) is
    select bill_id from bills where account_id = p_acct and status = 'OPEN';

  -- forward declaration
  function total(p_acct varchar2) return number;

  procedure log(p_text varchar2) is
    pragma autonomous_transaction;
  begin
    insert into bill_log (logged, text) values (sysdate, p_text);
    commit;
  end log;

  procedure close_bill(p_bill number) is
  begin
    update bills set status = 'CLOSED' where bill_id = p_bill;
  end;

  -- overload
  procedure close_bill(p_bill number, p_reason varchar2) is
    procedure note is
    begin
      log('closing ' || p_bill || ': ' || p_reason);
    end note;
  begin
    note;
    close_bill(p_bill);
  end;

  function total(p_acct varchar2) return number is
    cursor c_sum is select sum(amount) from bills where account_id = p_acct;
    l_total number;
    function rounded(p_value number) return number is
    begin
      return round(p_value, 2);
    end;
  begin
    open c_sum;
    fetch c_sum into l_total;
    close c_sum;
    if l_total is null then
      raise e_no_account;
    end if;
    return rounded(l_total);
  exception
    when e_no_account then
      log('no account ' || p_acct);
      return 0;
  end total;

begin
  log('initialized');
end billing_util;
