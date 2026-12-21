// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.


#include "debugger/todebugroutines.h"
#include "core/toconnectionsubloan.h"
#include "core/toquery.h"
#include "core/tosql.h"

static toSQL SQLArguments("toDebug:Arguments",
                          "SELECT NVL(overload, '0'), position, argument_name, data_type, pls_type,\n"
                          "       type_owner, type_name, type_subname, in_out, defaulted\n"
                          "  FROM sys.all_arguments\n"
                          " WHERE owner = :owner<char[200]> AND object_name = :name<char[200]>\n"
                          "   AND NVL(package_name, ' ') = NVL(:package<char[200]>, ' ')\n"
                          "   AND data_level = 0\n"
                          " ORDER BY subprogram_id, TO_NUMBER(NVL(overload, '0')), sequence",
                          "Debugger: the parameters of a routine to call, an overload after the other");

QString toDebugRoutinesSql(toConnection &connection)
{
    return toSQL::string(SQLArguments, connection);
}

QList<toDebugRoutine> toDebugRoutinesOf(const QList<QStringList> &rows, const QString &owner, const QString &package, const QString &name)
{
    QList<toDebugRoutine> routines;
    QString overload;
    for (const QStringList &row : rows)
    {
        if (row.size() < 10)
            continue;
        toDebugArgument argument;
        argument.position = row.at(1).toInt();
        argument.name = row.at(2);
        argument.dataType = row.at(3);
        argument.plsType = row.at(4);
        argument.typeOwner = row.at(5);
        argument.typeName = row.at(6);
        argument.typeSubname = row.at(7);
        argument.inOut = row.at(8);
        argument.defaulted = row.at(9) == QLatin1String("Y");
        if (routines.isEmpty() || row.at(0) != overload)
        {
            toDebugRoutine routine;
            routine.owner = owner;
            routine.package = package;
            routine.name = name;
            routines.append(routine);
            overload = row.at(0);
        }
        routines.last().arguments.append(argument);
    }
    if (routines.isEmpty())
    {
        toDebugRoutine routine;
        routine.owner = owner;
        routine.package = package;
        routine.name = name;
        routines.append(routine);
    }
    return routines;
}

QList<toDebugRoutine> toDebugRoutines(toConnectionSubLoan &loan, const QString &owner, const QString &package, const QString &name)
{
    auto text = [](const toQValue &value) { return value.isNull() ? QString() : value.displayData(); };
    QList<QStringList> rows;
    toQuery query(loan, SQLArguments, toQueryParams() << toQValue(owner) << toQValue(name) << toQValue(package));
    while (!query.eof())
    {
        QStringList row;
        for (int i = 0; i < 10; ++i)
            row << text(query.readValue());
        rows << row;
    }
    return toDebugRoutinesOf(rows, owner, package, name);
}
