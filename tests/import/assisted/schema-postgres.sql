-- The tables the assisted-import fixtures are loaded into, for PostgreSQL.
create table tora_demo_customers (
  customer_id    integer        primary key,
  name           varchar(60)    not null,
  country        varchar(2),
  postal_code    varchar(10),
  customer_since date,
  credit_limit   numeric(10,2),
  active         char(1)        not null default 'Y' check (active in ('Y', 'N')),
  account_id     varchar(18)    unique
);
create table tora_demo_orders (
  order_ref      varchar(12)    primary key,
  customer_id    integer        not null references tora_demo_customers,
  order_date     date           not null,
  quantity       integer,
  unit_price     numeric(10,2),
  amount         numeric(12,2),
  tracking_id    varchar(18),
  notes          varchar(400)
);
