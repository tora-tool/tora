-- width 78
create or replace package acct_api authid current_user as
  -- public types
  type t_ids is table of number index by pls_integer;
  subtype t_name is varchar2(100);
  c_max constant pls_integer := 100;
  e_missing exception; pragma exception_init(e_missing, -20001);

  procedure close_account(p_acct_id in accounts.account_id%type, p_reason in varchar2 default null, p_force in boolean default false);
  function balance(p_acct_id in number) return number deterministic;
end acct_api;
/
create or replace package body acct_api as
  g_calls pls_integer := 0;

  function balance(p_acct_id in number) return number deterministic is
    v_bal number;
  begin
    select sum(ft.amount) into v_bal from transactions ft join agreements sa on sa.agreement_id = ft.agreement_id where sa.account_id = p_acct_id and ft.frozen = 'Y';
    return nvl(v_bal, 0);
  end balance;

  procedure close_account(p_acct_id in accounts.account_id%type, p_reason in varchar2 default null, p_force in boolean default false) is
    type t_rec is record (id number, name varchar2(30));
    r t_rec;
  begin
    g_calls := g_calls + 1;
    if not p_force and balance(p_acct_id) <> 0 then raise_application_error(-20002, 'balance is not zero'); end if;
    for i in reverse 1 .. 3 loop <<inner>> for j in 1..2 loop continue inner when j = 1; end loop; end loop;
    open c for select 1 from dual; fetch c into r; close c;
    x := case when a > 1 then 'big' else 'small' end;
    some_pkg.do_something(p_first => 1, p_second => 'a long string value to make this break', p_third => sysdate);
  end close_account;
begin
  g_calls := 0;
end acct_api;
/
create or replace trigger acct_biu before insert or update of bal on accounts for each row when (new.bal < 0)
declare v number;
begin
  if inserting then :new.created := sysdate; end if;
end;
/
