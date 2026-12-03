select a.account_id, p.person_id, n.entity_name
from accounts a
join account_people ap on ap.account_id = a.account_id
join people p on p.person_id = ap.person_id
join person_names n on n.person_id = p.person_id
where ap.main_holder = 'Y'