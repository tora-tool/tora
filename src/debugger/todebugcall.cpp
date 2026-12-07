// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.


#include "debugger/todebugcall.h"

#include <QtCore/QRegularExpression>

QList<toDebugBindRef> toDebugBinds(const QString &block)
{
    QList<toDebugBindRef> binds;
    static const QRegularExpression bind(QStringLiteral("\\G:([A-Za-z][A-Za-z0-9_$#]*)<([^>]*)>"));
    const int size = int(block.size());
    for (int i = 0; i < size; ++i)
    {
        const QChar c = block.at(i);
        const QChar next = i + 1 < size ? block.at(i + 1) : QChar();
        if (c == QLatin1Char('\'') || c == QLatin1Char('"'))
        {
            // to the closing quote; a doubled one is part of the text
            for (++i; i < size; ++i)
            {
                if (block.at(i) == c)
                {
                    if (i + 1 < size && block.at(i + 1) == c)
                        ++i;
                    else
                        break;
                }
            }
        }
        else if (c == QLatin1Char('-') && next == QLatin1Char('-'))
        {
            while (i < size && block.at(i) != QLatin1Char('\n'))
                ++i;
        }
        else if (c == QLatin1Char('/') && next == QLatin1Char('*'))
        {
            const int end = int(block.indexOf(QStringLiteral("*/"), i + 2));
            i = end < 0 ? size : end + 1;
        }
        else if (c == QLatin1Char(':'))
        {
            const QRegularExpressionMatch match = bind.match(block, i);
            if (!match.hasMatch())
                continue;
            const QString name = match.captured(1);
            const QString direction = match.captured(2).section(QLatin1Char(','), -1).trimmed().toLower();
            toDebugBindRef ref;
            ref.name = name;
            ref.in = direction != QLatin1String("out");
            ref.out = direction == QLatin1String("out") || direction == QLatin1String("inout");
            bool seen = false;
            for (const toDebugBindRef &known : std::as_const(binds))
                seen = seen || known.name.compare(name, Qt::CaseInsensitive) == 0;
            if (!seen)
                binds.append(ref);
            i = int(match.capturedEnd()) - 1;
        }
    }
    return binds;
}

QString toDebugSqlName(const QString &stored)
{
    static const QRegularExpression plain(QStringLiteral("^[A-Z][A-Z0-9_$#]*$"));
    if (plain.match(stored).hasMatch())
        return stored;
    QString quoted = stored;
    quoted.replace(QLatin1Char('"'), QStringLiteral("\"\""));
    return QLatin1Char('"') + quoted + QLatin1Char('"');
}

QString toDebugInBind(int position)
{
    return QStringLiteral("in%1").arg(position);
}

QString toDebugOutBind(int position)
{
    return QStringLiteral("out%1").arg(position);
}

QString toDebugResultBind()
{
    return QStringLiteral("result");
}

namespace
{
const QString DateFormat = QStringLiteral("'YYYY-MM-DD HH24:MI:SS'");
const QString TimestampFormat = QStringLiteral("'YYYY-MM-DD HH24:MI:SS.FF9'");
const QString ZoneFormat = QStringLiteral("'YYYY-MM-DD HH24:MI:SS.FF9 TZH:TZM'");

QString declaredType(const toDebugArgument &argument)
{
    QString type = toDebugSqlName(argument.typeOwner) + QLatin1Char('.') + toDebugSqlName(argument.typeName);
    if (!argument.typeSubname.isEmpty())
        type += QLatin1Char('.') + toDebugSqlName(argument.typeSubname);
    else if (argument.dataType == QLatin1String("PL/SQL RECORD"))
        type += QStringLiteral("%ROWTYPE");  // a record of a table's row
    return type;
}
}

