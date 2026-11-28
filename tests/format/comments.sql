-- A comment before everything
-- on two lines

/* a block comment
   of several lines */
select a, -- behind the first column
       b, /* inline */ c -- behind the last column
  from t -- behind the table
 where x = 1 -- behind a condition
   -- on a line of its own, before AND
   and y = 2
   and z in (1, -- in a list
             2)
   or -- behind OR
      w = 3
; -- behind the semicolon

select 1 from dual; -- one


-- two empty lines above become one
select 2 from dual;
select 3 from dual /* before the semicolon */;
/* the end */
-- really
