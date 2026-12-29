// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "core/toquestion.h"
#include "tools/toimportdata.h"
#include "widgets/towraplayout.h"

#include "assistant/toassistantlog.h"
#include "core/toconnection.h"
#include "core/toimportsql.h"
#include "core/torowsmessage.h"
#include "core/totool.h"
#include "core/utils.h"
#include "core/toconfiguration.h"
#include "core/tomainwindow.h"
#include "tools/toimportassist.h"
#include "tools/toimportpending.h"

#include <QtCore/QDir>
#include <QtCore/QJsonObject>
#include <QtCore/QLocale>
#include <QtCore/QSettings>
#include <QtCore/QTimer>
#include <QtGui/QClipboard>
#include <QtGui/QCloseEvent>
#include <QtWidgets/QApplication>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QGridLayout>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QHeaderView>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QMenu>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QSpinBox>
#include <QtWidgets/QSplitter>
#include <QtWidgets/QTabBar>
#include <QtWidgets/QTabWidget>
#include <QtWidgets/QTableWidget>
#include <QtWidgets/QToolButton>
#include <QtWidgets/QVBoxLayout>

using namespace toImport;

class toImportDataTool : public toTool
{
    public:
        toImportDataTool()
            : toTool(125, "Import Table Data") { }
        const char *menuItem() override
        {
            return "Import Table Data";
        }
        bool canHandle(const toConnection &conn) override
        {
            Dialect dialect;
            return toImportEngine::dialectOf(conn, dialect);
        }
        toToolWidget *toolWindow(QWidget *parent, toConnection &connection) override
        {
            return new toImportData(parent, connection);
        }
        void closeWindow(toConnection &) override {}

    private:
        const char *iconName(void) override
        {
            return "importdata";
        }
};

static toImportDataTool ImportDataTool;

namespace
{
// the columns of the mapping
enum { MapName, MapType, MapRequired, MapKey, MapSource, MapConstant, MapFormat, MapOptions, MapCheck, MapColumns };

// The red of what fails, readable on a light and on a dark list
static QColor failInk(const QPalette &colors)
{
    return colors.color(QPalette::Base).lightness() < 128 ? QColor(0xF0, 0x80, 0x78) : QColor(0xC0, 0x20, 0x20);
}

// what a source combo holds for an entry
const int SourceKind = Qt::UserRole, SourceColumn = Qt::UserRole + 1, SourceName = Qt::UserRole + 2;

QString grouped(qint64 n)
{
    return QLocale().toString(n);
}

struct NumberFormat
{
    const char *shown;
    char decimal;
    const char *thousands;
};
const NumberFormat NumberFormats[] = { { "1234.56", '.', "" }, { "1,234.56", '.', "," }, { "1234,56", ',', "" }, { "1.234,56", ',', "." }, { "1 234,56", ',', " " } };
}

toImportData::toImportData(QWidget *main, toConnection &connection)
    : toToolWidget(ImportDataTool, "importdata.html", main, connection, "toImportData")
{
    Engine = new toImportEngine(connection, this);
    connect(Engine, &toImportEngine::previewed, this, &toImportData::previewed);
    connect(Engine, &toImportEngine::described, this, &toImportData::described);
    connect(Engine, &toImportEngine::checked, this, &toImportData::checkDone);
    connect(Engine, &toImportEngine::loaded, this, &toImportData::loadDone);
    connect(Engine, &toImportEngine::transactionEnded, this, &toImportData::ended);
    connect(Engine, &toImportEngine::copySaved, this, &toImportData::copySaved);
    connect(Engine, &toImportEngine::looked, this, [this](qint64 count, const QJsonArray &columns, const QJsonArray &rows, const QString &error)
    {
        Running.clear();
        updateButtons();
        const auto then = LookThen;
        LookThen = nullptr;
        if (!then)
            return;
        if (!error.isEmpty())
            return then(QJsonObject { { "error", error } });
        then(QJsonObject { { "table", LoadedInto }, { "rows_in_the_table_as_this_session_sees_it", double(count) },
                           { "columns", columns }, { "first_rows", rows },
                           { "note", "read in the import window's own session: rows it loaded and has not committed are in it. "
                                     "Commit and Rollback there are the user's." } });
    });
    connect(Engine, &toImportEngine::progress, this, &toImportData::progress);

    CheckTimer = new QTimer(this);
    CheckTimer->setSingleShot(true);
    CheckTimer->setInterval(400);
    connect(CheckTimer, &QTimer::timeout, this, [this]()
    {
        WantCheck = true;
        pump();
    });

    QWidget *top = new QWidget(this);
    top->setObjectName("importTop");
    QGridLayout *grid = new QGridLayout(top);
    grid->setContentsMargins(4, 4, 4, 0);

    // --- the file
    grid->addWidget(new QLabel(tr("File"), top), 0, 0);
    FileEdit = new QLineEdit(top);
    FileEdit->setObjectName("importFile");
    FileEdit->setToolTip(tr("The CSV file or Excel workbook (.xlsx) to load"));
    connect(FileEdit, &QLineEdit::editingFinished, this, [this]()
    {
        if (!WorkTable.isEmpty() && FileEdit->text() == tr("(work copy) %1").arg(WorkTable))
            return;
        if (FileEdit->text() != Path && !(Clipboard && FileEdit->text() == tr("(clipboard)")))
            setFile(FileEdit->text());
    });
    grid->addWidget(FileEdit, 0, 1, 1, 5);
    QPushButton *browseButton = new QPushButton(tr("Browse..."), top);
    browseButton->setObjectName("importBrowse");
    browseButton->setToolTip(tr("Choose the file to load"));
    connect(browseButton, &QPushButton::clicked, this, &toImportData::browse);
    grid->addWidget(browseButton, 0, 6);
    QPushButton *pasteButton = new QPushButton(tr("From Clipboard"), top);
    pasteButton->setObjectName("importPaste");
    pasteButton->setToolTip(tr("Load the rows copied to the clipboard from a spreadsheet"));
    connect(pasteButton, &QPushButton::clicked, this, &toImportData::paste);
    grid->addWidget(pasteButton, 0, 7);

    // these go on in a second line in a narrow window
    toWrapLayout *details = new toWrapLayout;
    const auto labeled = [&](const QString &text, QWidget *widget, const QString &tip)
    {
        QWidget *pair = new QWidget(top);
        QHBoxLayout *both = new QHBoxLayout(pair);
        both->setContentsMargins(0, 0, 0, 0);
        QLabel *label = new QLabel(text, pair);
        label->setBuddy(widget);
        widget->setToolTip(tip);
        both->addWidget(label);
        both->addWidget(widget);
        details->addWidget(pair);
    };
    SheetCombo = new QComboBox(top);
    SheetCombo->setObjectName("importSheet");
    SheetCombo->setMinimumContentsLength(12);
    labeled(tr("Sheet"), SheetCombo, tr("The sheet of the workbook to load"));
    HeaderSpin = new QSpinBox(top);
    HeaderSpin->setObjectName("importHeaderRow");
    HeaderSpin->setRange(0, 1000000);
    HeaderSpin->setSpecialValueText(tr("none"));
    labeled(tr("Heading row"), HeaderSpin, tr("The row of the file that holds the column headings; none if it has no headings"));
    FirstSpin = new QSpinBox(top);
    FirstSpin->setObjectName("importFirstRow");
    FirstSpin->setRange(1, 2000000000);
    labeled(tr("First data row"), FirstSpin, tr("The first row of the file to load"));
    LastSpin = new QSpinBox(top);
    LastSpin->setObjectName("importLastRow");
    LastSpin->setRange(0, 2000000000);
    LastSpin->setSpecialValueText(tr("end"));
    labeled(tr("Last row"), LastSpin, tr("The last row of the file to load; the end of the file unless set"));
    DelimiterCombo = new QComboBox(top);
    DelimiterCombo->setObjectName("importDelimiter");
    DelimiterCombo->addItem(tr("detected"), QString());
    DelimiterCombo->addItem(tr("comma"), QStringLiteral(","));
    DelimiterCombo->addItem(tr("semicolon"), QStringLiteral(";"));
    DelimiterCombo->addItem(tr("tab"), QStringLiteral("\t"));
    DelimiterCombo->addItem(tr("pipe"), QStringLiteral("|"));
    labeled(tr("Delimiter"), DelimiterCombo, tr("What separates the fields of a text file"));
    EncodingCombo = new QComboBox(top);
    EncodingCombo->setObjectName("importEncoding");
    EncodingCombo->addItem(tr("detected"), -1);
    EncodingCombo->addItem(QStringLiteral("UTF-8"), int(toCsvReader::Utf8));
    EncodingCombo->addItem(QStringLiteral("UTF-16 LE"), int(toCsvReader::Utf16LE));
    EncodingCombo->addItem(QStringLiteral("UTF-16 BE"), int(toCsvReader::Utf16BE));
    EncodingCombo->addItem(QStringLiteral("Windows-1252"), int(toCsvReader::Windows1252));
    labeled(tr("Encoding"), EncodingCombo, tr("The character encoding of a text file"));
    grid->addLayout(details, 1, 1, 1, 7);
    FileNote = new QLabel(top);
    FileNote->setObjectName("importFileNote");
    FileNote->setWordWrap(true);
    grid->addWidget(FileNote, 2, 1, 1, 7);
    for (QComboBox *combo : { SheetCombo, DelimiterCombo, EncodingCombo })
        connect(combo, &QComboBox::activated, this, &toImportData::fileSettingsChanged);
    connect(HeaderSpin, &QSpinBox::valueChanged, this, [this]()
    {
        if (Filling)
            return;
        AutoHeader = false;
        // the data begin under the headings unless the user said otherwise
        if (FirstSpin->value() <= HeaderSpin->value())
        {
            Filling = true;
            FirstSpin->setValue(HeaderSpin->value() + 1);
            Filling = false;
        }
        readHeadings();
        if (HavePreview)
            showNote();
        remap();
        changed();
    });
    connect(FirstSpin, &QSpinBox::valueChanged, this, &toImportData::changed);
    connect(LastSpin, &QSpinBox::valueChanged, this, &toImportData::changed);

    // --- the table
    grid->addWidget(new QLabel(tr("Table"), top), 3, 0);
    TableEdit = new QLineEdit(top);
    TableEdit->setObjectName("importTable");
    TableEdit->setToolTip(tr("The table to load into, as SCHEMA.TABLE; without a schema, the connection's own"));
    connect(TableEdit, &QLineEdit::editingFinished, this, [this]() { setTable(TableEdit->text()); });
    grid->addWidget(TableEdit, 3, 1, 1, 3);
    QPushButton *headingButton = new QPushButton(tr("Map by Heading"), top);
    headingButton->setObjectName("importMapByHeading");
    headingButton->setToolTip(tr("Give every table column the file column of the same name"));
    connect(headingButton, &QPushButton::clicked, this, &toImportData::mapByHeading);
    grid->addWidget(headingButton, 3, 5);
    QPushButton *positionButton = new QPushButton(tr("Map by Position"), top);
    positionButton->setObjectName("importMapByPosition");
    positionButton->setToolTip(tr("Give the first table column the first file column, and so on"));
    connect(positionButton, &QPushButton::clicked, this, &toImportData::mapByPosition);
    grid->addWidget(positionButton, 3, 6);
    QPushButton *clearButton = new QPushButton(tr("Clear Mapping"), top);
    clearButton->setObjectName("importClearMapping");
    clearButton->setToolTip(tr("Take the source from every table column"));
    connect(clearButton, &QPushButton::clicked, this, &toImportData::clearMapping);
    grid->addWidget(clearButton, 3, 7);
    grid->setColumnStretch(1, 1);
    layout()->addWidget(top);

    // --- mapping, rows, failures
    QSplitter *splitter = new QSplitter(Qt::Vertical, this);
    Map = new QTableWidget(0, MapColumns, splitter);
    Map->setObjectName("importMapping");
    Map->setHorizontalHeaderLabels({ tr("Column"), tr("Type"), tr("Required"), tr("Key"), tr("Source"), tr("Constant"), tr("Format"), tr("Options"), tr("Check") });
    Map->verticalHeader()->hide();
    Map->setSelectionMode(QAbstractItemView::NoSelection);
    Map->horizontalHeader()->setStretchLastSection(true);
    // in a low window the two panes below give way first: three columns of the table stay whole above the scroll bar
    Map->setMinimumHeight(Map->horizontalHeader()->sizeHint().height() + 3 * Map->verticalHeader()->defaultSectionSize()
                          + Map->style()->pixelMetric(QStyle::PM_ScrollBarExtent) + 2 * Map->frameWidth());
    Map->horizontalHeaderItem(MapKey)->setToolTip(tr("The columns rows are found by for Update, Merge and Delete"));
    Map->horizontalHeaderItem(MapRequired)->setToolTip(tr("NOT NULL without a default: something has to feed it"));
    connect(Map, &QTableWidget::itemChanged, this, [this](QTableWidgetItem *item)
    {
        if (!Filling && item->column() == MapKey)
        {
            Gone.clear();
            changed();
        }
    });

    QWidget *rowsPane = new QWidget(splitter);
    QVBoxLayout *rowsLayout = new QVBoxLayout(rowsPane);
    rowsLayout->setContentsMargins(0, 0, 0, 0);
    OnlyFailing = new QCheckBox(tr("Only failing rows"), rowsPane);
    OnlyFailing->setObjectName("importOnlyFailing");
    OnlyFailing->setToolTip(tr("Show the rows that fail the check, not the first rows of the file"));
    connect(OnlyFailing, &QCheckBox::toggled, this, &toImportData::showRows);
    rowsLayout->addWidget(OnlyFailing);
    Rows = new QTableWidget(rowsPane);
    Rows->setObjectName("importRows");
    Rows->setEditTriggers(QAbstractItemView::NoEditTriggers);
    Rows->verticalHeader()->hide();
    rowsLayout->addWidget(Rows);

    HeldTimer = new QTimer(this);
    HeldTimer->setInterval(20000);
    connect(HeldTimer, &QTimer::timeout, this, &toImportData::heldCheck);
    // the failures of the check, and beside them what an assisted import proposes
    Lower = new QTabWidget(splitter);
    Lower->setObjectName("importLower");
    Lower->setDocumentMode(true);
    QWidget *failuresPane = new QWidget(Lower);
    Lower->addTab(failuresPane, tr("Failures"));
    Lower->tabBar()->hide();    // one tab until an assisted import begins
    QVBoxLayout *failuresLayout = new QVBoxLayout(failuresPane);
    failuresLayout->setContentsMargins(0, 0, 0, 0);
    FailureNote = new QLabel(failuresPane);
    FailureNote->setObjectName("importFailureNote");
    FailureNote->setWordWrap(true);
    failuresLayout->addWidget(FailureNote);
    Failures = new QTableWidget(0, 4, failuresPane);
    Failures->setObjectName("importFailures");
    Failures->setHorizontalHeaderLabels({ tr("Row"), tr("Column"), tr("Value"), tr("Reason") });
    Failures->setEditTriggers(QAbstractItemView::NoEditTriggers);
    Failures->setSelectionBehavior(QAbstractItemView::SelectRows);
    Failures->verticalHeader()->hide();
    Failures->horizontalHeader()->setStretchLastSection(true);
    connect(Failures, &QTableWidget::cellClicked, this, [this](int row, int)
    {
        // to its row in the grid above, when that row is among the ones shown
        const QString number = Failures->item(row, 0)->text();
        for (int r = 0; r < Rows->rowCount(); ++r)
            if (Rows->item(r, 0) && Rows->item(r, 0)->text() == number)
            {
                Rows->selectRow(r);
                Rows->scrollToItem(Rows->item(r, 0));
                return;
            }
        if (!OnlyFailing->isChecked())
        {
            OnlyFailing->setChecked(true);
            for (int r = 0; r < Rows->rowCount(); ++r)
                if (Rows->item(r, 0) && Rows->item(r, 0)->text() == number)
                {
                    Rows->selectRow(r);
                    Rows->scrollToItem(Rows->item(r, 0));
                }
        }
    });
    failuresLayout->addWidget(Failures);
    splitter->setStretchFactor(0, 3);
    splitter->setStretchFactor(1, 3);
    splitter->setStretchFactor(2, 2);
    layout()->addWidget(splitter);

    // --- how to load
    QWidget *bottom = new QWidget(this);
    bottom->setObjectName("importBottom");
    QVBoxLayout *bottomLayout = new QVBoxLayout(bottom);
    bottomLayout->setContentsMargins(4, 0, 4, 4);
    toWrapLayout *choices = new toWrapLayout;
    QHBoxLayout *lastPair = nullptr;
    const auto choice = [&](const QString &text, QWidget *widget, const QString &tip)
    {
        QWidget *pair = new QWidget(bottom);
        lastPair = new QHBoxLayout(pair);
        lastPair->setContentsMargins(0, 0, 0, 0);
        QLabel *label = new QLabel(text, pair);
        label->setBuddy(widget);
        widget->setToolTip(tip);
        lastPair->addWidget(label);
        lastPair->addWidget(widget);
        choices->addWidget(pair);
    };
    ModeCombo = new QComboBox(bottom);
    ModeCombo->setObjectName("importMode");
    ModeCombo->addItem(tr("Insert"), int(Insert));
    ModeCombo->addItem(tr("Update"), int(Update));
    ModeCombo->addItem(tr("Merge"), int(Merge));
    ModeCombo->addItem(tr("Delete"), int(Delete));
    choice(tr("Mode"), ModeCombo, tr("Insert adds the rows. Update changes the rows whose key matches. Merge updates where the key is there and inserts where it is not. "
                                     "Delete removes the rows whose key matches."));
    LoadCombo = new QComboBox(bottom);
    LoadCombo->setObjectName("importLoad");
    LoadCombo->addItem(tr("all or nothing"));
    LoadCombo->addItem(tr("good rows only"));
    choice(tr("Load"), LoadCombo, QString());
    CommitCombo = new QComboBox(bottom);
    CommitCombo->setObjectName("importCommit");
    CommitCombo->addItem(tr("once at the end"));
    CommitCombo->addItem(tr("every N rows"));
    CommitCombo->addItem(tr("don't commit"));
    choice(tr("Commit"), CommitCombo, QString());
    EverySpin = new QSpinBox(bottom);
    EverySpin->setObjectName("importEvery");
    EverySpin->setRange(1, 10000000);
    EverySpin->setValue(1000);
    EverySpin->setEnabled(false);
    EverySpin->setToolTip(tr("The rows between two commits"));
    lastPair->addWidget(EverySpin);   // beside Commit, whose "every N rows" it belongs to
    BeforeCombo = new QComboBox(bottom);
    BeforeCombo->setObjectName("importBefore");
    BeforeCombo->addItem(tr("nothing"));
    BeforeCombo->addItem(tr("delete all rows"));
    BeforeCombo->addItem(tr("truncate the table"));
    if (connection.providerIs("Oracle"))
        BeforeCombo->addItem(tr("truncate, reuse storage"));
    choice(tr("Before"), BeforeCombo, QString());
    promises();
    OutputCombo = new QComboBox(bottom);
    OutputCombo->setObjectName("importOutput");
    OutputCombo->addItem(tr("the table"));
    OutputCombo->addItem(tr("a file of SQL statements"));
    choice(tr("Output"), OutputCombo, tr("Load the table, or write the statements to a file and send nothing to the database"));
    bottomLayout->addLayout(choices);
    for (QComboBox *combo : { ModeCombo, LoadCombo, CommitCombo, BeforeCombo, OutputCombo })
        connect(combo, &QComboBox::activated, this, [this, combo]()
        {
            EverySpin->setEnabled(CommitCombo->currentIndex() == 1);
            // only what changes the check asks for another one
            if (combo == ModeCombo)
                changed();
            else
                updateButtons();
        });

    QHBoxLayout *buttons = new QHBoxLayout;
    Status = new QLabel(bottom);
    Status->setObjectName("importStatus");
    Status->setWordWrap(true);
    Status->setMargin(5);
    Status->setAutoFillBackground(true);
    Status->setTextInteractionFlags(Qt::TextSelectableByMouse);
    buttons->addWidget(Status, 1);
    const auto button = [&](const QString &text, const char *name, const QString &tip, void (toImportData::*slot)())
    {
        QPushButton *b = new QPushButton(text, bottom);
        b->setObjectName(name);
        b->setToolTip(tip);
        connect(b, &QPushButton::clicked, this, slot);
        buttons->addWidget(b);
        return b;
    };
    CopyButton = button(tr("Save Cleaned Copy..."), "importSaveCopy",
                        tr("Write the rows that were loaded, as they went into the table, to a file of your own"), &toImportData::saveCopyAsked);
    CommitButton = button(tr("Commit"), "importCommitButton", tr("Commit the rows loaded"), &toImportData::commit);
    RollbackButton = button(tr("Rollback"), "importRollbackButton", tr("Take back the rows loaded"), &toImportData::rollback);
    FormulaButton = button(tr("Formula Results..."), "importFormulas",
                           tr("Look at the first formula results the workbook does not confirm as calculated, and say whether they are taken"),
                           &toImportData::confirmFormulas);
    CheckButton = button(tr("Check"), "importCheck", tr("Read the whole file and check every value against the table"), &toImportData::check);
    LoadButton = button(tr("Load"), "importLoadButton", tr("Load the rows as chosen"), &toImportData::load);
    CancelButton = button(tr("Cancel"), "importCancel", tr("Stop the check or the load that runs"), &toImportData::cancel);
    bottomLayout->addLayout(buttons);
    layout()->addWidget(bottom);

    say(tr("Choose a file and a table."));
    updateButtons();
}

