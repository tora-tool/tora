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

QList<toDebugRoutine> toDebugRoutines(toConnectionSubLoan &loan, const QString &owner, const QString &package, const QString &name)
{
    auto text = [](const toQValue &value) { return value.isNull() ? QString() : value.displayData(); };
    QList<toDebugRoutine> routines;
    QString overload;
    toQuery query(loan, SQLArguments, toQueryParams() << toQValue(owner) << toQValue(name) << toQValue(package));
    while (!query.eof())
    {
        const QString thisOverload = text(query.readValue());
        toDebugArgument argument;
        argument.position = text(query.readValue()).toInt();
        argument.name = text(query.readValue());
        argument.dataType = text(query.readValue());
        argument.plsType = text(query.readValue());
        argument.typeOwner = text(query.readValue());
        argument.typeName = text(query.readValue());
        argument.typeSubname = text(query.readValue());
        argument.inOut = text(query.readValue());
        argument.defaulted = text(query.readValue()) == QLatin1String("Y");
        if (routines.isEmpty() || thisOverload != overload)
        {
            toDebugRoutine routine;
            routine.owner = owner;
            routine.package = package;
            routine.name = name;
            routines.append(routine);
            overload = thisOverload;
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
