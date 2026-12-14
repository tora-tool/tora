// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "core/toscriptoutput.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QVector>

QString toScriptOutput::cell(const QString &value)
{
    QString text = value;
    for (QChar &c : text)
        if (c == QLatin1Char('\n') || c == QLatin1Char('\r') || c == QLatin1Char('\t'))
            c = QLatin1Char(' ');
    if (text.size() > MostWidth)
        text = text.left(MostWidth - 1) + QChar(0x2026);
    return text;
}

QString toScriptOutput::table(const QStringList &headings, const QList<QStringList> &rows, const QList<bool> &numeric)
{
    const int columns = headings.size();
    if (columns == 0)
        return QString();
    QVector<int> widths(columns, 1);
    QList<QStringList> cells;
    cells.reserve(rows.size());
    for (int c = 0; c < columns; c++)
        widths[c] = qMax(1, cell(headings.at(c)).size());
    for (const QStringList &row : rows)
    {
        QStringList line;
        for (int c = 0; c < columns; c++)
        {
            line << cell(row.value(c));
            widths[c] = qMax(widths[c], line.last().size());
        }
        cells << line;
    }
    const auto write = [&](const QStringList &line)
    {
        QString text;
        for (int c = 0; c < columns; c++)
        {
            const QString value = c < line.size() ? line.at(c) : QString();
            const bool right = numeric.value(c, false);
            if (c > 0)
                text += QLatin1Char(' ');
            // the last column is not filled out with spaces
            if (right)
                text += value.rightJustified(widths[c]);
            else if (c == columns - 1)
                text += value;
            else
                text += value.leftJustified(widths[c]);
        }
        return text + QLatin1Char('\n');
    };
    QStringList heads, dashes;
    for (int c = 0; c < columns; c++)
    {
        heads << cell(headings.at(c));
        dashes << QString(widths[c], QLatin1Char('-'));
    }
    QString text = write(heads);
    // the dashes are as wide as their columns whichever way the values stand
    text += dashes.join(QLatin1Char(' ')) + QLatin1Char('\n');
    for (const QStringList &line : cells)
        text += write(line);
    return text;
}

QString toScriptOutput::counted(qint64 rows, bool more)
{
    if (more)
        return QCoreApplication::translate("toScriptOutput", "The first %1 rows are shown; there are more.").arg(rows);
    if (rows == 0)
        return QCoreApplication::translate("toScriptOutput", "no rows selected");
    if (rows == 1)
        return QCoreApplication::translate("toScriptOutput", "1 row selected.");
    return QCoreApplication::translate("toScriptOutput", "%1 rows selected.").arg(rows);
}
