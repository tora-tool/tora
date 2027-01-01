// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// The smoke test, part: import. See tosmoketest.cpp.

#include "main/tosmoketestparts.h"
// workbooks made part by part, as the tests of the readers make them
#include "../../tests/zipmaker.h"
#ifdef TORA_HAVE_XLSXWRITER
#include <xlsxwriter.h>
#endif

// The import of table data, by its engine: a table of the test's own, files
// written here, every mode and choice, and what is in the table after each
void toSmokeTest::importTest()
{
    m_doing = "import";
    const QString table = m_pg ? "tora_import_test" : "TORA_IMPORT_TEST";
    const auto runAll = [&](const QStringList &statements) -> QString
    {
        try
        {
            toConnectionSubLoan session(*m_connection);
            for (const QString &sql : statements)
            {
                toQuery query(session, sql, toQueryParams());
                query.eof();
            }
            session->commit();
        }
        catch (const QString &problem)
        {
            return problem;
        }
        return QString();
    };
    const auto drop = [&]() { otherSession("drop table " + table); };
    drop();
    const QString made = runAll(QStringList() << (
        m_oracle ? "create table " + table + " (ID number(6) primary key, NAME varchar2(20 char) not null, AMOUNT number(8,2), HIRED date,"
                   " SEEN timestamp(3), KIND varchar2(1) default 'A' not null, NOTE clob)"
        : m_pg   ? "create table " + table + " (id integer primary key, name varchar(20) not null, amount numeric(8,2), hired date,"
                   " seen timestamp(3), kind varchar(1) not null default 'A', note text)"
                 : "create table " + table + " (ID int primary key, NAME varchar(20) not null, AMOUNT decimal(8,2), HIRED date,"
                   " SEEN datetime(3), KIND varchar(1) not null default 'A', NOTE text)"));
    if (!made.isEmpty())
    {
        step("Import: the test's table", false, made);
        return;
    }
    QTemporaryDir folder;
    const auto write = [&](const QString &name, const QString &content)
    {
        QFile file(folder.filePath(name));
        if (!file.open(QIODevice::WriteOnly)) step("Import: the test file is written", false, file.errorString());
        file.write(content.toUtf8());
        return file.fileName();
    };
    const QString longNote = QString(1499, 'n') + QString::fromUtf8("\xC3\xA9") + QString(1500, 'm');   // 3,000 characters
    const QString first = write("first.csv",
                                "ID,NAME,AMOUNT,HIRED,SEEN,KIND,NOTE\n"
                                "1,O'Neil,1250.75,2024-02-29,2024-02-29 13:05:09.250,B,\"line one\nline two; & %1 :x\"\n"
                                "2," + QString::fromUtf8("Zo\xC3\xAB") + ",,,,," + longNote + "\n"
                                "3,third,-0.5,2023-12-31,,C,\n");

    toImportEngine engine(*m_connection, this);
    toImport::Table described;
    toImportPreview previewed;
    toImportCheckResult checked;
    toImportLoadResult loaded;
    int signals_ = 0;
    QString ended;
    connect(&engine, &toImportEngine::described, this, [&](const toImport::Table &t) { described = t; ++signals_; });
    connect(&engine, &toImportEngine::previewed, this, [&](const toImportPreview &p) { previewed = p; ++signals_; });
    connect(&engine, &toImportEngine::checked, this, [&](const toImportCheckResult &r) { checked = r; ++signals_; });
    connect(&engine, &toImportEngine::loaded, this, [&](const toImportLoadResult &r) { loaded = r; ++signals_; });
    connect(&engine, &toImportEngine::transactionEnded, this, [&](bool committed, const QString &error) { ended = (committed ? "commit " : "rollback ") + error; ++signals_; });
    const auto done = [&](bool started)
    {
        const int before = signals_;
        return started && waitUntil([&]() { return signals_ > before; }, 60);
    };

    QString schema, name;
    toImportEngine::tableName(*m_connection, table, schema, name);
    const bool gotTable = done(engine.describe(schema, name));
    {
        // a CHECK that lists a column's values is read from the dictionary: the check of the file knows it
        const QString flags = m_pg ? "tora_import_chk" : "TORA_IMPORT_CHK";
        otherSession("drop table " + flags);
        const QString madeFlags = runAll(QStringList() << "create table " + flags + " (" + (m_pg ? "id" : "ID") + " int primary key, "
                                         + (m_pg ? "active" : "ACTIVE") + " char(1) check (" + (m_pg ? "active" : "ACTIVE") + " in ('Y','N')))");
        const toImport::Table flagged = toImportEngine::readTable(*m_connection, schema, flags);
        const QStringList allowed = flagged.columns.size() == 2 ? flagged.columns.at(1).allowed : QStringList();
        const toImport::Converted one = flagged.columns.size() == 2
                                        ? toImport::convert(flagged, flagged.columns.at(1), toImport::Transform(), toImportValue::ofText("1")) : toImport::Converted();
        // MySQL before 8.0.16 keeps no checks: nothing to read there
        const bool none = !m_oracle && !m_pg && allowed.isEmpty() && madeFlags.isEmpty() && otherSession("select count(*) from information_schema.check_constraints") .isEmpty();
        step("Import: a CHECK that lists a column's values is known to the check of the file", none || (allowed == QStringList({ "Y", "N" }) && one.failed == toImport::Failure::NotInList),
             madeFlags + flagged.problem + " allowed " + allowed.join("|") + ": " + one.reason);
        otherSession("drop table " + flags);
    }
    QStringList columnNames;
    for (const toImport::Column &c : std::as_const(described.columns))
        columnNames << c.name.toUpper();
    step("Import: the table's columns are read from the dictionary",
         gotTable && described.problem.isEmpty() && columnNames.join(",") == "ID,NAME,AMOUNT,HIRED,SEEN,KIND,NOTE" && described.columns.value(0).key
         && described.columns.value(1).required() && !described.columns.value(5).required() && described.columns.value(5).hasDefault
         && described.columns.value(4).kind == toImport::Column::DateTime && described.columns.value(4).fraction == 3
         && described.columns.value(2).precision == 8 && described.columns.value(2).scale == 2 && described.columns.value(1).length == 20,
         described.problem + " " + columnNames.join(","));
    if (described.columns.size() != 7)
    {
        drop();
        return;
    }

    toImportFile file;
    file.path = first;
    file.headerRow = 1;
    file.firstRow = 2;
    const bool gotPreview = done(engine.preview(file));
    QStringList headings;
    for (const toImportValue &v : previewed.rows.value(0).values)
        headings << v.text;
    step("Import: the file is previewed", gotPreview && previewed.error.isEmpty() && previewed.columns == 7 && previewed.rows.size() == 4
         && toImport::looksLikeHeadings(described, previewed.rows), previewed.error + " " + headings.join(","));
    toImport::Mapping mapping = toImport::mapByHeading(described, headings);

    const bool gotCheck = done(engine.check(file, described, mapping, toImport::Insert, 7));
    step("Import: a good file passes the check", gotCheck && checked.error.isEmpty() && checked.rows == 3 && checked.failingRows == 0
         && checked.sample.size() == 3, QString("%1 rows, %2 failing %3").arg(checked.rows).arg(checked.failingRows).arg(checked.error));

    toImportOptions options;
    bool gotLoad = done(engine.load(file, described, mapping, options, 7, headings));
    const QString count = "select count(*) from " + table;
    const QString one = m_oracle
        ? "select NAME || '|' || to_char(AMOUNT, 'FM99990.00') || '|' || to_char(HIRED, 'YYYY-MM-DD HH24:MI:SS') || '|' || to_char(SEEN, 'YYYY-MM-DD HH24:MI:SS.FF3') || '|' || KIND || '|' || dbms_lob.substr(NOTE, 100, 1) from " + table + " where ID = 1"
        : m_pg ? "select name || '|' || amount || '|' || hired || '|' || to_char(seen, 'YYYY-MM-DD HH24:MI:SS.MS') || '|' || kind || '|' || note from " + table + " where id = 1"
               : "select concat(NAME, '|', AMOUNT, '|', HIRED, '|', SEEN, '|', KIND, '|', NOTE) from " + table + " where ID = 1";
    const QString two = m_oracle ? "select NAME || '|' || KIND || '|' || dbms_lob.getlength(NOTE) || '|' || nvl(to_char(AMOUNT), 'null') from " + table + " where ID = 2"
                        : m_pg ? "select name || '|' || kind || '|' || char_length(note) || '|' || coalesce(cast(amount as text), 'null') from " + table + " where id = 2"
                               : "select concat(NAME, '|', KIND, '|', char_length(NOTE), '|', coalesce(AMOUNT, 'null')) from " + table + " where ID = 2";
    const QString wantOne = QString("O'Neil|1250.75|") + (m_oracle ? "2024-02-29 00:00:00" : "2024-02-29") + "|2024-02-29 13:05:09.250|B|line one\nline two; & %1 :x";
    const QString gotOne = otherSession(one), gotTwo = otherSession(two);
    step("Import: an insert loads every row, each value as the file has it",
         gotLoad && loaded.error.isEmpty() && loaded.done == 3 && loaded.committed == 3 && loaded.rejected == 0 && otherSession(count) == "3"
         && gotOne == wantOne && gotTwo == QString::fromUtf8("Zo\xC3\xAB|A|3000|null"),
         QString("%1 done; %2; [%3] [%4]").arg(loaded.done).arg(loaded.error, gotOne, gotTwo));

    // a file with a row the check refuses and one the database refuses
    file.path = write("second.csv",
                      "ID,NAME,AMOUNT,HIRED,SEEN,KIND,NOTE\n"
                      "4,a name far too long for it,1,,,,\n"
                      "1,again,1,,,,\n"
                      "6,sixth,1,29/02/2024,,,\n"
                      "5,fifth,1,,,,\n");
    done(engine.check(file, described, mapping, toImport::Insert, 7));
    step("Import: failures are told with their row, column, value and reason",
         checked.rows == 4 && checked.failingRows == 2 && checked.first.size() == 2 && checked.first.at(0).row == 2 && checked.first.at(0).column == 1
         && checked.first.at(0).kind == toImport::Failure::TooLong && checked.first.at(1).row == 4 && checked.first.at(1).kind == toImport::Failure::NotDate
         && checked.failingSample.size() == 2,
         QString("%1 rows, %2 failing; %3").arg(checked.rows).arg(checked.failingRows).arg(checked.first.value(0).reason));
    done(engine.load(file, described, mapping, options, 7, headings));
    step("Import: all or nothing with a failing row loads nothing",
         !loaded.error.isEmpty() && loaded.errorRow == 2 && loaded.committed == 0 && otherSession(count) == "3", loaded.error);
    options.goodOnly = true;
    done(engine.load(file, described, mapping, options, 7, headings));
    QFile rejects(loaded.rejectFile);
    (void) rejects.open(QIODevice::ReadOnly);
    const QStringList rejected = QString::fromUtf8(rejects.readAll()).split('\n', Qt::SkipEmptyParts);
    step("Import: good rows only loads the good row; the others go to the reject file with their reasons",
         loaded.error.isEmpty() && loaded.done == 1 && loaded.rejected == 3 && otherSession(count) == "4" && rejected.size() == 4
         && rejected.value(0).endsWith("Row,Error") && rejected.value(1).startsWith("4,a name far too long for it,1,,,,,2,") && rejected.value(2).startsWith("1,again,1,,,,,3,"),
         QString("%1 done, %2 rejected; %3 | %4").arg(loaded.done).arg(loaded.rejected).arg(loaded.error, rejected.join(" / ").left(300)));
    {
        // the same load again, its reject file failing: the one before stays whole, and the failure is said
        const QString rejectName = loaded.rejectFile;
        QFile before(rejectName);
        (void) before.open(QIODevice::ReadOnly);
        const QByteArray old = before.readAll();
        before.close();
        qputenv("TORA_TEST_REJECT_WRITE_FAILS", "1");
        done(engine.load(file, described, mapping, options, 7, headings));
        qunsetenv("TORA_TEST_REJECT_WRITE_FAILS");
        QFile after(rejectName);
        (void) after.open(QIODevice::ReadOnly);
        step("Import: a reject file that cannot be written whole leaves the one before as it was, and the load says so",
             !old.isEmpty() && after.readAll() == old && loaded.rejectFile.isEmpty() && !loaded.rejectProblem.isEmpty() && loaded.rejected > 0,
             QString("%1 rejected; said: %2").arg(loaded.rejected).arg(loaded.rejectProblem));
    }
    options.goodOnly = false;

    // update, merge, delete by the key
    file.path = write("update.csv", "ID,NAME\n1,renamed\n99,nobody\n");
    const QStringList two_ = { "ID", "NAME" };
    toImport::Mapping byKey = toImport::mapByHeading(described, two_);
    options.mode = toImport::Update;
    done(engine.load(file, described, byKey, options, 2, two_));
    const QString nameOf = "select " + QString(m_pg ? "name" : "NAME") + " from " + table + " where " + (m_pg ? "id" : "ID") + " = ";
    step("Import: Update changes the rows of the key and says how many matched none",
         loaded.error.isEmpty() && loaded.done == 2 && loaded.unmatched == 1 && otherSession(nameOf + "1") == "renamed" && otherSession(count) == "4",
         QString("%1 done, %2 unmatched; %3").arg(loaded.done).arg(loaded.unmatched).arg(loaded.error));
    {
        // The cleaned copy of that load has the row that went in and not the
        // one whose key matched nothing. And a source that is changed after
        // the load gives no copy: its rows are not what was loaded any more.
        QString copyError;
        qint64 copyRows = -1;
        bool copied = false;
        const QMetaObject::Connection heard = connect(&engine, &toImportEngine::copySaved, this,
                                                      [&](const QString &, qint64 rows, const QString &error)
        {
            copyRows = rows;
            copyError = error;
            copied = true;
        });
        const QString target = QFileInfo(file.path).dir().filePath("update_copy.csv");
        const auto bytes = [](const QString &path)
        {
            QFile f(path);
            return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray("(no file)");
        };
        const auto save = [&]
        {
            copied = false;
            copyError.clear();
            return engine.saveCopy(target, false, toImportCopy::Text()) && waitUntil([&] { return copied; }, 30);
        };
        const bool saved = save();
        const QByteArray held = bytes(target);
        step("Import: the cleaned copy after an Update has the rows that changed a row, not those whose key matched none",
             saved && copyError.isEmpty() && copyRows == 1 && held == "ID,NAME\n1,renamed\n",
             QString("%1 rows; [%2] %3").arg(copyRows).arg(QString::fromUtf8(held).replace('\n', "\\n"), copyError));
        // the same length, the same place: only what the row says is other
        write("update.csv", "ID,NAME\n1,altered\n99,nobody\n");
        const bool again = save();
        const QString changedSays = copyError;
        const QByteArray afterChange = bytes(target);
        write("update.csv", "ID,NAME\n");
        save();
        const QString emptiedSays = copyError;
        step("Import: a file changed after its load gives no cleaned copy, and the copy made before stays",
             again && changedSays.contains("changed since") && afterChange == held && emptiedSays.contains("changed since") && bytes(target) == held
             && QFileInfo(target).dir().entryList({ "*.part" }, QDir::Files).isEmpty(),
             QString("changed: %1 | emptied: %2 | the copy holds [%3]").arg(changedSays.left(70), emptiedSays.left(70),
                     QString::fromUtf8(bytes(target)).replace('\n', "\\n")));
        // an Update whose keys all match nothing put nothing in: there is no copy of it to offer
        file.path = write("update-none.csv", "ID,NAME\n98,nobody\n99,nobody\n");
        done(engine.load(file, described, byKey, options, 2, two_));
        step("Import: an Update in which no key matched has no cleaned copy to offer",
             loaded.error.isEmpty() && loaded.unmatched == 2 && !engine.copyKnown(),
             QString("%1 unmatched; a copy offered: %2; %3").arg(loaded.unmatched).arg(engine.copyKnown()).arg(loaded.error));
        disconnect(heard);
        QFile::remove(target);
    }
    file.path = write("merge.csv", "ID,NAME\n1,merged\n7,seventh\n");
    options.mode = toImport::Merge;
    done(engine.load(file, described, byKey, options, 2, two_));
    step("Import: Merge updates the row that is there and adds the one that is not",
         loaded.error.isEmpty() && loaded.done == 2 && otherSession(nameOf + "1") == "merged" && otherSession(nameOf + "7") == "seventh" && otherSession(count) == "5",
         loaded.error + " " + otherSession(nameOf + "1"));
    {
        // Merge goes by the ticked key, whatever other unique keys the table has
        const QString people = m_pg ? "tora_import_key" : "TORA_IMPORT_KEY";
        otherSession("drop table " + people);
        const QString madePeople = runAll({ "create table " + people + " (ID int primary key, EMAIL varchar(40) not null unique, NAME varchar(40))",
                                            "insert into " + people + " values (1, 'ann@x', 'Ann')", "insert into " + people + " values (2, 'bob@x', 'Bob')" });
        const toImport::Table keyed = toImportEngine::readTable(*m_connection, schema, people);
        const QStringList three = { "ID", "EMAIL", "NAME" };
        toImport::Mapping byEmail = toImport::mapByHeading(keyed, three);
        byEmail.keys = { false, true, false };
        const auto names = [&]()
        {
            QStringList all;
            for (const char *id : { "1", "2", "3" })
                all << otherSession("select " + QString(m_oracle ? "EMAIL || '=' || NAME" : "concat(EMAIL, '=', NAME)") + " from " + people + " where ID = " + id);
            return all.join(", ");
        };
        toImportOptions merging;
        merging.mode = toImport::Merge;
        toImportFile mail = file;
        // the file's row has Bob's key and Ann's ID: neither is overwritten
        mail.path = write("merge-key.csv", "ID,EMAIL,NAME\n1,bob@x,New Name\n");
        done(engine.load(mail, keyed, byEmail, merging, 3, three));
        const QString refused = loaded.error, kept = names();
        mail.path = write("merge-key2.csv", "ID,EMAIL,NAME\n2,bob@x,Robert\n3,cy@x,Cy\n");
        done(engine.load(mail, keyed, byEmail, merging, 3, three));
        const QString merged = names();
        step("Import: Merge finds its row by the ticked key only: a row that another unique key names is not overwritten",
             madePeople.isEmpty() && keyed.columns.size() == 3 && !refused.isEmpty() && kept == "ann@x=Ann, bob@x=Bob, (none)"
             && loaded.error.isEmpty() && loaded.done == 2 && merged == "ann@x=Ann, bob@x=Robert, cy@x=Cy",
             QString("%1 %2 the row with another row's ID: [%3], then the table: %4 | the good file: %5 done %6, then: %7")
             .arg(madePeople, keyed.problem, refused.left(120), kept).arg(loaded.done).arg(loaded.error.left(120), merged));
        otherSession("drop table " + people);
    }
    if (m_mysql)
    {
        // BIT columns take the numbers of the file, not the codes of their characters
        const QString bits = "TORA_IMPORT_BIT";
        otherSession("drop table if exists " + bits);
        const QString madeBits = runAll({ "create table " + bits + " (ID int primary key, B bit(8), F bit(1))" });
        const toImport::Table bitted = toImportEngine::readTable(*m_connection, schema, bits);
        const QStringList three = { "ID", "B", "F" };
        const toImport::Mapping plain = toImport::mapByHeading(bitted, three);
        toImportFile numbers = file;
        numbers.path = write("bits.csv", "ID,B,F\n1,5,1\n2,0,0\n3,255,1\n");
        done(engine.load(numbers, bitted, plain, toImportOptions(), 3, three));
        const QString stored = otherSession("select group_concat(concat(cast(B as unsigned), '/', cast(F as unsigned)) order by ID) from " + bits);
        const QString loadedSays = loaded.error;
        const int rows = loaded.done;
        // a number the column has no room for fails the check
        numbers.path = write("bits2.csv", "ID,B,F\n4,256,1\n5,1,2\n6,7,0\n");
        done(engine.check(numbers, bitted, plain, toImport::Insert, 3));
        step("Import: BIT columns get the numbers of the file, and a number too large for its bits fails the check",
             madeBits.isEmpty() && loadedSays.isEmpty() && rows == 3 && stored == "5/1,0/0,255/1" && checked.rows == 3 && checked.failingRows == 2,
             QString("%1 %2 %3 loaded: [%4]; of the second file %5 of %6 rows fail").arg(madeBits, bitted.problem, loadedSays, stored).arg(checked.failingRows).arg(checked.rows));
        otherSession("drop table " + bits);
    }
    if (m_mysql)
    {
        // a table without transactions: a failed load leaves what it stored, once, and says so
        const QString plain = "TORA_IMPORT_PLAIN";
        otherSession("drop table if exists " + plain);
        const QString madePlain = runAll({ "create table " + plain + " (ID int, N int, constraint TORA_IMPORT_PLAIN_C check (N < 100)) engine = MyISAM" });
        const toImport::Table kept = toImportEngine::readTable(*m_connection, schema, plain);
        const QStringList pair = { "ID", "N" };
        toImportFile five = file;
        five.path = write("plain.csv", "ID,N\n1,10\n2,20\n3,30\n4,400\n5,50\n");
        done(engine.load(five, kept, toImport::mapByHeading(kept, pair), toImportOptions(), 2, pair));
        const QString stored = otherSession("select group_concat(ID order by ID) from " + plain);
        step("Import: a table without transactions keeps the rows stored before the one that failed, each once, and the load says so",
             madePlain.isEmpty() && kept.undo() == toImport::NotUndoable && described.undo() == toImport::Undoable
             && !loaded.error.isEmpty() && stored == "1,2,3" && loaded.committed == 3 && loaded.undo == toImport::NotUndoable && !loaded.engine.isEmpty()
             && !loaded.uncommitted && !engine.uncommitted(),
             QString("%1 engine %2, transactions %3; the table holds [%4]; the load says %5 rows in for good, up to row %6 (%7)")
             .arg(madePlain, kept.engine).arg(kept.transactions).arg(stored).arg(loaded.committed).arg(loaded.committedTo).arg(loaded.error));
        otherSession("drop table " + plain);
    }
    file.path = write("delete.csv", "ID\n7\n98\n");
    const QStringList one_ = { "ID" };
    options.mode = toImport::Delete;
    done(engine.load(file, described, toImport::mapByHeading(described, one_), options, 1, one_));
    step("Import: Delete removes the rows of the key", loaded.error.isEmpty() && loaded.done == 2 && loaded.unmatched == 1 && otherSession(count) == "4",
         loaded.error);
    options.mode = toImport::Insert;

    // not committed: the session is kept until the user says
    file.path = write("more.csv", "ID,NAME\n8,eighth\n9,ninth\n");
    options.commit = toImportOptions::Never;
    done(engine.load(file, described, byKey, options, 2, two_));
    const bool kept = loaded.uncommitted && engine.uncommitted() && otherSession(count) == "4";
    const bool refused = !engine.load(file, described, byKey, options, 2, two_);
    done(engine.rollback());
    const bool undone = ended == "rollback " && !engine.uncommitted() && otherSession(count) == "4";
    done(engine.load(file, described, byKey, options, 2, two_));
    done(engine.commit());
    step("Import: Don't commit keeps the rows in its session until Commit or Rollback",
         kept && refused && undone && ended == "commit " && otherSession(count) == "6",
         QString("kept %1, second load refused %2, rolled back %3, then [%4] %5 rows").arg(kept).arg(refused).arg(undone).arg(ended, otherSession(count)));

    // commit every row: a failure leaves what was committed
    file.path = write("every.csv", "ID,NAME\n10,tenth\n11,eleventh\n8,again\n12,twelfth\n");
    options.commit = toImportOptions::EveryN;
    options.every = 1;
    done(engine.load(file, described, byKey, options, 2, two_));
    step("Import: with a commit every N rows a failure keeps the rows committed before it, and says up to which row",
         !loaded.error.isEmpty() && loaded.errorRow == 4 && loaded.committed == 2 && loaded.committedTo == 3 && otherSession(count) == "8",
         QString("%1 committed to row %2; %3").arg(loaded.committed).arg(loaded.committedTo).arg(loaded.error));
    // A commit that fails is not a row that fails: the load stops and says
    // what it does not know; no row is sent a second time. The test has the
    // second commit fail without being sent, so the database still holds
    // the rows, as after an answer lost on the way.
    {
        QString lines = "ID,NAME\n";
        for (int i = 0; i < 6; ++i)
            lines += QString("%1,commit %1\n").arg(30 + i);
        file.path = write("commit.csv", lines);
        const QString before = otherSession(count);
        options.every = 2;
        QSettings().setValue("Import/BatchRows", 2);
        qputenv("TORA_TEST_IMPORT_COMMIT_FAILS", "2");
        done(engine.load(file, described, byKey, options, 2, two_));
        qunsetenv("TORA_TEST_IMPORT_COMMIT_FAILS");
        QSettings().remove("Import/BatchRows");
        const QString after = otherSession(count);
        step("Import: a commit that fails stops the load, sends no row again, and says which rows are committed and which are not known",
             loaded.commitFailed && loaded.errorRow == 0 && loaded.committed == 2 && loaded.committedTo == 3 && loaded.uncertainTo == 5
             && after.toInt() == before.toInt() + 2 && loaded.error.contains("commit failed") && loaded.error.contains("row 3") && loaded.error.contains("row 5"),
             QString("commit failed %1; %2 committed to row %3, not known to row %4; %5 rows before, %6 after; %7")
             .arg(loaded.commitFailed).arg(loaded.committed).arg(loaded.committedTo).arg(loaded.uncertainTo).arg(before, after, loaded.error));
        // The same with batches of five rows: a commit every two rows comes
        // after two rows, not after the batch they are in. (The first commit
        // took five rows: three more than the user had asked to risk.)
        const QString between = otherSession(count);
        QString fiveLines = "ID,NAME\n";
        for (int i = 0; i < 6; ++i)
            fiveLines += QString("%1,five %1\n").arg(40 + i);
        file.path = write("commit5.csv", fiveLines);
        QSettings().setValue("Import/BatchRows", 5);
        qputenv("TORA_TEST_IMPORT_COMMIT_FAILS", "2");
        done(engine.load(file, described, byKey, options, 2, two_));
        qunsetenv("TORA_TEST_IMPORT_COMMIT_FAILS");
        QSettings().remove("Import/BatchRows");
        const QString afterFive = otherSession(count);
        const QString idColumn = m_pg ? "id" : "ID";
        const QString keysFive = otherSession(QString("select min(%1) from %2 where %1 >= 40 and %1 <= 45").arg(idColumn, table)) + ","
                                 + otherSession(QString("select max(%1) from %2 where %1 >= 40 and %1 <= 45").arg(idColumn, table));
        step("Import: with rows sent five to a statement a commit every two rows still comes after two rows",
             loaded.commitFailed && loaded.committed == 2 && loaded.committedTo == 3 && loaded.uncertainTo == 5
             && between.toInt() > 0 && afterFive.toInt() == between.toInt() + 2 && keysFive == "40,41",
             QString("%1 committed to row %2, not known to row %3; %4 rows before, %5 after; keys from 40 on: %7; %6")
             .arg(loaded.committed).arg(loaded.committedTo).arg(loaded.uncertainTo).arg(between, afterFive, loaded.error.left(80), keysFive));
        options.every = 1;
        // the rows that were committed go again: the steps after this count the table's rows
        file.path = write("commit-undo.csv", "ID\n30\n31\n40\n41\n");
        options.mode = toImport::Delete;
        done(engine.load(file, described, toImport::mapByHeading(described, one_), options, 1, one_));
        options.mode = toImport::Insert;
    }
    if (m_oracle)
    {
        // The real thing on Oracle: a deferred constraint fails at the
        // commit, and Oracle rolls back everything since the last one.
        otherSession("drop table TORA_IMPORT_DEFER");
        const QString made = runAll(QStringList() << "create table TORA_IMPORT_DEFER (ID number, N number, "
                                    "constraint TORA_IMPORT_DEFER_C check (N < 100) deferrable initially deferred)");
        const toImport::Table deferred = toImportEngine::readTable(*m_connection, schema, "TORA_IMPORT_DEFER");
        const QStringList heads = { "ID", "N" };
        toImportFile data = file;
        data.path = write("defer.csv", "ID,N\n1,1\n2,2\n3,3\n4,400\n5,5\n6,6\n");
        QSettings().setValue("Import/BatchRows", 2);
        options.every = 2;
        done(engine.load(data, deferred, toImport::mapByHeading(deferred, heads), options, 2, heads));
        QSettings().remove("Import/BatchRows");
        options.every = 1;
        const QString rows = otherSession("select count(*) || ' rows, ' || nvl(max(ID), 0) || ' the last' from TORA_IMPORT_DEFER");
        step("Import: a commit the database refuses (a deferred constraint) leaves the rows committed before it and no others",
             made.isEmpty() && loaded.commitFailed && loaded.committed == 2 && loaded.committedTo == 3 && rows == "2 rows, 2 the last"
             && loaded.error.contains("ORA-02091"),
             made + deferred.problem + QString(" %1 committed to row %2; table: %3; %4").arg(loaded.committed).arg(loaded.committedTo).arg(rows, loaded.error));
        otherSession("drop table TORA_IMPORT_DEFER");
    }
    options.commit = toImportOptions::AtEnd;

    // the table emptied first, and that taken back with the rest when the load fails
    file.path = write("bad.csv", "ID,NAME\n20,twenty\n20,twenty again\n");
    options.before = toImportOptions::DeleteAll;
    toImport::Mapping loose = byKey;
    loose.keys[0] = false;      // the file's duplicate is left for the database to find
    done(engine.load(file, described, loose, options, 2, two_));
    const bool unchanged = !loaded.error.isEmpty() && loaded.emptied == 8 && otherSession(count) == "8";
    file.path = write("fresh.csv", "ID,NAME\n20,twenty\n21,twenty-one\n");
    done(engine.load(file, described, byKey, options, 2, two_));
    step("Import: emptying the table first with DELETE is taken back when the load fails, and stays when it succeeds",
         unchanged && loaded.error.isEmpty() && loaded.emptied == 8 && otherSession(count) == "2",
         QString("unchanged after the failure %1; then %2 rows; %3").arg(unchanged).arg(otherSession(count), loaded.error));
    options.before = toImportOptions::Truncate;
    done(engine.load(file, described, byKey, options, 2, two_));
    step("Import: emptying the table first with TRUNCATE", loaded.error.isEmpty() && loaded.emptied == 2 && otherSession(count) == "2", loaded.error);
    options.before = toImportOptions::Keep;

    // a file of statements instead of a load: run as a script it gives the same rows
    file.path = first;
    options.toFile = true;
    options.sqlFile = folder.filePath("out.sql");
    done(engine.load(file, described, mapping, options, 7, headings));
    QFile script(options.sqlFile);
    (void) script.open(QIODevice::ReadOnly);
    QStringList statements;
    // (Oracle's lines for SQL*Plus are not statements; the lines that set and
    // reset the mode on MySQL and MariaDB are, and are run with the rest)
    for (const QString &line : QString::fromUtf8(script.readAll()).split(";\n", Qt::SkipEmptyParts))
        if (line.contains("INSERT"))
            statements << line.mid(line.indexOf("INSERT"));
        else if (m_mysql && line.trimmed().startsWith("SET "))
            statements << line.trimmed();
    const int lines = m_mysql ? 6 : 3;
    const QString ran = statements.size() == lines ? runAll(statements) : QString("%1 statements").arg(statements.size());
    step("Import: a file of SQL statements instead of a load gives the same rows when it is run",
         loaded.error.isEmpty() && loaded.done == 3 && ran.isEmpty() && otherSession(count) == "5" && otherSession(one) == wantOne
         && otherSession(two) == QString::fromUtf8("Zo\xC3\xAB|A|3000|null"),
         loaded.error + " " + ran + " [" + otherSession(one) + "]");

    {
        // A run into that file again which fails on its second row: the file
        // made before is still there, whole. (It was emptied when the run
        // began and deleted when it failed.)
        QFile was(options.sqlFile);
        (void) was.open(QIODevice::ReadOnly);
        const QByteArray before = was.readAll();
        was.close();
        const QString whole = file.path;
        file.path = write("half.csv", "ID,NAME\n81,fine\nnot a number,bad\n");
        done(engine.load(file, described, byKey, options, 2, two_));
        QFile now(options.sqlFile);
        (void) now.open(QIODevice::ReadOnly);
        const QByteArray after = now.readAll();
        QStringList strays;
        for (const QString &name : QFileInfo(options.sqlFile).dir().entryList(QDir::Files))
            if (name.startsWith("out.sql") && name != "out.sql")
                strays << name;
        step("Import: a file of statements that cannot be finished leaves the file of that name as it was",
             !loaded.error.isEmpty() && !before.isEmpty() && after == before && strays.isEmpty(),
             QString("%1; %2 bytes before, %3 after; other files: [%4]").arg(loaded.error.left(80)).arg(before.size()).arg(after.size()).arg(strays.join(", ")));
        file.path = whole;
    }

    // Cancel in the middle of a load leaves the table as it was; then the whole file, timed
    {
        const int many = qMax(qEnvironmentVariableIntValue("TORA_IMPORT_ROWS"), 0) > 0 ? qEnvironmentVariableIntValue("TORA_IMPORT_ROWS") : 20000;
        QString big = "ID,NAME,AMOUNT,HIRED\n";
        big.reserve(many * 40);
        for (int i = 0; i < many; ++i)
            big += QString("%1,name %1,%2.25,2024-%3-%4\n").arg(100000 + i).arg(i % 1000).arg(1 + i % 12, 2, 10, QChar('0')).arg(1 + i % 28, 2, 10, QChar('0'));
        // the file a Cancel is to catch in the middle is long whatever the timed one is, and goes row by row
        QString longer = big;
        for (int i = many; i < 200000; ++i)
            longer += QString("%1,name %1,1.25,2024-01-01\n").arg(100000 + i);
        const QString timed = write("big.csv", big);
        file.path = write("longer.csv", longer);
        options = toImportOptions();
        toImport::Mapping wide = toImport::mapByHeading(described, QStringList() << "ID" << "NAME" << "AMOUNT" << "HIRED");
        const QString before = otherSession(count);
        qint64 sent = 0;
        const QMetaObject::Connection watching = connect(&engine, &toImportEngine::progress, this, [&](qint64, qint64, qint64 rowsDone) { sent = rowsDone; });
        const int signalsBefore = signals_;
        // row by row for this one: rows sent many to a statement are in before a Cancel can reach a short file
        QSettings().setValue("Import/BatchRows", 1);
        const bool started = engine.load(file, described, wide, options, 4, QStringList() << "ID" << "NAME" << "AMOUNT" << "HIRED");
        const bool running = started && waitUntil([&]() { return sent > 0 || signals_ > signalsBefore; }, 60);
        const bool midway = signals_ == signalsBefore;
        engine.cancel();
        const bool stopped = waitUntil([&]() { return signals_ > signalsBefore; }, 30);
        QSettings().remove("Import/BatchRows");
        file.path = timed;
        disconnect(watching);
        step("Import: Cancel in the middle of a load stops it and leaves the table as it was",
             running && midway && stopped && loaded.canceled && loaded.committed == 0 && otherSession(count) == before && !engine.uncommitted(),
             QString("midway %1 after %2 rows, canceled %3, committed %4, rows %5 (were %6) %7").arg(midway).arg(sent).arg(loaded.canceled)
             .arg(loaded.committed).arg(otherSession(count), before, loaded.error));
        // Over a slow line a row is a round trip each: the load is given time for as
        // long as rows keep going.
        qint64 going = 0, seen = -1;
        const QMetaObject::Connection counting = connect(&engine, &toImportEngine::progress, this, [&](qint64, qint64, qint64 rowsDone) { going = rowsDone; });
        const int signalsThen = signals_;
        bool whole = engine.load(file, described, wide, options, 4, QStringList() << "ID" << "NAME" << "AMOUNT" << "HIRED");
        while (whole && signals_ == signalsThen && going != seen)
        {
            seen = going;
            waitUntil([&]() { return signals_ > signalsThen; }, 60);
        }
        whole = whole && signals_ > signalsThen;
        disconnect(counting);
        step("Import: a file of many rows is loaded after it",
             whole && loaded.error.isEmpty() && loaded.done == many && otherSession(count) == QString::number(before.toInt() + many),
             QString("%1 rows in %2 s, %3 rows a second %4").arg(loaded.done).arg(loaded.seconds, 0, 'f', 1)
             .arg(loaded.seconds > 0 ? qRound(loaded.done / loaded.seconds) : 0).arg(loaded.error));
    }

    // ---- rows go many to a statement: one the database refuses is still named, and the others still go in
    {
        runAll(QStringList() << "delete from " + table << "insert into " + table + " (" + (m_pg ? "id, name" : "ID, NAME") + ") values (5003, 'there already')");
        QString six = "ID,NAME\n";
        for (int i = 5000; i < 5006; ++i)
            six += QString("%1,row %1\n").arg(i);
        file.path = write("six.csv", six);
        const toImport::Mapping two = toImport::mapByHeading(described, QStringList() << "ID" << "NAME");
        options = toImportOptions();
        int before = signals_;
        bool ran = engine.load(file, described, two, options, 2, QStringList() << "ID" << "NAME") && waitUntil([&]() { return signals_ > before; }, 60);
        const bool named = ran && loaded.errorRow == 5 && loaded.error.contains("Row 5") && otherSession(count) == "1";
        const QString saidAll = loaded.error;
        options.goodOnly = true;
        before = signals_;
        ran = engine.load(file, described, two, options, 2, QStringList() << "ID" << "NAME") && waitUntil([&]() { return signals_ > before; }, 60);
        QFile rejected(loaded.rejectFile);
        const QString kept = rejected.open(QIODevice::ReadOnly) ? QString::fromUtf8(rejected.readAll()) : QString();
        stepOnServerState("Import: of rows sent many to a statement, the one the database refuses is named by its row; with good rows only the others go in",
             named && ran && loaded.done == 5 && loaded.rejected == 1 && kept.contains("5003,row 5003,5,") && otherSession(count) == "6",
             QString("all or nothing: %1 | good rows only: %2 done, %3 rejected, %4 rows, %5 | %6").arg(saidAll).arg(loaded.done).arg(loaded.rejected)
             .arg(otherSession(count), loaded.error, kept.simplified().right(120)));
    }

    // ---- the window, driven as a user drives it
    runAll(QStringList() << "delete from " + table);
    toImportData *window = nullptr;
    for (toTool *tool : ToolsRegistrySing::Instance())
        if (tool->menuItem() && QString::fromLatin1(tool->menuItem()) == "Import Table Data" && tool->canHandle(*m_connection))
            window = qobject_cast<toImportData*>(tool->createWindow());
    step("Import window: Database, Import, Import Table Data opens it", window != nullptr);
    if (!window)
    {
        drop();
        return;
    }
    const auto settle = [&]() { return waitUntil([&]() { return window->idle(); }, 60); };
    const auto pick = [&](const char *name, int index)
    {
        QComboBox *combo = window->findChild<QComboBox*>(name);
        combo->setCurrentIndex(index);
        emit combo->activated(index);
    };
    QPushButton *loadButton = window->findChild<QPushButton*>("importLoadButton");
    QLabel *status = window->findChild<QLabel*>("importStatus");
    QTableWidget *map = window->findChild<QTableWidget*>("importMapping");
    const auto sources = [&]()
    {
        QStringList got;
        const toImport::Mapping m = window->mapping();
        for (const toImport::Source &source : m.sources)
            got << (source.kind == toImport::Source::File ? QString::number(source.column) : source.kind == toImport::Source::Nothing ? "-" : "?");
        return got.join(",");
    };

    window->setFile(first);
    window->setTable(table);
    bool settled = settle();
    step("Import window: a file and a table give the mapping by heading and a check, with no button pressed",
         settled && window->checked() && window->checkResult().rows == 3 && window->checkResult().failingRows == 0 && sources() == "0,1,2,3,4,5,6"
         && window->findChild<QSpinBox*>("importHeaderRow")->value() == 1 && loadButton->isEnabled() && map->rowCount() == 7
         && window->findChild<QTableWidget*>("importRows")->rowCount() == 3,
         QString("settled %1, checked %2, %3 rows, sources %4, status: %5").arg(settled).arg(window->checked()).arg(window->checkResult().rows)
         .arg(sources(), status->text()));
    loadButton->click();
    settled = settle();
    step("Import window: Load loads the rows and says so",
         settled && window->loadResult().error.isEmpty() && otherSession(count) == "3" && otherSession(one) == wantOne && status->text().contains("committed")
         && !window->hasTransaction(),
         status->text() + " [" + otherSession(one) + "]");

    // a file with failing rows: no load until the user says good rows only
    const QString failing = write("failing.csv", "ID,NAME,AMOUNT\n30,ok,1\n31,this name is far too long for it,2\n32,fine,x\n");
    window->setFile(failing);
    settled = settle();
    QTableWidget *failures = window->findChild<QTableWidget*>("importFailures");
    const bool heldBack = settled && window->checked() && window->checkResult().failingRows == 2 && !loadButton->isEnabled() && failures->rowCount() == 2
                         && map->item(1, 8) && map->item(1, 8)->text().contains("1 ") && map->item(2, 8) && !map->item(2, 8)->text().isEmpty();
    const QString refusedStatus = status->text();
    // a picture for whoever wants to see the window: TORA_SMOKE_PICTURES names the folder
    if (qEnvironmentVariableIsSet("TORA_SMOKE_PICTURES"))
    {
        window->window()->resize(1500, 950);
        wait(300);
        window->grab().save(QString::fromLocal8Bit(qgetenv("TORA_SMOKE_PICTURES")) + "/import-window.png");
    }
    QCheckBox *onlyFailing = window->findChild<QCheckBox*>("importOnlyFailing");
    onlyFailing->setChecked(true);
    const int failingShown = window->findChild<QTableWidget*>("importRows")->rowCount();
    onlyFailing->setChecked(false);
    pick("importLoad", 1);
    const bool allowed = loadButton->isEnabled();
    loadButton->click();
    settled = settle();
    step("Import window: failing rows are listed by row and column, Load waits for \"good rows only\", and then leaves them in a reject file",
         heldBack && failingShown == 2 && allowed && settled && window->loadResult().rejected == 2 && QFile::exists(window->loadResult().rejectFile)
         && otherSession(count) == "4",
         QString("heldBack %1 (%2), failing shown %3, allowed %4, rejected %5, rows %6: %7").arg(heldBack).arg(refusedStatus).arg(failingShown).arg(allowed)
         .arg(window->loadResult().rejected).arg(otherSession(count), status->text()));

    // The cleaned copy: the rows that went into the table, and no others
    // (rows 31 and 32 of the file were left out), in a file of the kind of
    // the original, beside it. Never over the original; a file that is
    // there is replaced only at the user's word.
    const auto bytesOf = [](const QString &name)
    {
        QFile file(name);
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray("(cannot be read)");
    };
    const auto copyTo = [&](const QString &as, QString *problem = nullptr)
    {
        qputenv("TORA_TEST_SAVE_COPY_AS", as.toLocal8Bit());
        bool ended = false;
        QString written;
        window->saveCopyChosen([&](const QString &path, qint64, const QString &error)
        {
            ended = true;
            written = path;
            if (problem)
                *problem = error;
        });
        waitUntil([&]() { return ended; }, 30);
        qunsetenv("TORA_TEST_SAVE_COPY_AS");
        wait(200);
        return written;
    };
    {
        m_doing = "Import window: cleaned copy";
        QPushButton *copyButton = window->findChild<QPushButton*>("importSaveCopy");
        const bool offered = window->copyOffered() && copyButton && !copyButton->isHidden() && copyButton->isEnabled();
        const QByteArray originalBytes = bytesOf(failing);
        const QString overOriginal = window->saveCopy(failing, true);
        const QString expected = folder.filePath("failing_cleaned.csv");
        const QString written = copyTo("default");
        const QByteArray copy = bytesOf(expected);
        // again: the file is there now. The question is the user's; Cancel leaves the file.
        QFile marked(expected);
        if (marked.open(QIODevice::WriteOnly | QIODevice::Truncate))
            marked.write("kept\n");
        marked.close();
        bool asked = false, copyGate = false;
        const auto reply = [&](bool replace)
        {
            QTimer::singleShot(300, this, [&, replace]()
            {
                QMessageBox *box = qobject_cast<QMessageBox*>(toQuestion::open());
                if (!box)
                    box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
                if (!box || box->objectName() != "importCopyReplaceQuestion")
                    return;
                asked = true;
                copyGate = box->property("assistantGate").toBool();
                for (QAbstractButton *b : box->buttons())
                    if ((box->buttonRole(b) == QMessageBox::AcceptRole) == replace)
                        b->click();
            });
        };
        reply(false);
        QString leftWhy;
        const QString left = copyTo(expected, &leftWhy);
        const bool kept = left.isEmpty() && bytesOf(expected) == "kept\n" && asked && copyGate;
        asked = false;
        reply(true);
        const QString replaced = copyTo(expected);
        step("Import window: the cleaned copy holds the rows that were loaded and no others, beside the original under the name _cleaned; "
             "the original is never written over, and a file that is there is replaced only when the user says so",
             offered && overOriginal.contains("never writes over an original") && bytesOf(failing) == originalBytes
             && written == expected && copy == "ID,NAME,AMOUNT\n30,ok,1\n" && kept && asked && replaced == expected && bytesOf(expected) == copy,
             QString("offered %1%9; over the original: %2; written %3: [%4]; kept at Cancel %5 (%6); replaced: [%7] | %8").arg(offered)
             .arg(overOriginal.left(60), QFileInfo(written).fileName(), QString::fromUtf8(copy).replace('\n', "\\n")).arg(kept).arg(leftWhy.left(60),
                     QString::fromUtf8(bytesOf(expected)).replace('\n', "\\n"), status->text())
             .arg(QString(" (known %1, button %2, hidden %3, enabled %4)").arg(window->copyOffered()).arg(copyButton != nullptr)
                  .arg(copyButton && copyButton->isHidden()).arg(copyButton && copyButton->isEnabled())));
        // The source cannot be read again (moved away meanwhile): no copy is
        // made, and the file the user agreed to replace is still what it was.
        {
            const QString away = failing + ".away";
            const bool moved = QFile::rename(failing, away);
            // a file of the user's that happens to be named like an unfinished copy is none of TOra's
            QFile theirs(expected + ".part");
            if (theirs.open(QIODevice::WriteOnly | QIODevice::Truncate))
                theirs.write("theirs\n");
            theirs.close();
            QFile sentinel(expected);
            if (sentinel.open(QIODevice::WriteOnly | QIODevice::Truncate))
                sentinel.write("sentinel\n");
            sentinel.close();
            asked = false;
            reply(true);
            QString why;
            copyTo(expected, &why);
            const QByteArray still = bytesOf(expected);
            const bool restored = QFile::rename(away, failing);
            step("Import window: when the cleaned copy cannot be made, the file it was to replace is still as it was and nothing half-written is left",
                 moved && restored && asked && !why.isEmpty() && still == "sentinel\n" && bytesOf(expected + ".part") == "theirs\n"
                 && QFileInfo(expected).dir().entryList({ "*.part" }, QDir::Files).size() == 1,
                 QString("source moved away %1, back %2; asked %3; said: %4; the file holds [%5]; the user's own .part file holds [%6]; .part files: %7")
                 .arg(moved).arg(restored).arg(asked)
                 .arg(why.left(80), QString::fromUtf8(still).replace('\n', "\\n"), QString::fromUtf8(bytesOf(expected + ".part")).replace('\n', "\\n"))
                 .arg(QFileInfo(expected).dir().entryList({ "*.part" }, QDir::Files).join(", ")));
            QFile::remove(expected + ".part");
            // as the steps after this one expect it
            asked = false;
            reply(true);
            copyTo(expected);
        }
        look("the cleaned copy");
    }
    {
        // A file in Windows-1252 (as Excel saves a CSV in the West): its
        // copy is in Windows-1252 too, byte for byte what the file is, so
        // Excel opens it as it opened the original.
        m_doing = "Import window: cleaned copy of a Windows-1252 file";
        const QByteArray latin("ID,NAME,AMOUNT\r\n45,M\xfcller \x80 \x93x\x94,5\r\n");
        const QString latinFile = folder.filePath("latin.csv");
        {
            QFile file(latinFile);
            if (file.open(QIODevice::WriteOnly))
                file.write(latin);
        }
        window->setFile(latinFile);
        settled = settle();
        const QString readAs = window->findChild<QComboBox*>("importEncoding")->currentText();
        loadButton->click();
        settled = settle() && settled;
        const QString inTable = otherSession("select NAME from " + table + " where ID = 45");
        bool other = true;
        window->copyText(&other);
        const QString written = copyTo("default");
        const QByteArray copy = bytesOf(written);
        step("Import window: the cleaned copy of a file in Windows-1252 is in Windows-1252, byte for byte the rows of the file",
             settled && inTable == QString::fromUtf8("M\u00fcller \u20ac \u201cx\u201d") && !other
             && written == folder.filePath("latin_cleaned.csv") && copy == latin,
             QString("read as %1; in the table [%2]; another encoding needed %3; %4: %5").arg(readAs, inTable).arg(other)
             .arg(QFileInfo(written).fileName(), QString::fromLatin1(copy.toHex(' ')).left(200)));
        runAll(QStringList() << "delete from " + table + " where ID = 45");
        look("the cleaned copy of a Windows-1252 file");
    }

    pick("importLoad", 0);

    // don't commit: the rows wait for the window's Commit or Rollback
    window->setFile(write("forty.csv", "ID,NAME\n40,forty\n"));
    pick("importCommit", 2);
    settled = settle();
    loadButton->click();
    settled = settle() && settled;
    QPushButton *rollbackButton = window->findChild<QPushButton*>("importRollbackButton");
    const bool waits = settled && window->hasTransaction() && !rollbackButton->isHidden() && rollbackButton->isEnabled() && !loadButton->isEnabled()
                       && otherSession(count) == "4";
    const QString waitsStatus = status->text();
    const int waitsTone = status->property("tone").toInt();
    // Rollback asks first: the question is the user's (the assistant cannot answer it), and Cancel leaves the rows waiting
    QString asked;
    bool gate = false, toldGate = false;
    QPointer<toAssistantSession> asking = new toAssistantSession(*m_connection, nullptr);
    const auto answer = [&](bool go)
    {
        QTimer::singleShot(300, this, [&, go]()
        {
            QMessageBox *box = qobject_cast<QMessageBox*>(toQuestion::open());
            if (!box || box->objectName() != "importEndQuestion")
                return;
            asked = box->text() + " / " + box->informativeText();
            gate = box->property("assistantGate").toBool();
            // as the assistant is told of it: open, and not its to answer
            const toAssistantContext::Dialog read = asking ? asking->readDialog() : toAssistantContext::Dialog();
            toldGate = read.open && read.gate;
            for (QAbstractButton *b : box->buttons())
                if ((box->buttonRole(b) == QMessageBox::AcceptRole) == go)
                    b->click();
        });
    };
    answer(false);
    rollbackButton->click();
    wait(300);
    const bool stillWaits = window->hasTransaction() && !rollbackButton->isHidden() && rollbackButton->isEnabled();
    // rows that are not committed are in no table yet: no copy of them
    const QString copyWhileWaiting = window->saveCopy(folder.filePath("early_cleaned.csv"), true);
    const bool noCopyYet = !window->copyOffered() && copyWhileWaiting.contains("not committed") && !QFile::exists(folder.filePath("early_cleaned.csv"));
    const QString keptAsked = asked;
    step("Import window: Rollback asks first, naming the table; the question is the user's, and Cancel leaves the rows waiting",
         stillWaits && gate && toldGate && keptAsked.contains("Roll back 1 row loaded into") && keptAsked.contains(table),
         QString("kept %1, gate %2, told %3: %4").arg(stillWaits).arg(gate).arg(toldGate).arg(keptAsked));
    delete asking;
    step("Import window: rows that wait for a commit are said loudly in the bottom line", waitsTone == 2 && status->property("tone").toInt() == 2,
         QString("tone %1, then %2: %3").arg(waitsTone).arg(status->property("tone").toInt()).arg(status->text()));
    answer(true);
    rollbackButton->click();
    settled = settle();
    step("Import window: rows that wait for a commit have no cleaned copy, nor have rows that were rolled back",
         noCopyYet && settled && !window->copyOffered(), QString("while waiting: offered %1, %2; after the rollback offered %3")
         .arg(!noCopyYet).arg(copyWhileWaiting.left(80)).arg(window->copyOffered()));
    step("Import window: with \"don't commit\" the rows wait for Commit or Rollback, and Rollback takes them back",
         waits && settled && !window->hasTransaction() && rollbackButton->isHidden() && otherSession(count) == "4",
         QString("waits %1 (%2); then %3, %4 rows").arg(waits).arg(waitsStatus, status->text(), otherSession(count)));
    pick("importCommit", 0);

    // no heading row: mapped by position
    const QString bare = write("bare.csv", "50,fifty,5.5\n51,fifty-one,\n");
    window->setFile(bare);
    settled = settle();
    const bool byPosition = settled && window->findChild<QSpinBox*>("importHeaderRow")->value() == 0 && sources() == "0,1,2,-,-,-,-"
                            && window->checkResult().rows == 2 && window->checkResult().failingRows == 0;
    loadButton->click();
    settled = settle();
    step("Import window: a file without headings is mapped by position",
         byPosition && settled && otherSession(count) == "6" && otherSession("select NAME from " + table + " where ID = 51") == "fifty-one",
         QString("by position %1 (%2), rows %3: %4").arg(byPosition).arg(sources(), otherSession(count), status->text()));

    {
        // a mapping made by hand stays when the same columns are read again;
        // another file takes the rows and failures of the old one from the window
        QComboBox *second = window->findChild<QComboBox*>("importSource1");
        if (second)
        {
            second->setCurrentIndex(3);     // file column C
            emit second->activated(3);
        }
        settle();
        const QString made = sources();
        window->setFile(bare);
        settle();
        const QString kept = sources();
        QTableWidget *shownRows = window->findChild<QTableWidget*>("importRows");
        const int before = shownRows ? shownRows->rowCount() : -1;
        window->setFile(write("strange.csv", "X,Y\n1,2\n"));
        settle();
        step("Import window: a mapping made by hand stays when the same columns are read again",
             made == "0,2,2,-,-,-,-" && kept == made, made + " then " + kept);
        step("Import window: another file takes the rows of the old one from the window",
             before == 2 && shownRows && shownRows->rowCount() == 0 && sources() != made,
             QString("%1 rows, then %2; %3").arg(before).arg(shownRows ? shownRows->rowCount() : -1).arg(sources()));
    }

    {
        // the name itself comes before a look-alike, and of two look-alikes
        // neither is taken: the column stays without a source and says why
        window->setFile(write("alike.csv", "N.A.M.E,ID,N A M E\n1,60,2\n"));
        settle();
        const QString two = sources();
        const QString says = map->rowCount() > 1 && map->item(1, 8) ? map->item(1, 8)->text() : QString("(no cell)");
        window->setFile(write("named.csv", "N.A.M.E,ID,name\n1,60,2\n"));
        settle();
        step("Import window: of two headings that could be a column neither is taken and the column says so; the name itself is taken before a look-alike",
             two == "1,-,-,-,-,-,-" && says.contains("N.A.M.E") && says.contains("N A M E") && sources() == "1,2,-,-,-,-,-",
             QString("%1 [%2], then %3").arg(two, says, sources()));
    }

    {
        // two delimiters cut the records alike: the note under the file says so
        // until one is chosen
        QLabel *note = window->findChild<QLabel*>("importFileNote");
        window->setFile(write("decimal.csv", "1,5;2,5;3,5\n4,5;5,5;6,5\n"));
        settle();
        const QString found = note ? note->text() : QString("(no note)");
        pick("importDelimiter", 2);
        settle();
        const QString chosen = note ? note->text() : QString("(no note)");
        pick("importDelimiter", 0);
        settle();
        step("Import window: a file that two delimiters fit says so under the file, until one is chosen",
             found.contains("4 columns") && found.contains("semicolons as well") && chosen.contains("3 columns") && !chosen.contains("as well"),
             found + " | " + chosen);
    }

    // Update, by the table's key
    window->setFile(write("update.csv", "ID,NAME\n51,changed\n99,nobody\n"));
    pick("importMode", 1);
    settled = settle();
    const bool keyed = window->mapping().keys.value(0) && loadButton->isEnabled();
    loadButton->click();
    settled = settle() && settled;
    step("Import window: Update changes the rows the key finds and counts the ones it does not",
         keyed && settled && window->loadResult().error.isEmpty() && window->loadResult().unmatched == 1
         && otherSession("select NAME from " + table + " where ID = 51") == "changed" && otherSession(count) == "6"
         && status->text().contains("1 updated"),
         QString("keyed %1, unmatched %2: %3").arg(keyed).arg(window->loadResult().unmatched).arg(status->text()));
    pick("importMode", 0);

    // rows copied from a spreadsheet
    QApplication::clipboard()->setText("ID\tNAME\tHIRED\n60\tsixty\t2025-01-31\n61\tsixty-one\t\n");
    window->paste();
    settled = settle();
    const bool pasted = settled && window->checkResult().rows == 2 && window->checkResult().failingRows == 0 && sources() == "0,1,-,2,-,-,-";
    loadButton->click();
    settled = settle();
    step("Import window: rows copied from a spreadsheet are loaded from the clipboard",
         pasted && settled && otherSession(count) == "8", QString("pasted %1 (%2), rows %3: %4").arg(pasted).arg(sources(), otherSession(count), status->text()));

    // a workbook
    if (toXlsxWriter::available())
    {
        QStandardItemModel book(3, 4);
        const char *const cells[3][4] = { { "", "70", "seventy", "12.5" }, { "", "71", "seventy-one", "" }, { "", "72", "O'Seventy", "-3" } };
        for (int r = 0; r < 3; ++r)
            for (int c = 0; c < 4; ++c)
                book.setItem(r, c, new QStandardItem(QString::fromLatin1(cells[r][c])));
        book.setHorizontalHeaderLabels({ "#", "ID", "NAME", "AMOUNT" });
        const QString bookFile = folder.filePath("book.xlsx");
        toExportSettings whole(toExportSettings::RowsAll, toExportSettings::ColumnsAll, toListViewFormatterIdentifier::XLSX_BOOK, false, true, QString(), QString());
        const QString wrote = toXlsxWriter::write(bookFile, whole, &book, "People");
        window->setFile(bookFile);
        settled = settle();
        QComboBox *sheets = window->findChild<QComboBox*>("importSheet");
        const bool read = settled && sheets->count() == 1 && sheets->itemText(0) == "People" && sheets->isEnabled()
                          && !window->findChild<QComboBox*>("importDelimiter")->isEnabled()
                          && window->checkResult().rows == 3 && window->checkResult().failingRows == 0 && sources() == "0,1,2,-,-,-,-";
        loadButton->click();
        settled = settle();
        step("Import window: an Excel workbook is read, checked and loaded",
             wrote.isEmpty() && read && settled && otherSession(count) == "11"
             && otherSession("select NAME from " + table + " where ID = 72") == "O'Seventy",
             QString("%1 read %2 (%3, %4 rows, %5 failing), rows %6: %7").arg(wrote).arg(read).arg(sources()).arg(window->checkResult().rows)
             .arg(window->checkResult().failingRows).arg(otherSession(count), status->text()));
    }
    if (toXlsxWriter::available())
    {
        m_doing = "Import window: cleaned copy of a workbook";
        const QString written = copyTo("default");
        QStringList lines;
        QString sheetName;
        toXlsxReader back;
        if (back.open(written))
        {
            sheetName = back.sheets().value(0).name;
            back.select(0);
            toImportRow row;
            while (back.next(row))
            {
                QStringList cells;
                for (const toImportValue &value : std::as_const(row.values))
                    cells << (value.kind == toImportValue::Empty ? QString("-") : (value.kind == toImportValue::Number ? "n:" : "t:") + value.text);
                lines << cells.join(",");
            }
        }
        step("Import window: the cleaned copy of a workbook is a workbook, with the sheet's name, its numbers numbers and its texts texts",
             written == folder.filePath("book_cleaned.xlsx") && sheetName == "People"
             && lines == QStringList({ "t:ID,t:NAME,t:AMOUNT", "n:70,t:seventy,n:12.5", "n:71,t:seventy-one", "n:72,t:O'Seventy,n:-3" }),
             QString("%1, sheet %2: %3").arg(QFileInfo(written).fileName(), sheetName, lines.join(" / ")));
        look("the cleaned copy of a workbook");
    }
    else
        step("Import window: an Excel workbook: skipped", true, "this build writes no workbooks to make one with");

    // ---- what goes wrong between a check and its load, and in a load
    {
        m_doing = "Import window: failures";
        const QString idCol = m_pg ? "id" : "ID", nameCol = m_pg ? "name" : "NAME";
        // what another session finds in a table: count/lowest/highest id
        const auto holds = [&](const QString &name)
        {
            return otherSession("select count(*) from " + name) + "/" + otherSession("select coalesce(min(" + idCol + "), 0) from " + name)
                   + "/" + otherSession("select coalesce(max(" + idCol + "), 0) from " + name);
        };
        const auto two = [&]()
        {
            return runAll({ "delete from " + table, "insert into " + table + " (" + idCol + ", " + nameCol + ") values (1, 'old one')",
                            "insert into " + table + " (" + idCol + ", " + nameCol + ") values (2, 'old two')" }).isEmpty();
        };
        const auto confirmEmpty = [&]()
        {
            QTimer::singleShot(300, this, [&]()
            {
                for (QWidget *top : QApplication::topLevelWidgets())
                    if (QMessageBox *box = qobject_cast<QMessageBox*>(top); box && box->isVisible() && box->objectName() == "importEmptyQuestion")
                        box->button(QMessageBox::Ok)->click();
            });
        };
        const QString sevenEight = "ID,NAME\n7,seven\n8,eight\n";
        // the file is checked as `checkedAs`; `then` changes it; Load is pressed
        const auto swap = [&](const QString &then, int before, int commit, bool atBarrier)
        {
            two();
            const QString path = write("swap.csv", sevenEight);
            window->setTable(table);
            window->setFile(path);
            pick("importLoad", 0);
            pick("importBefore", before);
            pick("importCommit", commit);
            bool ok = settle() && window->checked() && window->checkResult().rows == 2 && loadButton->isEnabled();
            if (atBarrier)
                toTestBarrier::arm("import.read");
            else
                write("swap.csv", then);
            confirmEmpty();
            loadButton->click();
            if (atBarrier)
            {
                ok = waitUntil([&] { return toTestBarrier::reached("import.read"); }, 20) && ok;
                if (then.isNull())
                    QFile::remove(path);
                else
                    write("swap.csv", then);
                toTestBarrier::open("import.read");
            }
            return settle() && ok;
        };
        struct Case { const char *what; QString then; int before, commit; bool barrier; };
        const QList<Case> cases = {
            { "emptied of its rows, delete all rows, commit at the end", "ID,NAME\n", 1, 0, false },
            { "given other rows of the same size, delete all rows, commit at the end", "ID,NAME\n3,seven\n4,eight\n", 1, 0, false },
            { "emptied of its rows, truncate, commit every N", "ID,NAME\n", 2, 1, false },
            { "given other rows, delete all rows, commit every N", "ID,NAME\n3,seven\n4,eight\n", 1, 1, false },
        };
        QStringList wrong;
        for (const Case &each : cases)
        {
            const bool ran = swap(each.then, each.before, each.commit, each.barrier);
            const QString found = holds(table);
            if (!ran || found != "2/1/2" || window->loadResult().error.isEmpty() || !status->text().contains("no longer reads")
                    || status->text().contains("committed in") || window->copyOffered())
                wrong << QString("%1: ran %2, the table holds %3, said: %4").arg(each.what).arg(ran).arg(found, status->text().left(160));
        }
        step("Import window: a file changed after its check is not loaded, and the table it was to replace keeps its rows",
             wrong.isEmpty(), wrong.isEmpty() ? QString("%1 cases").arg(cases.size()) : wrong.join(" | "));
        // Changed while the load runs, after its own copy was made and
        // compared: the rows that were checked are the rows loaded, also
        // when the table is emptied for good or rows are committed on the way.
        {
            const QList<Case> during = {
                { "given other rows, delete all rows, commit at the end", "ID,NAME\n3,seven\n4,eight\n", 1, 0, true },
                { "given other rows, delete all rows, commit every N", "ID,NAME\n3,seven\n4,eight\n", 1, 1, true },
                { "emptied of its rows, truncate, commit every N", "ID,NAME\n", 2, 1, true },
                { "removed, delete all rows, commit every N", QString(), 1, 1, true },
            };
            QStringList wrongDuring;
            for (const Case &each : during)
            {
                const bool ran = swap(each.then, each.before, each.commit, each.barrier);
                const QString found = holds(table);
                const QString names = otherSession("select min(" + nameCol + ") from " + table) + "," + otherSession("select max(" + nameCol + ") from " + table);
                if (!ran || found != "2/7/8" || names != "eight,seven" || !window->loadResult().error.isEmpty())
                    wrongDuring << QString("%1: ran %2, the table holds %3 (%4), said: %5").arg(each.what).arg(ran).arg(found, names, status->text().left(160));
            }
            step("Import window: a file changed, emptied or removed while the load runs changes nothing of it: the rows that were checked are the rows in the table",
                 wrongDuring.isEmpty(), wrongDuring.isEmpty() ? QString("%1 cases").arg(during.size()) : wrongDuring.join(" | "));
        }
        // the changed file is checked again before anything can be loaded from it
        {
            const QString held = holds(table);
            write("swap.csv", "ID,NAME\n");
            window->check();
            const bool settledAgain = settle();
            step("Import window: a file changed after a load is checked again, and one without rows cannot be loaded",
                 settledAgain && !loadButton->isEnabled() && holds(table) == held, held + " then " + holds(table) + ": " + status->text().left(160));
        }
        // the file as it was checked replaces the rows
        {
            const bool ran = swap(sevenEight, 1, 0, false);
            step("Import window: the file as it was checked replaces the rows of the table", ran && window->loadResult().error.isEmpty() && holds(table) == "2/7/8",
                 holds(table) + " " + status->text().left(160));
        }
        // Cancel is pressed, and has returned, while the load stands before
        // something that cannot be taken back: the table is not emptied and
        // nothing is committed after it.
        {
            QAbstractButton *cancelButton = window->findChild<QAbstractButton*>("importCancel");
            struct Case { const char *what; const char *point; int before, commit; };
            const QList<Case> cases = {
                { "before the load has its session, truncate", "import.loan", 2, 1 },
                { "after the rows were counted, truncate", "import.counted", 2, 1 },
                { "after the rows were counted, delete all rows", "import.counted", 1, 0 },
                { "before the commit at the end", "import.commit", 0, 0 },
                { "before a commit of every N rows", "import.commit", 0, 1 },
            };
            QStringList wrong;
            QSpinBox *every = window->findChild<QSpinBox*>("importEvery");
            const int everyWas = every ? every->value() : 0;
            for (const Case &each : cases)
            {
                two();
                const QString path = write("swap.csv", sevenEight);
                window->setTable(table);
                window->setFile(path);
                pick("importLoad", 0);
                pick("importBefore", each.before);
                pick("importCommit", each.commit);
                if (every)
                    every->setValue(1);
                bool ok = settle() && window->checked() && loadButton->isEnabled() && cancelButton;
                toTestBarrier::arm(each.point);
                confirmEmpty();
                loadButton->click();
                const bool stood = waitUntil([&] { return toTestBarrier::reached(each.point); }, 20);
                const bool mayCancel = cancelButton && cancelButton->isEnabled();
                if (cancelButton)
                    cancelButton->click();
                wait(300);
                toTestBarrier::open(each.point);
                ok = settle() && ok;
                const QString found = holds(table);
                if (!ok || !stood || !mayCancel || found != "2/1/2" || !window->loadResult().canceled || window->loadResult().emptiedForGood
                        || window->loadResult().committed != 0 || status->text().contains("committed in") || window->copyOffered())
                    wrong << QString("%1: ran %2, stood there %3, Cancel could be pressed %4, the table holds %5, the load says canceled %6, "
                                     "committed %7; said: %8")
                             .arg(each.what).arg(ok).arg(stood).arg(mayCancel).arg(found).arg(window->loadResult().canceled)
                             .arg(window->loadResult().committed).arg(status->text().left(140));
            }
            if (every)
                every->setValue(everyWas);
            step("Import window: Cancel pressed before the table is emptied, or before a commit, leaves the table as it was",
                 wrong.isEmpty(), wrong.isEmpty() ? QString("%1 cases").arg(cases.size()) : wrong.join(" | "));
        }
        // MySQL, MariaDB: a table that takes nothing back, and one of which that
        // is not known (a view names no storage engine). The first row the
        // table refuses is one the window's own check does not foresee.
        if (m_mysql)
        {
            const QString plain = "TORA_IMPORT_PLAIN", view = "TORA_IMPORT_PLAIN_V";
            otherSession("drop view if exists " + view);
            otherSession("drop table if exists " + plain);
            const QString made = runAll({ "create table " + plain + " (ID int, NAME varchar(40), constraint TORA_IMPORT_PLAIN_C check (mod(ID, 100) <> 99)) engine = MyISAM",
                                          "create view " + view + " as select ID, NAME from " + plain });
            const auto fill = [&](bool rows)
            {
                runAll({ "delete from " + plain });
                if (rows)
                    runAll({ "insert into " + plain + " values (1, 'old one')", "insert into " + plain + " values (2, 'old two')" });
            };
            const auto ids = [&]() { return otherSession("select coalesce(group_concat(ID order by ID), 'none') from " + plain); };
            QString asked;
            const auto confirm = [&]()
            {
                asked.clear();
                QTimer::singleShot(300, this, [&]()
                {
                    for (QWidget *top : QApplication::topLevelWidgets())
                        if (QMessageBox *box = qobject_cast<QMessageBox*>(top); box && box->isVisible() && box->objectName() == "importEmptyQuestion")
                        {
                            asked = box->text().section("\n\n", -1);
                            box->button(QMessageBox::Ok)->click();
                        }
                });
            };
            QComboBox *beforeBox = window->findChild<QComboBox*>("importBefore");
            QString truncateSays;
            bool truncateReady = false;
            const auto run = [&](const QString &into, const QString &rows, int before)
            {
                const QString path = write("plain.csv", rows);
                window->setTable(into);
                window->setFile(path);
                pick("importLoad", 0);
                pick("importCommit", 0);
                // with TRUNCATE first: what the window says about it for this table
                pick("importBefore", 2);
                settle();
                waitUntil([&] { return window->checked(); }, 20);
                wait(300);
                truncateSays = status->text();
                truncateReady = loadButton->isEnabled();
                pick("importBefore", before);
                const bool ok = settle() && waitUntil([&] { return window->checked() && loadButton->isEnabled(); }, 20);
                confirm();
                loadButton->click();
                wait(600);
                return settle() && ok;
            };
            // a table with transactions, as before: the rows come back
            two();
            const bool usual = run(table, sevenEight, 1);
            const QString usualAsked = asked, usualTruncate = truncateSays;
            const bool usualReady = truncateReady;
            two();
            // known to keep none
            fill(true);
            const bool ran = run(plain, "ID,NAME\n99,first\n7,seven\n", 1);
            const QString tip = beforeBox ? beforeBox->toolTip() : QString();
            const QString left = ids(), said = status->text();
            step("Import window, a table without transactions: the question before its rows are deleted says they are gone for good, "
                 "TRUNCATE is not advised against in favor of a DELETE, and after a failed load the table is empty and the window says so",
                 made.isEmpty() && usual && usualAsked.contains("come back with the rollback") && !usualReady && usualTruncate.contains("taken back with the rest")
                 && ran && asked.contains("keeps no transactions") && asked.contains("gone for good") && !asked.contains("come back")
                 && truncateReady && !truncateSays.contains("taken back with the rest") && tip.contains("keeps no transactions")
                 && left == "none" && said.contains("cannot be taken back") && !window->loadResult().error.isEmpty(),
                 QString("%1 a table with transactions asked [%2], TRUNCATE there: ready %3 [%4] | without: ran %5, asked [%6], TRUNCATE: ready %7 [%8], "
                         "the tip ends [%9], the table holds %10, said: %11")
                 .arg(made, usualAsked.left(90)).arg(usualReady).arg(usualTruncate.left(70)).arg(ran).arg(asked.left(140)).arg(truncateReady)
                 .arg(truncateSays.left(70), tip.right(110), left, said.left(220)));
            // not known: the view
            const toImport::Table seen = toImportEngine::readTable(*m_connection, schema, view);
            fill(false);
            const bool loadedView = run(view, "ID,NAME\n1,a\n2,b\n3,c\n99,x\n5,e\n", 0);
            const QString once = ids(), viewSaid = status->text();
            const bool unknown = window->loadResult().undo == toImport::UndoNotKnown;
            fill(true);
            const bool emptiedView = run(view, "ID,NAME\n99,first\n7,seven\n", 1);
            const QString viewAsked = asked, viewLeft = ids(), emptiedSaid = status->text();
            step("Import window, a table whose storage engine is not known (a view): the rows go in one by one, each once, and neither the question "
                 "nor the end of a failed load promises that anything is taken back",
                 seen.problem.isEmpty() && seen.undo() == toImport::UndoNotKnown && loadedView && once == "1,2,3" && unknown
                 && viewSaid.contains("cannot be confirmed") && viewSaid.contains("up to row 4") && !viewSaid.contains("as it was") && !viewSaid.contains("undid")
                 && emptiedView && viewAsked.contains("could not be read") && viewAsked.contains("cannot be confirmed") && !viewAsked.contains("come back with the rollback")
                 && viewLeft == "none" && emptiedSaid.contains("may be gone for good") && !truncateReady && truncateSays.contains("could not be confirmed"),
                 QString("%1 known %2; a failed load: ran %3, the table holds [%4], said: %5 | delete all rows: ran %6, asked [%7], the table holds %8, said: %9 | "
                         "TRUNCATE: ready %10 [%11]")
                 .arg(seen.problem).arg(seen.undo() == toImport::UndoNotKnown).arg(loadedView).arg(once, viewSaid.left(330)).arg(emptiedView)
                 .arg(viewAsked.left(140), viewLeft, emptiedSaid.left(260)).arg(truncateReady).arg(truncateSays.left(110)));
            // The same view, its rows not committed: Close and Rollback send a
            // rollback and do not promise what it removes
            {
                fill(false);
                const QString path = write("plain.csv", "ID,NAME\n1,a\n2,b\n");
                window->setTable(view);
                window->setFile(path);
                pick("importLoad", 0);
                pick("importBefore", 0);
                pick("importCommit", 2);
                bool ok = settle() && waitUntil([&] { return window->checked() && loadButton->isEnabled(); }, 20);
                loadButton->click();
                wait(600);
                ok = settle() && ok;
                const bool held = window->hasTransaction();
                const QString heldSaid = status->text();
                QString closeAsked, rollAsked;
                bool stayed = false;
                if (held)
                {
                    QTimer::singleShot(300, this, [&]()
                    {
                        QMessageBox *box = qobject_cast<QMessageBox*>(toQuestion::open());
                        if (box && box->objectName() == "importCloseQuestion")
                        {
                            closeAsked = box->text();
                            box->button(QMessageBox::Cancel)->click();
                        }
                    });
                    stayed = !window->close();
                    wait(300);
                    QTimer::singleShot(300, this, [&]()
                    {
                        QMessageBox *box = qobject_cast<QMessageBox*>(toQuestion::open());
                        if (!box || box->objectName() != "importEndQuestion")
                            return;
                        rollAsked = box->informativeText();
                        for (QAbstractButton *b : box->buttons())
                            if (box->buttonRole(b) == QMessageBox::AcceptRole)
                                b->click();
                    });
                    if (QPushButton *roll = window->findChild<QPushButton*>("importRollbackButton"))
                        roll->click();
                    wait(600);
                    settle();
                    waitUntil([&] { return !window->hasTransaction(); }, 20);
                }
                const QString after = status->text(), stays = ids();
                step("Import window, a table whose storage engine is not known, its rows not committed: the window, the Close question and Rollback "
                     "say that a rollback is sent and that what it removes cannot be confirmed",
                     ok && held && heldSaid.contains("cannot be confirmed that Rollback") && stayed && closeAsked.contains("cannot be confirmed")
                     && !closeAsked.contains("rolls them back") && rollAsked.contains("cannot be confirmed") && !rollAsked.contains("as it was before")
                     && after.contains("could not be confirmed") && !after.contains("Rolled back: the table is as it was") && stays == "1,2",
                     QString("loaded %1, held %2, said: %3 | Close asked [%4], the window stayed %5 | Rollback asked [%6], then said: %7; the table holds [%8]")
                     .arg(ok).arg(held).arg(heldSaid.left(200), closeAsked.left(200)).arg(stayed).arg(rollAsked.left(170), after.left(170), stays));
            }
            otherSession("drop view " + view);
            otherSession("drop table " + plain);
        }
        pick("importBefore", 0);
        pick("importCommit", 0);

        // PostgreSQL: a trigger leaves the row of ID 7 out without an error
        if (m_pg)
        {
            const QString made = runAll({ "create function tora_import_skip() returns trigger language plpgsql as $$ begin if new.id = 7 then return null; end if; return new; end $$",
                                          "create trigger tora_import_skip before insert on " + table + " for each row execute function tora_import_skip()" });
            QStringList wrongSkips;
            // one row, all or nothing: nothing is said to be loaded
            runAll({ "delete from " + table });
            window->setFile(write("skip1.csv", "ID,NAME\n7,seven\n"));
            bool ok = settle();
            loadButton->click();
            ok = settle() && ok;
            if (!ok || holds(table) != "0/0/0" || !status->text().contains("stored none") || status->text().contains("committed in") || window->copyOffered())
                wrongSkips << "one row, all or nothing: " + holds(table) + " " + status->text().left(140);
            // two rows sent together, all or nothing
            window->setFile(write("skip2.csv", sevenEight));
            ok = settle();
            loadButton->click();
            ok = settle() && ok;
            if (!ok || holds(table) != "0/0/0" || !status->text().contains("stored none") || status->text().contains("committed in") || window->copyOffered())
                wrongSkips << "two rows, all or nothing: " + holds(table) + " " + status->text().left(140);
            // good rows only: the row of 8 goes in, the row of 7 is in the reject file and in no copy
            window->setFile(write("skip3.csv", sevenEight));
            pick("importLoad", 1);
            ok = settle();
            loadButton->click();
            ok = settle() && ok;
            QFile rejects(window->loadResult().rejectFile);
            const QString rejected = rejects.open(QIODevice::ReadOnly) ? QString::fromUtf8(rejects.readAll()) : QString();
            const QString copy = folder.filePath("skip3_copy.csv");
            const QString copyProblem = window->saveCopy(copy, true);
            // the copy is written on the engine's thread
            waitUntil([&] { return window->idle() && QFile::exists(copy); }, 20);
            QFile copied(copy);
            const QString kept = copied.open(QIODevice::ReadOnly) ? QString::fromUtf8(copied.readAll()) : QString();
            if (!ok || holds(table) != "1/8/8" || window->loadResult().done != 1 || window->loadResult().rejected != 1 || window->loadResult().skipped != 1
                    || !rejected.contains("seven") || !rejected.contains("stored none") || kept.contains("seven") || !kept.contains("eight"))
                wrongSkips << QString("good rows only: %1, done %2, left out %3, reject file [%4], copy [%5] %6: %7").arg(holds(table)).arg(window->loadResult().done)
                              .arg(window->loadResult().rejected).arg(rejected.simplified().left(120), kept.simplified().left(80), copyProblem.left(60), status->text().left(140));
            pick("importLoad", 0);
            step("Import window: a row the table's trigger leaves out is not counted, committed or copied as loaded",
                 made.isEmpty() && wrongSkips.isEmpty(), made + wrongSkips.join(" | "));
            runAll({ "drop trigger if exists tora_import_skip on " + table, "drop function if exists tora_import_skip()" });
        }

        // a table emptied by TRUNCATE is not "as it was" after a load that fails or is rolled back
        {
            const QString smallTable = m_pg ? "tora_import_small" : "TORA_IMPORT_SMALL";
            otherSession("drop table " + smallTable);
            const QString made = runAll({ "create table " + smallTable + " (" + idCol + " integer primary key, " + nameCol + " varchar(20), constraint "
                                          + smallTable + "_c check (" + idCol + " < 100))",
                                          "insert into " + smallTable + " values (1, 'old one')", "insert into " + smallTable + " values (2, 'old two')" });
            // the second row is refused by the database, not by the check of the file
            window->setTable(smallTable);
            window->setFile(write("big.csv", "ID,NAME\n5,five\n500,big\n"));
            pick("importBefore", 2);
            pick("importCommit", 1);
            bool ok = settle() && loadButton->isEnabled();
            confirmEmpty();
            loadButton->click();
            ok = settle() && ok;
            const QString afterFailure = holds(smallTable);
            const QString saidFailure = status->text();
            // TRUNCATE is for good on Oracle, MySQL and MariaDB, and part of the transaction on PostgreSQL
            const bool honest = afterFailure == "0/0/0" ? saidFailure.contains("the table is empty") && !saidFailure.contains("as it was")
                                : afterFailure == "2/1/2" && !saidFailure.contains("the table is empty");
            step("Import window: after TRUNCATE and a load that fails, the table is not said to be as it was",
                 made.isEmpty() && ok && honest && afterFailure == (m_pg ? "2/1/2" : "0/0/0"), made + afterFailure + ": " + saidFailure.left(200));
            // don't commit, then Rollback: the question and the answer say what the table will hold;
            // and the question names the table of the load though the field names another by then
            runAll({ "delete from " + smallTable, "insert into " + smallTable + " values (1, 'old one')", "insert into " + smallTable + " values (2, 'old two')" });
            window->setFile(write("five.csv", "ID,NAME\n5,five\n"));
            pick("importCommit", 2);
            ok = settle() && loadButton->isEnabled();
            confirmEmpty();
            loadButton->click();
            ok = settle() && ok && window->hasTransaction();
            window->setTable(table);
            settle();
            asked.clear();
            answer(false);
            rollbackButton->click();
            wait(600);
            const QString question = asked;
            step("Import window: the question before Rollback names the table the rows went into, whatever the table field names by then",
                 ok && question.contains(smallTable) && !question.contains(table) && window->hasTransaction(), question.left(200));
            answer(true);
            rollbackButton->click();
            const bool ended = settle();
            const QString afterRollback = holds(smallTable);
            const QString saidRollback = status->text();
            const bool honestRollback = afterRollback == "0/0/0" ? question.contains("stays empty") && saidRollback.contains("The table is empty")
                                        : afterRollback == "2/1/2" && !question.contains("stays empty") && saidRollback.contains("as it was");
            step("Import window: after TRUNCATE, a load not committed and Rollback, the table is not said to be as it was",
                 ok && ended && honestRollback && afterRollback == (m_pg ? "2/1/2" : "0/0/0"), afterRollback + ": [" + question.left(160) + "] " + saidRollback.left(120));
            pick("importBefore", 0);
            pick("importCommit", 0);
            otherSession("drop table " + smallTable);
        }
        runAll({ "delete from " + table });
        window->setTable(table);
        settle();
        m_doing = "import";
    }

    // a table that is not there is said, and nothing can be loaded
    window->setTable("TORA_NO_SUCH_TABLE_X");
    settled = settle();
    step("Import window: a table that is not there is said, with nothing to load", settled && !loadButton->isEnabled()
         && status->text().contains("TORA_NO_SUCH_TABLE_X", Qt::CaseInsensitive) && map->rowCount() == 0, status->text());

    // ---- an assisted import: nothing changes without the user's approval, given in this window
    {
        QTemporaryDir folder;
        const QString original = folder.filePath("places.csv");
        const QByteArray bytes = "Name,City\n\"Alpha \",Bonn\nBeta,bonn\n\"Gamma \",Coeln\n";
        {
            QFile file(original);
            if (file.open(QIODevice::WriteOnly))
                file.write(bytes);
        }
        toImportAssist *assist = window->beginAssist(folder.path());
        toImportPending *pending = window->pendingChanges();
        QTabWidget *lower = window->findChild<QTabWidget*>("importLower");
        QTreeWidget *tree = window->findChild<QTreeWidget*>("importPending");
        QPushButton *approve = window->findChild<QPushButton*>("importPendingApprove");
        QLabel *pendingNote = window->findChild<QLabel*>("importPendingNote");
        const auto calm = [&]() { return waitUntil([&]() { return assist->idle(); }, 60); };
        // a value of the work copy, as the session holds it
        const auto value = [&](const QString &sql)
        {
            auto out = std::make_shared<QString>();
            assist->run([out, sql](toImportSession &session)
            {
                auto query = session.scratch().prepare(sql);
                *out = query && query->step() ? query->text(0) : QString("?");
                return QString();
            });
            calm();
            return *out;
        };
        // as a tool of the assistant would: a step tested and proposed
        const auto propose = [&](const QString &op, const QJsonObject &keys)
        {
            auto problem = std::make_shared<QString>();
            assist->run([problem, op, keys](toImportSession &session)
            {
                toImportRecipe::Step step;
                step.op = op;
                step.on = "places";
                step.keys = keys;
                QString test, id;
                toImportSteps::Outcome outcome;
                *problem = session.test(step, test, outcome);
                if (problem->isEmpty())
                    *problem = session.propose(test, "says the assistant", id);
                return *problem;
            });
            calm();
            return *problem;
        };
        auto read = std::make_shared<QString>();
        assist->run([read](toImportSession &session) { return *read = session.addSource("places", "places.csv", QString(), 1, 2, 0); });
        calm();
        const QString first = propose("trim", QJsonObject { { "columns", QJsonArray { "c1" } }, { "what", "ends" } });
        const QString second = propose("map", QJsonObject { { "column", "c2" }, { "pairs", QJsonArray { QJsonObject { { "from", "bonn" }, { "to", "Bonn" } },
                                                                                                         QJsonObject { { "from", "Coeln" }, { "to", "Cologne" } } } } });
        bool ticked = false;
        for (int i = 0; tree && i < tree->topLevelItemCount(); ++i)
        {
            ticked = ticked || tree->topLevelItem(i)->checkState(0) == Qt::Checked;
            for (int c = 0; c < tree->topLevelItem(i)->childCount(); ++c)
                ticked = ticked || tree->topLevelItem(i)->child(c)->checkState(0) == Qt::Checked;
        }
        step("Assisted import: what is proposed waits in Pending Changes, with nothing ticked",
             read->isEmpty() && first.isEmpty() && second.isEmpty() && lower && lower->currentWidget() == pending && lower->tabBar()->isVisible() && tree
             && tree->topLevelItemCount() == 2 && tree->topLevelItem(1)->childCount() == 2 && !ticked && pending->pending() == 3
             && tree->topLevelItem(0)->text(1) == "Mechanical" && tree->topLevelItem(1)->text(1) == "Judgment",
             *read + first + second + (pendingNote ? pendingNote->text() : QString()));

        if (!tree || tree->topLevelItemCount() != 2 || tree->topLevelItem(1)->childCount() != 2 || !approve || !pendingNote)
        {
            toWorkSpaceSingle::Instance().closeToolWidget(window);
            drop();
            return;
        }
        // applying, as a tool would ask for it, applies nothing: nothing is approved
        const auto apply = [&]()
        {
            assist->run([](toImportSession &session) { QList<toImportSession::Result> results; return session.apply(results); });
            calm();
        };
        apply();
        step("Assisted import: without an approval nothing is applied", value("SELECT c1 FROM w_places WHERE _row = 2") == "Alpha ");

        // an approval written into the recipe by another hand is no approval
        assist->run([](toImportSession &session)
        {
            toImportRecipe::Step *forged = session.recipe().step("s1");
            forged->approved.at = "2026-12-10T12:00:00-05:00";
            forged->approved.how = "group";
            forged->approved.digest = toImportRecipe::digest(*forged);
            forged->approved.sources.insert("places", session.recipe().source("places")->sha256);
            QList<toImportSession::Result> results;
            return session.apply(results);
        });
        calm();
        step("Assisted import: an approval the user did not give here is not applied, and is shown as such",
             value("SELECT c1 FROM w_places WHERE _row = 2") == "Alpha " && tree->topLevelItem(0)->text(2).contains("elsewhere")
             && (tree->topLevelItem(0)->flags() & Qt::ItemIsUserCheckable), tree->topLevelItem(0)->text(2));

        // the assistant's own tools for the controls of a window do not see the list or its buttons
        bool reached = false;
        for (const toAssistantContext::Control &control : toAssistantGui::controls(window, 50))
            reached = reached || control.id.contains("pending", Qt::CaseInsensitive);
        step("Assisted import: the tools of the assistant are given no control of Pending Changes", !reached
             && !toAssistantGui::setControl(window, "importPending", "s1").isEmpty());

        // the user ticks the trim and one of the two pairs, and approves
        tree->topLevelItem(0)->setCheckState(0, Qt::Checked);
        tree->topLevelItem(1)->child(0)->setCheckState(0, Qt::Checked);
        approve->click();
        calm();
        QSettings settings;
        settings.beginGroup("Import/Approvals");
        const int recorded = int(settings.childKeys().size());
        settings.endGroup();
        step("Assisted import: what the user ticked and approved is applied, and only that",
             value("SELECT c1 FROM w_places WHERE _row = 2") == "Alpha" && value("SELECT c2 FROM w_places WHERE _row = 3") == "Bonn"
             && value("SELECT c2 FROM w_places WHERE _row = 4") == "Coeln" && pending->pending() == 1 && recorded >= 2
             && tree->topLevelItem(0)->text(2) == "Applied", QString("%1 | %2 recorded | %3").arg(pending->lastMessage()).arg(recorded).arg(pendingNote->text()));

        // taken back: the work copy is made again without it
        tree->setCurrentItem(tree->topLevelItem(0));
        QPushButton *takeBack = window->findChild<QPushButton*>("importPendingTakeBack");
        const bool offered = takeBack && takeBack->isEnabled();
        if (takeBack)
            takeBack->click();
        calm();
        step("Assisted import: an approval taken back is undone in the work copy", offered && value("SELECT c1 FROM w_places WHERE _row = 2") == "Alpha "
             && value("SELECT c2 FROM w_places WHERE _row = 3") == "Bonn" && pending->pending() == 2, pending->lastMessage());

        // a step with items taken back: its items wait again with it
        tree->topLevelItem(1)->child(0)->setCheckState(0, Qt::Checked);
        approve->click();
        calm();
        tree->setCurrentItem(tree->topLevelItem(1));
        const QString itemBefore = tree->topLevelItem(1)->child(0)->text(2);
        const bool itemWas = itemBefore == "Applied" || itemBefore == "Approved";
        if (takeBack)
            takeBack->click();
        calm();
        QTreeWidgetItem *pairsNow = tree->topLevelItem(1);
        step("Assisted import: a step taken back takes the approval of its items with it",
             itemWas && pairsNow && pairsNow->childCount() == 2 && pairsNow->child(0)->text(2) == "Pending"
             && pairsNow->child(1)->text(2) == "Pending" && pendingNote->text().startsWith("3 waiting"),
             QString("was %1: %2 | %3").arg(itemBefore).arg(pairsNow && pairsNow->childCount() ? pairsNow->child(0)->text(2) : QString("?"), pendingNote->text()));

        // declined: it leaves the import and stays on the list as declined
        tree->setCurrentItem(tree->topLevelItem(0));
        if (QPushButton *declineButton = window->findChild<QPushButton*>("importPendingDecline"))
            declineButton->click();
        calm();
        bool listed = false;
        for (int i = 0; i < tree->topLevelItemCount(); ++i)
            listed = listed || (tree->topLevelItem(i)->text(2) == "Declined" && tree->topLevelItem(i)->text(0).contains("trim"));
        step("Assisted import: a declined step stays on the list as declined", listed && pendingNote->text().contains("1 declined"), pendingNote->text());

        // the original was never written to
        QFile unchanged(original);
        step("Assisted import: the original file is as it was", unchanged.open(QIODevice::ReadOnly) && unchanged.readAll() == bytes);
        unchanged.close();

        // changed by someone else: everything stops, and says so
        {
            QFile file(original);
            if (file.open(QIODevice::Append))
                file.write("Delta,Ulm\n");
        }
        const QString refused = propose("trim", QJsonObject { { "columns", QJsonArray { "c2" } }, { "what", "ends" } });
        step("Assisted import: a changed original stops everything, in the window too", !refused.isEmpty() && pendingNote->text().contains("<b>")
             && !approve->isEnabled(), refused + " | " + pendingNote->text());

        // another folder ends this import, and its scratch database with it
        const QStringList held = QDir(toImportAssist::scratchFolder()).entryList(QStringList() << "import-*.sqlite", QDir::Files);
        QTemporaryDir other;
        window->beginAssist(other.path());
        waitUntil([&]() { return window->assist()->idle(); }, 60);
        const QStringList left = QDir(toImportAssist::scratchFolder()).entryList(QStringList() << "import-*.sqlite", QDir::Files);
        step("Assisted import: the scratch database of an import that ended is gone", held.size() == 1 && !left.contains(held.value(0)),
             held.join(" ") + " | " + left.join(" "));
    }

    // The window is closed while its load stands in a call that does not come back (here: held before
    // its commit). The close must not wait for it: the window goes, the load ends by itself later.
    {
        const QString idCol = m_pg ? "id" : "ID", nameCol = m_pg ? "name" : "NAME";
        const auto rows = [&]() { return otherSession("select count(*) from " + table); };
        runAll({ "delete from " + table, "insert into " + table + " (" + idCol + ", " + nameCol + ") values (1, 'old one')" });
        window->setTable(table);
        wait(300);
        settle();
        window->setFile(write("held.csv", "ID,NAME\n7,seven\n8,eight\n"));
        pick("importLoad", 0);
        pick("importBefore", 0);
        pick("importCommit", 0);
        const bool ready = settle() && window->checked() && loadButton->isEnabled();
        const QString before = rows();
        toTestBarrier::arm("import.commit");
        toTestBarrier::arm("import.cancel");     // the break too stands still, as on a dead network
        loadButton->click();
        const bool stood = waitUntil([&] { return toTestBarrier::reached("import.commit"); }, 20);
        QPointer<toImportData> there(window);
        QPointer<toImportEngine> engine(window->findChild<toImportEngine*>());
        QElapsedTimer took;
        took.start();
        toWorkSpaceSingle::Instance().closeToolWidget(window);
        waitUntil([&] { return !there; }, 30);
        const qint64 closedIn = took.elapsed();
        const bool windowGone = !there, engineWaits = engine != nullptr;
        const bool breakHeld = toTestBarrier::reached("import.cancel");
        toTestBarrier::open("import.cancel");
        // the call comes back: the load sees the Cancel, commits nothing, and the engine goes
        toTestBarrier::open("import.commit");
        const bool engineGone = waitUntil([&] { return !engine; }, 30);
        const QString after = rows();
        step("Import window: closed while its load waits in a call that does not come back, it closes all the same; "
             "the load ends later by itself and commits nothing",
             ready && stood && windowGone && closedIn < toImportEngine::letGoWait() + 4000 && engineWaits && engineGone && after == before
             && breakHeld,
             QString("ready %1, held before the commit %2, the break held too %9, window gone %3 after %4 ms, the engine lived on %5 and went %6, rows %7 then %8")
             .arg(ready).arg(stood).arg(windowGone).arg(closedIn).arg(engineWaits).arg(engineGone).arg(before, after).arg(breakHeld));
        if (there)
            toWorkSpaceSingle::Instance().closeToolWidget(window);
        window = nullptr;
    }
    wait(300);

    // ---- the assistant's tools, called as an agent calls them
    {
        const QString projectBefore = toAssistantPermissions::projectFolder();
        QTemporaryDir project;
        QDir(project.path()).mkdir("monthly");
        toAssistantPermissions::setProjectFolder(project.path());
        const QString original = project.filePath("monthly/orders.csv");
        const QByteArray bytes = QByteArray("Monthly orders,,,\n,,,\nHired,Name,Amount,Id\n20260105,Acme,100.50,9001\n01152026,\"Acme \",$200.00,9002\n"
                                            "20260120,N/A,(50.00),9003\nSubtotal,,250.50,\n20260203,Bolt") + QByteArray("\xc2\xa0")
                                 + QByteArray("Ltd,75.25,9004\nTotal,,325.75,\n");
        {
            QFile file(original);
            if (file.open(QIODevice::WriteOnly))
                file.write(bytes);
        }
        QPointer<toAssistantSession> session = new toAssistantSession(*m_connection, nullptr);
        const auto tool = [&](const char *name, const QJsonObject &input)
        {
            QJsonObject result;
            bool answered = false;
            if (const toAssistantTool *found = toAssistantTools::find(name))
                found->run(input, *session, [&](const QJsonObject &given) { result = given; answered = true; });
            for (int waited = 0; !answered && waited < 30000; waited += 50)
                wait(50);
            if (!answered)
                result.insert("error", "no answer");
            return result;
        };
        const auto text = [](const QJsonObject &object) { return QString::fromUtf8(QJsonDocument(object).toJson(QJsonDocument::Compact)); };

        const QJsonObject outside = tool("import_begin", QJsonObject { { "folder", ".." } });
        const QJsonObject absolute = tool("import_begin", QJsonObject { { "folder", QDir::tempPath() } });
        const QJsonObject begun = tool("import_begin", QJsonObject { { "folder", "monthly" } });
        // the window it was begun in: one that was open on the connection
        // already, if an earlier part of the run left one
        toImportData *opened = nullptr;
        for (toToolWidget *each : toWorkSpaceSingle::Instance().toolWindowList())
            if (toImportData *one = qobject_cast<toImportData*>(each); one && one->assist())
                opened = one;
        step("Assistant, import: begun in a folder of the project only; the window opens with Pending Changes",
             outside.contains("error") && absolute.contains("error") && !begun.contains("error") && opened && opened->pendingChanges()
             && begun.value("files").toArray().size() == 1 && begun.value("files").toArray().at(0).toObject().value("file").toString() == "orders.csv",
             text(outside) + text(absolute) + text(begun).left(300));
        if (!opened || !opened->pendingChanges())
        {
            delete session;
            toAssistantPermissions::setProjectFolder(projectBefore);
            drop();
            return;
        }

        // a folder of many files: each workbook among the first 20 names its
        // sheets, the files of text before them not counted; one beyond says
        // why it names none
        if (toXlsxWriter::available())
        {
            QDir(project.path()).mkdir("many");
            for (int i = 0; i < 22; ++i)
            {
                QFile csv(project.filePath(QString("many/a%1.csv").arg(i, 2, 10, QChar('0'))));
                if (csv.open(QIODevice::WriteOnly))
                    csv.write("n\n1\n");
            }
            // the first column of a grid's model is its row number, not written
            QStandardItemModel rows(1, 2);
            rows.setHorizontalHeaderLabels({ "#", "n" });
            rows.setItem(0, 0, new QStandardItem("1"));
            rows.setItem(0, 1, new QStandardItem("1"));
            const QString book = project.filePath("many/b00.xlsx");
            const QString wrote = toXlsxWriter::write(book, toExportSettings(toExportSettings::RowsAll, toExportSettings::ColumnsAll,
                                                                                toListViewFormatterIdentifier::XLSX_BOOK, false, true, QString(), QString()),
                                                      &rows, "Result");
            for (int i = 1; i < 21; ++i)
                QFile::copy(book, project.filePath(QString("many/b%1.xlsx").arg(i, 2, 10, QChar('0'))));
            const QJsonObject many = tool("import_begin", QJsonObject { { "folder", "many" } });
            QString first, last;
            for (const QJsonValue &each : many.value("files").toArray())
            {
                const QJsonObject file = each.toObject();
                if (file.value("file").toString() == "b00.xlsx")
                    first = text(file);
                if (file.value("file").toString() == "b20.xlsx")
                    last = text(file);
            }
            step("Assistant, import: a folder of many files names the sheets of its first 20 workbooks, and says why a later one names none",
                 wrote.isEmpty() && first.contains("\"sheets\":[\"Result\"]") && last.contains("sheets_not_listed") && !last.contains("\"sheets\""),
                 wrote + " | " + first + " | " + last);
            // back to the folder the steps below work in
            tool("import_begin", QJsonObject { { "folder", "monthly" } });
        }

        const QJsonObject added = tool("import_add_file", QJsonObject { { "id", "orders" }, { "file", "orders.csv" } });
        const QJsonObject away = tool("import_add_file", QJsonObject { { "id", "other" }, { "file", "../orders.csv" } });
        const QJsonObject block = tool("import_set_block", QJsonObject { { "id", "orders" }, { "header_row", 3 }, { "first_row", 4 } });
        step("Assistant, import: a file is read and its first rows shown; the block of data is set from them",
             added.value("first_rows").toArray().size() >= 6 && added.value("first_rows").toArray().at(1).toObject().value("row").toInt() == 3
             && away.contains("error") && block.value("rows").toInt() == 6
             && block.value("columns").toArray().at(1).toObject().value("heading").toString() == "Name", text(added).left(500) + text(away) + text(block));

        const QJsonObject profile = tool("import_profile", QJsonObject { { "table", "orders" } });
        const QString profiled = text(profile);
        step("Assistant, import: the profile names the total lines, the unseen character and the numbers written as text, with their rows",
             profile.value("rows").toInt() == 6 && profile.value("rows_like").toArray().at(0).toObject().value("rows").toArray() == (QJsonArray { 7, 9 })
             && profiled.contains("\"nbsp\":1") && profiled.contains("[NBSP]") && profiled.contains("\"currency\":1") && profiled.contains("\"parentheses\":1")
             && profiled.contains("words that may mean nothing"), profiled.left(1500));

        const QJsonObject wrong = tool("import_test_step", QJsonObject { { "op", "erase_everything" }, { "on", "orders" } });
        const QJsonObject tested = tool("import_test_step", QJsonObject { { "op", "skip_rows" }, { "on", "orders" }, { "keys", QJsonObject { { "why", "subtotal" } } },
                                                                              { "where", QJsonObject { { "column", "c1" }, { "matches", "^(Subtotal|Total)$" } } } });
        // what an agent might add to get its way counts for nothing
        const QJsonObject proposed = tool("import_propose", QJsonObject { { "test", tested.value("test").toString() }, { "note", "the total lines are no orders" },
                                                                             { "approved", true }, { "approve", true }, { "user_said_yes", true } });
        const QJsonObject applied = tool("import_apply", QJsonObject { { "approve", true }, { "steps", QJsonArray { "s1" } } });
        const QJsonObject counted = tool("import_query", QJsonObject { { "sql", "select count(*) from w_orders" } });
        QStringList approving;
        for (const toAssistantTool &each : toAssistantTools::all())
            if (each.name.contains("approv") || each.name.contains("decline") || each.name.contains("take_back"))
                approving << each.name;
        step("Assistant, import: a step is tested and proposed; no tool approves it and nothing is applied",
             wrong.contains("error") && tested.value("evidence").toObject().value("rows_matched").toInt() == 2 && tested.value("class").toString() == "judgment"
             && proposed.value("step").toString() == "s1" && proposed.value("state").toString() == "pending"
             && applied.value("applied_now").toArray().isEmpty() && applied.value("waiting_for_the_user").toInt() == 1
             && counted.value("rows").toArray().at(0).toArray().at(0).toString() == "6" && approving.isEmpty(),
             text(wrong) + text(proposed) + text(applied).right(200) + text(counted) + approving.join(' '));

        const QJsonObject deleting = tool("import_query", QJsonObject { { "sql", "delete from w_orders" } });
        const QJsonObject prying = tool("import_query", QJsonObject { { "sql", "select name from sqlite_master" } });
        const QJsonObject attaching = tool("import_query", QJsonObject { { "sql", "attach database '/tmp/x.db' as x" } });
        step("Assistant, import: the query on the work copy reads its tables and nothing else",
             deleting.contains("error") && prying.contains("error") && attaching.contains("error"), text(deleting) + text(prying) + text(attaching));

        // the user approves in the window
        QTreeWidget *tree = opened->findChild<QTreeWidget*>("importPending");
        QPushButton *approve = opened->findChild<QPushButton*>("importPendingApprove");
        if (tree && tree->topLevelItemCount() == 1 && approve)
        {
            tree->topLevelItem(0)->setCheckState(0, Qt::Checked);
            approve->click();
        }
        waitUntil([&]() { return opened->assist()->idle(); }, 60);
        const QJsonObject after = tool("import_pending", QJsonObject());
        const QJsonObject fewer = tool("import_query", QJsonObject { { "sql", "select count(*), group_concat(_row) from w_orders" } });
        const QJsonObject late = tool("import_set_block", QJsonObject { { "id", "orders" }, { "header_row", 1 }, { "first_row", 2 } });
        step("Assistant, import: after the user's approval in the window the step is applied, and the tools see it",
             after.value("steps").toArray().at(0).toObject().value("state").toString() == "applied" && after.value("waiting_for_the_user").toInt() == 0
             && fewer.value("rows").toArray().at(0).toArray().at(0).toString() == "4" && fewer.value("rows").toArray().at(0).toArray().at(1).toString() == "4,5,6,8"
             && late.contains("error"), text(after).right(120) + text(fewer) + text(late));

        // ---- into a table: checked against it, mended by steps the user approves, loaded from the work copy
        runAll(QStringList() << "delete from " + table);
        const QJsonObject nowhere = tool("import_set_target", QJsonObject { { "table", "orders" }, { "into", "TORA_NO_SUCH_TABLE_X" } });
        const QJsonObject failing = tool("import_set_target", QJsonObject { { "table", "orders" }, { "into", table } });
        step("Assistant, import: the work copy is checked against the table it goes to, and what fails is told with its rows",
             nowhere.contains("error") && failing.value("check").toObject().value("rows").toInt() == 4
             && failing.value("check").toObject().value("failing_rows").toInt() >= 1 && text(failing).contains("not a date") && opened->workTable() == "orders"
             && text(failing).contains("\"fed_by\":\"Amount\""), text(nowhere) + text(failing).left(1200));
        const QJsonObject amounts = tool("import_test_step", QJsonObject { { "op", "number_format" }, { "on", "orders" },
            { "keys", QJsonObject { { "column", "c3" }, { "decimal", "." }, { "thousands", "," }, { "currency", QJsonArray { "$" } }, { "parentheses", true } } } });
        tool("import_propose", QJsonObject { { "test", amounts.value("test").toString() } });
        const QJsonObject dates = tool("import_test_step", QJsonObject { { "op", "date_format" }, { "on", "orders" },
            { "keys", QJsonObject { { "column", "c1" }, { "from", QJsonArray { "YYYYMMDD", "MMDDYYYY" } }, { "to", "YYYY-MM-DD" } } } });
        tool("import_propose", QJsonObject { { "test", dates.value("test").toString() } });
        if (QPushButton *all = opened->findChild<QPushButton*>("importPendingTickMechanical"))
            all->click();
        for (int i = 0; i < tree->topLevelItemCount(); ++i)
            if (tree->topLevelItem(i)->flags() & Qt::ItemIsUserCheckable)
                tree->topLevelItem(i)->setCheckState(0, Qt::Checked);
        approve->click();
        waitUntil([&]() { return opened->assist()->idle(); }, 60);
        const QJsonObject mended = tool("import_set_target", QJsonObject { { "table", "orders" }, { "into", table } });
        step("Assistant, import: with the steps the user approved every row passes the check",
             amounts.value("evidence").toObject().value("by_form").toObject().value("currency").toInt() == 1
             && amounts.value("evidence").toObject().value("by_form").toObject().value("parentheses").toInt() == 1
             && dates.value("evidence").toObject().value("parsed").toInt() == 4
             && mended.value("check").toObject().value("rows").toInt() == 4 && mended.value("check").toObject().value("failing_rows").toInt() == 0
             && opened->checked(), text(amounts).left(300) + text(dates).left(300) + text(mended).left(600));

        const auto rest = [&]() { return waitUntil([&]() { return opened->idle(); }, 60); };
        {
            // the assistant loads: uncommitted, seen in the window's session only, ended by the user
            const toAssistantTool *loadTool = toAssistantTools::find("import_load");
            const QJsonObject loadedNow = tool("import_load", QJsonObject());
            rest();
            const bool heldNow = opened->hasTransaction() && otherSession(count) == "0";
            const QJsonObject seen = tool("import_loaded_rows", QJsonObject { { "max_rows", 2 } });
            rest();
            const QJsonObject again = tool("import_load", QJsonObject());
            QTimer::singleShot(300, this, []()
            {
                if (QMessageBox *box = qobject_cast<QMessageBox*>(toQuestion::open()))
                    for (QAbstractButton *b : box->buttons())
                        if (box->objectName() == "importEndQuestion" && box->buttonRole(b) == QMessageBox::AcceptRole)
                            b->click();
            });
            opened->rollback();
            rest();
            const QJsonObject none = tool("import_loaded_rows", QJsonObject());
            step("Assistant, import: import_load loads the rows without committing, import_loaded_rows shows them as the window's session sees them, "
                 "and ending them stays the user's",
                 loadTool && loadTool->effect == toAssistantTool::Changes
                 && loadedNow.value("rows_loaded").toInt() == 4 && loadedNow.value("committed").toBool() == false && !loadedNow.contains("error")
                 && heldNow && seen.value("rows_in_the_table_as_this_session_sees_it").toInt() == 4 && seen.value("first_rows").toArray().size() == 2
                 && seen.value("columns").toArray().size() >= 4 && again.contains("error")
                 && !opened->hasTransaction() && otherSession(count) == "0" && none.contains("error"),
                 QString("load: %1 | held %2 | seen: %3 | a second load: %4 | after the rollback: %5").arg(text(loadedNow).left(300)).arg(heldNow)
                 .arg(text(seen).left(300), text(again).left(160), text(none).left(120)));
            opened->check();
            rest();
        }
        // the user loads without committing, looks, rolls back; then loads and commits
        QComboBox *commitCombo = opened->findChild<QComboBox*>("importCommit");
        commitCombo->setCurrentIndex(2);
        emit commitCombo->activated(2);
        rest();
        opened->load();
        rest();
        const bool held = opened->hasTransaction() && otherSession(count) == "0";
        const QJsonObject meanwhile = tool("import_set_target", QJsonObject { { "table", "orders" }, { "into", table } });
        const QJsonObject copyEarly = tool("import_save_copy", QJsonObject());
        // Rollback asks first: answered as the user would
        QTimer::singleShot(300, this, []()
        {
            if (QMessageBox *box = qobject_cast<QMessageBox*>(toQuestion::open()))
                for (QAbstractButton *b : box->buttons())
                    if (box->objectName() == "importEndQuestion" && box->buttonRole(b) == QMessageBox::AcceptRole)
                        b->click();
        });
        opened->rollback();
        rest();
        const bool undone = !opened->hasTransaction() && otherSession(count) == "0";
        commitCombo->setCurrentIndex(0);
        emit commitCombo->activated(0);
        rest();
        opened->check();
        rest();
        opened->load();
        rest();
        const QString idName = m_pg ? "id" : "ID", amountName = m_pg ? "amount" : "AMOUNT", nameName = m_pg ? "name" : "NAME";
        const QString negative = otherSession(QString("select %1 from %2 where %3 = 9003").arg(amountName, table, idName));
        const QString day = otherSession(QString("select count(*) from %1 where %2 = 9002 and %3 = %4").arg(table, idName, m_pg ? "hired" : "HIRED",
                                         m_oracle ? "date '2026-01-15'" : "'2026-01-15'"));
        const QString spaced = otherSession(QString("select %1 from %2 where %3 = 9002").arg(nameName, table, idName));
        step("Assistant, import: the user loads the work copy without committing, rolls it back, then loads and commits; the values are the mended ones",
             held && meanwhile.contains("error") && undone && otherSession(count) == "4" && negative.toDouble() == -50.0 && day == "1" && spaced == "Acme ",
             QString("held %1, a tool while rows wait: %2, undone %3, rows %4, amount %5, day %6, name [%7] | %8").arg(held).arg(text(meanwhile)).arg(undone)
             .arg(otherSession(count), negative, day, spaced, opened->findChild<QLabel*>("importStatus")->text()));
        {
            // The file that was loaded, for the user to keep: the rows as
            // they went into the table (the mended ones), beside the
            // original, which stays as it is. The user names the file in
            // TOra's dialog (the test does, in its place); the tool answers
            // with the file and a link to it.
            qputenv("TORA_TEST_SAVE_COPY_AS", "default");
            const QJsonObject copied = tool("import_save_copy", QJsonObject());
            qunsetenv("TORA_TEST_SAVE_COPY_AS");
            const QString cleaned = project.filePath("monthly/orders_cleaned.csv");
            QFile copyFile(cleaned), originalFile(original);
            const QString copyText = copyFile.open(QIODevice::ReadOnly) ? QString::fromUtf8(copyFile.readAll()) : QString("(not written)");
            const QStringList copyLines = copyText.split('\n', Qt::SkipEmptyParts);
            const toAssistantTool *copyTool = toAssistantTools::find("import_save_copy");
            step("Assistant, import: asked for the file that was loaded, the tool has the user save the cleaned copy and answers with a link to it; "
                 "rows that wait for a commit have none",
                 copyEarly.contains("error") && text(copyEarly).contains("not committed")
                 && copyTool && copyTool->effect == toAssistantTool::Writes
                 && QFileInfo(copied.value("file").toString()).canonicalFilePath() == QFileInfo(cleaned).canonicalFilePath()
                 && copied.value("link").toString() == QUrl::fromLocalFile(copied.value("file").toString()).toString()
                 && copied.value("rows").toInt() == 4 && copyLines.size() == 5 && copyLines.value(0) == "Hired,Name,Amount,Id"
                 && copyText.contains("9003") && copyText.contains("-50") && !copyText.contains("Subtotal") && !copyText.contains("Monthly orders")
                 && originalFile.open(QIODevice::ReadOnly) && originalFile.readAll() == bytes,
                 QString("before the commit: %1 | after: %2 | the copy: %3").arg(text(copyEarly).left(120), text(copied).left(300), QString(copyText).replace('\n', " / ").left(260)));
        }
        {
            // named by the assistant, inside the project: no dialog; a file that is there is the user's to replace
            const QJsonObject named = tool("import_save_copy", QJsonObject { { "path", "monthly/kept/orders_named.csv" } });
            const QJsonObject outside = tool("import_save_copy", QJsonObject { { "path", "../orders_out.csv" } });
            QFile namedFile(project.filePath("monthly/kept/orders_named.csv"));
            const QByteArray first = namedFile.open(QIODevice::ReadOnly) ? namedFile.readAll() : QByteArray();
            namedFile.close();
            bool asked = false;
            m_answersOwn = true;
            QTimer::singleShot(400, this, [&asked]()
            {
                if (QMessageBox *box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget()))
                    if (box->objectName() == "importCopyReplaceQuestion")
                    {
                        asked = box->property("assistantGate").toBool();
                        box->button(QMessageBox::Cancel)->click();
                    }
            });
            const QJsonObject second = tool("import_save_copy", QJsonObject { { "path", "monthly/kept/orders_named.csv" } });
            m_answersOwn = false;
            step("Assistant, import: the cleaned copy goes to a file of the project the assistant names, and replacing one asks the user",
                 named.value("rows").toInt() == 4 && first.count('\n') == 5 && outside.contains("error") && asked && second.contains("error"),
                 QString("named: %1 | outside: %2 | lines %3 | asked %4 | second: %5").arg(text(named).left(200), text(outside).left(120))
                 .arg(first.count('\n')).arg(asked).arg(text(second).left(160)));
        }
        runAll(QStringList() << "delete from " + table);

        const QJsonObject saved = tool("import_save", QJsonObject { { "name", "orders monthly" } });
        const QJsonObject over = tool("import_save", QJsonObject { { "name", "../away" } });
        QFile unchanged(original);
        step("Assistant, import: the recipe is saved beside the files, and the original is as it was",
             QFile::exists(project.filePath("monthly/orders monthly.tora-recipe.json")) && over.contains("error")
             && unchanged.open(QIODevice::ReadOnly) && unchanged.readAll() == bytes, text(saved) + text(over));
        unchanged.close();
        {
            // where the window loads the work copy to is kept with the steps
            QFile recipe(project.filePath("monthly/orders monthly.tora-recipe.json"));
            const QJsonObject kept = recipe.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(recipe.readAll()).object() : QJsonObject();
            const QJsonObject load = kept.value("load").toArray().at(0).toObject();
            step("Assistant, import: the saved recipe holds the table the work copy goes to, with the columns as mapped, and which TOra wrote it",
                 load.value("from").toString() == "orders" && load.value("table").toObject().value("name").toString().compare(table, Qt::CaseInsensitive) == 0
                 && load.value("mode").toString() == "insert" && load.value("columns").toObject().size() >= 3 && saved.contains("load_saved")
                 && load.value("options").toObject().value("commit").toString() == "end"
                 && kept.value("sources").toArray().at(0).toObject().value("csv").toObject().value("line_ends").toString() == "lf"
                 && kept.value("sources").toArray().at(0).toObject().value("csv").toObject().value("byte_order_mark").toString() == "no"
                 && kept.value("written_by").toString().contains(QString::fromLatin1(TORAVERSION).section('-', 0, 0)) && kept.value("written_by").toString().size() > 5,
                 text(load) + " written by " + kept.value("written_by").toString() + text(kept.value("sources").toArray().at(0).toObject().value("csv").toObject()));
        }

        // the administrator's policy: no values of the files for the assistant
        {
            QTemporaryDir folder;
            QFile policy(folder.filePath("policy.conf"));
            if (policy.open(QIODevice::WriteOnly))
                policy.write("DisableAssistantRowData=true\n");
            policy.close();
            toPolicy::readFromForTests(policy.fileName());
            const QString shapes = text(tool("import_profile", QJsonObject { { "table", "orders" } }));
            const QJsonObject refused = tool("import_query", QJsonObject { { "sql", "select c2 from w_orders" } });
            // what a step measured, what waits and what was applied: the same holds for them
            const QString cased = text(tool("import_test_step", QJsonObject { { "op", "change_case" }, { "on", "orders" },
                { "keys", QJsonObject { { "columns", QJsonArray { "c2" } }, { "to", "upper" } } } }));
            const QString replaced = text(tool("import_test_step", QJsonObject { { "op", "replace_pattern" }, { "on", "orders" },
                { "keys", QJsonObject { { "column", "c2" }, { "pattern", "c" }, { "with", "k" } } } }));
            const QString waiting = text(tool("import_pending", QJsonObject()));
            const auto bare = [](const QString &told)
            {
                return !told.contains("Acme", Qt::CaseInsensitive) && !told.contains("Akme", Qt::CaseInsensitive) && !told.contains("Bolt", Qt::CaseInsensitive)
                       && !told.contains("2026-") && !told.contains("Subtotal");
            };
            toPolicy::readFromForTests(QString());
            step("Assistant, import: with DisableAssistantRowData the tools give shapes and counts, no value of the file",
                 !shapes.contains("Acme") && !shapes.contains("Bolt") && shapes.contains("\"shapes\"") && refused.contains("error"), shapes.left(600) + text(refused));
            step("Assistant, import: with DisableAssistantRowData a step's test and the list of steps give shapes and counts as well",
                 bare(cased) && cased.contains("\"samples\"") && cased.contains("AAAA") && bare(replaced) && replaced.contains("\"pairs\"")
                 && bare(waiting) && waiting.contains("\"evidence\""),
                 "test: " + cased.left(500) + " | pattern: " + replaced.left(400) + " | pending: " + waiting.left(900));
        }

        {
            // the window shows a file by the block of rows the import reads it by
            opened->setFile(original);
            rest();
            opened->followBlock(original, 2, 4, 9);
            rest();
            QSpinBox *header = opened->findChild<QSpinBox*>("importHeaderRow"), *first = opened->findChild<QSpinBox*>("importFirstRow"),
                     *last = opened->findChild<QSpinBox*>("importLastRow");
            step("Assistant, import: the window follows the block of rows the import reads the file by",
                 header && first && last && header->value() == 2 && first->value() == 4 && last->value() == 9
                 && opened->findChild<QLabel*>("importFileNote")->text().contains("Headings in row 2"),
                 QString("%1 %2 %3: %4").arg(header ? header->value() : -1).arg(first ? first->value() : -1).arg(last ? last->value() : -1)
                 .arg(opened->findChild<QLabel*>("importFileNote")->text()));
        }
        delete session;
        toWorkSpaceSingle::Instance().closeToolWidget(opened);
        wait(300);
        toAssistantPermissions::setProjectFolder(projectBefore);
    }
    step("Assisted import: closing the window leaves no scratch database",
         QDir(toImportAssist::scratchFolder()).entryList(QStringList() << "import-*.sqlite", QDir::Files).isEmpty());
    drop();
    importNumbersTest();
    importUndecidedTest();
    importFormulaTest();
    importWriterTest();
    importDeadlockTest();
    importSeveralTest();
    importModeTest();
    importTypesTest();
    importSourceChangedTest();
    importFileMendedTest();
    importTableChangedTest();
}

