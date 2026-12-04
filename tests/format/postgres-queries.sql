-- postgres
select e.employee_id, e.first_name || ' ' || e.last_name as name, d.department_name, count(*) over (partition by d.department_id) as colleagues from employees e join departments d on d.department_id = e.department_id left join jobs j using (job_id) where e.salary > 1000 and (e.commission_pct is null or e.hire_date >= date '2020-01-01') order by 2 desc nulls last limit 10 offset 5;
select distinct on (a) a, b::text, c->>'key' as k, d @> '{"x": 1}'::jsonb, $1, -1, (array[1, 2])[1], (r).f from t where a = any($2) for update skip locked;
with recursive tree (id, parent, depth) as (select id, parent, 1 from nodes where parent is null union all select n.id, n.parent, t.depth + 1 from nodes n join tree t on n.parent = t.id) select * from tree;
select case when a > 0 then 'positive' when a < 0 then 'negative' else 'zero' end as sign, case b when 1 then 'one' else 'other' end from t;
select a from t1 union select a from t2 except select a from t3 intersect select a from t4;
values (1, 'one'), (2, 'two');
explain (analyze, costs off) select * from t where a = 1;
select "Mixed Case", MixedCase, café, u&"d\0061t\+000061" from "Some Table";
