-- mysql
create procedure shop.close_orders(in p_days int, out p_count int)
begin
declare done int default false; declare v_id bigint;
declare cur cursor for select id from orders where created_at < now() - interval p_days day;
declare continue handler for not found set done = true;
set p_count = 0;
open cur;
read_loop: loop
fetch cur into v_id;
if done then leave read_loop; end if;
-- close it
update orders set status = 'closed' where id = v_id;
set p_count = p_count + 1;
end loop;
close cur;
if p_count > 100 then select 'many'; elseif p_count > 0 then select 'some'; else select 'none'; end if;
case p_count when 0 then set @x = 'zero'; else set @x = 'more'; end case;
while p_count > 0 do set p_count = p_count - 1; end while;
end;
create function f(a int) returns int deterministic return a * 2;
create trigger trg before insert on orders for each row begin set new.created_at = now(); end;
create event ev on schedule every 1 day do delete from log where at < now() - interval 30 day;
/* block
   comment */
select 1; # pound comment