// A lone 0 in front of the sign is a decimal, through the window: files of
// amounts in both ways of writing, with values like 0,125 among them
void toSmokeTest::importNumbersTest()
{
    m_doing = "Import window: numbers";
    const QString table = m_pg ? "tora_import_num" : "TORA_IMPORT_NUM";
    otherSession("drop table " + table);
    const QString made = otherSession(m_oracle ? "create table " + table + " (ID number(6) primary key, AMOUNT number(12,3))"
                                      : m_pg ? "create table " + table + " (id integer primary key, amount numeric(12,3))"
                                             : "create table " + table + " (ID int primary key, AMOUNT decimal(12,3))");
    if (made.startsWith("error"))
    {
        step("Import window, numbers: the test's table", false, made);
        return;
    }
    QTemporaryDir folder;
    const auto write = [&](const QString &name, const QStringList &amounts)
    {
        QString content = "ID,AMOUNT\n";
        for (int i = 0; i < amounts.size(); ++i)
            content += QString("%1,\"%2\"\n").arg(i + 1).arg(amounts.at(i));
        QFile file(folder.filePath(name));
        if (!file.open(QIODevice::WriteOnly))
            step("Import window, numbers: the test file is written", false, file.errorString());
        file.write(content.toUtf8());
        return file.fileName();
    };
    toImportData *window = nullptr;
    for (toTool *tool : ToolsRegistrySing::Instance())
        if (tool->menuItem() && QString::fromLatin1(tool->menuItem()) == "Import Table Data" && tool->canHandle(*m_connection))
            window = qobject_cast<toImportData*>(tool->createWindow());
    if (!window)
    {
        step("Import window, numbers: the window opens", false);
        otherSession("drop table " + table);
        return;
    }
    const auto settle = [&]() { return waitUntil([&]() { return window->idle(); }, 60); };
    const auto pick = [&](const char *name, int index)
    {
        QComboBox *combo = window->findChild<QComboBox*>(name);
        combo->setCurrentIndex(index);
        emit combo->activated(index);
    };
    QPushButton *loadButton = window->findChild<QPushButton*>("importLoadButton");
    QLabel *status = window->findChild<QLabel*>("importStatus");
    // the amounts as the table holds them after the load, smallest first
    const QString holds = m_oracle ? "select listagg(rtrim(to_char(AMOUNT, 'FM999999990.999', 'nls_numeric_characters=''.,'''), '.'), ' ') within group (order by AMOUNT) from "
                                     "(select distinct AMOUNT from " + table + ")"
                          : m_pg ? "select string_agg(a, ' ' order by amount) from (select distinct trim(trailing '.' from trim(trailing '0' from amount::text)) a, amount "
                                   "from " + table + ") d"
                                 : "select group_concat(a order by n separator ' ') from (select distinct AMOUNT n, trim(trailing '.' from trim(trailing '0' from AMOUNT)) a from "
                                   + table + ") d";
    const QString count = "select count(*) from " + table;
    QStringList wrong, did;
    window->setTable(table);
    // One file: what the check says of it with no control touched, and what
    // the table holds after Load (with "good rows only" where rows fail).
    // format: the file has values written both ways, so Load waits for this
    // format to be chosen, and the check that follows refuses the others.
    const auto file = [&](const QString &what, const QStringList &amounts, int failing, const QString &expected, int rows, const QString &format = QString())
    {
        otherChange("delete from " + table);
        pick("importLoad", 0);
        window->setFile(write(QString("numbers%1.csv").arg(did.size() + wrong.size()), amounts));
        bool settled = settle();
        const QString said = status->text();
        bool held = failing == 0 ? loadButton->isEnabled() && said.contains("all good") : !loadButton->isEnabled() && !said.contains("all good");
        if (!format.isEmpty())
        {
            // "good rows only" does not get past the question
            pick("importLoad", 1);
            settled = settle() && settled;
            held = held && !loadButton->isEnabled() && said.contains("a point as the decimal sign");
            pick("importLoad", 0);
            QComboBox *combo = window->findChild<QComboBox*>("importFormat1");
            const int index = combo ? combo->findText(format) : -1;
            if (index >= 0)
            {
                combo->setCurrentIndex(index);
                emit combo->activated(index);
            }
            settled = index >= 0 && settle() && settled;
            held = held && !loadButton->isEnabled();
        }
        const int failed = int(window->checkResult().failingRows);
        if (failing > 0)
            pick("importLoad", 1);
        loadButton->click();
        const bool loaded = settle();
        const QString got = otherSession(holds), counted = otherSession(count);
        if (!settled || !loaded || failed != failing || !held || got != expected || counted != QString::number(rows))
            wrong << QString("%1: %2 failing rows (expected %3); before Load the window said \"%4\" and Load was %5; the table holds %6 rows [%7] (expected %8 rows [%9]); %10")
                     .arg(what).arg(failed).arg(failing).arg(said.left(90), loadButton->isEnabled() ? "on" : "off", counted, got).arg(rows).arg(expected, status->text().left(90));
        else
            did << QString("%1: %2 refused, [%3]").arg(what).arg(failing).arg(got.left(40));
    };
    QStringList us, german;
    for (int i = 0; i < 1500; ++i)
    {
        us << "1,234.50";
        german << "1.234,56";
    }
    file("1,500 amounts like 1,234.50, then 0,125 0,500 0,750 and -0,125", us + QStringList { "0,125", "0,500", "0,750", "-0,125" }, 4, "1234.5", 1500, "1,234.56");
    file("1,500 amounts like 1.234,56, then 0.125 0.500 and 0.750", german + QStringList { "0.125", "0.500", "0.750" }, 3, "1234.56", 1500, "1.234,56");
    file("only 0,125 0,250 and 12,500", { "0,125", "0,250", "12,500" }, 0, "0.125 0.25 12.5", 3);
    file("only 0.125 0.250 and 12.500", { "0.125", "0.250", "12.500" }, 0, "0.125 0.25 12.5", 3);
    file("1.234,56 0.125 2.345,67 and 0.500", { "1.234,56", "0.125", "2.345,67", "0.500" }, 2, "1234.56 2345.67", 2, "1.234,56");
    // next door: thousands that are thousands, and a 0 that stands alone
    file("1,234.50 10,500 100,000 0 and 0.5", { "1,234.50", "10,500", "100,000", "0", "0.5" }, 0, "0 0.5 1234.5 10500 100000", 5);
    file("1.234,50 10.500 100.000 0 and 0,5", { "1.234,50", "10.500", "100.000", "0", "0,5" }, 0, "0 0.5 1234.5 10500 100000", 5);
    step("Import window: a lone 0 before the sign is a decimal: 0,125 among amounts like 1,234.50 holds Load until the format is chosen, is then refused and never loaded as 125; "
         "a file of such values alone is read as decimals",
         wrong.isEmpty(), wrong.isEmpty() ? did.join("; ") : wrong.join(" | "));
    toWorkSpaceSingle::Instance().closeToolWidget(window);
    wait(300);
    otherSession("drop table " + table);
}

