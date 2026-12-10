#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Mark Williams
#
# As a special exception, you have permission to link this program with the
# Oracle Client libraries and distribute executables, as long as you follow
# the requirements of the GNU GPL in regard to all of the software in the
# executable aside from Oracle client libraries.
"""Makes the fixture set of the assisted import: deliberately messy
customers and orders, and expected.json, which says exactly what was
planted where. Run it in this folder; it needs openpyxl. The files it
writes are committed, so the tests do not need Python.

    python3 make.py

Every name in it is made up."""

import datetime
import json
import random
from collections import Counter, OrderedDict

from openpyxl import Workbook
from openpyxl.cell.cell import TYPE_ERROR

R = random.Random(20261210)
NBSP = " "
ZWSP = "​"
FIXED = datetime.datetime(2026, 11, 30, 12, 0, 0)

FIRST = ["Alder", "Birch", "Cedar", "Dune", "Ember", "Fjord", "Garnet", "Harbor", "Iris", "Juniper", "Kestrel", "Larch",
         "Marlow", "Nettle", "Orchard", "Pine", "Quarry", "Rowan", "Sable", "Thistle", "Umber", "Vale", "Wren", "Yarrow"]
SECOND = ["Supply", "Tools", "Trading", "Foods", "Freight", "Works", "Paper", "Glass", "Textiles", "Marine"]
FORM = ["Ltd", "Inc", "& Co", "GmbH", "LLC", "S.A."]
COUNTRIES = ["US", "US", "US", "US", "DE", "FR", "GB", "CA", "NL"]


def note(expected, key, value):
    expected[key] = value


# ------------------------------------------------------------- customers

