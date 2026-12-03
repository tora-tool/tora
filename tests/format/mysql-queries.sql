-- mysql
select distinct a.id, b.name, count(*) as n from orders a join customers b on b.id = a.customer_id left join items i using (order_id) where a.status = 'open' and b.country in ('US','CA') or a.total > 100 group by a.id, b.name having count(*) > 1 order by n desc limit 10;
select `weird name`, "text", @@session.sql_mode, @x := 1, doc->'$.a', doc ->> '$.b' from t where cast(a as char(10)) = convert(b using utf8mb4);
select case when a = 1 then 'one' when a = 2 then 'two' else 'many' end as word from t
union all select 'x' from dual;
with recursive cte (n) as (select 1 union all select n + 1 from cte where n < 5) select * from cte;
select a.id, (select max(x) from t2 where t2.id = a.id) as m, group_concat(distinct b order by b separator ',') from t a where exists (select 1 from t3 where t3.a = a.id) and a.x between 1 and 10 and a.name like 'A%' and a.flag is not null group by a.id with rollup;
select _utf8mb4'text' collate utf8mb4_bin, count(*), substring(c, 1, 3), trim(both 'x' from c), date_add(now(), interval 1 day) from t;
select * from t1 straight_join t2 on t1.a = t2.a for update skip locked;
select a, row_number() over (partition by b order by c) as rn, sum(x) over w from t window w as (order by c);