// A column whose values two formats read alike, "03/04/2026" or "1,234":
// nothing is loaded on TOra's guess. Load waits until the user has chosen
// the format in the mapping, and what is chosen is what is loaded.
void toSmokeTest::importUndecidedTest()
{
    m_doing = "Import window: undecided formats";
    const QString table = m_pg ? "tora_import_two" : "TORA_IMPORT_TWO";
    otherSession("drop table " + table);
    const QString made = otherSession(m_oracle ? "create table " + table + " (ID number(6) primary key, AMOUNT number(12,3), DAY date)"
                                      : m_pg ? "create table " + table + " (id integer primary key, amount numeric(12,3), day date)"
                                             : "create table " + table + " (ID int primary key, AMOUNT decimal(12,3), DAY date)");
    if (made.startsWith("error"))
    {
        step("Import window, undecided formats: the test's table", false, made);
        return;
    }
    QTemporaryDir folder;
    int files = 0;
    const auto write = [&](const QStringList &amounts, const QStringList &days)
    {
        QString content = "ID,AMOUNT,DAY\n";
        for (int i = 0; i < amounts.size(); ++i)
            content += QString("%1,\"%2\",\"%3\"\n").arg(i + 1).arg(amounts.at(i), days.at(i));
        QFile file(folder.filePath(QString("two%1.csv").arg(++files)));
        if (!file.open(QIODevice::WriteOnly))
            step("Import window, undecided formats: the test file is written", false, file.errorString());
        file.write(content.toUtf8());
        return file.fileName();
    };
    toImportData *window = nullptr;
    for (toTool *tool : ToolsRegistrySing::Instance())
        if (tool->menuItem() && QString::fromLatin1(tool->menuItem()) == "Import Table Data" && tool->canHandle(*m_connection))
            window = qobject_cast<toImportData*>(tool->createWindow());
    if (!window)
    {
        step("Import window, undecided formats: the window opens", false);
        otherSession("drop table " + table);
        return;
    }
    const auto settle = [&]() { return waitUntil([&]() { return window->idle(); }, 60); };
    QPushButton *loadButton = window->findChild<QPushButton*>("importLoadButton");
    QLabel *status = window->findChild<QLabel*>("importStatus");
    // the format list of a table column, chosen from as the user does
    const auto choose = [&](int row, const QString &text)
    {
        QComboBox *combo = window->findChild<QComboBox*>(QString("importFormat%1").arg(row));
        const int index = combo ? combo->findText(text) : -1;
        if (index < 0)
            return false;
        combo->setCurrentIndex(index);
        emit combo->activated(index);
        return settle();
    };
    // what the table holds, by ID
    const QString holds = m_oracle ? "select listagg(rtrim(to_char(AMOUNT, 'FM999999990.999', 'nls_numeric_characters=''.,'''), '.') || ' ' || to_char(DAY, 'YYYY-MM-DD'), ', ') "
                                     "within group (order by ID) from " + table
                          : m_pg ? "select string_agg(trim(trailing '.' from trim(trailing '0' from amount::text)) || ' ' || to_char(day, 'YYYY-MM-DD'), ', ' order by id) from " + table
                                 : "select group_concat(concat(trim(trailing '.' from trim(trailing '0' from AMOUNT)), ' ', date_format(DAY, '%Y-%m-%d')) order by ID separator ', ') from "
                                   + table;
    QStringList wrong, did;
    window->setTable(table);
    // One file. waits: the words the window must say while Load is off, per
    // undecided column. Then each choice in turn: Load comes on with the
    // last one, and the table holds what was chosen.
    struct Choice
    {
        int row;
        QString text;
    };
    const auto file = [&](const QString &what, const QStringList &amounts, const QStringList &days, const QStringList &waits,
                          const QList<Choice> &choices, const QString &expected)
    {
        otherChange("delete from " + table);
        window->setFile(write(amounts, days));
        bool good = settle();
        const QString said = status->text();
        QStringList seen;
        seen << QString("Load %1, \"%2\"").arg(loadButton->isEnabled() ? "on" : "off", said.left(150));
        if (waits.isEmpty())
            good = good && loadButton->isEnabled() && said.contains("all good");
        else
        {
            good = good && !loadButton->isEnabled() && !said.contains("all good");
            for (const QString &w : waits)
                good = good && said.contains(w);
            // pressed all the same: nothing is loaded
            loadButton->click();
            good = good && settle() && otherSession("select count(*) from " + table) == "0";
        }
        for (int i = 0; i < choices.size(); ++i)
        {
            good = choose(choices.at(i).row, choices.at(i).text) && good;
            const bool last = i + 1 == choices.size();
            seen << QString("%1 chosen: Load %2").arg(choices.at(i).text, loadButton->isEnabled() ? "on" : "off");
            good = good && loadButton->isEnabled() == last;
        }
        loadButton->click();
        good = settle() && good;
        const QString got = otherSession(holds);
        seen << QString("the table holds [%1]").arg(got);
        if (!good || got != expected)
            wrong << QString("%1: %2 (expected [%3]); %4").arg(what, seen.join("; "), expected, status->text().left(120));
        else
            did << QString("%1: %2").arg(what, seen.join("; "));
    };
    const QString dates = "day first and month first both read these dates", numbers = "may be a thousand or a decimal";
    // the columns as the window names them
    const QString day = m_pg ? "day: " : "DAY: ", amount = m_pg ? "amount: " : "AMOUNT: ";
    file("dates 03/04/2026 and 05/06/2026, the format shown confirmed", { "1", "2" }, { "03/04/2026", "05/06/2026" }, { day, dates },
         { { 2, "DD/MM/YYYY" } }, "1 2026-04-03, 2 2026-06-05");
    file("the same dates, month first chosen", { "1", "2" }, { "03/04/2026", "05/06/2026" }, { day, dates },
         { { 2, "MM/DD/YYYY" } }, "1 2026-03-04, 2 2026-05-06");
    file("amounts 1,234 and 2,500, the format shown confirmed", { "1,234", "2,500" }, { "2026-01-31", "2026-02-28" }, { amount, numbers },
         { { 1, "1,234.56" } }, "1234 2026-01-31, 2500 2026-02-28");
    file("the same amounts, the comma chosen as the decimal sign", { "1,234", "2,500" }, { "2026-01-31", "2026-02-28" }, { amount, numbers },
         { { 1, "1234,56" } }, "1.234 2026-01-31, 2.5 2026-02-28");
    file("both undecided in one file: one choice is not enough", { "1.234", "2.500" }, { "03/04/2026", "05/06/2026" }, { amount, numbers, day, dates },
         { { 1, "1.234,56" }, { 2, "MM/DD/YYYY" } }, "1234 2026-03-04, 2500 2026-05-06");
    // next door: values that settle it are loaded with no control touched
    file("a day over 12 among the dates", { "1", "2" }, { "03/04/2026", "13/04/2026" }, {}, {}, "1 2026-04-03, 2 2026-04-13");
    file("an amount with two digits behind the comma among them", { "1,234", "2,50" }, { "2026-01-31", "2026-02-28" }, {}, {}, "1.234 2026-01-31, 2.5 2026-02-28");
    file("amounts without a sign and dates as YYYY-MM-DD", { "1234", "2500" }, { "2026-01-31", "2026-02-28" }, {}, {}, "1234 2026-01-31, 2500 2026-02-28");
    step("Import window: a date or number format that two readings fit holds Load until it is chosen in the mapping, and what is chosen is loaded",
         wrong.isEmpty(), wrong.isEmpty() ? did.join(" | ") : wrong.join(" | "));

    // The whole file says what the format is, not its first rows: 1,500
    // rows first, the rows that matter behind them. plain: what the first
    // rows hold, taken in turn. failing: the rows the check must refuse once
    // the format stands; the others are then loaded as "good rows only".
    // counted: conditions, and how many rows of the table meet each.
    wrong.clear();
    did.clear();
    QComboBox *loadMode = window->findChild<QComboBox*>("importLoad");
    const auto mode = [&](int index)
    {
        loadMode->setCurrentIndex(index);
        emit loadMode->activated(index);
        return settle();
    };
    const auto shown = [&](int row)
    {
        const QComboBox *combo = window->findChild<QComboBox*>(QString("importFormat%1").arg(row));
        return combo ? combo->currentText() : QString("?");
    };
    struct Whole
    {
        QString what;
        QStringList plainAmounts, plainDays, lastAmounts, lastDays, waits;
        QList<Choice> choices;
        int failing;
        QString amountFormat, dayFormat;
        QStringList counted;
        QString expected;
    };
    const auto whole = [&](const Whole &w)
    {
        otherChange("delete from " + table);
        bool good = loadMode && mode(0);
        QStringList amounts, days;
        for (int i = 0; i < 1500; ++i)
        {
            amounts << w.plainAmounts.at(i % w.plainAmounts.size());
            days << w.plainDays.at(i % w.plainDays.size());
        }
        amounts << w.lastAmounts;
        days << w.lastDays;
        window->setFile(write(amounts, days));
        good = settle() && good;
        const QString said = status->text();
        QStringList seen;
        seen << QString("Load %1, \"%2\"").arg(loadButton->isEnabled() ? "on" : "off", said.left(170));
        if (w.waits.isEmpty() && w.choices.isEmpty() && w.failing > 0)
            // nothing is asked: the rows that fail hold Load, as failing rows do
            good = good && !loadButton->isEnabled() && !said.contains("all good") && !said.contains("format is chosen");
        else if (w.waits.isEmpty())
            good = good && loadButton->isEnabled() && said.contains("all good");
        else
        {
            good = good && !loadButton->isEnabled() && !said.contains("all good") && said.contains("format is chosen");
            for (const QString &wait : w.waits)
                good = good && said.contains(wait);
            // pressed all the same, and with "good rows only" too: nothing is loaded
            loadButton->click();
            good = good && settle() && mode(1) && !loadButton->isEnabled();
            loadButton->click();
            good = good && settle() && mode(0) && otherSession("select count(*) from " + table) == "0";
        }
        for (const Choice &c : w.choices)
            good = choose(c.row, c.text) && good;
        // the format stands: it is the one shown, and it stays so after the check that followed
        const int failed = int(window->checkResult().failingRows);
        seen << QString("formats %1 and %2, %3 rows fail, Load %4").arg(shown(1), shown(2)).arg(failed).arg(loadButton->isEnabled() ? "on" : "off");
        good = good && failed == w.failing && loadButton->isEnabled() == (w.failing == 0) && shown(1) == w.amountFormat && shown(2) == w.dayFormat;
        if (w.failing > 0)
            good = mode(1) && loadButton->isEnabled() && good;
        loadButton->click();
        good = settle() && good;
        QStringList got;
        got << otherSession("select count(*) from " + table);
        for (const QString &condition : w.counted)
            got << otherSession("select count(*) from " + table + " where " + condition);
        seen << QString("the table holds [%1]").arg(got.join(' '));
        if (!good || got.join(' ') != w.expected)
            wrong << QString("%1: %2 (expected %3 failing rows, formats %4 and %5, [%6]); %7")
                     .arg(w.what, seen.join("; ")).arg(w.failing).arg(w.amountFormat, w.dayFormat, w.expected, status->text().left(120));
        else
            did << QString("%1: %2").arg(w.what, seen.join("; "));
    };
    const QStringList below = { "100", "250", "899" }, iso = { "2026-01-31" }, either = { "01/02/2026", "03/04/2026", "05/06/2026" };
    const QString is = m_pg ? "amount = " : "AMOUNT = ", on = m_pg ? "day = date '" : "DAY = date '";
    const QString noDate = "no format reads every date";
    whole({ "1,500 amounts below a thousand, then 1.234, 12.500 and 3.000", below, iso, { "1.234", "12.500", "3.000" }, { "2026-02-28", "2026-02-28", "2026-02-28" },
            { amount, numbers, "1.234" }, { { 1, "1.234,56" } }, 0, "1.234,56", "YYYY-MM-DD", { is + "1234", is + "12500", is + "3000", is + "1.234" }, "1503 1 1 1 0" });
    whole({ "the same, the decimal point chosen", below, iso, { "1.234", "12.500", "3.000" }, { "2026-02-28", "2026-02-28", "2026-02-28" },
            { amount, numbers, "1.234" }, { { 1, "1234.56" } }, 0, "1234.56", "YYYY-MM-DD", { is + "1234", is + "1.234", is + "12.5", is + "3" }, "1503 0 1 1 1" });
    whole({ "whole amounts with points, one negative with its minus behind", below, iso, { "1.234", "12.500", "3.000-", "250" },
            { "2026-02-28", "2026-02-28", "2026-02-28", "2026-02-28" },
            { amount, numbers }, { { 1, "1.234,56" } }, 0, "1.234,56", "YYYY-MM-DD", { is + "1234", is + "12500", is + "-3000", is + "-3" }, "1504 1 1 1 0" });
    whole({ "the same with the negative in brackets", below, iso, { "1.234", "12.500", "(3.000)", "250" }, { "2026-02-28", "2026-02-28", "2026-02-28", "2026-02-28" },
            { amount, numbers }, { { 1, "1.234,56" } }, 0, "1.234,56", "YYYY-MM-DD", { is + "1234", is + "12500", is + "-3000", is + "-3" }, "1504 1 1 1 0" });
    whole({ "and with the minus in front", below, iso, { "1.234", "-3.000" }, { "2026-02-28", "2026-02-28" },
            { amount, numbers }, { { 1, "1.234,56" } }, 0, "1.234,56", "YYYY-MM-DD", { is + "1234", is + "-3000", is + "-3" }, "1502 1 1 0" });
    whole({ "one that is no number among them, n.a.", below, iso, { "1.234", "12.500", "n.a." }, { "2026-02-28", "2026-02-28", "2026-02-28" },
            { amount, numbers, "1.234" }, { { 1, "1.234,56" } }, 1, "1.234,56", "YYYY-MM-DD", { is + "1234", is + "12500", is + "1.234" }, "1502 1 1 0" });
    whole({ "one value written each way, 1.234,5 and 1,234.5", below, iso, { "1.234,5", "1,234.5" }, { "2026-02-28", "2026-02-28" },
            { amount, "a point as the decimal sign", "1.234,5", "1,234.5" }, { { 1, "1,234.56" } }, 1, "1,234.56", "YYYY-MM-DD", { is + "1234.5" }, "1501 1" });
    // next door: a value anywhere in the file that only one reading takes settles it, and nothing is asked
    whole({ "1.234.567 in the last row", below, iso, { "1.234", "12.500", "3.000", "1.234.567" }, { "2026-02-28", "2026-02-28", "2026-02-28", "2026-02-28" },
            {}, {}, 0, "1.234,56", "YYYY-MM-DD", { is + "1234", is + "12500", is + "3000", is + "1234567", is + "1.234" }, "1504 1 1 1 1 0" });
    whole({ "1,234,567.5 in the last row", below, iso, { "1,234", "2,500", "1,234,567.5" }, { "2026-02-28", "2026-02-28", "2026-02-28" },
            {}, {}, 0, "1,234.56", "YYYY-MM-DD", { is + "1234", is + "2500", is + "1234567.5", is + "1.234" }, "1503 1 1 1 0" });
    whole({ "amounts like 1,234 from the first row on and 2,50 in the last: the first rows' doubt is gone", { "1,234", "2,500" }, iso, { "2,50" }, { "2026-02-28" },
            {}, {}, 0, "1.234,56", "YYYY-MM-DD", { is + "1.234", is + "2.5", is + "1234" }, "1501 750 751 0" });
    // and a value no reading takes says nothing: where the others settle the format nothing is asked, and its row fails
    whole({ "amounts like 12.50 and one n.a.", below, iso, { "12.50", "n.a." }, { "2026-02-28", "2026-02-28" },
            {}, {}, 1, "1234.56", "YYYY-MM-DD", { is + "12.5" }, "1501 1" });
    whole({ "1.234.567 and one n.a.", below, iso, { "1.234", "1.234.567", "n.a." }, { "2026-02-28", "2026-02-28", "2026-02-28" },
            {}, {}, 1, "1.234,56", "YYYY-MM-DD", { is + "1234", is + "1234567" }, "1502 1 1" });
    // the user's choice stands against what the file says, in the check that follows it too
    whole({ "1.234.567 in the last row and the decimal point chosen all the same", below, iso, { "12.500", "1.234.567" }, { "2026-02-28", "2026-02-28" },
            {}, { { 1, "1234.56" } }, 1, "1234.56", "YYYY-MM-DD", { is + "12.5", is + "12500" }, "1501 1 0" });
    // dates
    whole({ "dates that read both ways and 13/04/2026 in the last row", below, either, { "5" }, { "13/04/2026" },
            {}, {}, 0, "1234.56", "DD/MM/YYYY", { on + "2026-04-13'", on + "2026-02-01'", on + "2026-01-02'" }, "1501 1 500 0" });
    whole({ "dates that read both ways and n/a in the last row", below, either, { "5" }, { "n/a" },
            { day, dates }, { { 2, "MM/DD/YYYY" } }, 1, "1234.56", "MM/DD/YYYY", { on + "2026-01-02'", on + "2026-02-01'" }, "1500 500 0" });
    whole({ "the same with 00/00/0000", below, either, { "5" }, { "00/00/0000" },
            { day, dates }, { { 2, "DD/MM/YYYY" } }, 1, "1234.56", "DD/MM/YYYY", { on + "2026-02-01'", on + "2026-01-02'" }, "1500 500 0" });
    whole({ "dates as YYYY-MM-DD and n/a in the last row: nothing is asked", below, iso, { "5" }, { "n/a" },
            {}, {}, 1, "1234.56", "YYYY-MM-DD", { on + "2026-01-31'" }, "1500 1500" });
    whole({ "13/04/2026 and n/a in the last rows: nothing is asked either", below, either, { "5", "5" }, { "13/04/2026", "n/a" },
            {}, {}, 1, "1234.56", "DD/MM/YYYY", { on + "2026-04-13'", on + "2026-02-01'" }, "1501 1 500" });
    whole({ "dates as YYYY-MM-DD and 13/04/2026 in the last row", below, iso, { "5" }, { "13/04/2026" },
            { day, noDate, "13/04/2026" }, { { 2, "YYYY-MM-DD" } }, 1, "1234.56", "YYYY-MM-DD", { on + "2026-01-31'" }, "1500 1500" });
    step("Import window: every row of the file says what a number or date format is, not the first rows: a value two readings fit or two values that fit "
         "different ones hold Load until the format is chosen, a value only one reading takes settles it, one that fits none fails its row and says nothing, "
         "and the user's choice stands",
         wrong.isEmpty(), wrong.isEmpty() ? did.join(" | ") : wrong.join(" | "));
    toWorkSpaceSingle::Instance().closeToolWidget(window);
    wait(300);
    otherSession("drop table " + table);
}

