// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include <functional>

#include "tools/toimportengine.h"
#include "widgets/totoolwidget.h"

#include <QtCore/QJsonArray>
#include <QtCore/QJsonObject>
#include <QtCore/QDateTime>
#include <QtCore/QTemporaryFile>

#include <memory>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;
class QTabWidget;
class QTableWidget;
class QTimer;
class toImportAssist;
class toImportPending;

// Map CSV, workbook or clipboard columns to a target table and preview
// validation errors. toImportEngine reads, validates and loads off the UI
// thread. Validate every value before writing.
class toImportData : public toToolWidget
{
        Q_OBJECT;
    public:
        toImportData(QWidget *parent, toConnection &connection);
        ~toImportData() override;

        // As the user would: the file to read, the table to load into ("schema.table")
        void setFile(const QString &path);
        void setTable(const QString &name);
        // Nothing runs and nothing waits to run
        bool idle() const;
        const toImportCheckResult &checkResult() const { return Check; }
        const toImportLoadResult &loadResult() const { return Loaded; }
        bool checked() const { return Checked; }
        // What the Check column says for each column of the table, and
        // whether it is shown as a problem (red) or as passing
        QJsonArray checkLines() const;
        toImport::Mapping mapping() const;

        bool hasTransaction() const override;

        // Reuse the current folder's import and show Pending Changes. Switching
        // folders ends the previous session and releases its scratch database.
        toImportAssist *beginAssist(const QString &folder);
        toImportAssist *assist() const { return Assist; }
        // A table of the assisted import's work copy in place of a file:
        // what is checked and loaded is the work copy as the approved steps
        // left it. false: there is no such table.
        bool setWorkTable(const QString &id);
        QString workTable() const { return WorkTable; }
        // the mode chosen in the window: 0 insert, 1 update, 2 merge, 3 delete
        int chosenMode() const;
        // the choices of the load as a recipe keeps them: good_rows_only, commit (end, every, none), every
        QJsonObject chosenOptions() const;
        // The assisted import reads the file by another block of rows: shown here when it is the file in the window
        void followBlock(const QString &file, qint64 headerRow, qint64 firstRow, qint64 lastRow);
        bool hasTable() const { return HaveTable; }
        const toImport::Table &targetTable() const { return Table; }
        // The file chosen in the window, or nothing
        QString filePath() const { return Path; }
        toImportPending *pendingChanges() const { return Pending; }

    public slots:
        void browse();
        void paste();
        void mapByHeading();
        void mapByPosition();
        void clearMapping();
        void check();
        // Shows the first formula results the workbook does not confirm, and asks whether they are taken
        void confirmFormulas();
        void load();
        void cancel();
        void commit();
        void rollback();
        // Asks where, and writes the cleaned copy there
        void saveCopyAsked();

    public:
        // The same for the assistant's tool: the user is asked where, in
        // TOra's dialog, and `then` hears how it ended (no path: the user
        // gave no name, or why it was refused)
        void saveCopyChosen(const std::function<void(const QString &path, qint64 rows, const QString &error)> &then);
        // Load for the assistant: what the window is set to, the rows left
        // uncommitted for the user to Commit or Roll back. A load that would
        // empty the table first or write a file is the user's own. `then`
        // hears why not, or the result.
        void loadUncommitted(bool goodRowsOnly, const std::function<void(const QString &refused, const toImportLoadResult &result)> &then);
        // What the window's own session sees in the table of the last load,
        // not committed yet: its count and first rows. Reads only.
        void lookLoaded(int rows, const std::function<void(const QJsonObject &seen)> &then);

    public:
        // The cleaned copy: the rows the last load put into the table, as
        // they went in, in a file of the kind of the original. Offered once
        // those rows are in the table for good.
        bool copyOffered() const;
        // Where it goes by default: beside the original, named _cleaned
        QString copyDefault() const;
        // How a text file of it is written: as the original is, or - set
        // in `other` - as UTF-8 with a byte order mark because a value of
        // the rows does not fit the original's Windows-1252
        toImportCopy::Text copyText(bool *other = nullptr) const;
        // Save a workbook (.xlsx) or text copy. Return an immediate error or
        // report completion via `then`. Never overwrite sources. Confirm
        // replacement unless the dialog already did so (mayReplace).
        QString saveCopy(const QString &file, bool mayReplace,
                         const std::function<void(const QString &path, qint64 rows, const QString &error)> &then = {});

    protected:
        void closeEvent(QCloseEvent *event) override;

    private slots:
        void slotWindowActivated(toToolWidget *) override {}
        void previewed(const toImportPreview &preview);
        void described(const toImport::Table &table);
        void checkDone(const toImportCheckResult &result);
        void loadDone(const toImportLoadResult &result);
        void ended(bool committed, const QString &error);
        void copySaved(const QString &path, qint64 rows, const QString &error);
        void progress(qint64 rows, qint64 failing, qint64 done);
        void fileSettingsChanged();
        void changed();
        void showRows();
        void showNote();
        void remap();
        void forget();
        void otherFile();

