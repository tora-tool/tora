// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "debugger/todebugdbms.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QRegularExpression>

namespace
{
QString tr(const char *text)
{
    return QCoreApplication::translate("toDebugDbms", text);
}
QString tr(const char *text, const char *disambiguation, int n)
{
    return QCoreApplication::translate("toDebugDbms", text, disambiguation, n);
}
}

QString toDebugDbms::reasonName(int reason)
{
    switch (reason)
    {
    case ReasonNone:
        return QStringLiteral("none");
    case ReasonInterpreterStarting:
        return QStringLiteral("interpreter starting");
    case ReasonBreakpoint:
        return QStringLiteral("breakpoint");
    case ReasonSql:
        return QStringLiteral("sql");
    case ReasonEnter:
        return QStringLiteral("enter");
    case ReasonReturn:
        return QStringLiteral("return");
    case ReasonFinish:
        return QStringLiteral("finish");
    case ReasonLine:
        return QStringLiteral("line");
    case ReasonInterrupt:
        return QStringLiteral("interrupt");
    case ReasonException:
        return QStringLiteral("exception");
    case ReasonWatch:
        return QStringLiteral("watch");
    case ReasonExit:
        return QStringLiteral("exit");
    case ReasonHandler:
        return QStringLiteral("handler");
    case ReasonTimeout:
        return QStringLiteral("timeout");
    case ReasonUnhandled:
        return QStringLiteral("unhandled exception");
    case ReasonInstantiate:
        return QStringLiteral("instantiate");
    case ReasonAbort:
        return QStringLiteral("abort");
    case ReasonKnlExit:
        return QStringLiteral("kernel exit");
    }
    return QStringLiteral("reason %1").arg(reason);
}

QString toDebugDbms::resultName(int result)
{
    switch (result)
    {
    case Success:
        return QStringLiteral("success");
    case ErrorBogusFrame:
        return QStringLiteral("bogus_frame");
    case ErrorNoDebugInfo:
        return QStringLiteral("no_debug_info");
    case ErrorNoSuchObject:
        return QStringLiteral("no_such_object");
    case ErrorUnknownType:
        return QStringLiteral("unknown_type");
    case ErrorIllegalValue:
        return QStringLiteral("illegal_value");
    case ErrorIllegalNull:
        return QStringLiteral("illegal_null");
    case ErrorValueMalformed:
        return QStringLiteral("value_malformed");
    case ErrorOther:
        return QStringLiteral("other");
    case ErrorNameIncomplete:
        return QStringLiteral("name_incomplete");
    case ErrorIllegalLine:
        return QStringLiteral("illegal_line");
    case ErrorNoSuchBreakpoint:
        return QStringLiteral("no_such_breakpt");
    case ErrorIdleBreakpoint:
        return QStringLiteral("idle_breakpt");
    case ErrorStaleBreakpoint:
        return QStringLiteral("stale_breakpt");
    case ErrorBadHandle:
        return QStringLiteral("bad_handle");
    case ErrorUnimplemented:
        return QStringLiteral("unimplemented");
    case ErrorIndexedTable:
        return QStringLiteral("indexed_table");
    case ErrorIllegalIndex:
        return QStringLiteral("illegal_index");
    case ErrorDeferred:
        return QStringLiteral("deferred");
    case ErrorException:
        return QStringLiteral("exception");
    case ErrorCommunication:
        return QStringLiteral("communication");
    case ErrorTimeout:
        return QStringLiteral("timeout");
    case ErrorNullValue:
        return QStringLiteral("nullvalue");
    case ErrorNullCollection:
        return QStringLiteral("nullcollection");
    }
    return QStringLiteral("result %1").arg(result);
}

toDebugDbms::Event toDebugDbms::classify(int reason, bool terminated)
{
    if (terminated)
        return Event::Ending;
    switch (reason)
    {
    case ReasonKnlExit:
    case ReasonExit:
    case ReasonAbort:
        return Event::Ending;
    // The start of each call the target makes, and events of no interest
    // to the user: the old debugger went on past them too
    case ReasonInterpreterStarting:
    case ReasonNone:
    case ReasonTimeout:
    case ReasonInstantiate:
    case ReasonSql:
    case ReasonWatch:
        return Event::GoOn;
    default:
        return Event::Halt;
    }
}