// ------------------------------------------------------------------ state

QString toImportData::letters(int column)
{
    QString s;
    for (int n = column; n >= 0; n = n / 26 - 1)
        s.prepend(QChar('A' + n % 26));
    return s;
}

bool toImportData::idle() const
{
    return !Engine->busy() && !WantPreview && !WantDescribe && !WantCheck && !WantLoad && !CheckTimer->isActive() && Running.isEmpty();
}

bool toImportData::hasTransaction() const
{
    return Engine->uncommitted();
}

int toImportData::fileColumns() const
{
    // a record of a text file has to have the fields of the first one; a
    // sheet's rows end at their last cell with something in it
    if (!WorkTable.isEmpty() || toImportFile::isWorkbook(Path) || Preview.rows.isEmpty())
        return -1;
    return int(Preview.rows.first().values.size());
}

toImportFile toImportData::file() const
{
    toImportFile f;
    if (!WorkTable.isEmpty() && Assist)
    {
        // the work copy itself; the name only says where the reject file goes
        f.path = Path;
        f.csv = false;
        f.scratch = Assist->snapshot().scratch;
        f.scratchTable = WorkTable;
        return f;
    }
    f.path = Path;
    f.csv = !toImportFile::isWorkbook(Path);
    f.sheet = SheetCombo->currentIndex() < 0 ? SheetGone : SheetCombo->currentData().toString();
    f.headerRow = HeaderSpin->value();
    f.firstRow = FirstSpin->value();
    f.lastRow = LastSpin->value();
    if (!f.csv && !TakenOf.isEmpty() && TakenSheet == f.sheet)
        f.takeUnconfirmedOf = TakenOf;
    if (f.csv)
    {
        const QString delimiter = DelimiterCombo->currentData().toString();
        if (!delimiter.isEmpty())
            f.delimiter = delimiter.at(0);
        f.encoding = EncodingCombo->currentData().toInt();
    }
    return f;
}

toImportOptions toImportData::options() const
{
    toImportOptions o;
    o.mode = Mode(ModeCombo->currentData().toInt());
    o.goodOnly = LoadCombo->currentIndex() == 1;
    o.commit = toImportOptions::Commit(CommitCombo->currentIndex());
    o.every = EverySpin->value();
    o.before = BeforeCombo->currentIndex() == 0 ? toImportOptions::Keep : BeforeCombo->currentIndex() == 1 ? toImportOptions::DeleteAll : toImportOptions::Truncate;
    o.reuseStorage = BeforeCombo->currentIndex() == 3;
    o.toFile = OutputCombo->currentIndex() == 1;
    return o;
}

Mapping toImportData::mapping() const
{
    Mapping m;
    for (int row = 0; row < Map->rowCount() && row < Table.columns.size(); ++row)
    {
        Source s;
        if (const QComboBox *combo = qobject_cast<QComboBox*>(Map->cellWidget(row, MapSource)))
        {
            s.kind = Source::Kind(combo->currentData(SourceKind).toInt());
            s.column = combo->currentData(SourceColumn).toInt();
            if (s.kind == Source::Sequence)
                s.text = combo->currentData(SourceName).toString();
        }
        if (s.kind == Source::Constant)
            if (const QLineEdit *edit = qobject_cast<QLineEdit*>(Map->cellWidget(row, MapConstant)))
                s.text = edit->text();
        m.sources << s;
        m.transforms << Transforms.value(row);
        m.keys << (Map->item(row, MapKey) && Map->item(row, MapKey)->checkState() == Qt::Checked);
    }
    return m;
}

