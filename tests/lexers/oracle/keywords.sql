SELECT Sysdate, NVL(a, b), substr(c, 1), SelectX, selected, with_x FROM t WHERE a IS NULL AND call = 1;
merge into t using s on (1=1) when matched then update set a = 1;
grant select on t to u; truncate table t; comment on table t is 'x';
commit; rollback to sp; savepoint sp; lock table t in exclusive mode; delete from t;
