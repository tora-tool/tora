// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include <QtCore/QSaveFile>
#include <QtCore/QString>
#include <QtCore/QStringEncoder>

#include <functional>
#include <memory>

/** Where a formatter puts the text of an export, piece by piece (a heading,
 * a row). add() false: the text was not taken, and the formatter stops. */
class toExportSink
{
    public:
        virtual ~toExportSink();
        virtual bool add(const QString &text) = 0;
        /** Asked before each piece is taken: false stops the writing (Cancel,
         * a value that could not be read). */
        std::function<bool()> goOn;
    protected:
        bool going() const
        {
            return !goOn || goOn();
        }
};

/** The text collected in one string (the clipboard, and every caller of
 * toListViewFormatter::getFormattedString). */
class toExportText : public toExportSink
{
    public:
        /** @param limit the most bytes of UTF-16 the text may take; -1: none */
        explicit toExportText(qint64 limit = -1);
        bool add(const QString &text) override;
        const QString &text() const
        {
            return Text;
        }
        QString take();
        /** A piece was refused because the text would have passed the limit. */
        bool over() const
        {
            return Over;
        }
    private:
        const qint64 Limit;
        QString Text;
        bool Over = false;
};

/** The text written to a file as it comes, the bytes as toWriteFile makes
 * of the whole text: the line ends of the preference set in the text, then
 * the encoding of the settings, a text beginning with a byte order mark
 * (U+FEFF) as UTF-8 with the mark. Written to a staged file (QSaveFile) that
 * takes the file's place only at commit(); a failure, Cancel, or a sink
 * dropped without commit() leaves the file as it was.
 *
 * When the encoding cannot hold a character, add() is false and
 * encodingFailed() true: the writer begins again with a new sink made with
 * asUtf8 (UTF-8 with the mark, as toWriteFile writes such a text). */
class toExportFile : public toExportSink
{
    public:
        enum class LineEnds { AsWritten, Unix, Windows, Mac };
        /** The line ends of the preference ToConfiguration::Main::LineEnd. */
        static LineEnds lineEnds(const QString &preference);

        /** @param piece characters encoded and written at a time */
        toExportFile(const QString &file, const QString &encoding, LineEnds ends, bool asUtf8 = false, int piece = 1 << 20);
        ~toExportFile() override;

        /** False, with problem(), when the file cannot be begun. */
        bool open();
        bool add(const QString &text) override;
        /** Writes what is held and puts the file in place. */
        bool commit();
        /** Gives the staged file up; the file stays as it was. */
        void cancel();

        bool encodingFailed() const
        {
            return EncodingFailed;
        }
        /** Written as UTF-8 with a mark because the encoding could not
         *  hold the text (asUtf8). */
        bool asUtf8() const
        {
            return AsUtf8;
        }
        QString problem() const
        {
            return Problem;
        }
        qint64 bytesWritten() const
        {
            return Bytes;
        }
        /** Tests: a write that reaches this byte fails, as on a full disk. */
        qint64 failAtByte = -1;

    private:
        bool take(QStringView text, bool last);
        bool put(const QByteArray &bytes);
        bool fail(const QString &why);

        const QString FileName;
        const QString Encoding;
        const LineEnds Ends;
        const bool AsUtf8;
        const int Piece;
        std::unique_ptr<QSaveFile> File;
        QStringEncoder Encoder;
        bool Begun = false;      // the first character was seen
        bool HeldCr = false;     // a \r at the end of the last piece
        bool EncodingFailed = false;
        bool Failed = false;
        bool Done = false;
        qint64 Bytes = 0;
        QString Problem;
};