// What Commit and Before promise holds where the table takes a change back.
// MySQL, MariaDB: a storage engine without transactions takes nothing back,
// and one that could not be read is not taken to have them.
void toImportData::promises()
{
    const bool mysql = connection().providerIs("QMYSQL");
    const bool known = mysql && HaveTable;
    const QString note = !mysql ? QString()
                         : known && Table.undo() == NotUndoable
                           ? QStringLiteral("\n\n") + tr("This table's storage engine (%1) keeps no transactions: nothing is taken back. A row stored is in for good "
                                                         "and rows deleted are gone for good, whatever happens to the load.").arg(Table.engine)
                         : known && Table.undo() == UndoNotKnown
                           ? QStringLiteral("\n\n") + tr("This table's storage engine could not be read (a view names none): it cannot be confirmed that a load, "
                                                         "or the rows deleted before it, can be taken back.")
                         : known ? QString()
                         : QStringLiteral("\n\n") + tr("All of this holds for a table whose storage engine keeps transactions. In one that keeps none "
                                                         "(MyISAM, MEMORY, Aria) nothing is taken back.");
    LoadCombo->setToolTip(tr("All or nothing: one failing row and nothing is loaded. Good rows only: failing rows are left out and written to a reject file "
                             "beside the source.") + note);
    CommitCombo->setToolTip(tr("Once at the end: a failure or Cancel leaves the table unchanged. Every N rows: a failure leaves the rows committed so far. "
                               "Don't commit: the rows wait in this window's session for Commit or Rollback.") + note);
    BeforeCombo->setToolTip(tr("What is done to the table before the rows are loaded. DELETE is taken back with the rest when the load fails; "
                               "TRUNCATE needs the privilege; it commits at once and cannot be taken back, except on PostgreSQL, "
                               "where it is taken back as DELETE is.") + note);
}

QStringList toImportData::problems() const
{
    if (!HaveTable)
        return QStringList();
    QStringList p = mappingProblems(Table, mapping(), Mode(ModeCombo->currentData().toInt()));
    const toImportOptions o = options();
    if (o.before != toImportOptions::Keep && o.mode != Insert)
        p << tr("The table is emptied first for an Insert only.");
    // (in a table without transactions "delete all rows" is taken back as little: nothing to advise)
    if (o.before == toImportOptions::Truncate && o.commit == toImportOptions::AtEnd && !o.toFile && !connection().providerIs("QPSQL")
            && Table.undo() != NotUndoable)
        p << (Table.undo() == UndoNotKnown
              ? tr("TRUNCATE commits at once and cannot be taken back. With a commit once at the end \"delete all rows\" is taken back with the rest "
                   "where the table's storage engine keeps transactions, which could not be confirmed for this table.")
              : tr("TRUNCATE commits at once and cannot be taken back: with a commit once at the end choose \"delete all rows\", which is taken back with the rest."));
    // a format TOra could not tell from the values is the user's to choose: nothing is loaded on a guess
    for (int row = 0; row < Table.columns.size(); ++row)
        if (Undecided.value(row))
            p << tr("%1: %2. Nothing is loaded until its format is chosen in the Format column; choosing the one shown confirms it.")
                 .arg(Table.columns.at(row).name, Notes.value(row));
        else if (!Lost.value(row).isEmpty())
            p << tr("%1: %2. Nothing is loaded until its source is chosen in the Source column; choosing the one shown confirms it.")
                 .arg(Table.columns.at(row).name, Lost.at(row));
    // what the mapping had for a column that left the table is the user's to look at before anything is loaded by what is left
    for (const QString &one : Gone)
        p << tr("%1 Nothing is loaded until a source is chosen or a key ticked in the list of columns; choosing a source that is shown confirms it.").arg(one);
    return p;
}

// ------------------------------------------------------------- the engine

void toImportData::pump()
{
    if (Engine->busy() || Running == "sources")
        return;
    if (WantPreview && !Path.isEmpty())
    {
        WantPreview = false;
        Running = "preview";
        Engine->preview(file());
    }
    else if (WantDescribe)
    {
        WantDescribe = false;
        Running = "describe";
        QString schema, table;
        toImportEngine::tableName(connection(), TableEdit->text(), schema, table);
        say(tr("Reading the columns of %1.%2...").arg(schema, table));
        Engine->describe(schema, table);
    }
    else if (WantCheck && HavePreview && HaveTable)
    {
        WantCheck = false;
        if (!mappingProblems(Table, mapping(), Mode(ModeCombo->currentData().toInt())).isEmpty())
        {
            // nothing to check with: the problems are shown instead
            WantLoad = false;
            updateButtons();
            return;
        }
        Running = "check";
        say(tr("Checking..."));
        Engine->check(file(), Table, mapping(), Mode(ModeCombo->currentData().toInt()), fileColumns());
    }
    else if (WantLoad && Checked && !WorkTable.isEmpty() && Assist)
    {
        // The work copy holds the rows as they were read: before the first of
        // them is sent, its files are read again
        Running = "sources";
        say(tr("Reading the files again before the load..."));
        Assist->run([](toImportSession &session) { return session.checkSources(true); }, this,
                    [this](const QString &refused) { sourcesRead(refused); });
    }
    else if (WantLoad && Checked)
        startLoad();
    else
        WantCheck = WantCheck && HavePreview && HaveTable;
    updateButtons();
}

void toImportData::startLoad()
{
    WantLoad = false;
    Running = "load";
    say(tr("Loading..."));
    toImportOptions o = LoadWith;
    o.sqlFile = property("importSqlFile").toString();
    // the rows the check read are the rows to load: a file that has
    // changed since is refused before the table is touched
    o.checked = Check.seen;
    LoadedInto = Statements(Table, mapping(), o.mode).tableName();
    // for the copy of what this load puts into the table: the user's
    // file its rows come from, and the files never to be written over
    CopyNever.clear();
    CopyText = toImportCopy::Text();
    if (WorkTable.isEmpty())
    {
        CopyOriginal = Clipboard ? QString() : Path;
        if (!Clipboard && !toImportFile::isWorkbook(Path))
        {
            CopyText.format = Preview.format;
            toImportCopy::likeFile(Path, CopyText);
        }
    }
    else
    {
        const QHash<QString, QString> files = Assist ? Assist->snapshot().files : QHash<QString, QString>();
        CopyNever = files.values();
        // a table made of several files has none of its own: its copy
        // goes beside them under its own name
        CopyOriginal = files.value(WorkTable, Assist ? QDir(Assist->folder()).filePath(WorkTable + QStringLiteral(".xlsx")) : QString());
        if (files.contains(WorkTable) && !toImportFile::isWorkbook(CopyOriginal))
        {
            toCsvReader like;
            if (like.open(CopyOriginal))
                CopyText.format = like.format();
            toImportCopy::likeFile(CopyOriginal, CopyText);
        }
    }
    if (!CopyOriginal.isEmpty())
        CopyNever << CopyOriginal;
    Engine->load(file(), Table, mapping(), o, fileColumns(), Headings);
}

void toImportData::sourcesRead(const QString &refused)
{
    Running.clear();
    const bool canceled = !WantLoad;
    // changed in the window meanwhile: no longer the load that was asked for
    if (refused.isEmpty() && !canceled && Checked && !WantCheck && !WantPreview && !WantDescribe && !CheckTimer->isActive())
    {
        startLoad();
        updateButtons();
        return;
    }
    WantLoad = false;
    if (!refused.isEmpty())
    {
        Checked = false;
        Check.error = refused;
        showChecks();
    }
    const QString why = !refused.isEmpty() ? refused : canceled ? tr("The load was canceled.")
                        : tr("The load did not start: something was changed in the import window.");
    const auto then = LoadThen;
    LoadThen = nullptr;
    pump();
    if (canceled && Running.isEmpty())
        say(why, Problem);
    if (then)
        then(why, toImportLoadResult());
}

void toImportData::setFile(const QString &path)
{
    if (path.trimmed().isEmpty())
        return;
    Path = path.trimmed();
    WorkTable.clear();
    HeaderSpin->setEnabled(true);
    FirstSpin->setEnabled(true);
    LastSpin->setEnabled(true);
    if (!(Clipboard && Path == Clipboard->fileName()))
    {
        Clipboard.reset();
        Filling = true;
        FileEdit->setText(Path);
        Filling = false;
    }
    otherFile();
    say(QString());     // what the bottom line said was about the file before
    AutoHeader = true;
    Filling = true;
    DelimiterCombo->setCurrentIndex(0);
    EncodingCombo->setCurrentIndex(0);
    LastSpin->setValue(0);
    Filling = false;
    const bool workbook = toImportFile::isWorkbook(Path);
    SheetCombo->setEnabled(workbook);
    DelimiterCombo->setEnabled(!workbook);
    EncodingCombo->setEnabled(!workbook);
    Preview = toImportPreview();
    WantPreview = true;
    Engine->cancel();
    pump();
}

void toImportData::setTable(const QString &name)
{
    if (name.trimmed().isEmpty())
        return;
    QString schema, table;
    toImportEngine::tableName(connection(), name, schema, table);
    Filling = true;
    TableEdit->setText(name.trimmed());
    Filling = false;
    // named once more: its columns are read again, and what was mapped stays with them
    if (!(HaveTable && Table.schema == schema && Table.name == table))
    {
        HaveTable = false;
        TableChanged = false;
        promises();
    }
    Checked = false;
    WantDescribe = true;
    Engine->cancel();
    pump();
}

void toImportData::browse()
{
    const QString chosen = Utils::toOpenFilename(tr("Data files (*.csv *.txt *.tsv *.tab *.xlsx *.xlsm);;All files (*)"), this);
    if (!chosen.isEmpty())
        setFile(chosen);
}

void toImportData::paste()
{
    const QString text = QApplication::clipboard()->text();
    if (text.trimmed().isEmpty())
    {
        say(tr("The clipboard holds no text."));
        return;
    }
    // rows copied from a spreadsheet are text with tabs: read as a file of its own
    auto file = std::make_unique<QTemporaryFile>(QDir::tempPath() + QStringLiteral("/tora-clipboard-XXXXXX.tsv"));
    if (!file->open())
    {
        say(tr("The clipboard could not be written to a temporary file: %1").arg(file->errorString()));
        return;
    }
    file->write(text.toUtf8());
    file->close();
    Clipboard = std::move(file);
    Filling = true;
    FileEdit->setText(tr("(clipboard)"));
    Filling = false;
    setFile(Clipboard->fileName());
}

void toImportData::fileSettingsChanged()
{
    if (Filling || Path.isEmpty())
        return;
    forget();
    WantPreview = true;
    Engine->cancel();
    pump();
}

void toImportData::readHeadings()
{
    Headings = !WorkTable.isEmpty() && Assist ? Assist->snapshot().headings.value(WorkTable) : headingsOf(Preview.rows);
}

// The headings among the first rows of the file, by the row chosen for them
QStringList toImportData::headingsOf(const QList<toImportRow> &rows) const
{
    QStringList headings;
    const qint64 header = HeaderSpin->value();
    for (const toImportRow &row : rows)
        if (row.number == header)
            for (const toImportValue &v : row.values)
                headings << shown(v).trimmed();
    return headings;
}

// What the file was read as, under the boxes that say it
void toImportData::showNote()
{
    QString note;
    if (!Preview.error.isEmpty())
        note = Preview.error;
    else if (Preview.rows.isEmpty())
        note = tr("The file has no rows.");
    else if (!WorkTable.isEmpty())
        note = tr("%1 columns, from the work copy of the assisted import: the files as the approved changes left them.").arg(Preview.columns);
    else if (!toImportFile::isWorkbook(Path))
    {
        static const char *const encodings[] = { "UTF-8", "UTF-16 LE", "UTF-16 BE", "Windows-1252" };
        const QChar d = Preview.format.delimiter;
        note = tr("%1 columns, separated by %2, %3.").arg(Preview.columns)
               .arg(d == QLatin1Char('\t') ? tr("tabs") : d == QLatin1Char(',') ? tr("commas") : d == QLatin1Char(';') ? tr("semicolons") : tr("\"%1\"").arg(d))
               .arg(QLatin1String(encodings[qBound(0, int(Preview.format.encoding), 3)]));
        // A delimiter that was found, not chosen, while another fits as well
        if (DelimiterCombo->currentData().toString().isEmpty() && !Preview.format.alsoFits.isEmpty())
        {
            QStringList others;
            for (const QChar other : Preview.format.alsoFits)
                others << (other == QLatin1Char('\t') ? tr("tabs") : other == QLatin1Char(',') ? tr("commas") : other == QLatin1Char(';') ? tr("semicolons")
                           : tr("\"%1\"").arg(other));
            note += QLatin1Char(' ') + tr("The file could be separated by %1 as well: if it is, choose that under Delimiter.").arg(others.join(tr(" or ")));
        }
    }
    else
        note = tr("%1 columns.").arg(Preview.columns);
    if (HavePreview)
        note += WorkTable.isEmpty() ? QLatin1Char(' ') + (Headings.isEmpty() ? tr("No heading row.") : tr("Headings in row %1.").arg(HeaderSpin->value()))
                : QString();
    if (TableChanged)
        note += QLatin1Char(' ') + tr("The table's columns were changed since they were first read here: they are shown and checked as the database has them now.");
    if (SavedAgain)
        note += QLatin1Char(' ') + tr("It was saved again with other sheets or columns since it was opened: they are taken by their names, as they are now.");
    FileNote->setText(note);
}