toDebugStop::Reason toDebugDbms::stopReason(int reason)
{
    switch (reason)
    {
    case ReasonBreakpoint:
        return toDebugStop::Breakpoint;
    case ReasonException:
    case ReasonUnhandled:
        return toDebugStop::Exception;
    case ReasonInterrupt:
        return toDebugStop::Pause;
    default:
        return toDebugStop::Step;
    }
}

QString toDebugDbms::unitType(int libunitType)
{
    switch (libunitType)
    {
    case 7:
        return QStringLiteral("PROCEDURE");
    case 8:
        return QStringLiteral("FUNCTION");
    case 9:
        return QStringLiteral("PACKAGE");
    case 11:
        return QStringLiteral("PACKAGE BODY");
    case 12:
        return QStringLiteral("TRIGGER");
    case 13:
        return QStringLiteral("TYPE");
    case 14:
        return QStringLiteral("TYPE BODY");
    default:
        return QString();  // 0, a cursor; -1, unknown: an anonymous block
    }
}

int toDebugDbms::unitNamespace(const QString &type)
{
    const QString upper = type.toUpper();
    if (upper == QLatin1String("PACKAGE BODY") || upper == QLatin1String("TYPE BODY"))
        return NamespaceBody;
    if (upper == QLatin1String("TRIGGER"))
        return NamespaceTrigger;
    if (upper.isEmpty())
        return NamespaceNone;
    return NamespaceSpecOrTopLevel;
}

QString toDebugDbms::valueProblem(int result)
{
    switch (result)
    {
    case Success:
    case ErrorNullValue:
        return QString();
    case ErrorNoSuchObject:
        return tr("not available at this line");
    case ErrorNoDebugInfo:
        return tr("the unit has no debug information");
    case ErrorBogusFrame:
        return tr("no such frame");
    case ErrorUnknownType:
        return tr("of a type DBMS_DEBUG cannot read");
    case ErrorIndexedTable:
        return tr("a collection: give an element");
    case ErrorIllegalIndex:
        return tr("no element with this index");
    case ErrorNullCollection:
        return tr("an uninitialized collection");
    case ErrorNameIncomplete:
        return tr("not a single value: open it");
    default:
        return tr("not available (%1)").arg(resultName(result));
    }
}

QString toDebugDbms::cursorText(const QString &value)
{
    static const QRegularExpression format(QStringLiteral("flags:\\s*(-?\\d+)\\s*,\\s*rowcount:\\s*(-?\\d+)"));
    const QRegularExpressionMatch match = format.match(value);
    if (!match.hasMatch())
        return value;
    const int flags = match.captured(1).toInt();
    const int rows = match.captured(2).toInt();
    QStringList parts;
    if (flags & 32)
        parts << tr("not initialized");
    parts << ((flags & 1) ? tr("open") : tr("closed"));
    if (flags & 1)
    {
        if (flags & 2)
            parts << tr("last fetch found a row");
        else if (flags & 4)
            parts << tr("last fetch found nothing");
        parts << tr("%n row(s) fetched", nullptr, rows);
    }
    return parts.join(QStringLiteral(", "));
}

QList<toDebugFrame> toDebugDbms::parseBacktrace(const QString &text)
{
    // Outermost first in the text; the interface counts from where the code is now
    QList<toDebugFrame> frames;
    const QStringList records = text.split(QChar(30), Qt::SkipEmptyParts);
    for (const QString &record : records)
    {
        const QStringList fields = record.split(QChar(31));
        if (fields.size() < 4)
            continue;
        toDebugFrame frame;
        frame.unit.owner = fields.at(0);
        frame.unit.name = fields.at(1);
        frame.unit.type = unitType(fields.at(2).toInt());
        frame.line = fields.at(3).toInt();
        frame.routine = fields.size() > 4 ? fields.at(4) : QString();
        frame.hasSource = true;
        frames.prepend(frame);
    }
    for (int i = 0; i < frames.size(); ++i)
        frames[i].index = i;
    return frames;
}