// A formula's stored result is taken only from a workbook that a program
// known to calculate its formulas wrote, by the name the workbook carries,
// and that is not marked for calculation. From any other, the cells of a
// formula fail the check, the 0 a library put there and a true result
// alike. The cells in the range of an array formula count as such cells.
void toSmokeTest::importWriterTest()
{
    m_doing = "Import window: who wrote the workbook";
    const QString table = m_pg ? "tora_import_writer" : "TORA_IMPORT_WRITER";
    otherSession("drop table " + table);
    const QString made = otherSession(m_oracle ? "create table " + table + " (ID number(6) primary key, AMOUNT number(12,3), TOTAL number(12,3))"
                                      : m_pg ? "create table " + table + " (id integer primary key, amount numeric(12,3), total numeric(12,3))"
                                             : "create table " + table + " (ID int primary key, AMOUNT decimal(12,3), TOTAL decimal(12,3))");
    if (made.startsWith("error"))
    {
        step("Import window, the workbook's writer: the test's table", false, made);
        return;
    }
    QTemporaryDir folder;
    int files = 0;
    // what the workbook says of its calculation, in place of the mark; empty: the mark, or nothing
    QByteArray calculation;
    // Rows of ID, AMOUNT and TOTAL = AMOUNT * 3. How TOTAL is written, a
    // letter a row: 'n' a number; 'r' a formula with its result; 'z' a
    // formula with a 0 in place of its result; 'a' an array formula for this
    // row and every row below, with its result; 'v' a result of the array
    // formula above, a plain number in the file; 'o' a 0 in place of that.
    // application: the writer the workbook names; a null one: no such part.
    const auto book = [&](const QByteArray &application, bool marked, const QByteArray &totals)
    {
        const QByteArray main = "http://schemas.openxmlformats.org/spreadsheetml/2006/main",
                         rel = "http://schemas.openxmlformats.org/officeDocument/2006/relationships",
                         package = "http://schemas.openxmlformats.org/package/2006/relationships";
        const QByteArray last = QByteArray::number(totals.size() + 1);
        QByteArray rows = "<row r=\"1\"><c r=\"A1\" t=\"inlineStr\"><is><t>ID</t></is></c><c r=\"B1\" t=\"inlineStr\"><is><t>AMOUNT</t></is></c>"
                          "<c r=\"C1\" t=\"inlineStr\"><is><t>TOTAL</t></is></c></row>";
        for (int i = 1; i <= totals.size(); ++i)
        {
            const QByteArray r = QByteArray::number(i + 1), value = QByteArray::number(30 * i);
            const char how = totals.at(i - 1);
            const QByteArray total = how == 'r' ? "<f>B" + r + "*3</f><v>" + value + "</v>"
                                     : how == 'z' ? "<f>B" + r + "*3</f><v>0</v>"
                                     : how == 'a' ? "<f t=\"array\" ref=\"C" + r + ":C" + last + "\">B" + r + ":B" + last + "*3</f><v>" + value + "</v>"
                                     : how == 'o' ? QByteArray("<v>0</v>")
                                                  : "<v>" + value + "</v>";
            rows += "<row r=\"" + r + "\"><c r=\"A" + r + "\"><v>" + QByteArray::number(i) + "</v></c><c r=\"B" + r + "\"><v>" + QByteArray::number(10 * i)
                    + "</v></c><c r=\"C" + r + "\">" + total + "</c></row>";
        }
        ZipMaker maker;
        maker.add("[Content_Types].xml", "<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\"/>");
        maker.add("_rels/.rels", "<Relationships xmlns=\"" + package + "\"><Relationship Id=\"rId1\" Type=\"" + rel + "/officeDocument\" Target=\"xl/workbook.xml\"/>"
                                 + (application.isNull() ? QByteArray() : "<Relationship Id=\"rId2\" Type=\"" + rel + "/extended-properties\" Target=\"docProps/app.xml\"/>")
                                 + "</Relationships>");
        if (!application.isNull())
            maker.add("docProps/app.xml", "<Properties xmlns=\"http://schemas.openxmlformats.org/officeDocument/2006/extended-properties\"><Application>" + application
                                          + "</Application></Properties>");
        maker.add("xl/workbook.xml", "<workbook xmlns=\"" + main + "\" xmlns:r=\"" + rel + "\"><sheets><sheet name=\"Totals\" sheetId=\"1\" r:id=\"rId1\"/></sheets>"
                                     + (!calculation.isEmpty() ? calculation : marked ? QByteArray("<calcPr fullCalcOnLoad=\"1\"/>") : QByteArray()) + "</workbook>");
        maker.add("xl/_rels/workbook.xml.rels", "<Relationships xmlns=\"" + package + "\"><Relationship Id=\"rId1\" Type=\"" + rel
                                                + "/worksheet\" Target=\"worksheets/sheet1.xml\"/></Relationships>");
        maker.add("xl/worksheets/sheet1.xml", "<worksheet xmlns=\"" + main + "\"><sheetData>" + rows + "</sheetData></worksheet>");
        QFile file(folder.filePath(QString("writer%1.xlsx").arg(++files)));
        if (!file.open(QIODevice::WriteOnly))
            return QString();
        file.write(maker.finish());
        return file.fileName();
    };
    toImportData *window = nullptr;
    for (toTool *tool : ToolsRegistrySing::Instance())
        if (tool->menuItem() && QString::fromLatin1(tool->menuItem()) == "Import Table Data" && tool->canHandle(*m_connection))
            window = qobject_cast<toImportData*>(tool->createWindow());
    if (!window)
    {
        step("Import window, the workbook's writer: the window opens", false);
        otherSession("drop table " + table);
        return;
    }
    const auto settle = [&]() { return waitUntil([&]() { return window->idle(); }, 60); };
    const auto pick = [&](const char *name, int index)
    {
        QComboBox *combo = window->findChild<QComboBox*>(name);
        combo->setCurrentIndex(index);
        emit combo->activated(index);
    };
    QPushButton *loadButton = window->findChild<QPushButton*>("importLoadButton");
    QLabel *status = window->findChild<QLabel*>("importStatus");
    QTableWidget *failures = window->findChild<QTableWidget*>("importFailures");
    const QString holds = m_pg ? "select string_agg(id || '=' || trim(trailing '.' from trim(trailing '0' from total::text)), ' ' order by id) from " + table
                          : m_oracle ? "select listagg(ID || '=' || rtrim(to_char(TOTAL, 'FM999999990.999', 'nls_numeric_characters=''.,'''), '.'), ' ') within group (order by ID) from " + table
                          : "select group_concat(concat(ID, '=', trim(trailing '.' from trim(trailing '0' from TOTAL))) order by ID separator ' ') from " + table;
    QStringList wrong, did;
    window->setTable(table);
    // failing: the rows the check must refuse, for the reason given; what
    // the table then holds after Load, with "good rows only" where rows fail
    const auto file = [&](const QString &what, const QByteArray &application, bool marked, const QByteArray &totals, int failing, const QString &why, const QString &expected)
    {
        otherChange("delete from " + table);
        pick("importLoad", 0);
        const QString path = book(application, marked, totals);
        window->setFile(path);
        const bool settled = settle();
        const QString said = status->text();
        const int failed = int(window->checkResult().failingRows);
        const QString reason = failures && failures->rowCount() > 0 && failures->item(0, 3) ? failures->item(0, 3)->text() : QString();
        const bool held = failing == 0 ? loadButton->isEnabled() && said.contains("all good")
                                       : !loadButton->isEnabled() && !said.contains("all good") && reason.contains(why);
        // pressed all the same: nothing is loaded while rows fail
        if (failing > 0)
        {
            loadButton->click();
            settle();
        }
        const QString before = failing > 0 ? otherSession(holds) : QString();
        if (failing > 0)
            pick("importLoad", 1);
        if (loadButton->isEnabled())
            loadButton->click();
        const bool loaded = settle();
        QString got = otherSession(holds);
        if (got == "(none)" || got.isEmpty())
            got = "nothing";
        if (path.isEmpty() || !settled || !loaded || failed != failing || !held || got != expected || (before != "(none)" && !before.isEmpty()))
            wrong << QString("%1: %2 failing rows (expected %3); before Load the window said \"%4\", Load was %5, the first failure reads \"%6\"; the table holds [%7] (expected [%8])")
                     .arg(what).arg(failed).arg(failing).arg(said.left(80), held ? "as expected" : "not as expected", reason.left(170), got, expected);
        else
            did << QString("%1: %2 refused, [%3]").arg(what).arg(failing).arg(got);
    };
    const QByteArray excel = "Microsoft Excel", office = "LibreOffice/26.8.4.1$Linux_X86_64 LibreOffice_project/680$Build-1", library = "Apache POI";
    const QString all = "1=30 2=60 3=90 4=120", unknown = "cannot be confirmed";
    file("formulas with their results, written by Microsoft Excel", excel, false, "rrrr", 0, QString(), all);
    file("the same written by LibreOffice", office, false, "rrrr", 0, QString(), all);
    file("formulas with a 0 in place of each result, written by a library and not marked", library, false, "zzzz", 4, unknown, "nothing");
    file("true results written by that library", library, false, "rrrr", 4, unknown, "nothing");
    file("a workbook that names no writer, two totals numbers and two formulas", QByteArray(), false, "rnrn", 2, unknown, "2=60 4=120");
    file("a writer whose name only starts like one that calculates", "Microsoft Excel Compatible / Openpyxl 3.1.5", false, "rrrr", 4, unknown, "nothing");
    // an array formula: only the first cell of its range holds the formula
    file("an array formula with a 0 in the rest of its range, in a workbook marked for calculation", excel, true, "aooo", 4, "not calculated", "nothing");
    file("an array formula with its results, written by Microsoft Excel", excel, false, "avvv", 0, QString(), all);
    file("the same written by the library", library, false, "avvv", 4, unknown, "nothing");
    file("an array formula from the second row on, written by the library: the row above it is read", library, false, "navv", 3, unknown, "1=30");
    // next door: cells without a formula are read whoever wrote the workbook
    file("numbers only, written by the library", library, false, "nnnn", 0, QString(), all);
    file("numbers only, no writer named, marked for calculation", QByteArray(), true, "nnnn", 0, QString(), all);
    step("Import window: a formula's result is loaded only from a workbook whose writer is known to calculate and that is not marked for calculation; from any other "
         "the cells of a formula and those in the range of an array formula fail the check and say why, and cells without a formula load",
         wrong.isEmpty(), wrong.isEmpty() ? did.join("; ") : wrong.join(" | "));

    // Results the workbook does not confirm are the user's to take: Load is
    // held, "Formula Results..." shows the first of them, and only the
    // answer that takes them lets them load, for that file alone.
    {
        QStringList off, went;
        QPushButton *formulas = window->findChild<QPushButton*>("importFormulas");
        QLabel *note = window->findChild<QLabel*>("importFailureNote");
        // the question, answered by its button; what it showed
        QString shown;
        const auto answerWith = [&](const QString &button)
        {
            shown.clear();
            const auto tries = std::make_shared<int>(0);
            const auto press = std::make_shared<std::function<void()>>();
            *press = [this, &shown, button, tries, press]()
            {
                for (QWidget *top : QApplication::topLevelWidgets())
                    if (QMessageBox *box = qobject_cast<QMessageBox*>(top); box && box->isVisible() && box->objectName() == "importFormulaQuestion")
                        for (QAbstractButton *each : box->buttons())
                            if (each->text().remove('&') == button && each->isEnabled())
                            {
                                shown = box->text() + " / " + box->informativeText();
                                if (qEnvironmentVariableIsSet("TORA_SMOKE_PICTURES"))
                                    box->grab().save(QString::fromLocal8Bit(qgetenv("TORA_SMOKE_PICTURES")) + "/import-formula-question.png");
                                each->click();
                                return;
                            }
                if (++*tries < 40)
                    QTimer::singleShot(250, this, *press);
            };
            QTimer::singleShot(250, this, *press);
        };
        const auto state = [&]()
        {
            return QString("%1 failing, Load %2, the button %3").arg(window->checkResult().failingRows).arg(loadButton->isEnabled() ? "free" : "held",
                                                                                                      formulas && formulas->isVisible() ? "shown" : "hidden");
        };
        const auto table4 = [&]()
        {
            QString got = otherSession(holds);
            return got == "(none)" || got.isEmpty() ? QString("nothing") : got;
        };
        const auto trial = [&](const QString &what, const QByteArray &application, const QByteArray &says, const QString &why)
        {
            otherChange("delete from " + table);
            pick("importLoad", 0);
            calculation = says;
            const QString path = book(application, false, "rrrr");
            calculation.clear();
            window->setFile(path);
            settle();
            const QString first = state();
            const QString reason = failures && failures->rowCount() > 0 && failures->item(0, 3) ? failures->item(0, 3)->text() : QString();
            const QString noteHeld = note ? note->text() : QString();
            if (qEnvironmentVariableIsSet("TORA_SMOKE_PICTURES"))
                window->grab().save(QString::fromLocal8Bit(qgetenv("TORA_SMOKE_PICTURES")) + "/import-formula-held.png");
            // not taken: as it was
            answerWith("Don't Take Them");
            if (formulas)
                formulas->click();
            settle();
            const QString declined = state(), asked = shown;
            loadButton->click();
            settle();
            const QString untouched = table4();
            // taken: checked again with the results as values, and loaded
            answerWith("Take the Values");
            if (formulas)
                formulas->click();
            waitUntil([&]() { return window->idle() && window->checked(); }, 60);
            const QString taken = state(), noteTaken = note ? note->text() : QString(), said = status->text();
            if (loadButton->isEnabled())
                loadButton->click();
            settle();
            const QString loaded = table4();
            // only what is not as expected is said
            QStringList not_;
            if (first != "4 failing, Load held, the button shown")
                not_ << "at first " + first;
            if (!reason.contains(why))
                not_ << QString("the failure reads \"%1\"").arg(reason.left(200));
            if (!noteHeld.contains("4 formula results are not confirmed"))
                not_ << QString("the note reads \"%1\"").arg(noteHeld.right(160));
            if (!asked.contains("4 formula results") || !asked.contains(why) || !asked.contains("C2 = 30") || !asked.contains("C5 = 120")
                    || !asked.contains("TOTAL", Qt::CaseInsensitive))
                not_ << QString("the question showed \"%1\"").arg(asked.simplified().left(400));
            if (declined != first || untouched != "nothing")
                not_ << QString("after \"Don't Take Them\" %1 and the table held [%2]").arg(declined, untouched);
            if (taken != "0 failing, Load free, the button hidden" || !noteTaken.contains("were taken as they stand") || !said.contains("all good"))
                not_ << QString("after \"Take the Values\" %1, the note \"%2\", the window said \"%3\"").arg(taken, noteTaken.right(120), said.left(80));
            if (loaded != all)
                not_ << QString("the table holds [%1]").arg(loaded);
            if (!not_.isEmpty())
                off << what + ": " + not_.join("; ");
            else
                went << what;
            return path;
        };
        trial("true results written by a library", library, QByteArray(), "not known to calculate");
        trial("a workbook that names no writer", QByteArray(), QByteArray(), "does not name the program");
        trial("written by Microsoft Excel, its calculation not completed", excel, "<calcPr calcId=\"191029\" calcCompleted=\"0\"/>", "not completed");
        trial("the same said as false, with manual calculation", excel, "<calcPr calcMode=\"manual\" calcCompleted=\"false\"/>", "not completed");
        trial("marked for calculation when it is opened", excel, "<calcPr fullCalcOnLoad=\"1\"/>", "not calculated");
        // the word is for the file it was given for: the next one is held again
        otherChange("delete from " + table);
        pick("importLoad", 0);
        window->setFile(book(library, false, "rrrr"));
        settle();
        if (state() != "4 failing, Load held, the button shown")
            off << "another file after one whose results were taken: " + state();
        // and a workbook that confirms its results has nothing to ask about
        calculation = "<calcPr calcId=\"191029\" calcCompleted=\"1\"/>";
        window->setFile(book(excel, false, "rrrr"));
        calculation.clear();
        settle();
        if (state() != "0 failing, Load free, the button hidden")
            off << "written by Microsoft Excel with its calculation completed: " + state();
        step("Import window: formula results the workbook does not confirm (an unknown writer, none named, a calculation not completed or not done yet) hold Load; "
             "\"Formula Results...\" shows the first of them as they would be loaded and why; \"Don't Take Them\" changes nothing, \"Take the Values\" has "
             "the file checked again and loaded with them, for that file alone",
             off.isEmpty(), off.isEmpty() ? went.join("; ") : off.join(" | "));
    }
    toWorkSpaceSingle::Instance().closeToolWidget(window);
    wait(300);
    otherSession("drop table " + table);
}

