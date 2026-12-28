// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include "core/toimportrecipe.h"
#include "core/toimportscratch.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QDate>
#include <QtCore/QJsonObject>
#include <QtCore/QTime>

#include <functional>

// Test and apply run the same operation on scratch tables. Roll back tests and
// commit applied changes (docs/RECIPE-FORMAT.md, sections 5–8).
//
// The evidence is made here and nowhere else. What class a step has is
// decided here from what was measured.
//
// Not for the UI thread.
class toImportSteps
{
        Q_DECLARE_TR_FUNCTIONS(toImportSteps)
    public:
        toImportSteps(toImportScratch &scratch, toImportRecipe &recipe);

        struct Outcome
        {
            QString error;          // it could not be run at all
            bool stopped = false;   // run and measured, but not to be applied as it is (a key with several rows)
            QString cls;            // mechanical judgment
            QJsonObject evidence;
            bool ok() const { return error.isEmpty(); }
        };
        // Which items of a judgment step count. None given: all of them
        // (a test measures what was proposed).
        typedef std::function<bool(const toImportRecipe::Step &, const QJsonObject &item)> Items;

        // The working table of every source made from its rows as read,
        // and the tables steps made dropped. Empty, or why not.
        QString start();
        // Runs the step and changes nothing. A step that makes columns and
        // names none gets their ids here ("makes").
        Outcome test(toImportRecipe::Step &step);
        // Runs the step and keeps what it did
        Outcome apply(const toImportRecipe::Step &step, const Items &items = nullptr);
        // Counts up with every change of a working table: a test made at
        // another count is of another table
        int generation() const { return Generation; }

        struct Column
        {
            QString id, heading;
        };
        // The columns of a working table as the steps have left them
        QList<Column> columns(const QString &table);
        bool hasTable(const QString &table);
        qint64 rows(const QString &table);

        // ---- what the operations are made of, for the tests and the profile
        // A text read by a date format of the recipe (5.3): the whole text,
        // a date that exists. baseYear 0: a format with YY is refused.
        static bool readDate(const QString &text, const QString &format, int baseYear, QDate &date, QTime &time, bool &hasTime);
        // The format with day and month exchanged; nothing when it has not
        // both, or begins with the year
        static QString dayMonthExchanged(const QString &format);
        // A text as a plain number ("-1234.5") under the keys of
        // number_format; `forms` gets the name of every form it took
        static bool readNumber(const QString &text, const QJsonObject &keys, QString &plain, QStringList &forms);
        // Both sides of a comparison made alike (6.5, compare)
        static QString compared(const QString &text, const QStringList &how);
        // The names of the characters of 6.3 found in a text
        static QStringList charactersIn(const QString &text);
        // The shape of a text: 9 for a digit, A for a letter, the rest itself
        static QString shapeOf(const QString &text);
        /** The evidence of a step for a reader who may see no value of the
         *  files: counts stay, a text that may be a value is given as its
         *  shape. The names of columns stay. */
        static QJsonObject shapesOnly(const QJsonObject &evidence);

    private:
        struct Run;
        Outcome run(const toImportRecipe::Step &step, bool keep, const Items &items);
        void perform(Run &run);
        QString nextColumn(const QString &table, int offset = 0);

        toImportScratch &Scratch;
        toImportRecipe &Recipe;
        int Generation = 0;
};
