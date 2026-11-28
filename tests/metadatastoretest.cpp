
/* BEGIN_COMMON_COPYRIGHT_HEADER
 *
 * TOra - An Oracle Toolkit for DBA's and developers
 *
 * Shared/mixed copyright is held throughout files in this product
 *
 * Portions Copyright (C) 2000-2001 Underscore AB
 * Portions Copyright (C) 2003-2005 Quest Software, Inc.
 * Portions Copyright (C) 2004-2013 Numerous Other Contributors
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation;  only version 2 of
 * the License is valid for this program.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program as the file COPYING.txt; if not, please see
 * http://www.gnu.org/licenses/old-licenses/gpl-2.0.txt.
 *
 *      As a special exception, you have permission to link this program
 *      with the Oracle Client libraries and distribute executables, as long
 *      as you follow the requirements of the GNU GPL in regard to all of the
 *      software in the executable aside from Oracle client libraries.
 *
 * All trademarks belong to their respective owners.
 *
 * END_COMMON_COPYRIGHT_HEADER */

// Checks toMetadataStore against a file in a temporary directory: what is put
// is found again, also by a second store on the same file; connections are
// kept apart; remove and forget take away what they should.
#include "core/tometadatastore.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QTemporaryDir>

#include <iostream>

namespace
{
int failures = 0;

void check(bool ok, const char *what)
{
    if (!ok)
    {
        std::cout << "FAILED: " << what << "\n";
        ++failures;
    }
}
}

int main(int argc, char **argv)
{
    QCoreApplication application(argc, argv);
    QTemporaryDir directory;
    const QString file = directory.filePath("metadata.sqlite");

    toMetadataStore::Entry columns;
    columns.owner = "SCOTT";
    columns.object = "EMP";
    columns.changeMark = "20261128120000/1";
    columns.readAt = QDateTime::fromSecsSinceEpoch(1795000000);
    columns.value = "[\"EMPNO\",\"ENAME\",\"na\xc3\xafve \\\"quoted\\\"\"]";
    {
        toMetadataStore store(file);
        check(store.isOpen(), "the store opens a new file");
        check(!store.get("scott@db", "C:SCOTT.EMP").found, "nothing is found in a new store");
        store.put("scott@db", "C:SCOTT.EMP", columns);
        store.put("hr@db", "C:SCOTT.EMP", columns);
        store.put("scott@db", "C:SCOTT.DEPT", columns);
        const toMetadataStore::Entry back = store.get("scott@db", "C:SCOTT.EMP");
        check(back.found, "what was put is found");
        check(back.owner == columns.owner && back.object == columns.object, "owner and object come back");
        check(back.changeMark == columns.changeMark, "the change mark comes back");
        check(back.readAt == columns.readAt, "the time of reading comes back");
        check(back.value == columns.value, "the value comes back byte for byte");

        toMetadataStore::Entry changed = columns;
        changed.changeMark = "20261129080000/1";
        store.put("scott@db", "C:SCOTT.EMP", changed);
        check(store.get("scott@db", "C:SCOTT.EMP").changeMark == changed.changeMark, "a second put replaces the first");
    }
    {
        toMetadataStore store(file);
        check(store.get("scott@db", "C:SCOTT.EMP").found, "a second store on the file finds the entry");
        store.remove("scott@db", "C:SCOTT.EMP");
        check(!store.get("scott@db", "C:SCOTT.EMP").found, "a removed entry is gone");
        check(store.get("scott@db", "C:SCOTT.DEPT").found, "its neighbor is still there");
        store.forget("scott@db");
        check(!store.get("scott@db", "C:SCOTT.DEPT").found, "forget drops the entries of the connection");
        check(store.get("hr@db", "C:SCOTT.EMP").found, "and not those of another connection");
    }
    {
        toMetadataStore store(directory.filePath("no/such/directory/metadata.sqlite"));
        check(!store.isOpen(), "a file that cannot be made leaves the store closed");
        store.put("scott@db", "k", columns);
        check(!store.get("scott@db", "k").found, "a closed store finds nothing");
    }
    std::cout << (failures ? "" : "all checks passed\n");
    return failures ? 1 : 0;
}
