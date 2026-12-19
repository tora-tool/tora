// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "tools/toresultstoreexport.h"

#include "core/toconfiguration.h"
#include "core/toexportsink.h"
#include "core/tolistviewformatter.h"
#include "core/tolistviewformatterfactory.h"
#include "core/tolistviewformatteridentifier.h"
#include "core/tomainwindow.h"
#include "core/toxlsxwriter.h"
#include "core/utils.h"
#include "widgets/toresultstoremodel.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QElapsedTimer>
#include <QtCore/QThread>
#include <QtWidgets/QApplication>
#include <QtWidgets/QProgressDialog>

#include <memory>

namespace
{
    unsigned long testDelay();

    QString tr(const char *text)
    {
        return QCoreApplication::translate("toResultStoreExport", text);
    }

    // The progress window, and Cancel. Events are let through a few times
    // a second, not at every row.
    class Progress
    {
        public:
            explicit Progress(qint64 rows)
                // the main window is the parent: the grid may go while this runs
                : Dialog(tr("Exporting rows..."), tr("Cancel"), 0, int(qMin<qint64>(rows, INT_MAX)), Utils::toQMainWindow())
            {
                Dialog.setWindowTitle(tr("Export"));
                Dialog.setWindowModality(Qt::WindowModal);
                Dialog.setMinimumDuration(500);
                Dialog.setObjectName(QStringLiteral("storeExportProgress"));
                Timer.start();
            }
            /** False after Cancel. */
            bool tick(qint64 done)
            {
                if (Delay > 0)
                    QThread::msleep(Delay);
                if (Timer.elapsed() >= 100)
                {
                    Timer.restart();
                    Dialog.setValue(int(qMin<qint64>(done, Dialog.maximum())));
                    QApplication::processEvents();
                }
                return !Dialog.wasCanceled();
            }
            bool canceled() const
            {
                return Dialog.wasCanceled();
            }
        private:
            QProgressDialog Dialog;
            QElapsedTimer Timer;
            const unsigned long Delay = testDelay();
    };

    bool testing()
    {
        static const bool smoke = QCoreApplication::arguments().contains(QStringLiteral("--smoke-test"));
        return smoke;
    }

    // tests: milliseconds the writing waits at each row, so that Cancel can
    // be pressed while it runs
    unsigned long testDelay()
    {
        return testing() ? qEnvironmentVariable("TORA_TEST_EXPORT_ROW_MS").toULong() : 0;
    }

    // Why the rows read are not the whole result, or empty when they are.
    QString notWhole(const toResultStoreModel &model, const toResultStorePtr &store)
    {
        if (model.failed())
            return model.failure();
        if (model.verified() != store->rows())
            return tr("%L1 of %L2 rows were read").arg(model.verified()).arg(store->rows());
        return QString();
    }

