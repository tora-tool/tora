// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include "core/toexportsettings.h"
#include "core/toresultstore.h"
#include "widgets/toresultmodel.h"

#include <QtCore/QString>

class QWidget;

/** An export or copy of all rows of a kept result, read from its store
 * rather than from the grid's model: the grid holds only the rows it has
 * shown, the store every row (docs/RESULT-STORE.md, stage 2).
 *
 * Written as it is read: a file through toExportFile (begun again as UTF-8
 * when the file encoding cannot hold a character), a workbook through
 * toXlsxWriter, the clipboard's text up to a limit. Nothing is written, and
 * the file or the clipboard stays as it was, unless every row was read and
 * checked and the count is the store's. */
namespace toResultStoreExport
{
    enum class Kind { File, Workbook, Clipboard };

    struct Job
    {
        explicit Job(const toExportSettings &chosen)
            : settings(chosen)
        {
        }
        toResultStorePtr store;
        toResultModel::HeaderList headers;
        /** The choice of the export window, with the grid's hidden columns
         * and selection taken. */
        toExportSettings settings;
        Kind kind = Kind::File;
        QString file;
    };

    struct Result
    {
        bool done = false;
        /** Why nothing was written; empty when done. */
        QString problem;
        /** What was changed to fit (a workbook), or that the file was
         * written as UTF-8. */
        QString notes;
        /** Kind::Clipboard: the text, given to the clipboard by the caller. */
        QString text;
    };

    /** The most bytes of text the clipboard is given (256 MiB). */
    qint64 clipboardLimit();

    /** Writes the job; a progress window with Cancel shows while it runs. */
    Result run(const Job &job);
}