toDebugPassing toDebugPassingOf(const toDebugArgument &argument)
{
    const QString type = argument.dataType.toUpper();
    const QString pls = argument.plsType.toUpper();
    auto passing = [](const QString &declared, const QString &fromText, const QString &toText) {
        toDebugPassing result;
        result.declared = declared;
        result.fromText = fromText;
        result.toText = toText;
        return result;
    };
    if (type == QLatin1String("NUMBER") || type == QLatin1String("FLOAT") || type == QLatin1String("INTEGER"))
        return passing(pls.isEmpty() || pls == QLatin1String("FLOAT") ? QStringLiteral("NUMBER") : pls, QStringLiteral("TO_NUMBER(%1)"), QStringLiteral("TO_CHAR(%1)"));
    if (type == QLatin1String("BINARY_INTEGER") || type == QLatin1String("PLS_INTEGER"))
        return passing(pls.isEmpty() ? QStringLiteral("PLS_INTEGER") : pls, QStringLiteral("TO_NUMBER(%1)"), QStringLiteral("TO_CHAR(%1)"));
    if (type == QLatin1String("BINARY_FLOAT") || type == QLatin1String("BINARY_DOUBLE"))
        return passing(type, QStringLiteral("TO_%1(%2)").arg(type, QStringLiteral("%1")), QStringLiteral("TO_CHAR(%1)"));
    if (type == QLatin1String("VARCHAR2") || type == QLatin1String("VARCHAR") || type == QLatin1String("CHAR") || type == QLatin1String("LONG"))
        return passing(QStringLiteral("VARCHAR2(32767)"), QStringLiteral("%1"), QStringLiteral("SUBSTR(%1, 1, 4000)"));
    if (type == QLatin1String("NVARCHAR2") || type == QLatin1String("NCHAR"))
        return passing(QStringLiteral("NVARCHAR2(16383)"), QStringLiteral("TO_NCHAR(%1)"), QStringLiteral("TO_CHAR(SUBSTR(%1, 1, 2000))"));
    if (type == QLatin1String("CLOB") || type == QLatin1String("NCLOB"))
        return passing(type, QStringLiteral("TO_%1(%2)").arg(type, QStringLiteral("%1")), QStringLiteral("DBMS_LOB.SUBSTR(%1, 4000, 1)"));
    if (type == QLatin1String("BLOB"))
        return passing(type, QStringLiteral("TO_BLOB(HEXTORAW(%1))"), QStringLiteral("RAWTOHEX(DBMS_LOB.SUBSTR(%1, 2000, 1))"));
    if (type == QLatin1String("RAW") || type == QLatin1String("LONG RAW"))
        return passing(QStringLiteral("RAW(32767)"), QStringLiteral("HEXTORAW(%1)"), QStringLiteral("RAWTOHEX(UTL_RAW.SUBSTR(%1, 1, 2000))"));
    if (type == QLatin1String("DATE"))
        return passing(type, QStringLiteral("TO_DATE(%1, ") + DateFormat + QLatin1Char(')'), QStringLiteral("TO_CHAR(%1, ") + DateFormat + QLatin1Char(')'));
    if (type == QLatin1String("TIMESTAMP"))
        return passing(type, QStringLiteral("TO_TIMESTAMP(%1, ") + TimestampFormat + QLatin1Char(')'), QStringLiteral("TO_CHAR(%1, ") + TimestampFormat + QLatin1Char(')'));
    if (type == QLatin1String("TIMESTAMP WITH TIME ZONE"))
        return passing(type, QStringLiteral("TO_TIMESTAMP_TZ(%1, ") + ZoneFormat + QLatin1Char(')'), QStringLiteral("TO_CHAR(%1, ") + ZoneFormat + QLatin1Char(')'));
    if (type == QLatin1String("TIMESTAMP WITH LOCAL TIME ZONE"))
        return passing(type, QStringLiteral("TO_TIMESTAMP(%1, ") + TimestampFormat + QLatin1Char(')'), QStringLiteral("TO_CHAR(%1, ") + TimestampFormat + QLatin1Char(')'));
    if (type == QLatin1String("INTERVAL YEAR TO MONTH"))
        return passing(type, QStringLiteral("TO_YMINTERVAL(%1)"), QStringLiteral("TO_CHAR(%1)"));
    if (type == QLatin1String("INTERVAL DAY TO SECOND"))
        return passing(type, QStringLiteral("TO_DSINTERVAL(%1)"), QStringLiteral("TO_CHAR(%1)"));
    if (type == QLatin1String("PL/SQL BOOLEAN") || type == QLatin1String("BOOLEAN"))
        return passing(QStringLiteral("BOOLEAN"), QStringLiteral("CASE UPPER(TRIM(%1)) WHEN 'TRUE' THEN TRUE WHEN 'FALSE' THEN FALSE END"),
                       QStringLiteral("CASE WHEN %1 THEN 'TRUE' WHEN NOT %1 THEN 'FALSE' END"));
    if (type == QLatin1String("ROWID") || type == QLatin1String("UROWID"))
        return passing(type, QStringLiteral("CHARTOROWID(%1)"), QStringLiteral("ROWIDTOCHAR(%1)"));
    if (type == QLatin1String("REF CURSOR"))
        return passing(QStringLiteral("SYS_REFCURSOR"), QString(), QString());
    if (argument.typeName.toUpper() == QLatin1String("XMLTYPE"))
        return passing(QStringLiteral("SYS.XMLTYPE"), QStringLiteral("SYS.XMLTYPE(%1)"), QStringLiteral("SUBSTR(%1.getStringVal(), 1, 4000)"));
    if (!argument.typeName.isEmpty())
        return passing(declaredType(argument), QString(), QString());
    // A type the dictionary does not name: passed as text, the database converts
    return passing(QStringLiteral("VARCHAR2(32767)"), QStringLiteral("%1"), QStringLiteral("SUBSTR(%1, 1, 4000)"));
}