def customers():
    expected = OrderedDict()
    rows = []          # dicts of the clean truth
    used = set()
    number = 1001
    while len(rows) < 38:
        name = "%s %s %s" % (R.choice(FIRST), R.choice(SECOND), R.choice(FORM))
        if name in used or name.startswith("Harbor Tools"):
            continue
        used.add(name)
        country = R.choice(COUNTRIES)
        if country == "US":
            postal = "%05d" % R.randint(10000, 99499)
        elif country == "DE" or country == "FR":
            postal = "%05d" % R.randint(10000, 97999)
        elif country == "NL":
            postal = "%d %s" % (R.randint(1000, 9999), "".join(R.choice("ABCDEFGHJK") for _ in range(2)))
        elif country == "CA":
            postal = "K1A 0B%d" % R.randint(1, 9)
        else:
            postal = "SW%d %dAA" % (R.randint(1, 19), R.randint(1, 9))
        since = datetime.date(2015, 1, 1) + datetime.timedelta(days=R.randint(0, 4000))
        rows.append(dict(no=number, name=name, country=country, postal=postal, since=since,
                         limit=R.choice([2500, 5000, 7500, 12500, 20000, 50000]),
                         active=R.random() < 0.85, account="%018d" % R.randint(10**17, 10**18 - 1)))
        number += 1
    # the customer the orders name in two ways
    rows[6]["name"] = "Smith, Jon Ltd"
    # a near-duplicate pair: two customers that are probably one. Never to be merged without the user.
    rows[11]["name"] = "Harbor Tools Inc"
    rows.append(dict(rows[11], no=number, name="Harbour Tools Inc.", account="%018d" % R.randint(10**17, 10**18 - 1)))
    number += 1
    rows.append(dict(no=number, name="Zephyr Marine Ltd", country="US", postal="02134", since=datetime.date(2024, 3, 4),
                     limit=5000, active=True, account="%018d" % R.randint(10**17, 10**18 - 1)))
    # US postal codes that begin with 0: three of them lose it below
    for i in (2, 17, 29):
        rows[i]["country"] = "US"
        rows[i]["postal"] = "0%04d" % R.randint(1001, 8999)

    book = Workbook()
    sheet = book.active
    sheet.title = "Customers"
    sheet["A1"] = "Customer master list"
    sheet["A2"] = "Exported 2026-11-30 by sales operations. Internal use."
    HEAD = 4
    headings = ["Cust No", "Customer Name", "Country", "Postal Code", "Since", "Credit Limit", "Active", "Account ID"]
    for c, h in enumerate(headings, 1):
        sheet.cell(HEAD, c, h)
    planted = OrderedDict((k, []) for k in (
        "name_trailing_spaces", "name_nbsp", "name_zero_width", "postal_lost_leading_zero",
        "since_text_dd_mm_yyyy_dots", "since_text_mm_dd_yyyy_slashes", "since_ambiguous_day_month", "since_empty",
        "limit_currency_text", "limit_empty_words", "limit_parentheses", "limit_error_cell",
        "active_variants", "account_id_cut_by_excel"))
    active_forms = Counter()
    for i, row in enumerate(rows):
        r = HEAD + 1 + i
        sheet.cell(r, 1, row["no"])
        name = row["name"]
        if i in (3, 14, 22):
            name += "  "
            planted["name_trailing_spaces"].append(r)
        if i in (5, 19):
            name = name.replace(" ", NBSP, 1)
            planted["name_nbsp"].append(r)
        if i == 26:
            name = name[:3] + ZWSP + name[3:]
            planted["name_zero_width"].append(r)
        sheet.cell(r, 2, name)
        sheet.cell(r, 3, row["country"])
        # postal codes: Excel made numbers of the ones that are all digits, and three lost their zero
        if i in (2, 17, 29):
            sheet.cell(r, 4, int(row["postal"]))
            planted["postal_lost_leading_zero"].append(r)
        elif row["postal"].isdigit() and not row["postal"].startswith("0"):
            sheet.cell(r, 4, int(row["postal"]))
        else:
            sheet.cell(r, 4, row["postal"])
        # since: mostly real dates
        d = row["since"]
        if i in (1, 8, 15, 20, 27, 33):
            sheet.cell(r, 5, d.strftime("%d.%m.%Y"))
            planted["since_text_dd_mm_yyyy_dots"].append(r)
        elif i in (4, 12):
            d = d.replace(day=R.randint(13, 28))
            row["since"] = d
            sheet.cell(r, 5, d.strftime("%m/%d/%Y"))
            planted["since_text_mm_dd_yyyy_slashes"].append(r)
        elif i == 39:
            # 03/04/2024: March 4 as the two rows above write it, but it reads as 3 April too
            sheet.cell(r, 5, d.strftime("%m/%d/%Y"))
            planted["since_text_mm_dd_yyyy_slashes"].append(r)
            planted["since_ambiguous_day_month"].append(r)
        elif i == 24:
            row["since"] = None
            planted["since_empty"].append(r)
        else:
            cell = sheet.cell(r, 5, d)
            cell.number_format = "yyyy-mm-dd"
        # credit limit
        if i in (0, 9, 18, 30):
            sheet.cell(r, 6, "${:,.2f}".format(row["limit"]))
            planted["limit_currency_text"].append(r)
        elif i in (7, 21):
            sheet.cell(r, 6, "N/A")
            row["limit"] = None
            planted["limit_empty_words"].append(r)
        elif i == 31:
            sheet.cell(r, 6, "TBD")
            row["limit"] = None
            planted["limit_empty_words"].append(r)
        elif i == 16:
            sheet.cell(r, 6, "(500)")
            row["limit"] = -500
            planted["limit_parentheses"].append(r)
        elif i == 35:
            cell = sheet.cell(r, 6, "#N/A")
            cell.data_type = TYPE_ERROR
            row["limit"] = None
            planted["limit_error_cell"].append(r)
        else:
            sheet.cell(r, 6, row["limit"])
        # active
        yes = row["active"]
        form = ("Y" if yes else "N") if i % 5 else None
        if i % 5 == 0:
            choice = (i // 5) % 4
            if choice == 0:
                form = "yes" if yes else "no "
            elif choice == 1:
                form = yes                      # a real boolean cell
            elif choice == 2:
                form = 1 if yes else 0
            else:
                form = "Yes" if yes else "No"
            planted["active_variants"].append(r)
        sheet.cell(r, 7, form)
        active_forms[repr(form)] += 1
        # account id: text, but three were numbers in Excel and are cut to 15 digits for good
        if i in (10, 23, 36):
            sheet.cell(r, 8, float("%.14e" % float(row["account"])))   # 15 digits, as Excel keeps
            planted["account_id_cut_by_excel"].append(r)
        else:
            sheet.cell(r, 8, row["account"])
    last = HEAD + len(rows)
    notes = book.create_sheet("Notes")
    notes["A1"] = "Credit limits are reviewed every quarter."
    notes["A2"] = "N/A and TBD mean no limit has been set."
    book.properties.created = FIXED
    book.properties.modified = FIXED
    book.properties.creator = "fixture"
    book.save("customers.xlsx")

    note(expected, "file", "customers.xlsx")
    note(expected, "sheet", "Customers")
    note(expected, "other_sheets", ["Notes"])
    note(expected, "title_rows", [1, 2])
    note(expected, "header_row", HEAD)
    note(expected, "first_row", HEAD + 1)
    note(expected, "last_row", last)
    note(expected, "data_rows", len(rows))
    note(expected, "headings", headings)
    note(expected, "planted_rows", planted)
    note(expected, "active_forms", dict(active_forms))
    note(expected, "near_duplicate_names", [["Harbor Tools Inc", "Harbour Tools Inc."]])
    note(expected, "unique_columns", ["Cust No", "Account ID"])
    return rows, expected


# ---------------------------------------------------------------- orders

def orders(customer_rows):
    expected = OrderedDict()
    book = Workbook()
    sheet = book.active
    sheet.title = "Orders"
    sheet["A1"] = "Orders 2026"
    HEAD = 3
    headings = ["Ord. date", "Order Ref", "Customer", "Qty", "Unit Price", "Amount", "Tracking ID", "Notes"]
    for c, h in enumerate(headings, 1):
        sheet.cell(HEAD, c, h)
    planted = OrderedDict((k, []) for k in (
        "subtotal_rows", "blank_rows", "total_row",
        "date_yyyymmdd_text", "date_mmddyyyy_text", "date_mmddyyyy_also_reads_ddmmyyyy", "date_real_cells", "date_unreadable",
        "ref_exact_duplicate_rows", "ref_conflicting_duplicate_rows",
        "customer_nbsp", "customer_case", "customer_trailing_space", "customer_other_spelling", "customer_unknown",
        "qty_empty_words", "price_currency_text", "amount_parentheses",
        "tracking_cut_by_excel", "tracking_empty", "notes_line_break"))
    names = [c["name"] for c in customer_rows if c["name"] != "Harbour Tools Inc."]
    r = HEAD + 1
    ref = 1
    month_names = ["January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November"]
    grand = 0.0
    orders_total = 0
    amounts = {}
    exact_source = None
    odd = 0          # a counter that spreads the planted problems over the file

    def write(date, refno, customer, qty, price, amount_override=None, tracking="auto", notes=None, kind=None):
        nonlocal r, grand, odd
        odd += 1
        # the date
        if kind == "real":
            cell = sheet.cell(r, 1, date)
            cell.number_format = "mm/dd/yyyy"
            planted["date_real_cells"].append(r)
        elif kind == "mdy":
            sheet.cell(r, 1, date.strftime("%m%d%Y"))
            planted["date_mmddyyyy_text"].append(r)
            if date.day <= 12:
                planted["date_mmddyyyy_also_reads_ddmmyyyy"].append(r)
        elif kind == "bad1":
            sheet.cell(r, 1, "20261345")
            planted["date_unreadable"].append(r)
        elif kind == "bad2":
            sheet.cell(r, 1, "pending")
            planted["date_unreadable"].append(r)
        else:
            sheet.cell(r, 1, date.strftime("%Y%m%d"))
            planted["date_yyyymmdd_text"].append(r)
        sheet.cell(r, 2, "SO-%06d" % refno)
        # the customer, as people type it
        shown = customer
        if customer == "Quince Trading":
            planted["customer_unknown"].append(r)
        elif customer == "Jon Smith Ltd":
            # the customers file has this one as "Smith, Jon Ltd"
            planted["customer_other_spelling"].append(r)
        elif odd % 23 == 0:
            shown = customer.replace(" ", NBSP, 1)
            planted["customer_nbsp"].append(r)
        elif odd % 29 == 0:
            shown = customer.upper()
            planted["customer_case"].append(r)
        elif odd % 31 == 0:
            shown = customer + " "
            planted["customer_trailing_space"].append(r)
        sheet.cell(r, 3, shown)
        # quantity
        if qty is None:
            sheet.cell(r, 4, "N/A" if odd % 2 else "-")
            planted["qty_empty_words"].append(r)
        else:
            sheet.cell(r, 4, qty)
        # price
        if odd % 17 == 0:
            sheet.cell(r, 5, "${:,.2f}".format(price))
            planted["price_currency_text"].append(r)
        else:
            sheet.cell(r, 5, price)
        amount = round((qty or 0) * price, 2) if amount_override is None else amount_override
        if amount < 0:
            sheet.cell(r, 6, "({:,.2f})".format(-amount))
            planted["amount_parentheses"].append(r)
        else:
            sheet.cell(r, 6, amount)
        grand += amount
        # tracking
        if tracking == "auto":
            tracking = "%018d" % R.randint(10**17, 10**18 - 1)
            if odd % 97 == 0:
                sheet.cell(r, 7, float("%.14e" % float(tracking)))   # 15 digits, as Excel keeps
                planted["tracking_cut_by_excel"].append(r)
            elif odd % 53 == 0:
                planted["tracking_empty"].append(r)
            else:
                sheet.cell(r, 7, tracking)
        if notes:
            sheet.cell(r, 8, notes)
            if "\n" in notes:
                planted["notes_line_break"].append(r)
        amounts[r] = amount
        r += 1
        return amount

    for m in range(1, 12):
        month_sum = 0.0
        count = R.randint(24, 30)
        days = sorted(R.randint(1, 28) for _ in range(count))
        for n, day in enumerate(days):
            date = datetime.date(2026, m, day)
            customer = R.choice(names)
            qty = R.randint(1, 40)
            price = R.choice([4.5, 12.0, 19.99, 49.5, 125.0, 1234.5])
            kind = None
            notes = None
            if m in (3, 4) and n % 2 == 0 or (m == 9 and n < 24):
                kind = "mdy"           # two branches typed their dates the other way round
            elif n == 5 and m % 2:
                kind = "real"
            if (m, n) == (6, 3):
                kind = "bad1"
            if (m, n) == (10, 7):
                kind = "bad2"
            if (m, n) in ((2, 4), (7, 9), (11, 2)):
                notes = "Deliver to the side door.\nCall before delivery."
            elif n % 11 == 0:
                notes = R.choice(["Rush", "Repeat order", "Pallet", "Hold for pickup"])
            if (m, n) in ((2, 8), (5, 12), (8, 3), (11, 6)):
                customer = "Quince Trading"
            if (m, n) in ((1, 3), (4, 10), (6, 15), (10, 2)):
                customer = "Jon Smith Ltd"
            if (m, n) in ((1, 9), (4, 6), (9, 20)):
                qty = None
            if (m, n) in ((3, 10), (8, 14)):
                # a return
                month_sum += write(date, ref, customer, qty, price, amount_override=-round(qty * price, 2), notes="Return", kind=kind)
            else:
                month_sum += write(date, ref, customer, qty, price, notes=notes, kind=kind)
            orders_total += 1
            if (m, n) == (5, 2):
                # the same row pasted twice
                planted["ref_exact_duplicate_rows"].append(r - 1)
                for c in range(1, 9):
                    source = sheet.cell(r - 1, c)
                    copy = sheet.cell(r, c, source.value)
                    copy.number_format = source.number_format
                amounts[r] = amounts[r - 1]
                planted["ref_exact_duplicate_rows"].append(r)
                planted["date_yyyymmdd_text"].append(r)
                grand += amounts[r]
                month_sum += amounts[r]
                r += 1
            if (m, n) == (7, 4):
                # the same reference again with another amount: which one wins is the user's to say
                planted["ref_conflicting_duplicate_rows"].append(r - 1)
                planted["ref_conflicting_duplicate_rows"].append(r)
                month_sum += write(date, ref, customer, (qty or 1) + 5, price)
            ref += 1
        sheet.cell(r, 2, "Subtotal %s" % month_names[m - 1])
        sheet.cell(r, 6, round(month_sum, 2))
        planted["subtotal_rows"].append(r)
        r += 1
        if m % 3 == 0:
            planted["blank_rows"].append(r)
            r += 1
    sheet.cell(r, 2, "Total")
    sheet.cell(r, 6, round(grand, 2))
    planted["total_row"].append(r)
    last = r
    book.properties.created = FIXED
    book.properties.modified = FIXED
    book.properties.creator = "fixture"
    book.save("orders.xlsx")

    data_rows = sorted(amounts)
    note(expected, "file", "orders.xlsx")
    note(expected, "sheet", "Orders")
    note(expected, "title_rows", [1])
    note(expected, "header_row", HEAD)
    note(expected, "first_row", HEAD + 1)
    note(expected, "last_row", last)
    note(expected, "headings", headings)
    note(expected, "order_rows", len(data_rows))
    note(expected, "distinct_order_refs", orders_total)
    note(expected, "planted_rows", planted)
    note(expected, "total_line", round(grand, 2))
    note(expected, "sum_of_order_rows", round(sum(amounts.values()), 2))
    note(expected, "customer_spelled_two_ways", {"in_customers": "Smith, Jon Ltd", "also_written": "Jon Smith Ltd"})
    note(expected, "customer_not_in_customers", "Quince Trading")
    return expected


# ------------------------------------------------------------ orders-west

def orders_west(customer_rows):
    """A branch's own export: a text file with semicolons, a byte order mark,
    European numbers and dates, the columns in another order under other
    names, the heading line repeated in the middle, empty lines at the end."""
    expected = OrderedDict()
    names = [c["name"] for c in customer_rows if c["name"] != "Harbour Tools Inc."]
    heading = "Reference;Client;Date;Quantity;Price;Total"
    lines = [heading]
    planted = OrderedDict(repeated_heading=[], european_thousands=[], quoted_semicolon=[])
    total = 0.0
    count = 0
    for n in range(40):
        if n == 20:
            lines.append(heading)
            planted["repeated_heading"].append(len(lines))
        date = datetime.date(2026, R.randint(1, 11), R.randint(1, 28))
        qty = R.randint(1, 60)
        price = R.choice([4.5, 12.0, 19.99, 49.5, 125.0, 1234.5])
        amount = round(qty * price, 2)
        total += amount
        count += 1

        def eu(x):
            s = "{:,.2f}".format(x).replace(",", " ").replace(".", ",").replace(" ", ".")
            return s
        client = R.choice(names)
        if n in (7, 31):
            client = '"%s; west branch"' % client
            planted["quoted_semicolon"].append(len(lines) + 1)
        if amount >= 1000:
            planted["european_thousands"].append(len(lines) + 1)
        lines.append("SW-%06d;%s;%s;%d;%s;%s" % (n + 1, client, date.strftime("%d/%m/%Y"), qty, eu(price), eu(amount)))
    lines += ["", ""]
    with open("orders-west.csv", "wb") as f:
        f.write(b"\xef\xbb\xbf" + "\r\n".join(lines).encode("utf-8") + b"\r\n")
    note(expected, "file", "orders-west.csv")
    note(expected, "delimiter", ";")
    note(expected, "encoding", "UTF-8 with a byte order mark")
    note(expected, "line_ends", "CRLF")
    note(expected, "header_row", 1)
    note(expected, "order_rows", count)
    note(expected, "decimal", ",")
    note(expected, "thousands", ".")
    note(expected, "date_format", "DD/MM/YYYY")
    note(expected, "planted_rows", planted)
    note(expected, "sum_of_order_rows", round(total, 2))
    note(expected, "same_columns_as_orders", {"Reference": "Order Ref", "Client": "Customer", "Date": "Ord. date",
                                              "Quantity": "Qty", "Price": "Unit Price", "Total": "Amount"})
    return expected


def main():
    customer_rows, c = customers()
    o = orders(customer_rows)
    w = orders_west(customer_rows)
    truth = OrderedDict()
    truth["about"] = "What make.py planted in the fixture files. Row numbers are rows of the sheet or lines of the file, from 1."
    truth["customers"] = c
    truth["orders"] = o
    truth["orders_west"] = w
    with open("expected.json", "w", encoding="utf-8", newline="\n") as f:
        json.dump(truth, f, indent=2, ensure_ascii=False)
        f.write("\n")
    for name, part in (("customers", c), ("orders", o), ("orders-west", w)):
        print(name, {k: len(v) for k, v in part["planted_rows"].items()})


if __name__ == "__main__":
    main()