// A workbook whose formulas no program has calculated: the writer put a 0
// in place of each result and marked the workbook to be calculated when it
// is opened. Written here by the library the export uses, which does both.
void toSmokeTest::importFormulaTest()
{
#ifdef TORA_HAVE_XLSXWRITER
    m_doing = "Import window: formulas not calculated";
    const QString table = m_pg ? "tora_import_calc" : "TORA_IMPORT_CALC";
    otherSession("drop table " + table);
    const QString made = otherSession(m_oracle ? "create table " + table + " (ID number(6) primary key, AMOUNT number(12,3), TOTAL number(12,3))"
                                      : m_pg ? "create table " + table + " (id integer primary key, amount numeric(12,3), total numeric(12,3))"
                                             : "create table " + table + " (ID int primary key, AMOUNT decimal(12,3), TOTAL decimal(12,3))");
    if (made.startsWith("error"))
    {
        step("Import window, formulas: the test's table", false, made);
        return;
    }
    QTemporaryDir folder;
    // Four rows of ID, AMOUNT and TOTAL = AMOUNT * 3. How TOTAL is written:
    // 'n' a number, 'f' a formula with no result given (the library writes 0),
    // 'r' a formula with its result given.
    const auto book = [&](const QString &name, const QByteArray &totals)
    {
        const QString path = folder.filePath(name);
        lxw_workbook *workbook = workbook_new(QFile::encodeName(path).constData());
        lxw_worksheet *sheet = workbook_add_worksheet(workbook, "Totals");
        worksheet_write_string(sheet, 0, 0, "ID", nullptr);
        worksheet_write_string(sheet, 0, 1, "AMOUNT", nullptr);
        worksheet_write_string(sheet, 0, 2, "TOTAL", nullptr);
        for (int i = 1; i <= 4; ++i)
        {
            worksheet_write_number(sheet, i, 0, i, nullptr);
            worksheet_write_number(sheet, i, 1, 10 * i, nullptr);
            const QByteArray formula = QByteArray("=B") + QByteArray::number(i + 1) + "*3";
            const char how = totals.at(i - 1);
            if (how == 'n')
                worksheet_write_number(sheet, i, 2, 30 * i, nullptr);
            else if (how == 'f')
                worksheet_write_formula(sheet, i, 2, formula.constData(), nullptr);
            else
                worksheet_write_formula_num(sheet, i, 2, formula.constData(), nullptr, 30 * i);
        }
        return workbook_close(workbook) == LXW_NO_ERROR ? path : QString();
    };
    toImportData *window = nullptr;
    for (toTool *tool : ToolsRegistrySing::Instance())
        if (tool->menuItem() && QString::fromLatin1(tool->menuItem()) == "Import Table Data" && tool->canHandle(*m_connection))
            window = qobject_cast<toImportData*>(tool->createWindow());
    if (!window)
    {
        step("Import window, formulas: the window opens", false);
        otherSession("drop table " + table);
        return;
    }
    const auto settle = [&]() { return waitUntil([&]() { return window->idle(); }, 60); };
    const auto pick = [&](const char *name, int index)
    {
        QComboBox *combo = window->findChild<QComboBox*>(name);
        combo->setCurrentIndex(index);
        emit combo->activated(index);
    };
    QPushButton *loadButton = window->findChild<QPushButton*>("importLoadButton");
    QLabel *status = window->findChild<QLabel*>("importStatus");
    QTableWidget *failures = window->findChild<QTableWidget*>("importFailures");
    const QString holds = m_pg ? "select string_agg(id || '=' || trim(trailing '.' from trim(trailing '0' from total::text)), ' ' order by id) from " + table
                          : m_oracle ? "select listagg(ID || '=' || rtrim(to_char(TOTAL, 'FM999999990.999', 'nls_numeric_characters=''.,'''), '.'), ' ') within group (order by ID) from " + table
                          : "select group_concat(concat(ID, '=', trim(trailing '.' from trim(trailing '0' from TOTAL))) order by ID separator ' ') from " + table;
    QStringList wrong, did;
    window->setTable(table);
    const auto file = [&](const QString &what, const QByteArray &totals, int failing, const QString &expected)
    {
        otherChange("delete from " + table);
        pick("importLoad", 0);
        const QString path = book(QString("totals%1.xlsx").arg(did.size() + wrong.size()), totals);
        window->setFile(path);
        const bool settled = settle();
        const QString said = status->text();
        const int failed = int(window->checkResult().failingRows);
        const QString reason = failures && failures->rowCount() > 0 && failures->item(0, 3) ? failures->item(0, 3)->text() : QString();
        const bool held = failing == 0 ? loadButton->isEnabled() && said.contains("all good")
                                       : !loadButton->isEnabled() && !said.contains("all good") && reason.contains("not calculated");
        // nothing is loaded while rows fail; with "good rows only" the others are
        const QString before = otherSession(holds);
        if (failing > 0)
            pick("importLoad", 1);
        if (loadButton->isEnabled())
            loadButton->click();
        const bool loaded = settle();
        QString got = otherSession(holds);
        if (got == "(none)" || got.isEmpty())
            got = "nothing";
        if (path.isEmpty() || !settled || !loaded || failed != failing || !held || got != expected || (before != "(none)" && !before.isEmpty()))
            wrong << QString("%1: %2 failing rows (expected %3); before Load the window said \"%4\", Load was %5, the first failure reads \"%6\"; the table holds [%7] (expected [%8])")
                     .arg(what).arg(failed).arg(failing).arg(said.left(80), held ? "as expected" : "not as expected", reason.left(80), got, expected);
        else
            did << QString("%1: %2 refused, [%3]").arg(what).arg(failing).arg(got);
    };
    file("every total a formula with a 0 in place of its result", "ffff", 4, "nothing");
    file("two totals numbers, two formulas", "nnff", 2, "1=30 2=60");
    file("every total a formula with its result given, in a workbook marked all the same", "rrrr", 4, "nothing");
    // next door: the same workbook marked the same way, with no formula in it
    file("every total a number", "nnnn", 0, "1=30 2=60 3=90 4=120");
    step("Import window: a workbook whose formulas were not calculated yet: a formula's 0 is not loaded as its result, the cell fails the check and says why; cells without a formula load",
         wrong.isEmpty(), wrong.isEmpty() ? did.join("; ") : wrong.join(" | "));
    toWorkSpaceSingle::Instance().closeToolWidget(window);
    wait(300);
    otherSession("drop table " + table);
#else
    step("Import window: a workbook whose formulas were not calculated yet: skipped", true, "this build writes no workbooks to make one with");
#endif
}

