-- postgres
create table if not exists t (id bigint generated always as identity primary key, name varchar(40) not null, price numeric(10,2) check (price >= 0), created timestamptz(3) default now(), tags text[], constraint t_name unique (name)) partition by range (created);
create or replace view v as select a, b from t where a > 0 with check option;
create or replace function add(a integer, b integer default 1) returns integer language sql immutable strict as $$ select a + b $$;
create function trg() returns trigger language plpgsql as $body$
begin
  new.updated := now();   -- kept as written
  return new;
end;
$body$;
do $$ begin raise notice 'hi'; end $$;
create index concurrently t_lower on t using btree (lower(name), created desc) where name is not null;
alter table t add column note text, alter column name set not null;
comment on table t is 'A table';