toDebugDbms::Place toDebugDbms::raisedAt(const QString &error)
{
    Place place;
    // ORA-06512: at "HR.ADD_RAISE", line 12   /   ORA-06512: at line 3
    static const QRegularExpression stored(QStringLiteral("ORA-06512: at \"([^\"]+)\\.([^\"]+)\", line (\\d+)"));
    static const QRegularExpression anonymous(QStringLiteral("ORA-06512: at line (\\d+)"));
    const QStringList lines = error.split(QLatin1Char('\n'));
    for (const QString &line : lines)
    {
        QRegularExpressionMatch match = stored.match(line);
        if (match.hasMatch())
        {
            place.unit.owner = match.captured(1);
            place.unit.name = match.captured(2);
            place.line = match.captured(3).toInt();
            return place;
        }
        match = anonymous.match(line);
        if (match.hasMatch())
        {
            place.line = match.captured(1).toInt();
            return place;
        }
    }
    return place;
}

QString toDebugDbms::firstMessage(const QString &error)
{
    // An error of the client begins with an empty line
    return error.trimmed().section(QLatin1Char('\n'), 0, 0).trimmed();
}

QString toDebugDbms::lobText(const QString &value)
{
    static const QRegularExpression lob(QStringLiteral("^open=[TF], temp=[TF], length=(\\d+), chunksize=\\d+, data=(.*)$"),
                                        QRegularExpression::DotMatchesEverythingOption);
    const QRegularExpressionMatch match = lob.match(value);
    if (!match.hasMatch())
        return value;
    const qint64 length = match.captured(1).toLongLong();
    const QString data = match.captured(2);
    return length > data.size() ? tr("%1... (%2 characters)").arg(data).arg(length) : tr("%1 (%2 characters)").arg(data).arg(length);
}

QString toDebugDbms::runError(const QString &error)
{
    QStringList kept;
    for (const QString &line : error.split(QLatin1Char('\n')))
    {
        const QString trimmed = line.trimmed();
        if (trimmed.startsWith(QLatin1String("error at SQL position"), Qt::CaseInsensitive) || trimmed.startsWith(QLatin1String("last SQL statement"), Qt::CaseInsensitive))
            break;
        if (!trimmed.isEmpty() && !trimmed.startsWith(QLatin1String("Help: ")))
            kept.append(trimmed);
    }
    // The last frame is TOra's own block around the call: not the user's code
    static const QRegularExpression wrapper(QStringLiteral("^ORA-06512: at line \\d+$"));
    if (kept.size() > 2 && wrapper.match(kept.last()).hasMatch())
        kept.removeLast();
    return kept.isEmpty() ? error.trimmed() : kept.join(QLatin1Char('\n'));
}

bool toDebugDbms::assignment(const QString &target, const QString &type, const QString &text, QString *statement, QString *why)
{
    const QString kind = type.trimmed().toUpper();
    const QString value = text.trimmed();
    QString right;
    static const QRegularExpression number(QStringLiteral("^[-+]?(\\d+(\\.\\d*)?|\\.\\d+)([eE][-+]?\\d+)?$"));
    static const QRegularExpression numeric(QStringLiteral(
        "^(NUMBER|INTEGER|INT|SMALLINT|DECIMAL|DEC|NUMERIC|FLOAT|REAL|DOUBLE PRECISION|BINARY_INTEGER|PLS_INTEGER|SIMPLE_INTEGER|NATURAL|NATURALN|POSITIVE|POSITIVEN|SIGNTYPE|BINARY_FLOAT|BINARY_DOUBLE)\\b"));
    if (value.compare(QLatin1String("NULL"), Qt::CaseInsensitive) == 0)
        right = QStringLiteral("NULL");
    else if (numeric.match(kind).hasMatch())
    {
        if (!number.match(value).hasMatch())
        {
            if (why)
                *why = tr("\"%1\" is not a number").arg(value);
            return false;
        }
        right = value;
    }
    else if (kind == QLatin1String("BOOLEAN"))
    {
        if (value.compare(QLatin1String("TRUE"), Qt::CaseInsensitive) != 0 && value.compare(QLatin1String("FALSE"), Qt::CaseInsensitive) != 0)
        {
            if (why)
                *why = tr("a BOOLEAN is TRUE, FALSE or NULL");
            return false;
        }
        right = value.toUpper();
    }
    else
    {
        // Characters, dates (in the session's format, as they are shown) and
        // anything else: the text as a literal, quotes doubled
        right = QLatin1Char('\'') + QString(text).replace(QLatin1Char('\''), QLatin1String("''")) + QLatin1Char('\'');
    }
    if (statement)
        *statement = target + QStringLiteral(" := ") + right + QLatin1Char(';');
    return true;
}
