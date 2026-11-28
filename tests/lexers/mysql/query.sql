SELECT a.b, `quoted``id`, COUNT(*), CONCAT(a, 'x'), NOW() FROM db.t a
 WHERE a.c <=> NULL AND d != 1 OR e DIV 2 = f MOD 3 && g || h
 ORDER BY 1 DESC LIMIT 10; # hash comment
-- dash comment
/* block */ INSERT INTO t VALUES (1, 'a');