    private:
        void pump();
        void startLoad();
        // The files of the work copy were read again before a load: why it may not start, or nothing
        void sourcesRead(const QString &refused);
        void readHeadings();
        QStringList headingsOf(const QList<toImportRow> &rows) const;
        int headingRow(const QList<toImportRow> &rows) const;
        void guessHeadings();
        bool savedAgain(const toImportPreview &read) const;
        void takeTable(const toImport::Table &now);
        void take(const toImportPreview &preview, bool again);
        QStringList shape() const;
        void fillMapping(const toImport::Mapping &mapping);
        void suggestFormats(int row);
        void showFormat(int row);
        void showChecks();
        void showFailures();
        void updateButtons();
        toImportFile file() const;
        toImportOptions options() const;
        int fileColumns() const;
        QStringList problems() const;
        void promises();
        static QString letters(int column);

        toImportEngine *Engine;
        // top
        QLineEdit *FileEdit, *TableEdit;
        QComboBox *SheetCombo, *DelimiterCombo, *EncodingCombo;
        QSpinBox *HeaderSpin, *FirstSpin, *LastSpin;
        QLabel *FileNote;
        // mapping
        QTableWidget *Map;
        // rows and failures
        QCheckBox *OnlyFailing;
        QTableWidget *Rows, *Failures;
        QLabel *FailureNote;
        QTabWidget *Lower;
        QString WorkTable;          // of the assisted import, when that is what is loaded
        int WorkGeneration = -1;
        void workChanged();
        QTimer *HeldTimer;          // rows loaded and not committed: how long they have held their locks
        QDateTime HeldSince;
        void heldCheck();
        toImportAssist *Assist = nullptr;
        toImportPending *Pending = nullptr;
        // bottom
        QComboBox *ModeCombo, *LoadCombo, *CommitCombo, *BeforeCombo, *OutputCombo;
        QSpinBox *EverySpin;
        QLabel *Status;
        enum Tone { Plain, Good, Waiting, Problem };
        void say(const QString &text, Tone tone = Plain);
        bool sure(bool committing);
        QPushButton *CheckButton, *LoadButton, *CancelButton, *CommitButton, *RollbackButton, *CopyButton, *FormulaButton;
        // of the load whose rows the copy holds: the user's file the rows
        // came from, how a text file of it is written, the files that are
        // never written over
        QString CopyOriginal;
        toImportCopy::Text CopyText;
        QStringList CopyNever;
        std::function<void(const QString &, qint64, const QString &)> CopyThen;
        std::function<void(const QString &, const toImportLoadResult &)> LoadThen;
        std::function<void(const QJsonObject &)> LookThen;
        QTimer *CheckTimer;

        std::unique_ptr<QTemporaryFile> Clipboard;  // what was pasted, as a file
        QString Path;
        toImportPreview Preview;
        bool HavePreview = false, HaveTable = false;
        bool AutoHeader = true;     // the heading row is TOra's guess until the user sets it
        bool SavedAgain = false;    // with other sheets or columns, while it was open here
        bool TableChanged = false;  // the table's columns, since they were first read here
        QString SheetGone;          // the sheet that was chosen, when the file has it no more
        bool Filling = false;       // widgets are being set by the program
        QStringList Headings;
        QStringList MappedShape;    // the table and file columns the mapping in the grid was made for
        toImport::Table Table;
        QList<toImport::Transform> Transforms;
        QStringList Notes;          // per table column: what a suggestion assumed
        QStringList Lost;           // per table column: why its source is not in the file any more; Load waits for the user's choice
        QStringList Gone;           // what the mapping had for columns that left the table; Load waits until the user has set a source or the key
        QList<bool> Undecided;      // per table column: no one format reads its values, or two do, and the user has not chosen
        QList<bool> Chosen;         // per table column: the user chose its format, and what the file's values suggest is not taken
        /** The formats as every row of the file has them (the check's
         * readings), for the columns whose format the user has not chosen.
         * True if one changed: the check ran with another format. */
        bool takeReadings();
        toImportCheckResult Check;
        toImportLoadResult Loaded;
        toImportOptions LoadWith;   // the choices as they were when the load was asked for
        QString LoadedInto;     // the table of the last load, as its statements name it
        bool Checked = false;
        /** The file and sheet whose unconfirmed formula results the user
         * took; of any other, and of the file saved again, they read as
         * errors. */
        QByteArray TakenOf;     // the file's SHA-256
        QString TakenSheet;
        bool formulasTaken() const;
        /** Formula results the workbook does not confirm, in the file
         * columns that are mapped to a table column, as the check found. */
        qint64 unconfirmedMapped() const;
        bool WantPreview = false, WantDescribe = false, WantCheck = false, WantLoad = false;
        QString Running;            // "check", "load"... or nothing
};
