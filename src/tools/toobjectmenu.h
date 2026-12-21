// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
#pragma once

#include "core/tosqlliteral.h"

#include <QtCore/QList>
#include <QtCore/QObject>
#include <QtCore/QString>
#include <QtCore/QStringList>

class QComboBox;
class QMenu;
class QWidget;
class toConnection;
class toObjectChange;

/** The changes to one table and to what belongs to it, as entries of a
 * menu: the table itself, its columns, its constraints, its indexes. Every
 * entry opens a toObjectChange, so nothing is sent before its statements
 * were shown. An entry is there only where the database has a statement
 * for it; a menu left without entries hides itself.
 *
 * Lives as long as the menu it fills (its parent).
 */
class toObjectMenu : public QObject
{
        Q_OBJECT;
    public:
        /** @param window what the windows of the entries belong to */
        toObjectMenu(toConnection &connection, const QString &schema, const QString &table, QWidget *window, QObject *parent);

        void table(QMenu *menu);
        void columns(QMenu *menu);
        void constraints(QMenu *menu);
        void indexes(QMenu *menu);
        void triggers(QMenu *menu);
        void statistics(QMenu *menu);
    signals:
        /** A text to be put before the user in an editor, not sent: a trigger to write */
        void scriptWanted(const QString &text);
        /** A table came, went or changed its name */
        void listChanged();
    private:
        // a name as typed: quoted only where the database would not take it bare
        QString quoted(const QString &bare) const;
        // "a, b" as typed to a list of names for a statement
        QString quotedList(const QString &typed) const;
        // shows the window until its statements are done or it is given up
        // @param done what the status line says after it, in place of the statements
        bool ask(toObjectChange &window, bool list, const QString &done = QString());
        // name, ENABLED or DISABLED, and the name as a statement writes it
        QString triggersSql() const;
        QComboBox *triggerChoice(toObjectChange &window) const;
        // "disabled", "fires on a replica only": the dictionary's word for a trigger's state, in plain words
        static QString stateWord(const QString &state);
        QString columnsSql() const;
        // name, kind as the dictionary's letter, and on Oracle whether it is enabled
        QString constraintsSql() const;
        QString indexesSql() const;
        static QString kindWord(const QString &kind);
        // a box to choose one of them, filled when the dictionary has answered
        QComboBox *choice(toObjectChange &window, const QString &label, const QString &sql, const QString &none) const;
        QComboBox *constraintChoice(toObjectChange &window) const;

        toConnection &Connection;
        QString Schema, Name, Owner, Full;
        QWidget *Parent;
        bool Oracle, MySql, Postgres;
        toSqlLiteral::Dialect Dialect;
};