QString toDebugCallBlock(const toDebugRoutine &routine, const QStringList &omitted)
{
    static const QRegularExpression plain(QStringLiteral("^[A-Z][A-Z0-9_]*$"));
    QStringList declarations;
    QStringList passed;
    QStringList readBack;
    const toDebugArgument *returned = nullptr;
    for (const toDebugArgument &argument : routine.arguments)
    {
        if (argument.position == 0)
        {
            returned = &argument;
            continue;
        }
        if (argument.name.isEmpty())
            continue;  // the row ALL_ARGUMENTS has for a routine without parameters
        if (argument.defaulted && omitted.contains(argument.name))
            continue;
        const toDebugPassing passing = toDebugPassingOf(argument);
        // The variable is named as the parameter where that is a plain name
        const QString variable = plain.match(argument.name).hasMatch() && argument.name.size() <= 120 ? argument.name : QStringLiteral("A%1").arg(argument.position);
        const QString mode = argument.inOut.toUpper();
        const bool in = mode != QLatin1String("OUT");
        const bool out = mode == QLatin1String("OUT") || mode == QLatin1String("IN/OUT");
        QString declaration = QStringLiteral("  %1 %2").arg(variable, passing.declared);
        if (in && !passing.fromText.isEmpty())
            declaration += QStringLiteral(" := ") + passing.fromText.arg(QStringLiteral(":%1<char[4000],in>").arg(toDebugInBind(argument.position)));
        declaration += QLatin1Char(';');
        if (in && passing.fromText.isEmpty())
            declaration += QStringLiteral("  -- give it a value before the call");
        declarations.append(declaration);
        passed.append(QStringLiteral("    %1 => %2").arg(toDebugSqlName(argument.name), variable));
        if (out && !passing.toText.isEmpty())
            readBack.append(QStringLiteral("  :%1<char[4000],out> := %2;").arg(toDebugOutBind(argument.position), passing.toText.arg(variable)));
    }
    QString called;
    if (!routine.owner.isEmpty())
        called = toDebugSqlName(routine.owner) + QLatin1Char('.');
    if (!routine.package.isEmpty())
        called += toDebugSqlName(routine.package) + QLatin1Char('.');
    called += toDebugSqlName(routine.name);
    if (!passed.isEmpty())
        called += QStringLiteral("(\n") + passed.join(QStringLiteral(",\n")) + QLatin1Char(')');

    QString block;
    toDebugPassing result;
    if (returned)
    {
        result = toDebugPassingOf(*returned);
        declarations.append(QStringLiteral("  tora_result %1;").arg(result.declared));
    }
    if (!declarations.isEmpty())
        block += QStringLiteral("DECLARE\n") + declarations.join(QLatin1Char('\n')) + QLatin1Char('\n');
    block += QStringLiteral("BEGIN\n");
    block += returned ? QStringLiteral("  tora_result := %1;\n").arg(called) : QStringLiteral("  %1;\n").arg(called);
    for (const QString &line : std::as_const(readBack))
        block += line + QLatin1Char('\n');
    if (returned && !result.toText.isEmpty())
        block += QStringLiteral("  :%1<char[4000],out> := %2;\n").arg(toDebugResultBind(), result.toText.arg(QStringLiteral("tora_result")));
    block += QStringLiteral("END;");
    return block;
}
