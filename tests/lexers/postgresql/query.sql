SELECT a::int, b.c, "Quoted Id", count(*) FROM s.t AS x
 WHERE a ~= b AND c <> d OR e <= f -- line
 ORDER BY 1; /* block */ CREATE TABLE t (a varchar(10));
