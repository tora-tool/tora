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
#include "core/toimportsteps.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QDateTime>
#include <QtCore/QHash>
#include <QtCore/QSet>

#include <functional>
#include <memory>

// Store approvals in TOra settings because a recipe's "approved" field is
// editable (docs/RECIPE-FORMAT.md, section 5.5).
class toImportApprovals
{
    public:
        virtual ~toImportApprovals() = default;
        virtual bool given(const QString &digest) const = 0;
        virtual void record(const QString &digest, const QString &at) = 0;
};

class toImportApprovalsMemory : public toImportApprovals
{
    public:
        bool given(const QString &digest) const override { return Digests.contains(digest); }
        void record(const QString &digest, const QString &) override { Digests << digest; }
    private:
        QSet<QString> Digests;
};

// Only Pending Changes can construct the token required to approve, decline or
// undo a step. The importuser test enforces this boundary outside the test
// fixture.
class toImportUser
{
    private:
        toImportUser() = default;
        friend class toImportPending;
        friend struct toImportUserForTests;
};

// An assisted import owns its source list, scratch database and recipe.
//
// 1. Open sources read-only. Recheck their hashes before testing, proposing or
// applying a step. Reload changed files before continuing.
// 2. Apply a step only if TOra recorded user approval for its current digest and
// source hashes. Use evidence measured by TOra.
//
// Not for the UI thread: reading a file and running a step take time.
class toImportSession
{
        Q_DECLARE_TR_FUNCTIONS(toImportSession)
    public:
        // folder: where the recipe and its files are; scratch: TOra's folder for scratch databases
        toImportSession(const QString &folder, const QString &scratch, toImportApprovals &store);
        ~toImportSession();

        // Every one of these returns nothing, or why not.

        // ---- sources
        // A sheet of a workbook or a text file of the folder, read into
        // the scratch database. sheet: its name, or nothing for the first.
        // lastRow 0: to the end.
        QString addSource(const QString &id, const QString &file, const QString &sheet, qint64 headerRow, qint64 firstRow, qint64 lastRow);
        // The block of data of a source set anew (its row of headings, its
        // first and last row), after a look at the sheet. Only while no
        // step works on the source.
        QString setBlock(const QString &id, qint64 headerRow, qint64 firstRow, qint64 lastRow);
        // Rule one: every file is what was read. thorough: by its hash,
        // else by its size and time (and by its hash when those moved).
        QString checkSources(bool thorough);

        // ---- from a test to a pending step
        QString test(const toImportRecipe::Step &step, QString &testId, toImportSteps::Outcome &outcome);
        // The step of a test becomes a pending step of the recipe, with
        // TOra's evidence and class. Refused when a working table changed
        // since the test.
        QString propose(const QString &testId, const QString &note, QString &stepId);

        // ---- the user's, from the window only
        // Several at once only when all are mechanical
        QString approve(const toImportUser &, const QStringList &stepIds);
        // The items of a judgment step (pairs of a map, matches of a
        // lookup) by their place in its list; the step with them
        QString approveItems(const toImportUser &, const QString &stepId, const QList<int> &items);
        // The step leaves the recipe
        QString decline(const toImportUser &, const QString &stepId);
        // The approval is taken back; the step stays, pending
        QString takeBack(const toImportUser &, const QString &stepId);

        enum State
        {
            Pending,            // waits for the user
            ApprovedElsewhere,  // the file says approved, this TOra has no record of it: pending
            Approved,           // approved here, not applied yet
            Applied
        };
        State state(const toImportRecipe::Step &step) const;
        State state(const toImportRecipe::Step &step, const QJsonObject &item) const;
        // Why a step is pending again ("changed by an earlier step"), or nothing
        QString reason(const QString &stepId) const { return Reasons.value(stepId); }
        // Steps the user declined: gone from the recipe, and told to the one who proposed them
        const QList<QJsonObject> &declined() const { return DeclinedSteps; }

        // ---- applying what is approved
        struct Result
        {
            QString step;
            toImportSteps::Outcome outcome;
            bool differsFromTest = false;   // measured other numbers than its evidence said
            bool lostApproval = false;      // changed by an earlier step: pending again, not applied
        };
        // The working tables made again from the sources with every
        // approved step in the recipe's order. Pending steps are passed over.
        QString apply(QList<Result> &results);

        // ---- the file
        // <name>.tora-recipe.json in the folder, written whole or not at all
        QString save(const QString &name);
        // A recipe of the folder; its sources are read again
        QString open(const QString &name);
        // The path of an output of the recipe: inside the folder, and never a source
        QString outputPath(const QString &file, QString &error) const;

        toImportRecipe &recipe() { return Recipe; }
        // The version of the program, as a recipe names the one that wrote it
        static QString ProgramVersion;
        // Replace the recipe's previous load for this working table. Map each
        // target column to a source position, constant or sequence.
        struct LoadColumn { QString name; int column = -1; QString constant, sequence; };
        QString setLoad(const QString &from, const QString &schema, const QString &table, const QString &mode, const QStringList &keys,
                        const QList<LoadColumn> &columns, const QJsonObject &options = QJsonObject());
        toImportSteps &steps() { return *Steps; }
        toImportScratch &scratch() { return Scratch; }
        QString folder() const { return Folder; }
        // What was done, for the activity log: approvals above all
        std::function<void(const QString &)> log;

        // Whether two evidences measured the same (samples and times aside)
        static bool sameNumbers(const QJsonObject &a, const QJsonObject &b);

    private:
        struct Tested
        {
            toImportRecipe::Step step;
            toImportSteps::Outcome outcome;
            int generation = 0;
        };
        struct Seen
        {
            qint64 size = 0;
            QDateTime modified;
        };
        bool approvalHolds(const toImportRecipe::Approval &approval, const QString &digest, const QStringList &reads) const;
        toImportRecipe::Approval approvalFor(const QString &digest, const QStringList &reads, const QString &how);
        QString readSource(toImportRecipe::Source &source);
        void describeColumns(toImportRecipe::Source &source, int count);
        void say(const QString &text) { if (log) log(text); }

        QString Folder, ScratchFolder;
        toImportApprovals &Store;
        toImportScratch Scratch;
        toImportRecipe Recipe;
        std::unique_ptr<toImportSteps> Steps;
        QHash<QString, Tested> Tests;
        int LastTest = 0;
        QHash<QString, Seen> Files;         // by source id
        QSet<QString> AppliedSteps;
        QHash<QString, QString> Reasons;
        QList<QJsonObject> DeclinedSteps;   // what the user declined, for the one who proposed it to see
        QString Stopped;                    // rule one broken: why nothing runs
};