// The mapping for the columns as they are read now. One the user made stays
// while the table and the columns of the file are the same: a work copy read
// again after a step, the same block read again.
void toImportData::remap()
{
    if (!HaveTable)
        return;
    if (shape() == MappedShape && Map->rowCount() == Table.columns.size())
    {
        const QStringList lost = Lost, gone = Gone;
        fillMapping(mapping());
        Lost = lost;
        Gone = gone;
    }
    else
        fillMapping(Headings.isEmpty() ? toImport::mapByPosition(Table, Preview.columns) : toImport::mapByHeading(Table, Headings));
    MappedShape = shape();
}

QStringList toImportData::shape() const
{
    return QStringList { TableEdit->text().trimmed(), QString::number(Table.columns.size()), QString::number(Preview.columns) } + Headings;
}

// Another file, or the same read another way: what was checked is of the old one
void toImportData::forget()
{
    HavePreview = false;
    Checked = false;
    Check = toImportCheckResult();
    showRows();
    showFailures();
}

// Another file is read: nothing that was known of the one before is true of it
void toImportData::otherFile()
{
    forget();
    SavedAgain = false;
    SheetGone.clear();
    const bool filling = Filling;
    Filling = true;
    SheetCombo->clear();
    Filling = filling;
}

// The row of the headings, if the first row of these is one; else 0
int toImportData::headingRow(const QList<toImportRow> &rows) const
{
    return looksLikeHeadings(HaveTable ? Table : toImport::Table(), rows) ? int(rows.first().number) : 0;
}

void toImportData::guessHeadings()
{
    const int heading = headingRow(Preview.rows);
    HeaderSpin->setValue(heading);
    FirstSpin->setValue(heading > 0 ? heading + 1 : Preview.rows.isEmpty() ? 1 : int(Preview.rows.first().number));
}

// Whether the file has other sheets, columns or headings than those the
// window shows and the mapping was made for: it was saved again since
bool toImportData::savedAgain(const toImportPreview &read) const
{
    if (!WorkTable.isEmpty() || read.sheets.isEmpty())
        return false;
    if (read.sheets.size() != SheetCombo->count())
        return true;
    for (int i = 0; i < read.sheets.size(); ++i)
        if (read.sheets.at(i).name != SheetCombo->itemData(i).toString())
            return true;
    if (!read.error.isEmpty())
        return false;
    return read.columns != Preview.columns || (AutoHeader && headingRow(read.rows) != HeaderSpin->value()) || headingsOf(read.rows) != Headings;
}

// The file as it was read: its sheets, its first rows, its headings.
// again: the one that was here before, saved with other sheets or columns
void toImportData::take(const toImportPreview &preview, bool again)
{
    const QStringList before = Headings.isEmpty() ? QStringList(Preview.columns) : Headings;
    SavedAgain = SavedAgain || again;
    Preview = preview;
    HavePreview = preview.error.isEmpty() && !preview.rows.isEmpty();
    Filling = true;
    if (WorkTable.isEmpty() && !preview.sheets.isEmpty())
    {
        const QString shown = SheetCombo->currentIndex() < 0 ? SheetGone : SheetCombo->currentData().toString();
        const bool first = SheetCombo->count() == 0;
        SheetCombo->clear();
        for (const toImportReader::Sheet &sheet : preview.sheets)
            SheetCombo->addItem(sheet.hidden ? tr("%1 (hidden)").arg(sheet.name) : sheet.name, sheet.name);
        SheetCombo->setCurrentIndex(first ? 0 : SheetCombo->findData(shown));
        SheetGone = SheetCombo->currentIndex() < 0 ? shown : QString();
    }
    if (AutoHeader && !again)
        guessHeadings();
    else if (AutoHeader && HavePreview)
    {
        // the rows chosen to be loaded move with the headings
        const int moved = headingRow(preview.rows) - HeaderSpin->value();
        HeaderSpin->setValue(HeaderSpin->value() + moved);
        FirstSpin->setValue(FirstSpin->value() + moved);
        if (LastSpin->value() > 0)
            LastSpin->setValue(LastSpin->value() + moved);
    }
    Filling = false;
    readHeadings();
    showNote();
    if (!again)
        remap();
    else if (HavePreview && HaveTable)
    {
        QStringList lost = Lost;
        const QStringList gone = Gone;
        fillMapping(toImport::mapAgain(Table, mapping(), before, Headings, lost));
        Lost = lost;
        Gone = gone;
        MappedShape = shape();
    }
}

void toImportData::previewed(const toImportPreview &preview)
{
    Running.clear();
    if (WantPreview)
    {
        pump();     // another file was chosen meanwhile
        return;
    }
    take(preview, false);
    changed();
    pump();
}

void toImportData::described(const toImport::Table &table)
{
    Running.clear();
    if (WantDescribe)
    {
        pump();
        return;
    }
    if (HaveTable && Table.schema == table.schema && Table.name == table.name)
    {
        takeTable(table);
        changed();
        pump();
        return;
    }
    Table = table;
    HaveTable = table.problem.isEmpty();
    promises();
    if (!HaveTable)
    {
        Map->setRowCount(0);
        say(table.problem);
        updateButtons();
        pump();
        return;
    }
    // names of the table in the first row settle whether it is headings
    if (AutoHeader && HavePreview)
    {
        Filling = true;
        guessHeadings();
        Filling = false;
        readHeadings();
    }
    remap();
    changed();
    pump();
}

// The table that is chosen, read again: where its columns were changed, the
// mapping goes over to them by their names
void toImportData::takeTable(const toImport::Table &now)
{
    if (now.sameAs(Table))
        return;
    const toImport::Table before = Table;
    const Mapping was = mapping();
    const QStringList lost = Lost;
    const QList<bool> chosen = Chosen;
    Table = now;
    HaveTable = now.problem.isEmpty();
    TableChanged = HaveTable;
    Checked = false;
    Check = toImportCheckResult();
    promises();
    showRows();
    showFailures();
    if (HavePreview)
        showNote();
    if (!HaveTable)
    {
        Map->setRowCount(0);
        say(now.problem);
        return;
    }
    QStringList gone = Gone;
    const Mapping onto = toImport::mapOnto(before, was, Table, Headings, gone);
    fillMapping(onto);
    Gone = gone;
    for (int row = 0; row < Table.columns.size(); ++row)
    {
        const int old = before.indexOf(Table.columns.at(row).name);
        if (old < 0)
            continue;
        if (onto.sources.at(row).kind == Source::Nothing)
            Lost[row] = lost.value(old);
        // a format the user chose stays theirs while the column is what it was
        if (chosen.value(old) && Table.columns.at(row) == before.columns.at(old))
        {
            Transforms[row] = onto.transforms.at(row);
            Notes[row].clear();
            Undecided[row] = false;
            Chosen[row] = true;
            showFormat(row);
        }
    }
    MappedShape = shape();
}

// ------------------------------------------------------------ the mapping

void toImportData::fillMapping(const Mapping &mapping)
{
    Filling = true;
    Map->setRowCount(0);
    Map->setRowCount(int(Table.columns.size()));
    Transforms = mapping.transforms;
    Notes = QStringList(Table.columns.size());
    Undecided = QList<bool>(Table.columns.size(), false);
    Chosen = QList<bool>(Table.columns.size(), false);
    Lost = QStringList(Table.columns.size());
    Gone.clear();
    for (int row = 0; row < Table.columns.size(); ++row)
    {
        const Column &c = Table.columns.at(row);
        const bool takes = !c.generated && c.kind != Column::Unsupported;
        const auto fixed = [&](int column, const QString &text, const QString &tip = QString())
        {
            QTableWidgetItem *item = new QTableWidgetItem(text);
            item->setFlags(Qt::ItemIsEnabled);
            item->setToolTip(tip);
            Map->setItem(row, column, item);
            return item;
        };
        fixed(MapName, c.name);
        fixed(MapType, c.type, c.generated ? tr("Filled by the database itself: it takes no value")
                               : c.kind == Column::Unsupported ? tr("This type cannot be loaded from a file")
                               : c.kind == Column::Other ? tr("TOra does not check this type: the text is sent and the database judges") : QString());
        fixed(MapRequired, c.required() ? tr("yes") : QString());
        QTableWidgetItem *key = fixed(MapKey, QString());
        key->setFlags(takes ? Qt::ItemIsEnabled | Qt::ItemIsUserCheckable : Qt::NoItemFlags);
        key->setCheckState(mapping.keys.value(row) ? Qt::Checked : Qt::Unchecked);
        fixed(MapCheck, QString());

        QComboBox *source = new QComboBox(Map);
        source->setObjectName(QStringLiteral("importSource") + QString::number(row));
        source->addItem(c.generated ? tr("(the database fills it)") : c.hasDefault ? tr("(nothing: the default)") : tr("(nothing)"));
        source->setItemData(0, int(Source::Nothing), SourceKind);
        if (takes)
        {
            for (int f = 0; f < Preview.columns; ++f)
            {
                source->addItem(f < Headings.size() && !Headings.at(f).isEmpty() ? tr("%1  \"%2\"").arg(letters(f), Headings.at(f)) : tr("column %1").arg(letters(f)));
                source->setItemData(source->count() - 1, int(Source::File), SourceKind);
                source->setItemData(source->count() - 1, f, SourceColumn);
            }
            source->addItem(tr("a constant"));
            source->setItemData(source->count() - 1, int(Source::Constant), SourceKind);
            for (const QString &sequence : std::as_const(Table.sequences))
            {
                source->addItem(tr("sequence %1").arg(sequence));
                source->setItemData(source->count() - 1, int(Source::Sequence), SourceKind);
                source->setItemData(source->count() - 1, sequence, SourceName);
            }
        }
        else
            source->setEnabled(false);
        const Source &s = mapping.sources.value(row);
        for (int i = 0; i < source->count(); ++i)
            if (source->itemData(i, SourceKind).toInt() == int(s.kind)
                    && (s.kind != Source::File || source->itemData(i, SourceColumn).toInt() == s.column)
                    && (s.kind != Source::Sequence || source->itemData(i, SourceName).toString() == s.text))
            {
                source->setCurrentIndex(i);
                break;
            }
        Map->setCellWidget(row, MapSource, source);

        QLineEdit *constant = new QLineEdit(Map);
        constant->setObjectName(QStringLiteral("importConstant") + QString::number(row));
        constant->setText(s.kind == Source::Constant ? s.text : QString());
        constant->setEnabled(s.kind == Source::Constant);
        connect(constant, &QLineEdit::textEdited, this, &toImportData::changed);
        Map->setCellWidget(row, MapConstant, constant);

        QComboBox *format = new QComboBox(Map);
        format->setObjectName(QStringLiteral("importFormat") + QString::number(row));
        if (c.kind == Column::Date || c.kind == Column::DateTime)
        {
            format->setEditable(true);
            format->addItems(dateFormats());
            format->setToolTip(tr("How the dates of the file are written. YYYY YY MM DD MON MONTH HH24 HH MI SS FF AM; a time may follow a date whose format names none. "
                                  "Dates of a workbook need no format."));
            connect(format, &QComboBox::currentTextChanged, this, [this, row](const QString &text)
            {
                if (Filling)
                    return;
                Transforms[row].dateFormat = text.trimmed();
                Notes[row].clear();
                Undecided[row] = false;
                Chosen[row] = true;
                changed();
            });
            // the format shown, chosen from the list as it stands: the user's word for it
            connect(format, &QComboBox::activated, this, [this, row]()
            {
                if (Filling)
                    return;
                Chosen[row] = true;
                if (!Undecided.value(row))
                    return;
                Notes[row].clear();
                Undecided[row] = false;
                changed();
            });
        }
        else if (c.kind == Column::Number)
        {
            for (const NumberFormat &f : NumberFormats)
                format->addItem(QLatin1String(f.shown));
            format->setToolTip(tr("How the numbers of a text file are written: the decimal sign and the sign between thousands. Numbers of a workbook need no format."));
            connect(format, &QComboBox::activated, this, [this, row](int index)
            {
                Transforms[row].decimal = QLatin1Char(NumberFormats[index].decimal);
                Transforms[row].thousands = QLatin1String(NumberFormats[index].thousands);
                Notes[row].clear();
                Undecided[row] = false;
                Chosen[row] = true;
                changed();
            });
        }
        else
            format->setEnabled(false);
        Map->setCellWidget(row, MapFormat, format);

        QToolButton *more = new QToolButton(Map);
        more->setObjectName(QStringLiteral("importOptions") + QString::number(row));
        more->setPopupMode(QToolButton::InstantPopup);
        more->setToolButtonStyle(Qt::ToolButtonTextOnly);
        more->setAutoRaise(true);
        more->setToolTip(tr("What is done to this column's values on their way"));
        QMenu *menu = new QMenu(more);
        const auto summary = [this, row, more]()
        {
            const Transform &t = Transforms.at(row);
            QStringList on;
            if (t.trim) on << tr("trim");
            if (t.letters == Transform::Upper) on << tr("upper");
            if (t.letters == Transform::Lower) on << tr("lower");
            if (t.cutToFit) on << tr("cut");
            if (!t.emptyIsNull) on << tr("keep empty");
            if (t.nullWord) on << tr("NULL word");
            more->setText(on.isEmpty() ? tr("...") : on.join(QStringLiteral(", ")));
        };
        const auto option = [&](const QString &text, const QString &tip, bool on, std::function<void(Transform &, bool)> set)
        {
            QAction *action = menu->addAction(text);
            action->setObjectName(QStringLiteral("importOption%1_%2").arg(row).arg(menu->actions().size()));
            action->setCheckable(true);
            action->setChecked(on);
            action->setToolTip(tip);
            connect(action, &QAction::toggled, this, [this, row, set, summary](bool checked)
            {
                set(Transforms[row], checked);
                summary();
                changed();
            });
            return action;
        };
        const Transform &t = Transforms.at(row);
        option(tr("Trim spaces"), tr("Take the spaces from both ends of a text (they are data unless this is on)"), t.trim, [](Transform &tt, bool on) { tt.trim = on; });
        QAction *upper = option(tr("Upper case"), QString(), t.letters == Transform::Upper, [](Transform &tt, bool on) { tt.letters = on ? Transform::Upper : Transform::AsIs; });
        QAction *lower = option(tr("Lower case"), QString(), t.letters == Transform::Lower, [](Transform &tt, bool on) { tt.letters = on ? Transform::Lower : Transform::AsIs; });
        connect(upper, &QAction::toggled, lower, [lower](bool on) { if (on) lower->setChecked(false); });
        connect(lower, &QAction::toggled, upper, [upper](bool on) { if (on) upper->setChecked(false); });
        option(tr("Cut to fit"), tr("Cut a text too long for the column instead of refusing it"), t.cutToFit, [](Transform &tt, bool on) { tt.cutToFit = on; });
        option(tr("Empty text is NULL"), tr("A text of no length is NULL (always so in Oracle)"), t.emptyIsNull, [](Transform &tt, bool on) { tt.emptyIsNull = on; });
        option(tr("The word NULL is NULL"), tr("A cell that says NULL is NULL, not that word"), t.nullWord, [](Transform &tt, bool on) { tt.nullWord = on; });
        more->setMenu(menu);
        more->setEnabled(takes);
        summary();
        Map->setCellWidget(row, MapOptions, more);

        // a format is of use only where a value comes from the file or is typed
        const bool formatted = c.kind == Column::Date || c.kind == Column::DateTime || c.kind == Column::Number;
        format->setEnabled(formatted && (s.kind == Source::File || s.kind == Source::Constant));
        connect(source, &QComboBox::activated, this, [this, row, source, constant, format, formatted]()
        {
            const int kind = source->currentData(SourceKind).toInt();
            constant->setEnabled(kind == int(Source::Constant));
            format->setEnabled(formatted && (kind == int(Source::File) || kind == int(Source::Constant)));
            Lost[row].clear();
            Gone.clear();
            suggestFormats(row);
            changed();
        });
        suggestFormats(row);
    }
    Map->resizeColumnsToContents();
    Filling = false;
}

