select a.account_id, p.person_id, n.entity_name
from accounts a, account_people ap, people p, person_names n
where ap.account_id = a.account_id and p.person_id = ap.person_id and n.person_id = p.person_id and ap.main_holder = 'Y'