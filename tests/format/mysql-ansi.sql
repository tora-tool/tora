-- mysql ansi_quotes
select "a", `b` from "t" where "b" = 'x' and c || d = 'e'
