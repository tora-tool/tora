select a.acct_id, p.per_id, n.entity_name
from ci_acct a, ci_acct_per ap, ci_per p, ci_per_name n
where ap.acct_id = a.acct_id and p.per_id = ap.per_id and n.per_id = p.per_id and ap.main_cust_sw = 'Y'