void toImportData::suggestFormats(int row)
{
    const Column &c = Table.columns.at(row);
    const QComboBox *source = qobject_cast<QComboBox*>(Map->cellWidget(row, MapSource));
    Notes[row].clear();
    Undecided[row] = false;
    Chosen[row] = false;
    if (!source || source->currentData(SourceKind).toInt() != int(Source::File))
        return;
    const int column = source->currentData(SourceColumn).toInt();
    QList<toImportValue> sample;
    for (const toImportRow &r : std::as_const(Preview.rows))
        if (r.number >= FirstSpin->value() && r.number != HeaderSpin->value() && column < r.values.size())
            sample << r.values.at(column);
    const Suggestion s = suggest(c, sample);
    if (c.kind == Column::Date || c.kind == Column::DateTime)
        Transforms[row].dateFormat = s.transform.dateFormat;
    else if (c.kind == Column::Number)
    {
        Transforms[row].decimal = s.transform.decimal;
        Transforms[row].thousands = s.transform.thousands;
        Transforms[row].currency = s.transform.currency;
    }
    Notes[row] = s.note;
    Undecided[row] = s.ambiguous;
    showFormat(row);
}

void toImportData::showFormat(int row)
{
    QComboBox *format = qobject_cast<QComboBox*>(Map->cellWidget(row, MapFormat));
    if (!format || format->count() == 0)
        return;
    const bool was = Filling;
    Filling = true;
    const Column &c = Table.columns.at(row);
    const Transform &t = Transforms.at(row);
    if (c.kind == Column::Date || c.kind == Column::DateTime)
        format->setCurrentText(t.dateFormat.isEmpty() ? QStringLiteral("YYYY-MM-DD") : t.dateFormat);
    else
        for (int i = 0; i < int(std::size(NumberFormats)); ++i)
            if (t.decimal == QLatin1Char(NumberFormats[i].decimal) && t.thousands == QLatin1String(NumberFormats[i].thousands))
                format->setCurrentIndex(i);
    Filling = was;
}

void toImportData::mapByHeading()
{
    if (!HaveTable)
        return;
    if (Headings.isEmpty())
    {
        say(tr("The file has no heading row to map by."));
        return;
    }
    fillMapping(toImport::mapByHeading(Table, Headings));
    changed();
}

void toImportData::mapByPosition()
{
    if (!HaveTable)
        return;
    fillMapping(toImport::mapByPosition(Table, Preview.columns));
    changed();
}

void toImportData::clearMapping()
{
    if (!HaveTable)
        return;
    fillMapping(toImport::mapByPosition(Table, 0));
    changed();
}

// -------------------------------------------------------------- the check

void toImportData::changed()
{
    if (Filling)
        return;
    Checked = false;
    if (Running == "check")
        Engine->cancel();
    showChecks();
    updateButtons();
    if (HavePreview && HaveTable)
        CheckTimer->start();    // a moment after the last change
}

void toImportData::check()
{
    CheckTimer->stop();
    WantCheck = true;
    pump();
}

bool toImportData::formulasTaken() const
{
    return !TakenOf.isEmpty() && TakenOf == Check.hash && TakenSheet == file().sheet;
}

qint64 toImportData::unconfirmedMapped() const
{
    if (Check.unconfirmed.counts.isEmpty())
        return 0;
    QList<int> columns;
    for (const Source &source : mapping().sources)
        if (source.kind == Source::File && !columns.contains(source.column))
            columns << source.column;
    return Check.unconfirmed.count(columns);
}

// The results are the user's to take: they see the first of each column,
// as they would be loaded, and say so.
void toImportData::confirmFormulas()
{
    if (!Checked || unconfirmedMapped() == 0)
        return;
    const Mapping mapped = mapping();
    QStringList lines;
    for (int row = 0; row < mapped.sources.size() && row < Table.columns.size(); ++row)
    {
        const Source &source = mapped.sources.at(row);
        if (source.kind != Source::File || Check.unconfirmed.counts.value(source.column) == 0)
            continue;
        QStringList cells;
        for (const toImportUnconfirmed::Cell &cell : std::as_const(Check.unconfirmed.first))
            if (cell.column == source.column)
                cells << tr("%1%2 = %3").arg(letters(cell.column)).arg(cell.row).arg(cell.shown);
        lines << tr("%1 (%2 results): %3").arg(Table.columns.at(row).name, grouped(Check.unconfirmed.counts.value(source.column)), cells.join(QStringLiteral(",  ")));
    }
    QMessageBox box(QMessageBox::Question, tr("Import Table Data"),
                    tr("%1 formula results in this sheet are not confirmed by the workbook.").arg(grouped(unconfirmedMapped())),
                    QMessageBox::NoButton, this);
    box.setObjectName("importFormulaQuestion");
    box.setInformativeText(Check.unconfirmed.why + QStringLiteral("\n\n") + tr("The first of them, as they would be loaded:") + QStringLiteral("\n")
                           + lines.join(QLatin1Char('\n')) + QStringLiteral("\n\n")
                           + tr("If these are the values you expect, all of them are taken as they stand in the file. If they are not, "
                                "open the workbook in Microsoft Excel or LibreOffice, save it and choose it again."));
    QPushButton *take = box.addButton(tr("Take the Values"), QMessageBox::ActionRole);
    QPushButton *leave = box.addButton(tr("Don't Take Them"), QMessageBox::RejectRole);
    box.setDefaultButton(leave);
    box.setEscapeButton(leave);
    box.exec();
    if (box.clickedButton() != take)
        return;
    TakenOf = Check.hash;
    TakenSheet = file().sheet;
    changed();      // read again, with the results as values
    check();
}

void toImportData::progress(qint64 rows, qint64 failing, qint64 done)
{
    if (Running == "check")
        say(tr("Checking: %1 rows, %2 failing...").arg(grouped(rows), grouped(failing)));
    else if (Running == "load")
        say(tr("Loading: %1 rows read, %2 done, %3 left out...").arg(grouped(rows), grouped(done), grouped(failing)));
}

void toImportData::checkDone(const toImportCheckResult &result)
{
    Running.clear();
    if (result.canceled || CheckTimer->isActive() || WantCheck)
    {
        // something changed while it ran: its result is of the settings before
        if (result.canceled && !CheckTimer->isActive() && !WantCheck && !WantPreview && !WantDescribe)
            say(tr("The check was stopped."));
        WantLoad = false;
        pump();
        return;
    }
    if (result.tableChanged)
    {
        // checked for columns the table does not have any more: once more for those it has
        Checked = false;
        takeTable(result.table);
        WantCheck = HaveTable;
        showChecks();
        updateButtons();
        pump();
        return;
    }
    if (savedAgain(result.read))
    {
        // checked by columns the file does not have any more: once more by those it has
        Checked = false;
        take(result.read, true);
        WantCheck = true;
        showChecks();
        pump();
        return;
    }
    Check = result;
    Checked = result.error.isEmpty();
    if (Checked && WorkTable.isEmpty() && result.read.error.isEmpty())
        Preview = result.read;      // the same columns; its first rows as they are now
    if (Checked && takeReadings())
    {
        // the file's rows say another format than the first rows did: checked again by it
        Checked = false;
        WantCheck = true;
        showChecks();
        updateButtons();
        pump();
        return;
    }
    showChecks();
    showRows();
    showFailures();
    updateButtons();
    pump();
}

bool toImportData::takeReadings()
{
    bool another = false;
    for (int row = 0; row < Table.columns.size() && row < Check.readings.size(); ++row)
    {
        const Suggestion &s = Check.readings.at(row);
        if (!s.seen || Chosen.value(row))
            continue;
        const Column &c = Table.columns.at(row);
        Transform &t = Transforms[row];
        // in doubt: Load waits for the user's choice (problems())
        Notes[row] = s.note;
        Undecided[row] = s.ambiguous;
        if (c.kind == Column::Date || c.kind == Column::DateTime)
        {
            if (t.dateFormat == s.transform.dateFormat || (t.dateFormat.isEmpty() && s.transform.dateFormat == QLatin1String("YYYY-MM-DD")))
                continue;
            t.dateFormat = s.transform.dateFormat;
        }
        else
        {
            if (t.decimal == s.transform.decimal && t.thousands == s.transform.thousands && t.currency == s.transform.currency)
                continue;
            t.decimal = s.transform.decimal;
            t.thousands = s.transform.thousands;
            t.currency = s.transform.currency;
        }
        showFormat(row);
        another = true;
    }
    return another;
}

