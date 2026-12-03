-- Declarations of procedures, functions and methods: Toad puts a space before
-- the parameter list, the modern style does not; calls never have one
create or replace procedure p(a number) is begin q(1); end;
/
create or replace function f(a number) return number is begin return g(a); end;
/
create or replace package k as procedure q(a number); function f(x number) return number; end;
/
create or replace package body k as procedure q(a number) is begin null; end; function f(x number) return number is begin return x; end; end;
/
create or replace type t as object (a number, member procedure m(x number), member function n(x number) return number, constructor function t(a number) return self as result);
/
create or replace type body t as member procedure m(x number) is begin null; end; member function n(x number) return number is begin return x; end; constructor function t(a number) return self as result is begin return; end; end;
/
