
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
 * as published by the Free Software Foundation;  only version 3 of
 * the License is valid for this program.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program as the file COPYING.txt; if not, please see
 * https://www.gnu.org/licenses/.
 *
 *      As a special exception, you have permission to link this program
 *      with the Oracle Client libraries and distribute executables, as long
 *      as you follow the requirements of the GNU GPL in regard to all of the
 *      software in the executable aside from Oracle client libraries.
 *
 * All trademarks belong to their respective owners.
 *
 * END_COMMON_COPYRIGHT_HEADER */

#include "connection/tooracleconfiguration.h"
#include "core/toconfiguration.h"

QVariant ToConfiguration::Oracle::defaultValue(int option) const
{
    switch (option)
    {
        case ConfDateFormat:
            return QVariant(QString("YYYY-MM-DD HH24:MI:SS"));
        case ConfTimestampFormat:
            return QVariant(QString("YYYY-MM-DD HH24:MI:SSXFF"));
        case MaxLong:
            return QVariant((int)30000);
        case PlanTable:
            return QVariant(QString("PLAN_TABLE"));
        case KeepPlansBool:
            return QVariant((bool)false);
        case SharedPlanBool:
            return QVariant((bool)false);
        case UseDbmsMetadataBool:
            return QVariant((bool)true);
        case IncludeStorageBool:
            return QVariant((bool)true);
        case SkipOrgMonBool:
            return QVariant((bool)false);
        case SkipStorageExceptTablespaceBool:
            return QVariant((bool)false);
        case IncludePartitionBool:
            return QVariant((bool)true);
        case SegmentAttrsBool:
            return QVariant((bool)true);
        case StorageBool:
            return QVariant((bool)true);
        case TablespaceBool:
            return QVariant((bool)true);
        case ConstraintsBool:
            return QVariant((bool)true);
        case RefConstraintsBool:
            return QVariant((bool)true);
        case ConstraintsAsAlterBool:
            return QVariant((bool)false);
        case XPlanFormat:
            return QVariant(QString("BASIC"));
        default:
            Q_ASSERT_X( false, qPrintable(__QHERE__), qPrintable(QString("Context Oracle un-registered enum value: %1").arg(option)));
            return QVariant();
    }
}

QString ToConfiguration::Oracle::planTable(QString const& schema)
{
    bool sharedPlan = toConfigurationNewSingle::Instance().option(SharedPlanBool).toBool();
    QString planTable = toConfigurationNewSingle::Instance().option(PlanTable).toString();

    // Leave PLAN_TABLE unqualified so Oracle can resolve a local table or the
    // public synonym available since 10g.
    Q_UNUSED(sharedPlan);
    Q_UNUSED(schema);
    return planTable;
}

QString ToConfiguration::Oracle::dateFormatInForce()
{
    static const QString format = toConfigurationNewSingle::Instance().option(ConfDateFormat).toString();
    return format;
}

QString ToConfiguration::Oracle::timestampFormatInForce()
{
    static const QString format = toConfigurationNewSingle::Instance().option(ConfTimestampFormat).toString();
    return format;
}
