// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include <QtCore/QLatin1String>
#include <QtCore/QString>

/** The names the providers have outside the program: in the entries of the
 * keychain (core/tosavedpasswords.h) and in the file of exported
 * connections (core/toconnectionfile.h). They are not the labels the
 * connection dialog shows and the history holds, which may be reworded. */
namespace toProviderId
{
    namespace detail
    {
        // the labels: core/tooracleconst.h, connection/toqsqlprovider.h
        inline constexpr struct { const char *label, *id; } Providers[] =
        {
            { "Oracle (Instant Client)", "oracle" },
            { "Oracle (TNS)", "oracle-tns" },
            { "MySQL (QSql)", "mysql" },
            { "PgSQL (QSql)", "postgresql" },
            { "ODBC (QSql)", "odbc" },
        };
    }

    /** The id of a provider named by its label. A provider that is not
     * known here keeps its label. */
    inline QString id(const QString &label)
    {
        for (const auto &one : detail::Providers)
            if (label == QLatin1String(one.label))
                return QLatin1String(one.id);
        return label;
    }

    /** The label for an id. What is no id comes back as it is: a label
     * already, or a provider not known here. */
    inline QString label(const QString &id)
    {
        for (const auto &one : detail::Providers)
            if (id == QLatin1String(one.id))
                return QLatin1String(one.label);
        return id;
    }
}
