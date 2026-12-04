-- postgres
-- a minus after a keyword that is a value subtracts: it is no sign
select current_date - interval '10 years', current_timestamp + interval '1 hour', case when a then 1 end - 2, -b, a * -1 from t;
