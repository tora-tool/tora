select a.acct_id, p.per_id, n.entity_name
from ci_acct a
join ci_acct_per ap on ap.acct_id = a.acct_id
join ci_per p on p.per_id = ap.per_id
join ci_per_name n on n.per_id = p.per_id
where ap.main_cust_sw = 'Y'