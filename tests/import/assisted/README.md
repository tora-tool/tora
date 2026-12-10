# Fixtures of the assisted import

Customers and orders as people really keep them: deliberately messy.
They are the test data of the assisted import (`docs/ASSISTED-IMPORT-PLAN.md`,
`docs/RECIPE-FORMAT.md`) and its demonstration. Every name is made up.

| File | What |
|---|---|
| `customers.xlsx` | 40 customers under two title rows; a second sheet of notes |
| `orders.xlsx` | 297 order rows of 2026 under a title row, with a subtotal row after every month, some blank rows and a total line |
| `orders-west.csv` | 40 more orders as a branch exports them: semicolons, a byte order mark, European numbers and dates, other column names in another order |
| `expected.json` | The truth: what was planted, in which rows |
| `schema-*.sql` | The two tables they are loaded into, for each database |
| `make.py` | Makes all of the above again (needs openpyxl). The files are committed; tests do not run it |

## What is planted

**Customers**

- names with spaces at the end, a no-break space, a zero-width space;
- two customers that are probably one (`Harbor Tools Inc`, `Harbour Tools
  Inc.`): to be reported, never merged without the user;
- postal codes Excel made numbers of, three of which lost their leading
  zero;
- "Since": real date cells, texts as `DD.MM.YYYY`, texts as `MM/DD/YYYY`
  (one of which reads as day/month too), one empty;
- credit limits as numbers, as `$12,500.00`, `N/A`, `TBD`, `(500)` and one
  `#N/A` error cell;
- "Active" as `Y`, `N`, `yes`, `no `, `Yes`, a real boolean, 1;
- three account IDs that were numbers in Excel and are cut to 15 digits:
  not recoverable.

**Orders**

- dates as `YYYYMMDD` text (240 rows), as `MMDDYYYY` text (50, of which 19
  also read as `DDMMYYYY`), as real date cells (5), and two that cannot be
  read;
- columns in another order than the table's, under other names;
- the customer by name, not by number: with no-break spaces, in capitals,
  with a space at the end, one customer written two ways (`Jon Smith Ltd`
  for `Smith, Jon Ltd`), and one that is not in the customers file at all;
- a row pasted twice, and an order reference used twice with different
  amounts;
- quantities of `N/A` and `-`, prices as `$1,234.50`, returns as
  `(123.00)`;
- three tracking IDs cut by Excel, five empty;
- notes with line breaks inside the cell;
- the total line equals the sum of the order rows, so a load can be
  checked against it.

**Orders, west branch**

- the heading line repeated in the middle, empty lines at the end;
- `1.234,50` numbers, `DD/MM/YYYY` dates;
- two client names in quotes with a semicolon inside.