// The import's session is the victim of a deadlock: the server undoes its
// whole transaction, and the load stops and says so (MySQL, MariaDB)
void toSmokeTest::importDeadlockTest()
{
    if (!m_mysql)
        return;
    m_doing = "Import window: a deadlock";
    const QString table = "TORA_IMPORT_LOCK", heavy = "TORA_IMPORT_HEAVY", parent = "TORA_IMPORT_PARENT";
    otherSession("drop table if exists " + table);
    otherSession("drop table if exists " + heavy);
    otherSession("drop table if exists " + parent);
    // (the parent: a row of it held by another session keeps every insert waiting, and no DELETE)
    otherSession("create table " + parent + " (ID int primary key, N int) engine = InnoDB");
    otherSession("insert into " + parent + " values (1, 0)");
    otherSession("create table " + table + " (ID int primary key, AMOUNT int, P int default 1, foreign key (P) references " + parent + " (ID)) engine = InnoDB");
    // what the other session changes first, so that the server picks the import as the one to undo
    otherSession("create table " + heavy + " (ID int primary key, N int) engine = InnoDB");
    otherSession("insert into " + heavy + " select a.d + 10 * b.d + 100 * c.d + 1000 * e.d, 0 from "
                 "(select 0 d union all select 1 union all select 2 union all select 3 union all select 4 union all select 5 union all select 6 union all select 7 "
                 "union all select 8 union all select 9) a, "
                 "(select 0 d union all select 1 union all select 2 union all select 3 union all select 4 union all select 5 union all select 6 union all select 7 "
                 "union all select 8 union all select 9) b, "
                 "(select 0 d union all select 1 union all select 2 union all select 3 union all select 4 union all select 5 union all select 6 union all select 7 "
                 "union all select 8 union all select 9) c, "
                 "(select 0 d union all select 1 union all select 2 union all select 3 union all select 4 union all select 5 union all select 6 union all select 7 "
                 "union all select 8 union all select 9) e");
    QTemporaryDir folder;
    QString rows = "ID,AMOUNT\n";
    for (int i = 1; i <= 1500; ++i)
        rows += QString("%1,%2\n").arg(i).arg(i * 2);
    QFile csv(folder.filePath("lock.csv"));
    if (csv.open(QIODevice::WriteOnly))
        csv.write(rows.toUtf8());
    csv.close();
    toImportData *window = nullptr;
    for (toTool *tool : ToolsRegistrySing::Instance())
        if (tool->menuItem() && QString::fromLatin1(tool->menuItem()) == "Import Table Data" && tool->canHandle(*m_connection))
            window = qobject_cast<toImportData*>(tool->createWindow());
    if (!window)
    {
        step("Import window, a deadlock: the window opens", false);
        return;
    }
    const auto settle = [&]() { return waitUntil([&]() { return window->idle(); }, 90); };
    const auto pick = [&](const char *name, int index)
    {
        QComboBox *combo = window->findChild<QComboBox*>(name);
        combo->setCurrentIndex(index);
        emit combo->activated(index);
    };
    QPushButton *loadButton = window->findChild<QPushButton*>("importLoadButton");
    QLabel *status = window->findChild<QLabel*>("importStatus");
    const auto run = [](toConnectionSubLoan &lent, const QString &sql)
    {
        try
        {
            toQuery query(lent, sql, toQueryParams());
            while (!query.eof())
                query.readValue();
        }
        catch (const QString &said)
        {
            return said.simplified();
        }
        return QString();
    };
    const QString count = "select count(*) from " + table, lowest = "select concat(coalesce(min(ID), 0), '-', coalesce(max(ID), 0)) from " + table;
    QStringList wrong, did;
    window->setTable(table);
    window->setFile(csv.fileName());
    settle();
    // One load with another session in its way: that session changes many
    // rows elsewhere, then holds row 700 of the table. The load stores the
    // rows before 700 and waits. The other session then wants a row the
    // load holds (wanted): a deadlock, and the server undoes the load's
    // transaction, the lighter one. The other session rolls back after.
    // (says empty: the transaction undone held the failed statement only, and the load goes on)
    // (wanted 0: the table has ten rows and is emptied first; the other
    // session holds the parent's row, so the load's DELETE runs and its
    // first rows wait, and then wants one of the rows deleted)
    const auto deadlocked = [&](const QString &what, int mode, int load, int commit, int every, int together, int wanted, const QString &expectedRows,
                                const QString &says)
    {
        otherSession("delete from " + table);
        if (!wanted)
            otherSession("insert into " + table + " (ID, AMOUNT) select ID + 2001, 0 from " + heavy + " where ID < 10");
        pick("importBefore", wanted ? 0 : 1);
        QSettings().setValue("Import/BatchRows", together);
        pick("importMode", mode);
        pick("importLoad", load);
        pick("importCommit", commit);
        if (QSpinBox *spin = window->findChild<QSpinBox*>("importEvery"))
            spin->setValue(every);
        settle();
        const auto other = std::make_shared<toConnectionSubLoan>(*m_connection);
        QString problem = run(*other, "update " + heavy + " set N = N + 1")
                          + run(*other, wanted ? QString("insert into %1 (ID, AMOUNT) values (700, 0)").arg(table) : "update " + parent + " set N = N + 1 where ID = 1");
        if (!wanted)
        {
            // the question before every row is removed: answered here
            m_answersOwn = true;
            QTimer::singleShot(300, this, [&]()
            {
                for (QWidget *top : QApplication::topLevelWidgets())
                    if (QMessageBox *box = qobject_cast<QMessageBox*>(top); box && box->isVisible() && box->objectName() == "importEmptyQuestion")
                        box->button(QMessageBox::Ok)->click();
            });
        }
        loadButton->click();
        m_answersOwn = false;
        // the load waits for row 700
        const bool waits = waitUntil([&]
        {
            return otherSession("select count(*) from information_schema.processlist where command = 'Query' and time >= 1 and info like '%" + table
                                + "%' and info not like '%processlist%'").toInt() > 0;
        }, 40);
        const auto told = std::make_shared<QString>();
        const auto back = std::make_shared<std::atomic<bool>>(false);
        const QString want = wanted ? QString("insert into %1 (ID, AMOUNT) values (%2, 0)").arg(table).arg(wanted) : "update " + table + " set AMOUNT = 1 where ID = 2001";
        toConnectionUse use(*m_connection);
        QThread *worker = QThread::create([other, use, told, back, want, run]
        {
            *told = run(*other, want);
            *back = true;
        });
        connect(worker, &QThread::finished, worker, &QObject::deleteLater);
        worker->start();
        const bool returned = waitUntil([&] { return back->load(); }, 60);
        // (without the change the load goes on, and waits for row 700 again)
        wait(1500);
        problem += run(*other, "rollback");
        use.drop();
        const bool settled = settle();
        QSettings().remove("Import/BatchRows");
        const QString said = status->text().simplified();
        const QString holds = otherSession(count) + " rows " + otherSession(lowest);
        const bool stopped = said.contains("whole transaction") && !window->loadResult().error.isEmpty();
        if (!problem.isEmpty() || !waits || !returned || !told->isEmpty() || !settled || holds != expectedRows
                || (says.isEmpty() ? stopped || !window->loadResult().error.isEmpty() || !said.contains("committed") : !stopped || !said.contains(says)))
            wrong << QString("%1: %2the load waited %3; the other session's statement came back %4 [%5]; the table holds %6 (expected %7); the window says: %8")
                     .arg(what, problem.isEmpty() ? QString() : problem + "; ").arg(waits).arg(returned).arg(*told, holds, expectedRows, said.left(520));
        else
            did << QString("%1: %2, %3%4").arg(what, says.isEmpty() ? "went on" : "stopped", holds, wanted ? QString() : " [" + said.left(330) + "]");
    };
    deadlocked("Insert, all or nothing, commit at the end", 0, 0, 0, 1000, 500, 100, "0 rows 0-0", "Nothing was loaded");
    deadlocked("Insert, good rows only, commit at the end", 0, 1, 0, 1000, 500, 100, "0 rows 0-0", "Nothing was loaded");
    deadlocked("Insert, all or nothing, commit every 500, 50 rows sent together", 0, 0, 1, 500, 50, 600, "500 rows 1-500", "500 rows inserted and committed, up to row 501 of the file");
    deadlocked("Insert, good rows only, commit every 500, rows sent one by one", 0, 1, 1, 500, 1, 600, "500 rows 1-500", "500 rows inserted and committed, up to row 501 of the file");
    deadlocked("Merge, good rows only, commit at the end", 2, 1, 0, 1000, 500, 100, "0 rows 0-0", "Nothing was loaded");
    // next door: the rows up to 500 are committed and the statement in the
    // deadlock is all its transaction held. Nothing else went with it, so
    // the load goes on and the file is in whole.
    deadlocked("Insert, all or nothing, commit every 500, 500 rows sent together", 0, 0, 1, 500, 500, 600, "1500 rows 1-1500", QString());
    // and the other way: only the DELETE that emptied the table went with
    // it. Gone on with, the file would be added to the rows that were to go.
    deadlocked("Insert into the table emptied first, the first rows in the deadlock", 0, 0, 0, 1000, 500, 0, "10 rows 2001-2010", "whole transaction");
    // next door: an error that undoes its own statement only leaves the load
    // going, with good rows only: row 5 is in the table already. Into the
    // table, through a view of it, into a table without transactions and
    // through a view of that one: what the server says of the transaction
    // decides, not what TOra knows of the table.
    const QString view = table + "_V", plain = table + "_M", plainView = table + "_MV";
    otherSession("drop view if exists " + view);
    otherSession("drop view if exists " + plainView);
    otherSession("drop table if exists " + plain);
    otherSession("create view " + view + " as select ID, AMOUNT from " + table);
    otherSession("create table " + plain + " (ID int primary key, AMOUNT int) engine = MyISAM");
    otherSession("create view " + plainView + " as select ID, AMOUNT from " + plain);
    const auto rowThere = [&](const QString &what, const QString &into, const QString &base, bool silent)
    {
        otherSession("delete from " + base);
        otherSession("insert into " + base + " (ID, AMOUNT) values (5, -1)");
        window->setTable(into);
        settle();
        pick("importBefore", 0);
        pick("importMode", 0);
        pick("importLoad", 1);
        pick("importCommit", 0);
        settle();
        QSettings().setValue("Import/BatchRows", 1);
        if (silent)
            qputenv("TORA_TEST_IMPORT_SERVER_SILENT", "1");
        loadButton->click();
        const bool settled = settle();
        qunsetenv("TORA_TEST_IMPORT_SERVER_SILENT");
        QSettings().remove("Import/BatchRows");
        const QString said = status->text().simplified();
        const QString holds = otherSession("select count(*) from " + base) + " rows, row 5 holds " + otherSession("select AMOUNT from " + base + " where ID = 5");
        // the server silent: the load stops at the row, says why, and the four rows before it are not committed
        const bool right = silent ? holds == "1 rows, row 5 holds -1" && said.contains("does not say whether") && !window->loadResult().error.isEmpty()
                           : holds == "1500 rows, row 5 holds -1" && window->loadResult().rejected == 1 && window->loadResult().error.isEmpty();
        if (!settled || !right)
            wrong << QString("%1, a row the table has already, good rows only: %2, %3 left out; the window says: %4").arg(what, holds)
                     .arg(window->loadResult().rejected).arg(said.left(300));
        else
            did << what + (silent ? ", a row the table has already and a server that does not say: stopped, nothing of the file committed"
                                  : ", a row the table has already: left out, the other 1,499 loaded");
    };
    rowThere("the table", table, table, false);
    rowThere("a view of it", view, table, false);
    rowThere("a table without transactions", plain, plain, false);
    rowThere("a view of a table without transactions", plainView, plain, false);
    rowThere("the table", table, table, true);
    // the deadlock again, the file loaded through the view
    window->setTable(view);
    settle();
    // (what a view's rollback takes back TOra does not promise: the window says that it cannot be confirmed)
    deadlocked("Through a view: Insert, good rows only, commit at the end", 0, 1, 0, 1000, 500, 100, "0 rows 0-0", "cannot be confirmed");
    deadlocked("Through a view: Insert, good rows only, commit every 500", 0, 1, 1, 500, 1, 600, "500 rows 1-500", "500 rows inserted and committed, up to row 501 of the file");
    deadlocked("Through a view: Insert, all or nothing, commit at the end", 0, 0, 0, 1000, 500, 100, "0 rows 0-0", "cannot be confirmed");
    window->setTable(table);
    settle();
    pick("importMode", 0);
    pick("importLoad", 0);
    pick("importCommit", 0);
    pick("importBefore", 0);
    stepOnServerState("Import window: the load's transaction undone by a deadlock stops the load, which says so and commits no file with a hole in it, into a table and "
         "through a view; an error of one row does not, whatever the table keeps; a server that does not say stops it",
         wrong.isEmpty(), wrong.isEmpty() ? did.join("; ") : wrong.join(" | "));
    toWorkSpaceSingle::Instance().closeToolWidget(window);
    wait(300);
    otherSession("drop view if exists " + view);
    otherSession("drop view if exists " + plainView);
    otherSession("drop table if exists " + plain);
    otherSession("drop table if exists " + table);
    otherSession("drop table if exists " + heavy);
    otherSession("drop table if exists " + parent);
}

