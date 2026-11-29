// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// Checks what a "filter the names" field makes of the text typed into it.
#include "core/tonamefilter.h"

#include <iostream>

namespace
{
int failures = 0;

void shows(const char *text, const char *name, bool expected)
{
    if (toNameFilter::shows(toNameFilter::pattern(QString::fromUtf8(text)), QString::fromUtf8(name)) != expected)
    {
        std::cout << "FAILED: \"" << text << "\" " << (expected ? "does not show " : "shows ") << name << "\n";
        ++failures;
    }
}
}

int main()
{
    shows("", "CI_PREM", true);
    shows("   ", "CI_PREM", true);
    shows("prem", "CI_PREM", true);              // a word occurs anywhere, in either case
    shows("prem", "CI_PREM_CHAR", true);
    shows("prem", "CI_ACCT", false);
    shows("ci_prem*", "CI_PREM_CHAR", true);     // a wildcard means the whole name
    shows("ci_prem*", "F1_CI_PREM", false);
    shows("*_char", "CI_PREM_CHAR", true);
    shows("*_char", "CI_CHAR_VAL", false);
    shows("ci%k", "CI_PREM_K", true);            // the percent sign of LIKE works too
    shows("ci_ac?t", "CI_ACCT", true);
    shows("ci_ac?t", "CI_ACCOUNT", false);
    shows("ci_", "CIXPREM", false);              // an underscore is an underscore
    shows("prem, acct", "CI_ACCT", true);        // any of several
    shows("prem acct", "CI_PREM", true);
    shows("prem,acct", "CI_SA", false);
    shows("ci_sa*,*_k", "CI_SA_TYPE", true);
    shows("ci_sa*,*_k", "CI_BILL_K", true);
    shows("ci_sa*,*_k", "CI_BILL", false);
    shows("v$", "V$SESSION", true);              // nothing else is special
    shows("a.b", "AXB", false);
    shows("(", "F(X)", true);
    shows("sal grade", "Sal Grade", true);

    if (failures)
        std::cout << failures << " check(s) failed\n";
    else
        std::cout << "name filter: ok\n";
    return failures ? 1 : 0;
}