QJsonArray toImportData::checkLines() const
{
    QJsonArray lines;
    for (int row = 0; row < Map->rowCount() && row < Table.columns.size(); ++row)
        if (const QTableWidgetItem *item = Map->item(row, MapCheck))
            lines << QJsonObject { { "column", Table.columns.at(row).name }, { "says", item->text() },
                                   { "shown_as", item->text().isEmpty() ? "nothing" : item->foreground().style() == Qt::NoBrush ? "passes" : "fails (red)" } };
    return lines;
}

void toImportData::showChecks()
{
    if (!HaveTable)
        return;
    const QStringList misfit = HavePreview ? misfits(Table, mapping(), Headings) : QStringList();
    // headings the mapping could not choose between, for columns that have no source yet
    const QStringList doubts = HavePreview && !Headings.isEmpty() ? undecided(Table, mapping(), Headings) : QStringList();
    for (int row = 0; row < Map->rowCount(); ++row)
    {
        QTableWidgetItem *item = Map->item(row, MapCheck);
        if (!item)
            continue;
        QStringList says;
        bool bad = false;
        // mapped one off: said before any check runs
        for (const QString &m : misfit)
            if (m.endsWith(QLatin1Char(' ') + Table.columns.at(row).name))
            {
                says << m;
                bad = true;
            }
        if (!Lost.value(row).isEmpty())
        {
            says << Lost.at(row);
            bad = true;
        }
        if (!doubts.value(row).isEmpty())
        {
            says << doubts.at(row);
            bad = true;
        }
        if (!Notes.value(row).isEmpty())
        {
            says << Notes.at(row);
            bad = true;
        }
        if (Checked)
        {
            for (const Checker::Count &count : std::as_const(Check.counts))
                if (count.column == row)
                {
                    says << tr("%1 %2").arg(grouped(count.count), kindName(count.kind));
                    bad = true;
                }
            const QComboBox *source = qobject_cast<QComboBox*>(Map->cellWidget(row, MapSource));
            if (says.isEmpty() && source && source->currentData(SourceKind).toInt() != int(Source::Nothing))
                says << tr("ok");
        }
        item->setText(says.join(QStringLiteral("; ")));
        item->setToolTip(item->text());
        item->setForeground(bad ? QBrush(failInk(palette())) : QBrush());
    }
    // what the check says is read whole: the column is as wide as its words,
    // and takes the room that is left when they are short
    QHeaderView *header = Map->horizontalHeader();
    header->setStretchLastSection(false);
    Map->resizeColumnToContents(MapCheck);
    int others = 0;
    for (int column = 0; column < MapCheck; ++column)
        others += header->sectionSize(column);
    if (others + header->sectionSize(MapCheck) < Map->viewport()->width())
        header->setStretchLastSection(true);
}

void toImportData::showRows()
{
    const QList<toImportShownRow> &rows = OnlyFailing->isChecked() ? Check.failingSample : Check.sample;
    Rows->clear();
    if (!HaveTable || !Checked)
    {
        Rows->setRowCount(0);
        Rows->setColumnCount(0);
        return;
    }
    // the columns that get a value
    QList<int> columns;
    const Mapping m = mapping();
    for (int i = 0; i < Table.columns.size(); ++i)
        if (m.sources.value(i).kind == Source::File || m.sources.value(i).kind == Source::Constant)
            columns << i;
    QStringList labels = { tr("Row"), tr("Status") };
    for (int i : std::as_const(columns))
        labels << Table.columns.at(i).name;
    Rows->setColumnCount(int(labels.size()));
    Rows->setHorizontalHeaderLabels(labels);
    Rows->setRowCount(int(rows.size()));
    for (int r = 0; r < rows.size(); ++r)
    {
        const toImportShownRow &row = rows.at(r);
        QTableWidgetItem *number = new QTableWidgetItem(QString::number(row.number));
        number->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
        Rows->setItem(r, 0, number);
        QTableWidgetItem *status = new QTableWidgetItem(row.reasons.isEmpty() ? tr("ok") : row.reasons.join(QStringLiteral("; ")));
        status->setToolTip(status->text());
        if (!row.reasons.isEmpty())
            status->setForeground(failInk(palette()));
        Rows->setItem(r, 1, status);
        for (int c = 0; c < columns.size(); ++c)
        {
            QTableWidgetItem *item = new QTableWidgetItem(row.values.value(columns.at(c)));
            if (row.failed.contains(columns.at(c)))
            {
                // on a dark list the light wash would not show under the look's own row colors: the value itself is lit
                const bool dark = palette().color(QPalette::Base).lightness() < 128;
                item->setBackground(dark ? QColor(0x5A, 0x1F, 0x1F) : QColor(0xFF, 0xD8, 0xD8));
                item->setForeground(dark ? QColor(0xFF, 0xB4, 0xA8) : QColor(0x60, 0x00, 0x00));
                item->setToolTip(tr("As read from the file: this value fails the check"));
            }
            Rows->setItem(r, c + 2, item);
        }
    }
    Rows->resizeColumnsToContents();
    if (Rows->columnCount() > 1 && Rows->columnWidth(1) > 360)
        Rows->setColumnWidth(1, 360);
}

void toImportData::showFailures()
{
    Failures->setRowCount(0);
    if (!Checked)
    {
        FailureNote->clear();
        return;
    }
    Failures->setRowCount(int(Check.first.size()));
    for (int r = 0; r < Check.first.size(); ++r)
    {
        const Failure &f = Check.first.at(r);
        QTableWidgetItem *number = new QTableWidgetItem(QString::number(f.row));
        number->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
        Failures->setItem(r, 0, number);
        Failures->setItem(r, 1, new QTableWidgetItem(f.column >= 0 ? Table.columns.value(f.column).name : tr("(the row)")));
        Failures->setItem(r, 2, new QTableWidgetItem(f.value));
        Failures->setItem(r, 3, new QTableWidgetItem(f.reason));
    }
    Failures->resizeColumnsToContents();
    QString note;
    if (Check.failures == 0)
        note = tr("No failures.");
    else
    {
        note = Check.failures > Check.first.size()
               ? tr("%1 failures in %2 rows; the first %3 are listed.").arg(grouped(Check.failures), grouped(Check.failingRows), grouped(Check.first.size()))
               : tr("%1 failures in %2 rows.").arg(grouped(Check.failures), grouped(Check.failingRows));
        // every failure counted by column and kind, so none is hidden behind the first ones
        QStringList counts;
        for (const Checker::Count &count : std::as_const(Check.counts))
            counts << tr("%1: %2 %3").arg(count.column >= 0 ? Table.columns.value(count.column).name : tr("rows"), grouped(count.count), kindName(count.kind));
        note += QLatin1Char(' ') + counts.join(QStringLiteral(", ")) + QLatin1Char('.');
    }
    if (const qint64 doubted = unconfirmedMapped(); doubted > 0)
        note += QLatin1Char(' ') + (formulasTaken()
                                    ? tr("%1 formula results that the workbook does not confirm were taken as they stand in the file, as you said.")
                                    : tr("%1 formula results are not confirmed by the workbook and count as failures: "
                                         "\"Formula Results...\" shows the first of them.")).arg(grouped(doubted));
    FailureNote->setText(note);
}

// --------------------------------------------------------------- the load

void toImportData::updateButtons()
{
    const bool busy = Engine->busy() || !Running.isEmpty();
    const bool kept = Engine->uncommitted();
    const QStringList p = problems();
    const toImportOptions o = options();
    const bool ready = HavePreview && HaveTable && Checked && p.isEmpty() && Check.rows > 0 && (Check.failingRows == 0 || o.goodOnly);
    CheckButton->setEnabled(HavePreview && HaveTable && Running != "load" && Running != "sources" && !kept);
    LoadButton->setEnabled(ready && !busy && !kept);
    CancelButton->setEnabled(Running == "check" || Running == "load" || Running == "sources");
    FormulaButton->setVisible(Checked && unconfirmedMapped() > 0 && !formulasTaken());
    FormulaButton->setEnabled(!busy && !kept);
    CommitButton->setVisible(kept);
    RollbackButton->setVisible(kept);
    CopyButton->setVisible(Engine->copyKnown());
    CopyButton->setEnabled(Engine->copyKnown() && !busy);
    CommitButton->setEnabled(kept && !busy);
    RollbackButton->setEnabled(kept && !busy);
    if (busy || kept)
        return;
    const QString what = o.mode == Insert ? tr("Load") : o.mode == Update ? tr("Update") : o.mode == Merge ? tr("Merge") : tr("Delete");
    LoadButton->setText(o.toFile ? tr("Write File...") : what);
    if (!p.isEmpty())
        say(p.join(QLatin1Char('\n')));
    else if (!HavePreview || !HaveTable)
    {
        if (HavePreview != HaveTable && Running.isEmpty() && !WantDescribe && !WantPreview)
            say(!HavePreview ? (Preview.error.isEmpty() ? tr("Choose the file to load.") : Preview.error)
                            : Table.problem.isEmpty() ? tr("Choose the table to load into.") : Table.problem);
    }
    else if (!Check.error.isEmpty() && !Checked && !CheckTimer->isActive())
        say(Check.error, Problem);
    else if (Checked)
    {
        if (Check.rows == 0)
            say(tr("The file has no rows of data."));
        else if (Check.failingRows == 0)
            say(tr("%1 rows read, all good.").arg(grouped(Check.rows)), Good);
        else if (o.goodOnly)
            say(tr("%1 rows read, %2 good, %3 failing: the failing rows will be left out and written to the reject file.")
                            .arg(grouped(Check.rows), grouped(Check.rows - Check.failingRows), grouped(Check.failingRows)), Waiting);
        else
            say(tr("%1 rows read, %2 good, %3 failing: nothing is loaded while a row fails. Fix the file or the mapping, or choose \"good rows only\".")
                            .arg(grouped(Check.rows), grouped(Check.rows - Check.failingRows), grouped(Check.failingRows)), Problem);
    }
}

void toImportData::load()
{
    if (!LoadButton->isEnabled())
        return;
    const toImportOptions o = options();
    const Statements statements(Table, mapping(), o.mode);
    if (o.toFile)
    {
        const QString name = Utils::toSaveFilename(QString(), QStringLiteral("*.sql"), this);
        if (name.isEmpty())
            return;
        setProperty("importSqlFile", name);
    }
    else if (o.before != toImportOptions::Keep)
    {
        // PostgreSQL's TRUNCATE is part of the transaction, as a DELETE is
        const bool truncate = o.before == toImportOptions::Truncate, forGood = truncate && !connection().providerIs("QPSQL");
        // MySQL, MariaDB: a DELETE comes back only where the storage engine keeps transactions
        const bool none = Table.undo() == NotUndoable, unknown = Table.undo() == UndoNotKnown;
        QMessageBox box(QMessageBox::Warning, tr("Import Table Data"),
                        tr("Every row of %1 is removed before the load:").arg(statements.tableName()) + QStringLiteral("\n\n")
                        + statements.emptyTable(truncate, o.reuseStorage) + QStringLiteral("\n\n")
                        + (forGood ? tr("TRUNCATE commits at once: it cannot be taken back, whatever happens to the load after it.")
                                    : none ? tr("The table's storage engine (%1) keeps no transactions: the rows are gone for good, "
                                                "whatever happens to the load after it.").arg(Table.engine)
                                    : unknown ? tr("The table's storage engine could not be read: it cannot be confirmed that the rows come back "
                                                   "if the load fails or is canceled.")
                                    : o.commit == toImportOptions::AtEnd ? tr("If the load fails or is canceled, the rows come back with the rollback.")
                                    : tr("With this commit choice the rows removed are gone once the first commit has run.")),
                        QMessageBox::Ok | QMessageBox::Cancel, this);
        box.setObjectName("importEmptyQuestion");
        box.setDefaultButton(QMessageBox::Cancel);
        toQuestion::destroys(box.button(QMessageBox::Ok));
        if (box.exec() != QMessageBox::Ok)
            return;
    }
    LoadWith = o;
    WantLoad = true;
    pump();
}

// "1 row", "25 rows"
static QString rowsText(qint64 rows)
{
    return rows == 1 ? toImportData::tr("1 row") : toImportData::tr("%1 rows").arg(grouped(rows));
}