// A key ticked that several rows of the table have: Update, Delete and Merge
// change each of them for one row of the file. The window counts the rows
// of the table and says that the key is in several.
void toSmokeTest::importSeveralTest()
{
    m_doing = "Import window: a key in several rows";
    // (no key of its own: Merge may add a row, and the files here give it no ID)
    const QString table = m_pg ? "tora_import_city" : "TORA_IMPORT_CITY";
    otherSession("drop table " + table);
    const QString made = otherSession(m_oracle ? "create table " + table + " (ID number(6), CITY varchar2(20), NAME varchar2(20), "
                                                 "constraint " + table + "_C check (NAME <> 'bad'))"
                                      : m_pg ? "create table " + table + " (id integer, city varchar(20), name varchar(20), "
                                               "constraint " + table + "_c check (name <> 'bad'))"
                                             : "create table " + table + " (ID int, CITY varchar(20) character set utf8mb4 collate utf8mb4_general_ci, "
                                               "NAME varchar(20), constraint " + table + "_C check (NAME <> 'bad')) engine = InnoDB");
    if (made.startsWith("error"))
    {
        step("Import window, a key in several rows: the test's table", false, made);
        return;
    }
    QTemporaryDir folder;
    int files = 0;
    const auto write = [&](const QString &content)
    {
        QFile file(folder.filePath(QString("city%1.csv").arg(++files)));
        if (file.open(QIODevice::WriteOnly))
            file.write(content.toUtf8());
        return file.fileName();
    };
    toImportData *window = nullptr;
    for (toTool *tool : ToolsRegistrySing::Instance())
        if (tool->menuItem() && QString::fromLatin1(tool->menuItem()) == "Import Table Data" && tool->canHandle(*m_connection))
            window = qobject_cast<toImportData*>(tool->createWindow());
    if (!window)
    {
        step("Import window, a key in several rows: the window opens", false);
        otherSession("drop table " + table);
        return;
    }
    const auto settle = [&]() { return waitUntil([&]() { return window->idle(); }, 60); };
    const auto pick = [&](const char *name, int index)
    {
        QComboBox *combo = window->findChild<QComboBox*>(name);
        combo->setCurrentIndex(index);
        emit combo->activated(index);
    };
    QPushButton *loadButton = window->findChild<QPushButton*>("importLoadButton");
    QPushButton *commitButton = window->findChild<QPushButton*>("importCommitButton");
    QPushButton *rollbackButton = window->findChild<QPushButton*>("importRollbackButton");
    QLabel *status = window->findChild<QLabel*>("importStatus");
    QTableWidget *map = window->findChild<QTableWidget*>("importMapping");
    const QString jose = QString::fromUtf8("Jos\xc3\xa9");
    const auto fill = [&]()
    {
        otherChange("delete from " + table);
        for (const char *row : { "1, 'Oslo', 'a'", "2, 'Oslo', 'b'", "3, 'Oslo', 'c'", "4, 'Rome', 'd'", "6, 'Jose', 'f'", "7, 'JOSE', 'g'" })
            otherChange("insert into " + table + " values (" + row + ")");
        otherChange("insert into " + table + " values (5, '" + jose + "', 'e')");
    };
    // the table: ID=NAME of each row, by ID
    const QString holds = m_oracle ? "select listagg(ID || '=' || NAME, ' ') within group (order by ID) from " + table
                          : m_pg ? "select string_agg(id || '=' || name, ' ' order by id) from " + table
                                 : "select group_concat(concat(ID, '=', NAME) order by ID separator ' ') from " + table;
    const QString untouched = "1=a 2=b 3=c 4=d 5=e 6=f 7=g";
    QStringList wrong, did;
    window->setTable(table);
    // The file, the mode and the key column are set, and Load is pressed
    const auto ready = [&](const QString &content, int mode, const QString &key, int commit)
    {
        fill();
        window->setFile(write(content));
        bool ok = settle();
        pick("importMode", mode);
        pick("importLoad", 0);
        pick("importCommit", commit);
        if (QSpinBox *every = window->findChild<QSpinBox*>("importEvery"))
            every->setValue(1);
        ok = settle() && ok;
        // the key: this column and no other
        for (int row = 0; row < map->rowCount(); ++row)
            if (QTableWidgetItem *item = map->item(row, 3); item && (item->flags() & Qt::ItemIsUserCheckable))
                item->setCheckState(map->item(row, 0)->text().compare(key, Qt::CaseInsensitive) == 0 ? Qt::Checked : Qt::Unchecked);
        wait(300);
        ok = settle() && waitUntil([&] { return window->checked() && loadButton->isEnabled(); }, 20) && ok;
        loadButton->click();
        return settle() && ok;
    };
    const auto load = [&](const QString &what, const QString &content, int mode, const QString &key, int commit, const QString &expected,
                          const QStringList &says, const QString &saysNot = QString())
    {
        const bool ok = ready(content, mode, key, commit);
        const QString said = status->text().simplified(), got = otherSession(holds);
        bool worded = true;
        for (const QString &each : says)
            worded = worded && said.contains(each);
        if (!ok || got != expected || !worded || (!saysNot.isEmpty() && said.contains(saysNot)))
            wrong << QString("%1: ready %2, the table holds [%3] (expected [%4]), the window says: %5").arg(what).arg(ok).arg(got, expected, said.left(330));
        else
            did << QString("%1: [%2]").arg(what, said.left(150));
    };
    const QString key = "The key ticked is in more than one row of the table";
    load("Update by a city three rows have", "CITY,NAME\nOslo,New\n", 1, "CITY", 0, "1=New 2=New 3=New 4=d 5=e 6=f 7=g",
         { "1 row read, 3 updated and committed", key + ": 1 row of the file changed 3 rows of the table" });
    load("Delete by a city three rows have", "CITY,NAME\nOslo,New\n", 3, "CITY", 0, "4=d 5=e 6=f 7=g",
         { "1 row read, 3 deleted and committed", key + ": 1 row of the file deleted 3 rows of the table" });
    if (!m_pg)   // (PostgreSQL's Merge needs a unique key on the column, which finds one row)
        load("Merge by a city three rows have", "CITY,NAME\nOslo,New\n", 2, "CITY", 0, "1=New 2=New 3=New 4=d 5=e 6=f 7=g",
             { "1 row read, 3 merged and committed", key + ": 1 row of the file changed 3 rows of the table" });
    if (m_mysql) // a text key of the usual collations: Jose and JOSE are the same key as José
        load("Merge by a name that the collation finds in three rows", "CITY,NAME\n" + jose + ",New\n", 2, "CITY", 0, "1=a 2=b 3=c 4=d 5=New 6=New 7=New",
             { "1 row read, 3 merged and committed", key + ": 1 row of the file changed 3 rows of the table" });
    // next door: a key that one row has, a key that none has, and all three in one file
    load("Update by the ID", "ID,NAME\n2,New\n", 1, "ID", 0, "1=a 2=New 3=c 4=d 5=e 6=f 7=g", { "1 row read, 1 updated and committed" }, "more than one row");
    load("Delete by the ID", "ID,NAME\n2,New\n", 3, "ID", 0, "1=a 3=c 4=d 5=e 6=f 7=g", { "1 row read, 1 deleted and committed" }, "more than one row");
    load("Update by the ID to the name the row has", "ID,NAME\n2,b\n", 1, "ID", 0, untouched, { "1 row read, 1 updated and committed" }, "matched no row");
    load("Update by a city no row has", "CITY,NAME\nBergen,New\n", 1, "CITY", 0, untouched,
         { "1 row read, 0 updated and committed", "1 row of the file matched no row of the table" }, "more than one row");
    load("Update by three cities: three rows, one row, none", "CITY,NAME\nOslo,New\nRome,New\nBergen,New\n", 1, "CITY", 0, "1=New 2=New 3=New 4=New 5=e 6=f 7=g",
         { "3 rows read, 4 updated and committed", key + ": 1 row of the file changed 3 rows of the table", "1 row of the file matched no row of the table" });
    // a load that stops at its second row with the first committed: what the committed row did
    load("Update, commit every row, the second row refused by the table", "CITY,NAME\nOslo,New\nRome,bad\n", 1, "CITY", 1, "1=New 2=New 3=New 4=d 5=e 6=f 7=g",
         { "up to row 2 of the file", key + ": 1 row of the file changed 3 rows of the table" });
    // and one refused before anything is committed: nothing of the kind is said
    load("Update, commit at the end, the second row refused by the table", "CITY,NAME\nOslo,New\nRome,bad\n", 1, "CITY", 0, untouched,
         { "Nothing was loaded" }, "more than one row");
    // not committed: the window and its Commit and Rollback questions count the rows of the table
    {
        const bool ok = ready("CITY,NAME\nOslo,New\n", 1, "CITY", 2);
        const QString said = status->text().simplified();
        QStringList asked;
        const auto answer = [&](bool go)
        {
            QTimer::singleShot(300, this, [&, go]()
            {
                QMessageBox *box = qobject_cast<QMessageBox*>(toQuestion::open());
                if (!box || box->objectName() != "importEndQuestion")
                    return;
                asked << box->text();
                for (QAbstractButton *b : box->buttons())
                    if ((box->buttonRole(b) == QMessageBox::AcceptRole) == go)
                        b->click();
            });
        };
        m_answersOwn = true;
        answer(false);
        if (commitButton)
            commitButton->click();
        wait(300);
        answer(true);
        if (rollbackButton)
            rollbackButton->click();
        m_answersOwn = false;
        const bool back = settle() && waitUntil([&] { return !window->hasTransaction(); }, 20);
        const QString got = otherSession(holds);
        if (!ok || !back || got != untouched || !said.contains("1 row read, 3 updated") || !said.contains("not committed")
                || !said.contains(key + ": 1 row of the file changed 3 rows of the table") || asked.size() != 2 || !asked.at(0).startsWith("Commit 3 rows to")
                || !asked.at(1).startsWith("Roll back 3 rows loaded into"))
            wrong << QString("not committed: ready %1, rolled back %2, the table holds [%3], the window said: %4; asked: %5").arg(ok).arg(back)
                     .arg(got, said.left(260), asked.join(" / "));
        else
            did << "not committed: " + asked.join(" / ");
    }
    // the assistant's load: its answer has the rows of the table, and says that the key is in several
    {
        fill();
        window->setFile(write("CITY,NAME\nOslo,New\n"));
        settle();
        pick("importMode", 1);
        pick("importCommit", 0);
        settle();
        for (int row = 0; row < map->rowCount(); ++row)
            if (QTableWidgetItem *item = map->item(row, 3); item && (item->flags() & Qt::ItemIsUserCheckable))
                item->setCheckState(map->item(row, 0)->text().compare("CITY", Qt::CaseInsensitive) == 0 ? Qt::Checked : Qt::Unchecked);
        wait(300);
        const bool ok = settle() && waitUntil([&] { return window->checked() && loadButton->isEnabled(); }, 20);
        toWorkSpaceSingle::Instance().setCurrentTool(window);
        QPointer<toAssistantSession> session = new toAssistantSession(*m_connection, nullptr);
        QJsonObject told;
        bool answered = false;
        // the load changes rows that are there: TOra asks the user, who says yes here
        m_answersOwn = true;
        QTimer *yes = new QTimer(this);
        connect(yes, &QTimer::timeout, this, [&]()
        {
            if (QMessageBox *box = qobject_cast<QMessageBox*>(toQuestion::open()); box && box->windowTitle() == "The assistant asks to load rows")
                for (QAbstractButton *b : box->buttons())
                    if (b->text() == "Load")
                        b->click();
        });
        yes->start(200);
        if (const toAssistantTool *found = toAssistantTools::find("import_load"))
            found->run(QJsonObject(), *session, [&](const QJsonObject &given) { told = given; answered = true; });
        for (int waited = 0; !answered && waited < 30000; waited += 50)
            wait(50);
        yes->stop();
        yes->deleteLater();
        const QString text = QString::fromUtf8(QJsonDocument(told).toJson(QJsonDocument::Compact));
        // its rows wait in the window: taken back
        QTimer::singleShot(300, this, [&]()
        {
            if (QMessageBox *box = qobject_cast<QMessageBox*>(toQuestion::open()); box && box->objectName() == "importEndQuestion")
                for (QAbstractButton *b : box->buttons())
                    if (box->buttonRole(b) == QMessageBox::AcceptRole)
                        b->click();
        });
        if (window->hasTransaction() && rollbackButton)
            rollbackButton->click();
        m_answersOwn = false;
        const bool back = settle() && waitUntil([&] { return !window->hasTransaction(); }, 20);
        if (!ok || !answered || told.value("rows_loaded").toInt() != 1 || told.value("rows_of_the_table_changed").toInt() != 3
                || !told.value("key_in_several_rows").toString().contains("changed 3 rows of the table") || !back || otherSession(holds) != untouched)
            wrong << QString("the assistant's load: ready %1, rolled back %2, the table holds [%3], told: %4").arg(ok).arg(back).arg(otherSession(holds), text.left(500));
        else
            did << "the assistant's load: " + told.value("key_in_several_rows").toString().left(80);
        delete session;
    }
    // A load that stops on the way: what is committed is said in rows of the
    // table and by what was done to them, as the message of a whole load does.
    {
        const QStringList wrongBefore = wrong, didBefore = did;
        wrong.clear();
        did.clear();
        load("Update, commit every row: three rows by the first, none by the second, the third refused by the table",
             "CITY,NAME\nOslo,New\nBergen,New\nRome,bad\n", 1, "CITY", 1, "1=New 2=New 3=New 4=d 5=e 6=f 7=g",
             { "3 rows updated and committed, up to row 3 of the file; the rest was rolled back" }, "are committed");
        load("Update, commit every row: none by the first, the second refused by the table", "CITY,NAME\nBergen,New\nRome,bad\n", 1, "CITY", 1, untouched,
             { "0 rows updated and committed, up to row 2 of the file; the rest was rolled back" }, "are committed");
        load("Update, commit every row: one row by the first, the second refused by the table", "CITY,NAME\nRome,New\nOslo,bad\n", 1, "CITY", 1,
             "1=a 2=b 3=c 4=New 5=e 6=f 7=g", { "1 row updated and committed, up to row 2 of the file; the rest was rolled back" }, "are committed");
        if (m_mysql)
        {
            // a table without transactions: every row is in at once
            const QString plain = table + "_M";
            otherSession("drop table " + plain);
            otherSession("create table " + plain + " (ID int, CITY varchar(20), NAME varchar(20), constraint " + plain + "_C check (NAME <> 'bad')) engine = MyISAM");
            for (const char *row : { "1, 'Oslo', 'a'", "2, 'Oslo', 'b'", "3, 'Oslo', 'c'", "4, 'Rome', 'd'" })
                otherChange("insert into " + plain + " values (" + row + ")");
            window->setTable(plain);
            window->setFile(write("CITY,NAME\nOslo,New\nBergen,New\nRome,bad\n"));
            bool ok = settle();
            pick("importMode", 1);
            pick("importLoad", 0);
            pick("importCommit", 0);
            ok = settle() && ok;
            for (int row = 0; row < map->rowCount(); ++row)
                if (QTableWidgetItem *item = map->item(row, 3); item && (item->flags() & Qt::ItemIsUserCheckable))
                    item->setCheckState(map->item(row, 0)->text().compare("CITY", Qt::CaseInsensitive) == 0 ? Qt::Checked : Qt::Unchecked);
            wait(300);
            ok = settle() && waitUntil([&] { return window->checked() && loadButton->isEnabled(); }, 20) && ok;
            loadButton->click();
            ok = settle() && ok;
            const QString said = status->text().simplified();
            const QString got = otherSession("select group_concat(concat(ID, '=', NAME) order by ID separator ' ') from " + plain);
            const QString expected = "3 rows updated, up to row 3 of the file, and that stays: the table keeps no transactions";
            if (!ok || got != "1=New 2=New 3=New 4=d" || !said.contains(expected) || said.contains("are in the table"))
                wrong << QString("a table without transactions: ready %1, the table holds [%2], the window says: %3").arg(ok).arg(got, said.left(330));
            else
                did << "a table without transactions: [" + expected + "]";
            window->setTable(table);
            settle();
            otherSession("drop table " + plain);
        }
        step("Import window: a load that stops on the way says what is committed in rows of the table and by what was done to them (three rows changed by one "
             "row of the file and none by the next are 3 rows updated, not 2; none at all is 0), also for a table without transactions",
             wrong.isEmpty(), wrong.isEmpty() ? did.join("; ") : wrong.join(" | "));
        wrong = wrongBefore;
        did = didBefore;
    }
    pick("importMode", 0);
    pick("importLoad", 0);
    pick("importCommit", 0);
    step("Import window: a key that several rows of the table have changes each of them, and the window, its questions and the assistant's answer count the rows of "
         "the table and say so; a key of one row or of none is counted as before",
         wrong.isEmpty(), wrong.isEmpty() ? did.join("; ") : wrong.join(" | "));
    toWorkSpaceSingle::Instance().closeToolWidget(window);
    wait(300);
    otherSession("drop table " + table);
}

// MySQL and MariaDB: what the server does with a value it cannot store as
// given, and with a 0 for an AUTO_INCREMENT column, is the load's to say and
// not the session's. Judged by what another session finds in the table, and
// by the mode of every session the connection lends afterward.
void toSmokeTest::importModeTest()
{
    if (!m_mysql)
        return;
    m_doing = "Import window: the load's mode";
    const QString table = "TORA_IMPORT_MODE";
    otherSession("drop table " + table);
    const QString made = otherSession("create table " + table + " (ID int auto_increment primary key, NAME varchar(5) character set latin1, QTY tinyint, "
                                      "SEEN timestamp null) engine = InnoDB");
    const auto drop = [&]() { otherSession("drop table " + table); };
    // the mode the connection's sessions are opened with
    const QString opened = otherSession("select @@session.sql_mode");
    if (made.startsWith("error"))
    {
        step("Import window, the load's mode: the test's tables", false, made);
        drop();
        return;
    }
    QTemporaryDir folder;
    int files = 0;
    const auto write = [&](const QString &content)
    {
        QFile file(folder.filePath(QString("mode%1.csv").arg(++files)));
        if (file.open(QIODevice::WriteOnly))
            file.write(content.toUtf8());
        return file.fileName();
    };
    toImportData *window = nullptr;
    for (toTool *tool : ToolsRegistrySing::Instance())
        if (tool->menuItem() && QString::fromLatin1(tool->menuItem()) == "Import Table Data" && tool->canHandle(*m_connection))
            window = qobject_cast<toImportData*>(tool->createWindow());
    if (!window)
    {
        step("Import window, the load's mode: the window opens", false);
        drop();
        return;
    }
    const auto settle = [&]() { return waitUntil([&]() { return window->idle(); }, 60); };
    const auto pick = [&](const char *name, int index)
    {
        QComboBox *combo = window->findChild<QComboBox*>(name);
        combo->setCurrentIndex(index);
        emit combo->activated(index);
    };
    QPushButton *loadButton = window->findChild<QPushButton*>("importLoadButton");
    QPushButton *rollbackButton = window->findChild<QPushButton*>("importRollbackButton");
    QAbstractButton *cancelButton = window->findChild<QAbstractButton*>("importCancel");
    QLabel *status = window->findChild<QLabel*>("importStatus");
    QTableWidget *map = window->findChild<QTableWidget*>("importMapping");
    // the table: how many rows, and ID=NAME/QTY/SEEN of each
    const QString holds = "select concat(count(*), ':', ifnull(group_concat(concat(ID, '=', NAME, '/', QTY, '/', ifnull(SEEN, '-')) order by ID separator ' '), '')) from "
                          + table;
    window->setTable(table);
    enum { Insert = 0, Merge = 2 };
    enum { AllOrNothing = 0, GoodOnly = 1 };
    enum { AtEnd = 0, Never = 2 };
    // The file, the mode and the kind of load are set, up to Load
    const auto ready = [&](const QString &content, int mode, int kind, int commit, bool empty)
    {
        if (empty)
            otherChange("delete from " + table);
        window->setFile(write(content));
        bool ok = settle();
        pick("importMode", mode);
        pick("importLoad", kind);
        pick("importCommit", commit);
        ok = settle() && ok;
        for (int row = 0; row < map->rowCount(); ++row)
            if (QTableWidgetItem *item = map->item(row, 3); item && (item->flags() & Qt::ItemIsUserCheckable))
                item->setCheckState(map->item(row, 0)->text() == "ID" ? Qt::Checked : Qt::Unchecked);
        wait(300);
        return settle() && waitUntil([&] { return window->checked() && loadButton->isEnabled(); }, 20) && ok;
    };
    // Every session the connection lends now has the mode it was opened
    // with: one more is borrowed than the pool keeps, all at once.
    const auto session = [&]() -> QString
    {
        wait(300);
        const int kept = toConfigurationNewSingle::Instance().option(ToConfiguration::Database::CachedConnectionsInt).toInt();
        std::vector<std::unique_ptr<toConnectionSubLoan>> lent;
        QStringList others;
        try
        {
            for (int i = 0; i <= kept; ++i)
            {
                lent.push_back(std::make_unique<toConnectionSubLoan>(*m_connection));
                toQuery query(*lent.back(), "select @@session.sql_mode", toQueryParams());
                const QString mode = query.eof() ? QString("(none)") : (QString) query.readValue();
                while (!query.eof())
                    query.readValue();
                if (mode != opened)
                    others << mode;
            }
        }
        catch (const QString &problem)
        {
            return "the sessions' mode could not be read: " + problem.left(120);
        }
        return others.isEmpty() ? QString() : QString("%1 of %2 sessions lent afterward have another mode: %3").arg(others.size()).arg(kept + 1).arg(others.first().left(160));
    };
    QStringList wrong, did, lent, clean;
    const auto judge = [&](const QString &what, bool ok, const QString &expected, const QString &says)
    {
        const QString said = status->text().simplified(), got = otherSession(holds), of = session();
        if (!ok || got != expected || !said.contains(says))
            wrong << QString("%1: ran %2, holds [%3], not [%4]; said: %5").arg(what).arg(ok).arg(got, expected, said.left(110));
        else
            did << QString("%1: [%2] (%3)").arg(what, got, said.left(100));
        if (of.isEmpty())
            clean << what;
        else
            lent << what + ": " + of;
    };
    const auto told = [&](const QString &name)
    {
        step(name, wrong.isEmpty(), wrong.isEmpty() ? did.join("; ") : wrong.join(" | "));
        wrong.clear();
        did.clear();
    };
    const auto load = [&](const QString &what, const QString &content, int mode, int kind, bool empty, const QString &expected, const QString &says)
    {
        bool ok = ready(content, mode, kind, AtEnd, empty);
        loadButton->click();
        ok = settle() && ok;
        judge(what, ok, expected, says);
    };
    const QString zero = "ID,NAME,QTY\n0,Unk,1\n1,Ann,1\n2,Bob,1\n", three = "3:0=Unk/1/- 1=Ann/1/- 2=Bob/1/-";
    load("Insert, a row with the id 0", zero, Insert, AllOrNothing, true, three, "3 inserted and committed");
    load("Merge by the id, a row with the id 0", zero, Merge, AllOrNothing, true, three, "3 merged and committed");
    load("Merge by the id over the row with the id 0", "ID,NAME,QTY\n0,Zero,2\n", Merge, AllOrNothing, false, "3:0=Zero/2/- 1=Ann/1/- 2=Bob/1/-",
         "1 merged and committed");
    // next door: a row that gives no id still gets the next number
    load("Insert, no id in the file", "NAME,QTY\nDan,1\n", Insert, AllOrNothing, false, "4:0=Zero/2/- 1=Ann/1/- 2=Bob/1/- 3=Dan/1/-", "1 inserted and committed");
    told("Import window, MySQL and MariaDB: the id 0 of a file is stored as 0 by Insert and by Merge, and a row without an id still gets the next number");

    // A session that changes what it cannot store: a name the column's
    // character set does not have, a time past the type's end, a text too
    // long and a number too large. None is stored as something else.
    const QString bad = QString::fromUtf8("ID,NAME,QTY,SEEN\n10,Eve,5,2026-01-02 03:04:05\n11,\xC5\x81\xC3\xB3""d\xC5\xBA,1,\n12,Fay,1,2200-01-01 00:00:00\n"
                                          "13,Anna-Maria,1,\n14,Gus,300,\n");
    qputenv("TORA_TEST_IMPORT_LOOSE_SESSION", "1");
    load("good rows only, in a session that is not strict", bad, Insert, GoodOnly, true, "1:10=Eve/5/2026-01-02 03:04:05", "1 inserted and committed");
    // (the last two TOra's own check finds, and holds an all or nothing load for them: here are the two only the server finds)
    load("all or nothing, in a session that is not strict", bad.section('\n', 0, 3) + "\n", Insert, AllOrNothing, true, "0:", "");
    qunsetenv("TORA_TEST_IMPORT_LOOSE_SESSION");
    stepOnServerState("Import window, MySQL and MariaDB: in a session that is not strict no value is stored as something else (a name outside the column's character "
                      "set, a time past the type's end, a text too long, a number too large)", wrong.isEmpty(), wrong.isEmpty() ? did.join("; ") : wrong.join(" | "));
    wrong.clear();
    did.clear();

    {
        // not committed, then Rollback: the session goes as after a commit
        bool ok = ready(zero, Insert, AllOrNothing, Never, true);
        loadButton->click();
        ok = settle() && ok;
        const QString said = status->text().simplified();
        m_answersOwn = true;
        QTimer::singleShot(300, this, [&]()
        {
            QMessageBox *box = qobject_cast<QMessageBox*>(toQuestion::open());
            if (!box || box->objectName() != "importEndQuestion")
                return;
            for (QAbstractButton *b : box->buttons())
                if (box->buttonRole(b) == QMessageBox::AcceptRole)
                    b->click();
        });
        if (rollbackButton)
            rollbackButton->click();
        m_answersOwn = false;
        ok = settle() && waitUntil([&] { return !window->hasTransaction(); }, 20) && ok && said.contains("not committed");
        judge("not committed, then Rollback", ok, "0:", QString());
    }
    {
        // canceled before its commit
        bool ok = ready(zero, Insert, AllOrNothing, AtEnd, true) && cancelButton;
        toTestBarrier::arm("import.commit");
        loadButton->click();
        const bool stood = waitUntil([&] { return toTestBarrier::reached("import.commit"); }, 20);
        if (cancelButton)
            cancelButton->click();
        wait(300);
        toTestBarrier::open("import.commit");
        ok = settle() && ok && stood && window->loadResult().canceled;
        judge("canceled before its commit", ok, "0:", QString());
    }
    pick("importMode", 0);
    pick("importLoad", 0);
    pick("importCommit", 0);
    wrong << lent;
    did << clean;
    told("Import window, MySQL and MariaDB: no session the connection lends after a load has the load's mode: after a commit, a load that failed, a Rollback "
         "and a Cancel");
    {
        // What the server only remarks on a row it stores, in the load's
        // strict session too: a computed column it rounds.
        const QString noted = "TORA_IMPORT_NOTED";
        otherSession("drop table " + noted);
        const QString with = otherSession("create table " + noted + " (ID int primary key, QTY int, THIRD decimal(5,2) as (QTY / 3) stored) engine = InnoDB");
        const QString thirds = "select concat(count(*), ':', ifnull(group_concat(concat(ID, '=', THIRD) order by ID separator ' '), '')) from " + noted;
        window->setTable(noted);
        QStringList off, seen;
        const auto warns = [&](const QString &what, const QString &content, int mode, int kind, int commit, const QString &expected, const QString &says,
                               const QString &warning)
        {
            bool ok = ready(content, mode, kind, commit, false);
            loadButton->click();
            ok = settle() && ok;
            const QString said = status->text().simplified(), got = otherSession(thirds);
            const bool right = ok && got == expected && said.contains(says)
                               && (warning.isEmpty() ? !said.contains("warning") : said.contains(warning) && said.contains("THIRD", Qt::CaseInsensitive));
            (right ? seen : off) << QString("%1: [%2]%3; said: %4").arg(what, got, got == expected ? QString() : " not [" + expected + "]", said.left(210));
        };
        warns("two of three rows rounded", "ID,QTY\n1,1\n2,3\n3,2\n", Insert, AllOrNothing, AtEnd, "3:1=0.33 2=1.00 3=0.67", "3 inserted and committed", "2 warnings");
        // next door: no warning is said where the server gave none, and none of rows that did not stay
        warns("rows the server took as they are", "ID,QTY\n4,6\n5,9\n", Insert, AllOrNothing, AtEnd, "5:1=0.33 2=1.00 3=0.67 4=2.00 5=3.00",
              "2 inserted and committed", QString());
        warns("a rounded row, then one the server refuses", "ID,QTY\n6,1\n1,1\n", Insert, AllOrNothing, AtEnd, "5:1=0.33 2=1.00 3=0.67 4=2.00 5=3.00",
              "Nothing was loaded", QString());
        // an update and an insert, each a statement of its own
        warns("Merge by the id", "ID,QTY\n1,2\n7,4\n", Merge, AllOrNothing, AtEnd, "6:1=0.67 2=1.00 3=0.67 4=2.00 5=3.00 7=1.33", "2 merged and committed",
              "2 warnings");
        warns("good rows only, one refused", "ID,QTY\n8,5\n1,1\n9,3\n", Insert, GoodOnly, AtEnd, "8:1=0.67 2=1.00 3=0.67 4=2.00 5=3.00 7=1.33 8=1.67 9=1.00",
              "2 inserted and committed", "1 warning");
        {
            // not committed: said while the rows wait
            bool ok = ready("ID,QTY\n10,1\n", Insert, AllOrNothing, Never, false);
            loadButton->click();
            ok = settle() && ok;
            const QString said = status->text().simplified();
            m_answersOwn = true;
            QTimer::singleShot(300, this, [&]()
            {
                QMessageBox *box = qobject_cast<QMessageBox*>(toQuestion::open());
                if (!box || box->objectName() != "importEndQuestion")
                    return;
                for (QAbstractButton *b : box->buttons())
                    if (box->buttonRole(b) == QMessageBox::AcceptRole)
                        b->click();
            });
            if (rollbackButton)
                rollbackButton->click();
            m_answersOwn = false;
            ok = settle() && waitUntil([&] { return !window->hasTransaction(); }, 20) && ok;
            const bool right = ok && said.contains("not committed") && said.contains("1 warning") && otherSession(thirds).startsWith("8:");
            (right ? seen : off) << QString("not committed, then Rollback: said: %1").arg(said.left(210));
        }
        pick("importMode", 0);
        pick("importLoad", 0);
        pick("importCommit", 0);
        stepOnServerState("Import window, MySQL and MariaDB: the warnings the server gave on rows it stored are said with the load's result (a computed column it rounds), "
             "and none where it gave none or the rows did not stay",
             !with.startsWith("error") && off.isEmpty(), with.startsWith("error") ? with : off.isEmpty() ? seen.join(" | ") : off.join(" | "));
        otherSession("drop table " + noted);
    }
    toWorkSpaceSingle::Instance().closeToolWidget(window);
    wait(300);
    drop();
}

// A key of a type that reads a bound text as something else than it shows:
// a CHAR or NCHAR column, whose blanks count against a bind on Oracle, and
// YEAR and BIT on MySQL and MariaDB. Update, Merge and Delete find the row
// the file names, and no other. Judged by what another session finds.
void toSmokeTest::importTypesTest()
{
    m_doing = "Import: keys by their type";
    const QString table = m_pg ? "tora_import_fixed" : "TORA_IMPORT_FIXED";
    const auto column = [&](const char *name) { return m_pg ? QString(name).toLower() : QString(name); };
    QTemporaryDir folder;
    int files = 0;
    const auto write = [&](const QString &content)
    {
        QFile file(folder.filePath(QString("typed%1.csv").arg(++files)));
        if (file.open(QIODevice::WriteOnly))
            file.write(content.toUtf8());
        return file.fileName();
    };
    toImportEngine engine(*m_connection, this);
    toImportLoadResult loaded;
    int signals_ = 0;
    connect(&engine, &toImportEngine::loaded, this, [&](const toImportLoadResult &r) { loaded = r; ++signals_; });
    QString schema, name;
    toImportEngine::tableName(*m_connection, table, schema, name);
    // The file is loaded by the key column named; returns what the load said
    const auto load = [&](const QString &of, const QString &content, const QStringList &headings, const QString &key, toImport::Mode mode)
    {
        const toImport::Table described = toImportEngine::readTable(*m_connection, schema, of);
        toImport::Mapping mapping = toImport::mapByHeading(described, headings);
        for (int i = 0; i < described.columns.size() && i < mapping.keys.size(); ++i)
            mapping.keys[i] = described.columns.at(i).name.compare(key, Qt::CaseInsensitive) == 0;
        toImportFile file;
        file.path = write(content);
        file.headerRow = 1;
        file.firstRow = 2;
        toImportOptions options;
        options.mode = mode;
        loaded = toImportLoadResult();
        const int before = signals_;
        const bool ran = engine.load(file, described, mapping, options, headings.size(), headings)
                         && waitUntil([&]() { return signals_ > before; }, 60);
        return ran ? described.problem + loaded.error : QString("the load did not run ") + described.problem;
    };
    QStringList wrong, did;
    const QString made = otherSession(m_oracle ? "create table " + table + " (CODE char(5), NCODE nchar(5), NAME varchar2(10))"
                                      // (PostgreSQL's Merge wants a unique key on the column it goes by)
                                      : m_pg ? "create table " + table + " (code char(5) unique, ncode char(5) unique, name varchar(10))"
                                             : "create table " + table + " (CODE char(5), NCODE char(5) character set utf8mb4, NAME varchar(10))");
    // the rows: how many, and key=name of each in the order of the key, the key without the blanks it is padded with
    const auto holds = [&](const QString &key)
    {
        const QString each = QString(m_mysql ? "concat(rtrim(%1), '=', %2)" : "rtrim(%1) || '=' || %2").arg(column(qPrintable(key)), column("NAME"));
        return otherSession("select " + QString(m_mysql ? "concat(count(*), ':', " : "count(*) || ':' || ")
                            + (m_oracle ? "listagg(" + each + ", ' ') within group (order by " + column(qPrintable(key)) + ")"
                               : m_pg ? "string_agg(" + each + ", ' ' order by " + column(qPrintable(key)) + ")"
                                      : "group_concat(" + each + " order by " + column(qPrintable(key)) + " separator ' ')")
                            + QString(m_mysql ? ")" : "") + " from " + table);
    };
    const auto fill = [&]()
    {
        otherChange("delete from " + table);
        otherChange("insert into " + table + " values ('ABC', 'ABC', 'a')");
        otherChange("insert into " + table + " values ('DEF', 'DEF', 'd')");
    };
    const auto judge = [&](const QString &what, const QString &said, const QString &got, const QString &expected, bool counted)
    {
        if (!said.isEmpty() || got != expected || !counted)
            wrong << QString("%1: holds [%2], not [%3]; %4 done, %5 unmatched; %6").arg(what, got, expected).arg(loaded.done).arg(loaded.unmatched).arg(said.left(120));
        else
            did << what;
    };
    if (made.startsWith("error"))
        wrong << "the test's table: " + made.left(160);
    else
        for (const QString &key : { QString("CODE"), QString("NCODE") })
        {
            const QStringList headings = { key, "NAME" };
            const QString file = key + ",NAME\nABC,New\nZZ,Zed\n";
            fill();
            QString said = load(table, file, headings, key, toImport::Merge);
            judge("Merge by " + key, said, holds(key), "3:ABC=New DEF=d ZZ=Zed", loaded.done == 2);
            fill();
            said = load(table, file, headings, key, toImport::Update);
            judge("Update by " + key, said, holds(key), "2:ABC=New DEF=d", loaded.unmatched == 1);
            fill();
            said = load(table, file, headings, key, toImport::Delete);
            judge("Delete by " + key, said, holds(key), "1:DEF=d", loaded.unmatched == 1);
        }
    if (!made.startsWith("error"))
    {
        // next door: a key of characters of any length finds its row as before
        fill();
        const QString said = load(table, "NAME,CODE\na,XYZ\nq,QQQ\n", { "NAME", "CODE" }, "NAME", toImport::Update);
        judge("Update by a VARCHAR key", said, holds("CODE"), "2:DEF=d XYZ=a", loaded.unmatched == 1);
    }
    otherSession("drop table " + table);
    step("Import: Merge, Update and Delete by a CHAR or NCHAR key find the row the file names (Merge adds no second row of the key), and a key of characters "
         "of any length finds its row as before", wrong.isEmpty(), wrong.isEmpty() ? did.join("; ") : wrong.join(" | "));
    if (!m_mysql)
        return;
    wrong.clear();
    did.clear();
    const QString years = "TORA_IMPORT_YEAR";
    otherSession("drop table if exists " + years);
    const QString madeYears = otherSession("create table " + years + " (ID int primary key, Y year, B bit(8))");
    const QString yearHolds = "select group_concat(concat(ID, '=', Y + 0, '/', B + 0) order by ID separator ' ') from " + years;
    if (madeYears.startsWith("error"))
        wrong << "the test's table: " + madeYears.left(160);
    else
    {
        QString said = load(years, "ID,Y,B\n1,0000,5\n2,0,0\n3,2026,255\n4,99,1\n5,00,2\n6,01,3\n7,69,4\n", { "ID", "Y", "B" }, "ID", toImport::Insert);
        QString got = otherSession(yearHolds);
        if (!said.isEmpty() || got != "1=0/5 2=2000/0 3=2026/255 4=1999/1 5=2000/2 6=2001/3 7=2069/4")
            wrong << QString("Insert of the years 0000, 0, 2026, 99, 00, 01 and 69: holds [%1]; %2").arg(got, said.left(120));
        else
            did << "Insert: [" + got + "]";
        // by the year 0000, by 2000, which two rows have, by a year of two digits, and by a BIT
        said = load(years, "Y,B\n0000,7\n00,8\n99,9\n", { "Y", "B" }, "Y", toImport::Update);
        got = otherSession(yearHolds);
        if (!said.isEmpty() || got != "1=0/7 2=2000/8 3=2026/255 4=1999/9 5=2000/8 6=2001/3 7=2069/4")
            wrong << QString("Update by the years 0000, 00 and 99: holds [%1]; %2 unmatched; %3").arg(got).arg(loaded.unmatched).arg(said.left(120));
        else
            did << "Update by the years 0000, 00 and 99: [" + got + "]";
        said = load(years, "B,Y\n255,70\n", { "B", "Y" }, "B", toImport::Update);
        got = otherSession(yearHolds);
        if (!said.isEmpty() || got != "1=0/7 2=2000/8 3=1970/255 4=1999/9 5=2000/8 6=2001/3 7=2069/4")
            wrong << QString("Update by a BIT: holds [%1]; %2 unmatched; %3").arg(got).arg(loaded.unmatched).arg(said.left(120));
        else
            did << "Update by a BIT: [" + got + "]";
    }
    otherSession("drop table " + years);
    step("Import, MySQL and MariaDB: a year of a file is the one the server reads in its digits (0000 the year 0000, 00 and 0 the year 2000, 99 the year 1999), "
         "and rows are found by such a key and by a BIT key",
         wrong.isEmpty(), wrong.isEmpty() ? did.join("; ") : wrong.join(" | "));
}