    toResultStoreExport::Result text(const toResultStoreExport::Job &job)
    {
        using toResultStoreExport::Kind;
        toResultStoreExport::Result result;
        const qint64 rows = job.store->rows();
        // The XML spreadsheet says that it is UTF-8, and is written as it is
        // made, as toWriteFile writes its bytes; every other text takes the
        // encoding and line ends of the preferences.
        const bool xml = job.settings.type == toListViewFormatterIdentifier::XLSX;
        const QString encoding = xml ? QStringLiteral("UTF-8")
                                 : toConfigurationNewSingle::Instance().option(ToConfiguration::Main::Encoding).toString();
        const toExportFile::LineEnds ends = xml ? toExportFile::LineEnds::AsWritten
                                            : toExportFile::lineEnds(toConfigurationNewSingle::Instance().option(ToConfiguration::Main::LineEnd).toString());

        for (int attempt = 0; attempt < 2; ++attempt)
        {
            // a new start: the model, its reader, the formatter, the settings
            toExportSettings settings = job.settings;
            toResultStoreModel model(job.store, job.headers);
            if (model.failed())
            {
                result.problem = model.failure();
                return result;
            }
            std::unique_ptr<toListViewFormatter> formatter(toListViewFormatterFactory::Instance().CreateObject(settings.type));
            Progress progress(rows);
            const auto goOn = [&]() { return progress.tick(model.verified()) && !model.failed(); };

            if (job.kind == Kind::Clipboard)
            {
                toExportText sink(toResultStoreExport::clipboardLimit());
                sink.goOn = goOn;
                formatter->write(settings, &model, sink);
                if (progress.canceled())
                    result.problem = tr("Copy canceled");
                else if (model.failed())
                    result.problem = model.failure();
                else if (sink.over())
                    result.problem = tr("The text of all rows is larger than the %L1 MiB the clipboard is given; export the rows to a file")
                                     .arg(toResultStoreExport::clipboardLimit() >> 20);
                else if (!settings.notWritten.isEmpty())
                    result.problem = tr("A value cannot be written in this format (%1)").arg(settings.notWritten);
                else if (!notWhole(model, job.store).isEmpty())
                    result.problem = notWhole(model, job.store);
                else
                {
                    result.text = sink.take();
                    result.done = true;
                }
                return result;
            }

            toExportFile sink(job.file, encoding, ends, attempt == 1);
            // tests: the disk fills at this byte
            bool given = false;
            const qint64 full = testing() ? qEnvironmentVariable("TORA_TEST_EXPORT_FAIL_AT_BYTE").toLongLong(&given) : -1;
            if (given)
                sink.failAtByte = full;
            if (!sink.open())
            {
                result.problem = sink.problem();
                return result;
            }
            sink.goOn = goOn;
            const bool written = formatter->write(settings, &model, sink);
            if (!written && sink.encodingFailed() && attempt == 0)
                continue;   // begun again from the first row, as UTF-8
            // the first cause is said: a failed write stops the rows too
            QString why;
            if (progress.canceled())
                why = tr("Export canceled");
            else if (model.failed())
                why = model.failure();
            else if (!written && !sink.problem().isEmpty())
                why = sink.problem();
            else if (!notWhole(model, job.store).isEmpty())
                why = notWhole(model, job.store);
            else if (!settings.notWritten.isEmpty())
                why = tr("A value cannot be written in this format (%1)").arg(settings.notWritten);
            else if (!written)
                why = tr("The file could not be written");
            if (!why.isEmpty())
            {
                sink.cancel();
                result.problem = why;
                return result;
            }
            if (!sink.commit())
            {
                result.problem = sink.problem();
                return result;
            }
            if (sink.asUtf8())
                result.notes = tr("It was written as UTF-8: the text has characters the file encoding of this system cannot hold.");
            result.done = true;
            return result;
        }
        return result;
    }

    toResultStoreExport::Result workbook(const toResultStoreExport::Job &job)
    {
        toResultStoreExport::Result result;
        toResultStoreModel model(job.store, job.headers);
        if (model.failed())
        {
            result.problem = model.failure();
            return result;
        }
        Progress progress(job.store->rows());
        const QString problem = toXlsxWriter::write(job.file, job.settings, &model, QString(), &result.notes, [&](bool last) -> QString
        {
            if (!progress.tick(model.verified()))
                return tr("Export canceled: no file was written.");
            if (model.failed())
                return tr("%1: no file was written.").arg(model.failure());
            // the last word: every row went through
            if (last && !notWhole(model, job.store).isEmpty())
                return tr("%1: no file was written.").arg(notWhole(model, job.store));
            return QString();
        }, true);
        result.problem = problem;
        result.done = problem.isEmpty();
        return result;
    }
}

qint64 toResultStoreExport::clipboardLimit()
{
    // a smaller limit for the smoke test only
    if (QCoreApplication::arguments().contains(QStringLiteral("--smoke-test")))
    {
        bool number = false;
        const qint64 test = qEnvironmentVariable("TORA_TEST_CLIPBOARD_LIMIT").toLongLong(&number);
        if (number && test >= 0)
            return test;
    }
    return 256LL << 20;
}

toResultStoreExport::Result toResultStoreExport::run(const Job &job)
{
    if (!job.store)
    {
        Result result;
        result.problem = tr("The rows of this result are not kept");
        return result;
    }
    return job.kind == Kind::Workbook ? workbook(job) : text(job);
}