void toImportData::loadUncommitted(bool goodRowsOnly, const std::function<void(const QString &, const toImportLoadResult &)> &then)
{
    const toImportOptions o = options();
    QString refused;
    if (!Engine->uncommitted() && idle())
    {
        // the choices of this load first: whether the window can load depends on them
        CommitCombo->setCurrentIndex(2);
        LoadCombo->setCurrentIndex(goodRowsOnly ? 1 : 0);
        updateButtons();
    }
    if (Engine->uncommitted())
        refused = tr("Rows are loaded and not committed in the import window: the user commits or rolls back first.");
    else if (!idle())
        refused = tr("The import window is busy: wait for it to end.");
    else if (!LoadButton->isEnabled())
        refused = tr("The import window cannot load now: %1").arg(Status->text().isEmpty() ? tr("a file, a table and a mapping are needed") : Status->text());
    else if (o.toFile)
        refused = tr("The import window is set to write a file of statements: that load is the user's.");
    else if (o.before != toImportOptions::Keep)
        refused = tr("The import window is set to empty the table before the load: that load is the user's.");
    if (!refused.isEmpty())
        return then(refused, toImportLoadResult());
    LoadThen = then;
    load();
    if (!WantLoad && Running.isEmpty())
    {
        LoadThen = nullptr;
        then(tr("The load did not start."), toImportLoadResult());
    }
}

void toImportData::lookLoaded(int rows, const std::function<void(const QJsonObject &)> &then)
{
    if (!Engine->uncommitted())
        return then(QJsonObject { { "error", "no rows are loaded and uncommitted in the import window: what is committed is read with run_query" } });
    if (!idle() || LoadedInto.isEmpty())
        return then(QJsonObject { { "error", "the import window is busy" } });
    LookThen = then;
    if (!Engine->look(LoadedInto, rows))
    {
        LookThen = nullptr;
        return then(QJsonObject { { "error", "the import window is busy" } });
    }
    Running = QStringLiteral("look");
    updateButtons();
}

void toImportData::loadDone(const toImportLoadResult &result)
{
    Running.clear();
    Loaded = result;
    if (const auto then = LoadThen)
    {
        LoadThen = nullptr;
        // after the window has said and shown it
        QTimer::singleShot(0, this, [then, result]() { then(QString(), result); });
    }
    const toImportOptions o = options();
    QStringList says;
    // A key that several rows of the table have: of a load that failed or
    // was canceled, what its committed rows did
    const bool whole = result.uncommitted || (result.error.isEmpty() && !result.canceled);
    const qint64 several = o.toFile ? 0 : whole ? result.several : result.committedSeveral;
    const qint64 extra = whole ? result.extra : result.committedExtra;
    if (result.canceled)
        says << tr("The load was canceled.");
    else if (!result.error.isEmpty())
        says << result.error;
    if (!result.sqlFile.isEmpty())
        says << tr("%1 statements written to %2.").arg(grouped(result.done), result.sqlFile);
    else if (!o.toFile)
    {
        const QString verb = o.mode == Insert ? tr("inserted") : o.mode == Update ? tr("updated") : o.mode == Merge ? tr("merged") : tr("deleted");
        // a row of the file that found no row of the table changed nothing
        if (result.uncommitted && !HeldSince.isValid())
        {
            HeldSince = QDateTime::currentDateTime();
            HeldTimer->start();
        }
        // the storage engine could not be read: what the rollback that was
        // sent took back is not claimed
        const auto unsure = [&]()
        {
            QStringList may;
            if (result.emptied >= 0 && !result.emptiedForGood)
                may << tr("the %1 removed before the load may be gone for good").arg(rowsText(result.emptied));
            if (result.uncertainTo > 0)
                may << tr("the rows stored after the last commit, up to row %1 of the file, may still be in the table").arg(grouped(result.uncertainTo));
            return tr("A rollback was sent, but the table's storage engine could not be read, so it cannot be confirmed that it took anything back: %1. "
                      "Look at the table before loading the file again.").arg(may.join(tr(", and ")));
        };
        const bool doubt = result.undo == UndoNotKnown && ((result.emptied >= 0 && !result.emptiedForGood) || result.uncertainTo > 0);
        const bool atOnce = result.undo == NotUndoable;
        if (result.uncommitted && result.undo == UndoNotKnown)
            says << tr("%1 read, %2 %3 in %4 s, not committed: Commit or Rollback.").arg(rowsText(result.rows), grouped(result.tableRows()), verb)
                 .arg(result.seconds, 0, 'f', 1)
                 << tr("The table's storage engine could not be read: it cannot be confirmed that Rollback takes these rows out again.");
        else if (result.uncommitted)
            says << tr("%1 read, %2 %3 in %4 s, not committed: Commit or Rollback.").arg(rowsText(result.rows), grouped(result.tableRows()), verb)
                 .arg(result.seconds, 0, 'f', 1);
        else if (result.error.isEmpty() && !result.canceled)
            says << tr("%1 read, %2 %3 and committed in %4 s.").arg(rowsText(result.rows), grouped(result.committed - result.unmatched + result.extra), verb)
                 .arg(result.seconds, 0, 'f', 1);
        else if (result.commitFailed)
            ;   // the error has said what is known and what is not: nothing here may claim more
        else if (atOnce && result.committed > 0)
            says << tr("%1 %2, up to row %3 of the file, and that stays: the table keeps no transactions.")
                    .arg(rowsText(result.committedTableRows()), verb, grouped(result.committedTo));
        else if (result.committed > 0 && doubt)
            says << tr("%1 %2 and committed, up to row %3 of the file.").arg(rowsText(result.committedTableRows()), verb, grouped(result.committedTo)) << unsure();
        else if (result.committed > 0)
            says << tr("%1 %2 and committed, up to row %3 of the file; the rest was rolled back.")
                    .arg(rowsText(result.committedTableRows()), verb, grouped(result.committedTo));
        else if (result.emptiedForGood && atOnce)
            says << tr("Nothing was loaded, and the table is empty: its %1 were removed before the load, which cannot be taken back.")
                    .arg(rowsText(result.emptied));
        else if (result.emptiedForGood && doubt)
            says << tr("TRUNCATE had removed the table's %1 before the load, which cannot be taken back.").arg(rowsText(result.emptied)) << unsure();
        else if (result.emptiedForGood)
            // TRUNCATE ran, and no rollback brings its rows back
            says << tr("Nothing was loaded, and the table is empty: TRUNCATE had removed its %1 before the load, which cannot be taken back.")
                    .arg(rowsText(result.emptied));
        else if (doubt)
            says << unsure();
        else
            says << tr("Nothing was loaded: the table is as it was.");
        // why nothing waited for a commit and nothing was rolled back
        if (atOnce && (result.done > 0 || result.emptiedForGood))
            says << tr("The table's storage engine (%1) keeps no transactions: every row was in for good as it was stored.").arg(result.engine);
        if (several > 0)
            says << tr("The key ticked is in more than one row of the table: %1 of the file %2 %3 of the table.")
                    .arg(rowsText(several), o.mode == Delete ? tr("deleted") : tr("changed"), rowsText(several + extra));
        if (result.unmatched > 0)
            says << tr("%1 of the file matched no row of the table.").arg(rowsText(result.unmatched));
        if (result.emptied >= 0 && result.error.isEmpty() && !result.canceled)
            says << tr("The table had %1 rows before it was emptied.").arg(grouped(result.emptied));
        // what the server remarked on the rows that stay or wait
        if (result.warned())
        {
            QString remark = toRemarksLine(result.remarks);
            if (!remark.endsWith(QLatin1Char('.')))
                remark += QLatin1Char('.');
            says << tr("The server stored them with %1").arg(remark);
        }
    }
    if (result.rejected > 0 && !result.rejectProblem.isEmpty())
        says << tr("%1 left out.").arg(rowsText(result.rejected)) << result.rejectProblem;
    else if (result.rejected > 0)
        says << tr("%1 left out, written with their reasons to %2.").arg(rowsText(result.rejected), result.rejectFile);
    if (result.skipped > 0)
        says << tr("%1 of them the database took without an error and did not store: a trigger or a rule of the table left them out.")
                .arg(grouped(result.skipped));
    say(says.join(QLatin1Char(' ')),
        result.uncommitted ? Waiting : !result.error.isEmpty() || result.canceled || result.rejected > 0 || several > 0 || result.warned() ? Problem : Good);
    // the table changed under the keys the check compared: another check before another load
    Checked = false;
    CheckButton->setEnabled(!Engine->uncommitted());
    LoadButton->setEnabled(false);
    CancelButton->setEnabled(false);
    CommitButton->setVisible(Engine->uncommitted());
    RollbackButton->setVisible(Engine->uncommitted());
    CommitButton->setEnabled(Engine->uncommitted());
    RollbackButton->setEnabled(Engine->uncommitted());
    // rows that are in the table for good can be kept as a file
    CopyButton->setVisible(Engine->copyKnown());
    CopyButton->setEnabled(Engine->copyKnown());
}

void toImportData::cancel()
{
    WantCheck = WantLoad = false;
    CheckTimer->stop();
    Engine->cancelApart();      // the break may wait on the session: not on the window's thread
}

// What the bottom line says, and how loudly: rows that wait for a commit
// and things that went wrong are not to be read past.
void toImportData::say(const QString &text, Tone tone)
{
    Status->setTextFormat(Qt::PlainText);
    Status->setText(text);
    Status->setProperty("tone", int(tone));
    QFont font = this->font();
    font.setBold(tone != Plain);
    Status->setFont(font);
    QPalette colors = palette();
    if (tone != Plain)
    {
        const QColor base = colors.color(QPalette::Window);
        const QColor ink = tone == Good ? QColor(0x2e, 0x8b, 0x57) : tone == Waiting ? QColor(0xe0, 0x9b, 0x00) : QColor(0xd0, 0x3a, 0x2f);
        const auto mix = [&](int a, int b) { return (a * 3 + b) / 4; };
        colors.setColor(QPalette::Window, QColor(mix(base.red(), ink.red()), mix(base.green(), ink.green()), mix(base.blue(), ink.blue())));
    }
    Status->setPalette(colors);
}

// Commit and Rollback end what a load left waiting: asked first, with the
// table by name. The question is the user's alone.
bool toImportData::sure(bool committing)
{
    QMessageBox box(QMessageBox::Question, committing ? tr("Commit the import") : tr("Roll back the import"),
                    // the table the rows went into: the field may name another by now
                    committing ? tr("Commit %1 to %2?").arg(rowsText(Loaded.tableRows()), LoadedInto)
                               : tr("Roll back %1 loaded into %2?").arg(rowsText(Loaded.tableRows()), LoadedInto),
                    QMessageBox::NoButton, this);
    box.setObjectName("importEndQuestion");
    box.setProperty("assistantGate", true);
    box.setInformativeText(committing ? tr("They become a lasting part of the table. After the commit a rollback no longer removes them.")
                                      : Loaded.undo == UndoNotKnown
                                        ? tr("A rollback is sent. The table's storage engine could not be read, so it cannot be confirmed "
                                             "that it removes them or brings back rows removed before the load.")
                                      : Loaded.emptiedForGood
                                        ? tr("They are removed again. The table stays empty: TRUNCATE removed the %1 it had before the load, "
                                             "and that cannot be taken back.").arg(rowsText(Loaded.emptied))
                                        : tr("They are removed again. The table will be as it was before the load."));
    QPushButton *go = box.addButton(committing ? tr("Commit") : tr("Roll Back"), QMessageBox::AcceptRole);
    if (!committing)
        toQuestion::destroys(go);
    box.setDefaultButton(box.addButton(QMessageBox::Cancel));
    box.exec();
    return box.clickedButton() == go;
}

void toImportData::commit()
{
    if (!sure(true))
        return;
    if (Engine->commit())
        Running = "commit";
    CommitButton->setEnabled(false);
    RollbackButton->setEnabled(false);
}

void toImportData::rollback()
{
    if (!sure(false))
        return;
    if (Engine->rollback())
        Running = "rollback";
    CommitButton->setEnabled(false);
    RollbackButton->setEnabled(false);
}

// ------------------------------------------------------------ cleaned copy

bool toImportData::copyOffered() const
{
    return Engine->copyKnown() && !Engine->busy();
}

QString toImportData::copyDefault() const
{
    if (!CopyOriginal.isEmpty())
    {
        QString name = toImportCopy::nameFor(CopyOriginal);
        // a workbook cannot be written by a TOra built without the library
        if (toImportFile::isWorkbook(name) && !toImportCopy::workbooks())
            name = QFileInfo(name).dir().filePath(QFileInfo(name).completeBaseName() + QStringLiteral(".csv"));
        return name;
    }
    // pasted rows have no file: the folder last used
    const QString last = Utils::toSaveFolder(toConfigurationNewSingle::Instance().option(ToConfiguration::Main::LastDir).toString());
    return QDir(last.isEmpty() ? QDir::homePath() : last).filePath(QStringLiteral("pasted_cleaned.csv"));
}

