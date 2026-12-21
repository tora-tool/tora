// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include "core/tora_export.h"

#include <QtCore/QJsonObject>
#include <QtCore/QList>
#include <QtCore/QObject>
#include <QtCore/QString>
#include <QtCore/QStringList>

#include <functional>

/** A part of the main window, outside the tools, that the user works with
 * and that is no menu entry, drop-down, tab set or plain list: the pages of
 * a side column, a switch, a tree with paths. Whatever draws the window
 * says what it has by making these as children of the window; the assistant
 * lists and sets them beside the controls of the tool in front, and never
 * asks which workspace drew them. */
class TORA_EXPORT toShellPart : public QObject
{
        Q_OBJECT;
    public:
        enum Kind
        {
            Choice,   // one of a few: options(), current(), choose()
            Toggle,   // "on" or "off"
            List,     // rows by their text or path
            Panel     // only read: read()
        };
        toShellPart(const QString &id, const QString &label, Kind kind, QObject *parent)
            : QObject(parent)
            , id(id)
            , label(label)
            , kind(kind)
        {
        }

        const QString id, label;
        const Kind kind;
        /** It shows now. Not set: always. */
        std::function<bool()> shown;
        /** What may be chosen, at most so many. */
        std::function<QStringList(int)> options;
        std::function<QString()> current;
        /** Choose as the user would. @return why not, or empty */
        std::function<QString(const QString &)> choose;
        /** What a panel shows, as text. */
        std::function<QJsonObject()> read;

        /** Those of a window that show now. */
        static QList<toShellPart*> of(const QObject *window)
        {
            QList<toShellPart*> parts;
            if (window)
                for (toShellPart *part : window->findChildren<toShellPart*>())
                    if (!part->shown || part->shown())
                        parts << part;
            return parts;
        }
};
