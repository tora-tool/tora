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
    shows("", "EMPLOYEES", true);
    shows("   ", "EMPLOYEES", true);
    shows("emp", "EMPLOYEES", true);             // a word occurs anywhere, in either case
    shows("emp", "EMP_DETAILS_VIEW", true);
    shows("emp", "JOBS", false);
    shows("emp*", "EMP_DETAILS_VIEW", true);     // a wildcard means the whole name
    shows("emp*", "OLD_EMPLOYEES", false);
    shows("*_view", "EMP_DETAILS_VIEW", true);
    shows("*_view", "VIEW_LOG", false);
    shows("emp%w", "EMP_DETAILS_VIEW", true);    // the percent sign of LIKE works too
    shows("jo?s", "JOBS", true);
    shows("jo?s", "JOB_HISTORY", false);
    shows("job_", "JOBXHISTORY", false);         // an underscore is an underscore
    shows("emp, jobs", "JOBS", true);            // any of several
    shows("emp jobs", "EMPLOYEES", true);
    shows("emp,jobs", "REGIONS", false);
    shows("job*,*_view", "JOB_HISTORY", true);
    shows("job*,*_view", "EMP_DETAILS_VIEW", true);
    shows("job*,*_view", "EMPLOYEES", false);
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