toImportCopy::Text toImportData::copyText(bool *other) const
{
    return toImportCopy::asWritten(CopyText, Engine->copyFits1252(), other);
}

QString toImportData::saveCopy(const QString &file, bool mayReplace, const std::function<void(const QString &, qint64, const QString &)> &then)
{
    if (!Engine->copyKnown())
        return Engine->uncommitted() ? tr("The rows loaded are not committed yet: commit them, then the copy can be written.")
                                     : tr("No rows of a file are in the table from a load of this window: there is nothing to copy.");
    if (Engine->busy() || !Running.isEmpty())
        return tr("The import is busy: wait for it to end.");
    const QFileInfo target(file);
    if (file.isEmpty() || !target.dir().exists())
        return tr("The folder %1 is not there.").arg(QDir::toNativeSeparators(target.absolutePath()));
    // An original is never changed: not the file the rows came from, nor
    // any other file of the assisted import
    for (const QString &never : std::as_const(CopyNever))
    {
        const QFileInfo original(never);
        const bool same = original.exists() && target.exists() ? original.canonicalFilePath() == target.canonicalFilePath()
                                                              : QDir::cleanPath(original.absoluteFilePath()) == QDir::cleanPath(target.absoluteFilePath());
        if (same)
            return tr("%1 is a file the rows were read from. TOra never writes over an original: choose another name.")
                   .arg(QDir::toNativeSeparators(file));
    }
    const bool workbook = toImportFile::isWorkbook(file);
    if (workbook && !toImportCopy::workbooks())
        return tr("This TOra was built without the library that writes workbooks: give the copy a name ending .csv.");
    if (target.exists() && !mayReplace)
    {
        QMessageBox box(QMessageBox::Question, tr("Save Cleaned Copy"),
                        tr("%1 already exists.\nDo you want to replace it?").arg(QDir::toNativeSeparators(file)),
                        QMessageBox::NoButton, this);
        box.setObjectName("importCopyReplaceQuestion");
        // the user's to answer, never the assistant's
        box.setProperty("assistantGate", true);
        QPushButton *replace = box.addButton(tr("Replace"), QMessageBox::AcceptRole);
        toQuestion::destroys(replace);
        box.setDefaultButton(box.addButton(QMessageBox::Cancel));
        box.exec();
        if (box.clickedButton() != replace)
            return tr("%1 is there already and was left as it is.").arg(QDir::toNativeSeparators(file));
    }
    CopyThen = then;
    if (!Engine->saveCopy(file, workbook, copyText()))
    {
        CopyThen = {};
        return tr("The import is busy: wait for it to end.");
    }
    Running = "copy";
    say(tr("Writing the cleaned copy..."));
    updateButtons();
    return QString();
}

void toImportData::saveCopyAsked()
{
    saveCopyChosen({});
}

void toImportData::saveCopyChosen(const std::function<void(const QString &, qint64, const QString &)> &then)
{
    const auto ends = [&](const QString &why)
    {
        if (!why.isEmpty())
            say(why, Problem);
        if (then)
            then(QString(), 0, why.isEmpty() ? tr("The user closed the dialog without a name: no copy was written.") : why);
    };
    if (!Engine->copyKnown() || Engine->busy() || !Running.isEmpty())
        return ends(saveCopy(QString(), false));    // says which of them it is
    const QString proposed = copyDefault();
    const bool book = toImportFile::isWorkbook(proposed);
    QStringList kinds;
    if (toImportCopy::workbooks())
        kinds << tr("Excel workbook (*.xlsx)");
    // Said in the dialog, where the name is chosen: a text file that
    // cannot be written in the original's encoding
    bool other = false;
    copyText(&other);
    kinds << (other ? tr("Text file, as UTF-8 with a byte-order mark: a value does not fit the original's Windows-1252 (*.csv *.txt)")
                    : tr("Text file (*.csv *.txt)"));
    if (!book && kinds.size() > 1)
        kinds.move(1, 0);
    // The smoke test names the file in place of the dialog, which no test
    // can answer; a file that is there is then asked about here.
    QString file;
    bool asked = true;
    if (QCoreApplication::arguments().contains(QStringLiteral("--smoke-test")) && qEnvironmentVariableIsSet("TORA_TEST_SAVE_COPY_AS"))
    {
        file = qEnvironmentVariable("TORA_TEST_SAVE_COPY_AS");
        if (file == QLatin1String("default"))
            file = proposed;
        asked = false;
    }
    else
        // the dialog asks before it replaces a file
        file = Utils::toSaveFilename(proposed, kinds.join(QStringLiteral(";;")), this);
    if (file.isEmpty())
        return ends(QString());
    const QString refused = saveCopy(file, asked, then);
    if (!refused.isEmpty())
        ends(refused);
}

void toImportData::copySaved(const QString &path, qint64 rows, const QString &error)
{
    Running.clear();
    updateButtons();
    if (!error.isEmpty())
        say(tr("The cleaned copy was not written: %1").arg(error), Problem);
    else
    {
        bool other = false;
        copyText(&other);
        say(tr("Cleaned copy: %1 written to %2.").arg(rows == 1 ? tr("1 row") : tr("%1 rows").arg(grouped(rows)), QDir::toNativeSeparators(path))
            + (other && !toImportFile::isWorkbook(path)
               ? QLatin1Char(' ') + tr("It is written as UTF-8 with a byte-order mark: a value does not fit the original's Windows-1252.") : QString()),
            Good);
    }
    if (CopyThen)
    {
        const auto then = CopyThen;
        CopyThen = {};
        then(path, rows, error);
    }
}

void toImportData::ended(bool committed, const QString &error)
{
    Running.clear();
    HeldTimer->stop();
    HeldSince = QDateTime();
    CommitButton->setVisible(false);
    RollbackButton->setVisible(false);
    CopyButton->setVisible(Engine->copyKnown());
    CopyButton->setEnabled(Engine->copyKnown());
    CheckButton->setEnabled(HavePreview && HaveTable);
    say(!error.isEmpty() ? error : committed ? tr("Committed.")
        : Loaded.undo == UndoNotKnown ? tr("A rollback was sent. Whether the table is as it was could not be confirmed: its storage engine could not be read. Look at the table.")
        : Loaded.emptiedForGood ? tr("Rolled back. The table is empty: TRUNCATE had removed its %1 before the load.").arg(rowsText(Loaded.emptied))
        : tr("Rolled back: the table is as it was."),
        !error.isEmpty() ? Problem : committed ? Good : Plain);
}

// Rows loaded and not committed hold their locks: other sessions that
// want those rows wait. Said in the window from the first minute, and
// loudly after a time (Import/RehearsalWarnMinutes, five by default).
void toImportData::heldCheck()
{
    if (!HeldSince.isValid() || !Engine->uncommitted())
    {
        HeldTimer->stop();
        HeldSince = QDateTime();
        return;
    }
    const qint64 minutes = HeldSince.secsTo(QDateTime::currentDateTime()) / 60;
    const int warn = qMax(1, QSettings().value("Import/RehearsalWarnMinutes", 5).toInt());
    if (minutes < 1)
        return;
    const QString held = tr("The rows loaded have been uncommitted for %n minute(s): they hold their locks, and other sessions that need "
                            "those rows wait. Commit or Rollback.", nullptr, int(minutes));
    say(held, minutes >= warn ? Problem : Waiting);
    Status->setProperty("heldMinutes", int(minutes));
}

int toImportData::chosenMode() const
{
    return int(options().mode);
}

QJsonObject toImportData::chosenOptions() const
{
    const toImportOptions o = options();
    QJsonObject out { { "good_rows_only", o.goodOnly ? "yes" : "no" },
                      { "commit", o.commit == toImportOptions::AtEnd ? "end" : o.commit == toImportOptions::EveryN ? "every" : "none" } };
    if (o.commit == toImportOptions::EveryN)
        out.insert("every", o.every);
    return out;
}

void toImportData::followBlock(const QString &file, qint64 headerRow, qint64 firstRow, qint64 lastRow)
{
    if (!WorkTable.isEmpty() || Path.isEmpty() || QFileInfo(Path) != QFileInfo(file))
        return;
    HeaderSpin->setValue(int(headerRow));
    FirstSpin->setValue(int(qMax<qint64>(1, firstRow)));
    LastSpin->setValue(int(lastRow));
}

bool toImportData::setWorkTable(const QString &id)
{
    if (!Assist || !Assist->snapshot().headings.contains(id))
        return false;
    WorkTable = id;
    WorkGeneration = Assist->snapshot().generation;
    Path = QDir(Assist->folder()).filePath(id + QStringLiteral(".work"));
    Clipboard.reset();
    otherFile();
    AutoHeader = false;
    Filling = true;
    FileEdit->setText(tr("(work copy) %1").arg(id));
    DelimiterCombo->setCurrentIndex(0);
    EncodingCombo->setCurrentIndex(0);
    HeaderSpin->setValue(0);
    FirstSpin->setValue(1);
    LastSpin->setValue(0);
    Filling = false;
    // the block of its data was said where the file was read
    for (QWidget *each : QList<QWidget*> { SheetCombo, DelimiterCombo, EncodingCombo, HeaderSpin, FirstSpin, LastSpin })
        each->setEnabled(false);
    Preview = toImportPreview();
    WantPreview = true;
    Engine->cancel();
    pump();
    return true;
}

// The work copy changed (a step approved, taken back): what was read and checked is of another table
void toImportData::workChanged()
{
    if (WorkTable.isEmpty() || !Assist || Assist->snapshot().generation == WorkGeneration)
        return;
    WorkGeneration = Assist->snapshot().generation;
    if (!Assist->snapshot().headings.contains(WorkTable))
    {
        say(tr("The work copy has no table %1 any more.").arg(WorkTable));
        return;
    }
    forget();
    Preview = toImportPreview();
    WantPreview = true;
    Engine->cancel();
    pump();
}

toImportAssist *toImportData::beginAssist(const QString &folder)
{
    if (Assist && QDir(Assist->folder()) == QDir(folder))
    {
        Lower->setCurrentWidget(Pending);
        return Assist;
    }
    if (Assist)
    {
        if (!WorkTable.isEmpty())
        {
            WorkTable.clear();
            Path.clear();
            Filling = true;
            FileEdit->clear();
            Filling = false;
            HavePreview = false;
            Checked = false;
        }
        Lower->removeTab(Lower->indexOf(Pending));
        delete Pending;
        delete Assist;
        Assist = nullptr;
        // its answer went with it
        if (Running == "sources")
            sourcesRead(tr("The assisted import was closed before the load began."));
    }
    Assist = new toImportAssist(folder, this);
    Pending = new toImportPending(Assist, Lower);
    // what the user approved, declined and took back goes to the activity log with the assistant's calls
    connect(Assist, &toImportAssist::logged, this, [this](const QString &text)
    {
        toAssistantLog &log = toAssistantLog::instance();
        log.end(log.begin(connection().description(false), QStringLiteral("import"), QJsonObject { { "what", text } }), QJsonObject(), false);
    });
    connect(Assist, &toImportAssist::changed, this, &toImportData::workChanged);
    Lower->addTab(Pending, tr("Pending Changes"));
    Lower->tabBar()->show();
    Lower->setCurrentWidget(Pending);
    return Assist;
}

toImportData::~toImportData()
{
    // (not deleted as a child: a statement the database does not answer must not hold the window)
    if (Engine)
        Engine->letGo();
    Engine = nullptr;
}

void toImportData::closeEvent(QCloseEvent *event)
{
    if (Engine->uncommitted())
    {
        // (with their commit or rollback under way nothing is promised: closing does not wait for its end)
        QMessageBox box(QMessageBox::Question, tr("Import Table Data"),
                        Engine->ending() ? tr("The rows loaded are being committed or rolled back. Closing now does not wait for the end of that, "
                                              "and how it ended will not be shown.")
                        : Loaded.undo == UndoNotKnown
                          ? tr("The rows loaded are not committed. Closing sends a rollback. The table's storage engine could not be read, "
                               "so it cannot be confirmed that the rollback removes them: look at the table before loading the file again.")
                        : tr("The rows loaded are not committed. Closing rolls them back."), QMessageBox::Close | QMessageBox::Cancel, this);
        box.setObjectName("importCloseQuestion");
        box.setDefaultButton(QMessageBox::Cancel);
        if (!Engine->ending())
            toQuestion::destroys(box.button(QMessageBox::Close));
        if (box.exec() != QMessageBox::Close)
        {
            event->ignore();
            return;
        }
    }
    Engine->cancelApart();
    toToolWidget::closeEvent(event);
}