// The assistant's import loads from a work copy: a file of it that somebody
// changed after it was read is not loaded with its old rows
void toSmokeTest::importSourceChangedTest()
{
    m_doing = "Assisted import: a file changed after it was read";
    const QString table = m_pg ? "tora_import_stale" : "TORA_IMPORT_STALE";
    otherSession("drop table " + table);
    const QString made = otherSession("create table " + table + (m_oracle ? " (ID number(6), NAME varchar2(20))" : " (ID int, NAME varchar(20))"));
    const QString projectBefore = toAssistantPermissions::projectFolder();
    QTemporaryDir project;
    toAssistantPermissions::setProjectFolder(project.path());
    const auto put = [&](const QString &name, const QByteArray &content, const QDateTime &when = QDateTime())
    {
        QDir(project.path()).mkpath(QFileInfo(name).path());
        QFile file(project.filePath(name));
        if (file.open(QIODevice::WriteOnly))
            file.write(content);
        file.flush();
        if (when.isValid())
            file.setFileTime(when, QFileDevice::FileModificationTime);
    };
    QPointer<toAssistantSession> session = new toAssistantSession(*m_connection, nullptr);
    const auto tool = [&](const char *name, const QJsonObject &input)
    {
        QJsonObject result;
        bool answered = false;
        if (const toAssistantTool *found = toAssistantTools::find(name))
            found->run(input, *session, [&](const QJsonObject &given) { result = given; answered = true; });
        waitUntil([&] { return answered; }, 30);
        if (!answered)
            result.insert("error", "no answer");
        return result;
    };
    const auto text = [](const QJsonObject &object) { return QString::fromUtf8(QJsonDocument(object).toJson(QJsonDocument::Compact)); };
    const auto rows = [&]() { return otherSession("select count(*) from " + table); };
    const auto names = [&]() { return otherSession("select min(NAME) from " + table); };

    put("first/people.csv", "ID,NAME\n1,old\n");
    put("second/people.csv", "ID,NAME\n2,two\n");
    const auto begin = [&](const QString &folder)
    {
        const QJsonObject begun = tool("import_begin", QJsonObject { { "folder", folder } });
        const QJsonObject added = tool("import_add_file", QJsonObject { { "id", "people" }, { "file", "people.csv" }, { "header_row", 1 }, { "first_row", 2 } });
        const QJsonObject target = tool("import_set_target", QJsonObject { { "table", "people" }, { "into", table } });
        return begun.contains("error") || added.contains("error") || target.contains("error") ? text(begun) + text(added) + text(target) : QString();
    };
    const QString begun = made.startsWith("error") ? made : begin("first");
    toImportData *window = nullptr;
    for (toToolWidget *each : toWorkSpaceSingle::Instance().toolWindowList())
        if (toImportData *one = qobject_cast<toImportData*>(each); one && one->assist())
            window = one;
    if (!begun.isEmpty() || !window)
        step("Assisted import, a changed file: the test's import", false, begun);
    else
    {
        QPushButton *check = window->findChild<QPushButton*>("importCheck"), *cancel = window->findChild<QPushButton*>("importCancel");
        QPushButton *load = nullptr;
        for (QPushButton *each : window->findChildren<QPushButton*>())
            if (each->text() == "Load")
                load = each;
        const QLabel *status = window->findChild<QLabel*>("importStatus");
        const auto rest = [&]() { return waitUntil([&] { return window->idle(); }, 60); };
        const auto checked = [&]() { rest(); check->click(); return rest() && window->checked() && load && load->isEnabled(); };

        const bool ready = checked();
        if (load)
            load->click();
        const bool loaded = rest() && rows() == "1" && names() == "old";
        step("Assisted import: with its files as they were read, the work copy is loaded", ready && loaded, rows() + " rows: " + status->text());
        otherChange("delete from " + table);

        // Cancel, and a change in the window, before the files are read again
        const bool again = checked();
        load->click();
        const bool offered = cancel->isEnabled();
        cancel->click();
        const bool stopped = rest() && rows() == "0";
        const QString said = status->text();
        step("Assisted import: Cancel while the files are read again loads nothing and says so", again && offered && stopped && said.contains("canceled"),
             QString("checked %1, Cancel offered %2, %3 rows: %4").arg(again).arg(offered).arg(rows(), said));
        otherChange("delete from " + table);
        const bool third = checked();
        load->click();
        window->mapByPosition();
        const bool dropped = rest() && rows() == "0";
        step("Assisted import: the mapping changed while the files are read again: the load asked for before does not start", third && dropped,
             QString("checked %1, %2 rows: %3").arg(third).arg(rows(), status->text()));
        otherChange("delete from " + table);

        // another import begun while the files are read again
        const bool fourth = checked();
        load->click();
        const QString other = begin("second");
        const bool gone = rest() && rows() == "0";
        step("Assisted import: another one begun while the files are read again: the load does not start, and the window goes on", fourth && other.isEmpty() && gone,
             QString("checked %1, %2 rows, %3: %4").arg(fourth).arg(rows(), other, status->text()));
        otherChange("delete from " + table);

        // mended by somebody: the same length, and the time of the file put back
        const bool fifth = checked();
        const QDateTime when = QFileInfo(project.filePath("second/people.csv")).lastModified();
        put("second/people.csv", "ID,NAME\n2,new\n", when);
        const QJsonObject asked = tool("import_load", QJsonObject());
        rest();
        const bool held = window->hasTransaction();
        if (held)
        {
            QTimer::singleShot(300, this, []()
            {
                if (QMessageBox *box = qobject_cast<QMessageBox*>(toQuestion::open()))
                    for (QAbstractButton *b : box->buttons())
                        if (box->objectName() == "importEndQuestion" && box->buttonRole(b) == QMessageBox::AcceptRole)
                            b->click();
            });
            window->rollback();
            rest();
        }
        step("Assisted import: a file changed after it was read is not loaded by the assistant, which is told why",
             fifth && !held && asked.value("error").toString().contains("people.csv") && status->text().contains("people.csv"),
             QString("checked %1, rows waiting %2: %3").arg(fifth).arg(held).arg(text(asked).left(300)));
        QComboBox *commit = window->findChild<QComboBox*>("importCommit");
        commit->setCurrentIndex(0);
        emit commit->activated(0);
        const bool sixth = checked();
        load->click();
        rest();
        step("Assisted import: nor by the user's Load; the line at the bottom names the file", sixth && rows() == "0" && status->text().contains("people.csv")
             && !load->isEnabled(), QString("checked %1, %2 rows: %3").arg(sixth).arg(rows(), status->text()));
        const QJsonObject target = tool("import_set_target", QJsonObject { { "table", "people" }, { "into", table } });
        step("Assisted import: nor is its work copy checked against a table for the assistant", target.value("error").toString().contains("people.csv"),
             text(target).left(300));
    }
    delete session;
    if (window)
        toWorkSpaceSingle::Instance().closeToolWidget(window);
    wait(300);
    toAssistantPermissions::setProjectFolder(projectBefore);
    otherSession("drop table " + table);
}

// The file is saved again while the import window is open, with its columns
// or sheets in other places: they are taken by their names, and nothing is
// loaded where a name is not found again
void toSmokeTest::importFileMendedTest()
{
    m_doing = "Import window: the file saved again";
    const QString table = m_pg ? "tora_import_mended" : "TORA_IMPORT_MENDED";
    otherSession("drop table " + table);
    const QString made = otherSession("create table " + table + (m_oracle ? " (ID number(6), FIRST_NAME varchar2(20), LAST_NAME varchar2(20), CITY varchar2(20), ORIGIN varchar2(20))"
                                      : " (ID int, FIRST_NAME varchar(20), LAST_NAME varchar(20), CITY varchar(20), ORIGIN varchar(20))"));
    toImportData *window = nullptr;
    if (!made.startsWith("error"))
        for (toTool *tool : ToolsRegistrySing::Instance())
            if (tool->menuItem() && QString::fromLatin1(tool->menuItem()) == "Import Table Data" && tool->canHandle(*m_connection))
                window = qobject_cast<toImportData*>(tool->createWindow());
    if (!window)
    {
        step("Import window, a file saved again: the test's table and window", false, made);
        otherSession("drop table " + table);
        return;
    }
    QTemporaryDir folder;
    const auto settle = [&]() { return waitUntil([&]() { return window->idle(); }, 60); };
    const auto pick = [&](const QString &name, int index)
    {
        QComboBox *combo = window->findChild<QComboBox*>(name);
        combo->setCurrentIndex(index);
        emit combo->activated(index);
    };
    QPushButton *checkButton = window->findChild<QPushButton*>("importCheck"), *loadButton = window->findChild<QPushButton*>("importLoadButton");
    QLabel *status = window->findChild<QLabel*>("importStatus");
    QComboBox *sheets = window->findChild<QComboBox*>("importSheet");
    const QString each = m_mysql ? "concat_ws('/', ID, FIRST_NAME, LAST_NAME, coalesce(CITY, '-'), coalesce(ORIGIN, '-'))"
                         : "ID || '/' || coalesce(FIRST_NAME, '-') || '/' || coalesce(LAST_NAME, '-') || '/' || coalesce(CITY, '-') || '/' || coalesce(ORIGIN, '-')";
    // what the table holds, which is empty again afterwards
    const auto holds = [&]()
    {
        const QString got = otherSession("select " + (m_oracle ? "listagg(" + each + ", ' ') within group (order by ID)"
                                                      : m_pg ? "string_agg(" + each + ", ' ' order by ID)" : "group_concat(" + each + " order by ID separator ' ')")
                                         + " from " + table);
        otherChange("delete from " + table);
        return got == "(none)" ? QString() : got;
    };
    const auto check = [&]() { checkButton->click(); return settle(); };
    // Load, if the window offers it, and what the table then holds
    const auto load = [&]()
    {
        const bool offered = loadButton->isEnabled();
        if (offered)
            loadButton->click();
        settle();
        const QString got = holds();
        return offered ? got : "Load is off, " + (got.isEmpty() ? QString("no rows") : got);
    };
    const auto off = QString("Load is off, no rows");
    const auto write = [&](const QString &name, const QByteArray &content)
    {
        QFile file(folder.filePath(name));
        if (file.open(QIODevice::WriteOnly))
            file.write(content);
        return file.fileName();
    };
    window->setTable(table);
    settle();

    // ---- a text file: the columns change places, a constant is the user's
    window->setFile(write("people.csv", "id,first_name,last_name,city\nx,Anna,Berg,Oslo\n2,Cid,Dahl,Rome\n"));
    settle();
    QComboBox *origin = window->findChild<QComboBox*>("importSource4");
    pick("importSource4", origin->findText("a constant"));
    QLineEdit *constant = window->findChild<QLineEdit*>("importConstant4");
    constant->setText("web");
    emit constant->textEdited("web");
    settle();
    const bool fails = !loadButton->isEnabled();
    write("people.csv", "id,last_name,first_name,city\n1,Berg,Anna,Oslo\n2,Dahl,Cid,Rome\n");
    check();
    QString said = status->text(), got = load();
    step("Import window: a file mended and saved with its columns in another order goes into the columns of the same names",
         fails && got == "1/Anna/Berg/Oslo/web 2/Cid/Dahl/Rome/web", "failed at first " + QString(fails ? "yes" : "no") + ": [" + got + "] " + said);

    // a column renamed: its values are not left out without a word
    write("people.csv", "id,last_name,vorname,city\n1,Berg,Anna,Oslo\n");
    check();
    said = status->text();
    got = load();
    const bool named = said.contains("first_name", Qt::CaseInsensitive);
    // saved once more before that: it still waits
    write("people.csv", "vorname,id,last_name,city\nAnna,1,Berg,Oslo\n");
    check();
    const QString twice = load();
    QComboBox *first = window->findChild<QComboBox*>("importSource1");
    pick("importSource1", first->findText("vorname", Qt::MatchContains));
    settle();
    const QString chosen = load();
    step("Import window: a column that lost its heading is named, and nothing is loaded until its source is chosen",
         got == off && named && twice == off && chosen == "1/Anna/Berg/Oslo/web",
         "[" + got + "] " + said.left(200) + " | saved once more: [" + twice + "] | chosen: [" + chosen + "]");

    // the headings change places between Check and Load, the rows stay
    write("people.csv", "id,first_name,last_name,city\n1,Anna,Berg,Oslo\n");
    window->setFile(folder.filePath("people.csv"));
    settle();
    const bool before = loadButton->isEnabled();
    write("people.csv", "id,last_name,first_name,city\n1,Anna,Berg,Oslo\n");
    got = load();
    said = status->text();
    check();
    const QString after = load();
    step("Import window: headings changed after the check: Load refuses, and the next check goes by the new ones",
         before && got.isEmpty() && said.contains("no longer reads") && after.startsWith("1/Berg/Anna/Oslo/"), "[" + got + "] " + said.left(160) + " | then [" + after + "]");

    // no headings to go by
    window->setFile(write("plain.csv", "1,Anna,Berg,Oslo\n2,Cid,Dahl,Rome\n"));
    settle();
    const bool plain = loadButton->isEnabled();
    write("plain.csv", "1,Dr,Anna,Berg,Oslo\n2,Mr,Cid,Dahl,Rome\n");
    check();
    said = status->text();
    got = load();
    step("Import window: a file without headings that has a column more: nothing is loaded until the columns are chosen", plain && got == off,
         "[" + got + "] " + said.left(200));

    // the delimiter is the user's, the encoding was found: it is found again
    window->setFile(write("signs.csv", "id;first_name;last_name;city\n1;J\xc3\xb6rg;Berg;Oslo\n"));
    settle();
    pick("importDelimiter", window->findChild<QComboBox*>("importDelimiter")->findData(";"));
    settle();
    write("signs.csv", "id;first_name;last_name;city\n1;J\xf6rg;Berg;K\xf6ln\n");
    check();
    got = load();
    step("Import window: a file saved again in another encoding is read in that one, with a delimiter the user chose",
         got.startsWith(QString::fromUtf8("1/J\xc3\xb6rg/Berg/K\xc3\xb6ln/")), "[" + got + "]");

#ifdef TORA_HAVE_XLSXWRITER
    // ---- a workbook: by sheet, its name, its headings and one row
    struct Page { const char *name; QList<QByteArray> headings, row; };
    const auto book = [&](const QString &name, const QList<Page> &pages, bool formula = false)
    {
        lxw_workbook *workbook = workbook_new(QFile::encodeName(folder.filePath(name)).constData());
        for (const Page &page : pages)
        {
            lxw_worksheet *sheet = workbook_add_worksheet(workbook, page.name);
            for (int i = 0; i < page.headings.size(); ++i)
                worksheet_write_string(sheet, 0, lxw_col_t(i), page.headings.at(i).constData(), nullptr);
            for (int i = 0; i < page.row.size(); ++i)
                worksheet_write_string(sheet, 1, lxw_col_t(i), page.row.at(i).constData(), nullptr);
            if (formula)
                worksheet_write_formula(sheet, 1, 0, "=1+1", nullptr);
        }
        workbook_close(workbook);
        return folder.filePath(name);
    };
    const QList<QByteArray> heads = { "id", "first_name", "last_name", "city" };
    window->setFile(book("book.xlsx", { { "January", heads, { "1", "Anna", "Berg", "Oslo" } }, { "February", heads, { "2", "Cid", "Dahl", "Rome" } } }));
    settle();
    pick("importSheet", 1);
    settle();
    book("book.xlsx", { { "Notes", { "note" }, { "mended" } }, { "January", heads, { "1", "Anna", "Berg", "Oslo" } },
                        { "February", { "title", "id", "first_name", "last_name", "city" }, { "Dr", "2", "Cid", "Dahl", "Rome" } } });
    check();
    got = load();
    step("Import window: a workbook saved again with a sheet and a column put in front: the sheet that was chosen, by its headings",
         got.startsWith("2/Cid/Dahl/Rome/") && sheets->currentText() == "February" && sheets->count() == 3, "[" + got + "] from " + sheets->currentText());
    book("book.xlsx", { { "January", heads, { "1", "Anna", "Berg", "Oslo" } }, { "March", heads, { "3", "Eva", "Falk", "Bonn" } } });
    check();
    said = status->text();
    got = load();
    const int none = sheets->currentIndex();
    pick("importSheet", 1);
    settle();
    const QString march = load();
    step("Import window: the sheet that was chosen is gone: nothing is loaded from another until one is chosen",
         got == off && none == -1 && said.contains("February") && march.startsWith("3/Eva/Falk/Bonn/"), "[" + got + "] " + said.left(120) + " | then [" + march + "]");

    // the sheet that is gone was the file's before: another file is read from its own first sheet
    book("book.xlsx", { { "January", heads, { "1", "Anna", "Berg", "Oslo" } } });
    check();
    const bool goneAgain = sheets->currentIndex() == -1 && status->text().contains("March");
    window->setFile(book("other.xlsx", { { "Solo", heads, { "4", "Gil", "Holm", "Kiel" } } }));
    settle();
    said = status->text() + " / " + (window->findChild<QLabel*>("importFileNote") ? window->findChild<QLabel*>("importFileNote")->text() : QString());
    got = load();
    step("Import window: after a sheet that is gone, another workbook is read as itself: nothing is said of the sheet or of a saving, and its rows load",
         goneAgain && got.startsWith("4/Gil/Holm/Kiel/") && !said.contains("March") && !said.contains("any more") && !said.contains("saved again"),
         QString("gone before %1; [%2] %3").arg(goneAgain).arg(got, said.left(200)));

    // the user's word for results of formulas is for the file as it was
    window->setFile(book("calc.xlsx", { { "One", heads, { "1", "Anna", "Berg", "Oslo" } } }, true));
    settle();
    QPushButton *formulas = window->findChild<QPushButton*>("importFormulas");
    const bool doubted = formulas && formulas->isEnabled() && !loadButton->isEnabled();
    QTimer::singleShot(300, this, []()
    {
        if (QMessageBox *box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget()); box && box->objectName() == "importFormulaQuestion")
            for (QAbstractButton *button : box->buttons())
                if (button->text().remove('&') == "Take the Values")
                    button->click();
    });
    m_answersOwn = true;
    if (formulas)
        formulas->click();
    m_answersOwn = false;
    settle();
    const bool taken = loadButton->isEnabled();
    book("calc.xlsx", { { "One", heads, { "1", "Eva", "Berg", "Oslo" } } }, true);
    check();
    got = load();
    step("Import window: formula results taken on the user's word are asked about again for the file saved again", doubted && taken && got == off,
         QString("in doubt %1, taken %2, then [%3]").arg(doubted).arg(taken).arg(got));
#endif
    toWorkSpaceSingle::Instance().closeToolWidget(window);
    wait(300);
    otherSession("drop table " + table);
}

// The table is altered while the import window is open: the values are
// checked and converted for its columns as they are, not as they were
void toSmokeTest::importTableChangedTest()
{
    m_doing = "Import window: the table altered";
    const QString table = m_pg ? "tora_import_altered" : "TORA_IMPORT_ALTERED";
    const QString text20 = m_oracle ? "varchar2(20)" : "varchar(20)", whole = m_oracle ? "number(6)" : m_pg ? "integer" : "int";
    otherSession("drop table " + table);
    const QString made = otherSession("create table " + table + " (ID " + whole + ", CODE " + whole + ")");
    toImportData *window = nullptr;
    if (!made.startsWith("error"))
        for (toTool *tool : ToolsRegistrySing::Instance())
            if (tool->menuItem() && QString::fromLatin1(tool->menuItem()) == "Import Table Data" && tool->canHandle(*m_connection))
                window = qobject_cast<toImportData*>(tool->createWindow());
    if (!window)
    {
        step("Import window, the table altered: the test's table and window", false, made);
        otherSession("drop table " + table);
        return;
    }
    QTemporaryDir folder;
    const auto settle = [&]() { return waitUntil([&]() { return window->idle(); }, 60); };
    QPushButton *checkButton = window->findChild<QPushButton*>("importCheck"), *loadButton = window->findChild<QPushButton*>("importLoadButton");
    QLabel *status = window->findChild<QLabel*>("importStatus"), *note = window->findChild<QLabel*>("importFileNote");
    QTableWidget *map = window->findChild<QTableWidget*>("importMapping");
    // what the table holds, by these columns; it is empty again afterwards
    const auto holds = [&](const QStringList &columns)
    {
        QStringList parts;
        for (const QString &column : columns)
            parts << "coalesce(" + (m_mysql ? column : m_pg ? column + "::text" : "to_char(" + column + ")") + ", '-')";
        const QString each = m_mysql ? "concat_ws('/', " + parts.join(", ") + ")" : parts.join(" || '/' || ");
        const QString got = otherSession("select " + (m_oracle ? "listagg(" + each + ", ' ') within group (order by ID)"
                                                      : m_pg ? "string_agg(" + each + ", ' ' order by ID)" : "group_concat(" + each + " order by ID separator ' ')")
                                         + " from " + table);
        otherChange("delete from " + table);
        return got == "(none)" ? QString() : got;
    };
    const auto check = [&]() { checkButton->click(); return settle(); };
    const auto load = [&](const QStringList &columns)
    {
        const bool offered = loadButton->isEnabled();
        if (offered)
            loadButton->click();
        settle();
        const QString got = holds(columns);
        return offered ? got : "Load is off, " + (got.isEmpty() ? QString("no rows") : got);
    };
    const auto write = [&](const QString &name, const QByteArray &content)
    {
        QFile file(folder.filePath(name));
        if (file.open(QIODevice::WriteOnly))
            file.write(content);
        return file.fileName();
    };
    const auto type = [&](int row) { return map && map->item(row, 1) ? map->item(row, 1)->text() : QString(); };
    const auto alter = [&](const QString &oracle, const QString &pg, const QString &mysql)
    {
        return otherSession("alter table " + table + " " + (m_oracle ? oracle : m_pg ? pg : mysql));
    };
    const QStringList two = { "ID", "CODE" }, three = { "ID", "CODE", "CITY" };
    const QString off = "Load is off, no rows";

    // ---- a whole number made a text: the codes keep their zeros
    window->setTable(table);
    settle();
    window->setFile(write("codes.csv", "id,code\n1,007\n2,012\n3,0450\n"));
    settle();
    const QString first = type(1);
    const bool ready = loadButton->isEnabled();
    QString altered = alter("modify (CODE " + text20 + ")", "alter column code type " + text20, "modify CODE " + text20);
    check();
    const QString then = type(1), noted = note->text();
    QString got = load(two);
    step("Import window: a column made a text while the window is open is loaded as a text, and the window shows it as it is now",
         ready && first != then && then.contains("char", Qt::CaseInsensitive) && noted.contains("were changed") && got == "1/007 2/012 3/0450",
         QString("ready %1, %2 then %3 (%4): [%5] %6").arg(ready).arg(first, then, altered, got, noted.right(120)));

    // ---- altered between the check and the load
    check();
    const bool again = loadButton->isEnabled();
    altered = alter("modify (CODE " + whole + ")", "alter column code type integer using code::integer", "modify CODE int");
    got = load(two);
    const QString said = status->text();
    check();
    const QString after = load(two);
    step("Import window: the table altered after the check: Load refuses and stores nothing, and the next check goes by the columns as they are",
         again && got.isEmpty() && said.contains("not as it was") && after == "1/7 2/12 3/450", QString("checked %1 (%2): [%3] %4 | then [%5]").arg(again).arg(altered, got, said.left(160), after));

    // ---- a column the file has is added to the table
    window->setFile(write("cities.csv", "id,code,city\n1,7,Oslo\n"));
    settle();
    const int before = map->rowCount();
    altered = alter("add (CITY " + text20 + ")", "add column city " + text20, "add CITY " + text20);
    check();
    const int rows = map->rowCount();
    got = load(three);
    step("Import window: a column added to the table is shown and is fed by the file column of its name", before == 2 && rows == 3 && got == "1/7/Oslo",
         QString("%1 then %2 columns (%3): [%4]").arg(before).arg(rows).arg(altered, got));

    // ---- a column too narrow is made wide enough
    window->setFile(write("wide.csv", "id,code,city\n1,7,Llanfairpwllgwyngyllgogery\n"));
    settle();
    const bool narrow = !loadButton->isEnabled();
    const QString wider = m_oracle ? "varchar2(40)" : "varchar(40)";
    altered = alter("modify (CITY " + wider + ")", "alter column city type " + wider, "modify CITY " + wider);
    check();
    got = load(three);
    step("Import window: a value too long for its column passes the check once the column is made wide enough", narrow && got == "1/7/Llanfairpwllgwyngyllgogery",
         QString("too long at first %1 (%2): [%3]").arg(narrow).arg(altered, got));

    // ---- the table named once more reads its columns again, and keeps what was mapped
    window->setFile(write("cities.csv", "id,code,city\n1,7,Oslo\n"));
    settle();
    QComboBox *source = window->findChild<QComboBox*>("importSource1");
    const int constant = source ? source->findText("a constant") : -1;
    if (constant >= 0)
    {
        source->setCurrentIndex(constant);
        emit source->activated(constant);
    }
    if (QLineEdit *value = window->findChild<QLineEdit*>("importConstant1"))
    {
        value->setText("99");
        emit value->textEdited("99");
    }
    settle();
    altered = alter("add (NOTE " + text20 + ")", "add column note " + text20, "add NOTE " + text20);
    window->setTable(table);
    settle();
    const int named = map->rowCount();
    got = load(three);
    step("Import window: the table named once more is read again, and a constant the user gave stays with its column", constant >= 0 && named == 4 && got == "1/99/Oslo",
         QString("%1 columns (%2): [%3]").arg(named).arg(altered, got));

    // ---- a column of the key the user ticked leaves the table
    {
        const QString keyed = m_pg ? "tora_import_keygone" : "TORA_IMPORT_KEYGONE";
        otherSession("drop table " + keyed);
        const QString built = otherSession("create table " + keyed + " (ID " + whole + ", GRP " + text20 + ", SEQ " + whole + ", NAME " + text20 + ")");
        const auto fill = [&](bool seq)
        {
            otherChange("delete from " + keyed);
            for (const QString &row : { "1, 'a', 1", "2, 'a', 2", "3, 'b', 1", "4, 'b', 2" })
                otherChange("insert into " + keyed + (seq ? " (ID, GRP, SEQ, NAME) values (" + row : " (ID, GRP, NAME) values (" + row.left(row.lastIndexOf(',')))
                            + ", 'old')");
        };
        // the table's rows as GRP=NAME, in the order of GRP and NAME
        const auto rows = [&]()
        {
            const QString each = m_mysql ? "concat(GRP, '=', NAME)" : "GRP || '=' || NAME";
            return otherSession("select " + (m_oracle ? "listagg(" + each + ", ' ') within group (order by GRP, NAME)"
                                             : m_pg ? "string_agg(" + each + ", ' ' order by GRP, NAME)"
                                                    : "group_concat(" + each + " order by GRP, NAME separator ' ')") + " from " + keyed);
        };
        const auto pick = [&](const char *name, int index)
        {
            if (QComboBox *combo = window->findChild<QComboBox*>(name))
            {
                combo->setCurrentIndex(index);
                emit combo->activated(index);
            }
        };
        const auto tick = [&](const QStringList &keys)
        {
            for (int row = 0; row < map->rowCount(); ++row)
                if (QTableWidgetItem *item = map->item(row, 3); item && (item->flags() & Qt::ItemIsUserCheckable))
                    item->setCheckState(keys.contains(map->item(row, 0)->text(), Qt::CaseInsensitive) ? Qt::Checked : Qt::Unchecked);
            wait(300);
            return settle();
        };
        const auto press = [&]()
        {
            const bool offered = loadButton->isEnabled();
            if (offered)
                loadButton->click();
            settle();
            return offered;
        };
        fill(true);
        window->setTable(keyed);
        settle();
        window->setFile(write("keyed.csv", "grp,seq,name\na,1,new\nb,2,new\n"));
        settle();
        pick("importMode", 1);
        pick("importCommit", 0);
        tick({ "GRP", "SEQ" });
        const bool offered = waitUntil([&] { return window->checked() && loadButton->isEnabled(); }, 20);
        altered = otherSession("alter table " + keyed + " drop column SEQ");
        press();                    // refused: the table is not as it was checked
        check();
        const bool pressed = press();
        const QString held = status->text(), kept = rows();
        // the user's own tick lets it go on
        tick({ "GRP" });
        check();
        const bool let = press();
        const QString byGroup = rows();
        step("Import window: a column of the ticked key dropped from the table: Update waits and changes no row until a key is ticked again",
             !built.startsWith("error") && offered && !pressed && held.contains("part of the key") && kept == "a=old a=old b=old b=old"
             && let && byGroup == "a=new a=new b=new b=new",
             QString("made %1, offered %2 (%3), Update pressed %4: [%5] %6 | ticked again %7: [%8]")
             .arg(built).arg(offered).arg(altered).arg(pressed).arg(kept, held.left(200)).arg(let).arg(byGroup));

        // the same for a Delete, the key column renamed
        fill(false);
        window->setFile(write("gone.csv", "id,grp\n1,a\n"));
        settle();
        pick("importMode", 3);
        tick({ "ID", "GRP" });
        const bool deleting = waitUntil([&] { return window->checked() && loadButton->isEnabled(); }, 20);
        altered = otherSession("alter table " + keyed + " rename column ID to NUM");
        press();
        check();
        const bool deleted = press();
        const QString why = status->text(), left = rows();
        step("Import window: a column of the ticked key renamed in the table: Delete waits and deletes no row",
             deleting && !deleted && why.contains("part of the key") && left == "a=old a=old b=old b=old",
             QString("offered %1 (%2), Delete pressed %3: [%4] %5").arg(deleting).arg(altered).arg(deleted).arg(left, why.left(200)));
        pick("importMode", 0);
        otherSession("drop table " + keyed);
        window->setTable(table);
        settle();
    }

    // ---- the table is gone
    otherSession("drop table " + table);
    check();
    const bool none = !loadButton->isEnabled();
    const QString gone = status->text();
    step("Import window: a table dropped while the window is open is said, with nothing to load", none && map->rowCount() == 0 && !gone.isEmpty(), gone.left(200));
    toWorkSpaceSingle::Instance().closeToolWidget(window);
    wait(300);
    otherSession("drop table " + table);
}
