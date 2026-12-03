-- An object type body: its methods laid out as the members of a package body
create or replace type body money as
  constructor function money(amount number) return self as result is begin self.amount := amount; self.currency := 'USD'; return; end;
  member function plus(other money) return money deterministic is total number; begin total := amount + other.amount; return money(total); end plus;
  member procedure show is begin dbms_output.put_line(amount); end;
  map member function value return number is begin return amount; end;
  static function zero return money is begin return money(0); end;
end;
/
