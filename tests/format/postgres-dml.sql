-- postgres
insert into t (a, b) values (1, 'x'), (2, 'y') on conflict (a) do update set b = excluded.b where t.b <> excluded.b returning *;
insert into t2 select a, b from t where a > 1;
update t set b = s.b, c = default from s where s.a = t.a returning t.a;
delete from t using s where s.a = t.a and s.gone;
merge into t using s on s.a = t.a when matched and s.gone then delete when matched then update set b = s.b when not matched by source then do nothing when not matched then insert (a, b) values (s.a, s.b) returning merge_action(), t.*;
