// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// Checks that every icon has a label of one or two words for the toolbar
// buttons, and what a button shows for the texts actions have.
#include "core/totoolbarlabels.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QDir>

#include <iostream>

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    int failures = 0;
    auto fail = [&failures](const QString &what)
    {
        std::cout << "FAILED: " << what.toStdString() << "\n";
        ++failures;
    };

    const QStringList icons = QDir(QString::fromLocal8Bit(ICON_DIR)).entryList({ "*.svg" }, QDir::Files);
    if (icons.size() < 100)
        fail(QString("only %1 icons found in %2").arg(icons.size()).arg(ICON_DIR));
    for (const QString &file : icons)
    {
        const QString name = file.chopped(4);
        const QString label = toToolbarLabels::label(name);
        const int count = label.split(' ', Qt::SkipEmptyParts).size();
        if (count < 1 || count > 2)
            fail(QString("the icon \"%1\" has the label \"%2\"").arg(name, label));
        if (label.size() > 18)
            fail(QString("the label \"%1\" of \"%2\" is long for a button").arg(label, name));
    }

    auto same = [&fail](const QString &got, const char *expected)
    {
        if (got != QLatin1String(expected))
            fail(QString("got \"%1\", expected \"%2\"").arg(got, expected));
    };
    same(toToolbarLabels::shown("Commit", "commit"), "Commit");                               // what the action was given
    same(toToolbarLabels::shown("Save changes", "commit"), "Save changes");
    same(toToolbarLabels::shown("Execute current statement", "execute"), "Execute");          // the sentence is the tooltip
    same(toToolbarLabels::shown("Show the SQL ID of the current statement", "sqlid"), "SQL ID");
    same(toToolbarLabels::shown("Single record view: one row as a form", "single"), "Form view");
    same(toToolbarLabels::shown("Delete current record from table", "minus"), "Remove");
    same(toToolbarLabels::shown("Something long without an icon", ""), "Something long");
    same(toToolbarLabels::shown("", "refresh"), "Refresh");
    same(toToolbarLabels::label("no such icon"), "");

    std::cout << (failures ? "toolbar labels: failed\n" : "toolbar labels: ok\n");
    return failures ? 1 : 0;
}
