create or replace package body pkg is
  procedure p is begin null; end p;
  function f(a number) return number is begin return a; end f;
end pkg;
