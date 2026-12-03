-- mysql
insert into t (a, b, c) values (1, 'x', now()), (2, 'y', default) on duplicate key update b = values(b), c = now();
insert into t2 select a, b from t where a > 1;
replace into t set a = 1, b = 2;
update orders o join customers c on c.id = o.cid set o.status = 'closed', o.closed_at = now() where c.blocked = 1 order by o.id limit 5;
delete from t where a = 1 order by id limit 10;
delete t1, t2 from t1 inner join t2 on t1.id = t2.id where t1.x = 0;
with recursive cte (n) as (select 1 union all select n + 1 from cte where n < 5) select * from cte;
create table if not exists shop.orders (id bigint unsigned not null auto_increment, customer_id int not null, total decimal(10,2) default 0.00, note varchar(200) character set utf8mb4 collate utf8mb4_bin, primary key (id), key idx_c (customer_id), constraint fk_c foreign key (customer_id) references customers (id) on delete cascade) engine=InnoDB default charset=utf8mb4;
create or replace view v as select a, b from t where a > 1;
