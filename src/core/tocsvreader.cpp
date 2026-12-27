// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "core/tocsvreader.h"

#include <QtCore/QFile>
#include <QtCore/QStringDecoder>

namespace
{
const int Chunk = 64 * 1024;
const qsizetype Sample = 1024 * 1024;
const qsizetype DefaultFieldLimit = 16 * 1024 * 1024;
const int SampleRecords = 50;
// Lines above the records that a delimiter may leave whole, as a title
const int TitleLines = 5;

// Windows-1252 is Latin-1 but for these 32 places
const char16_t High1252[32] = { 0x20AC, 0x0081, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0x008D, 0x017D, 0x008F,
                                0x0090, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x009D, 0x017E, 0x0178 };

QString from1252(const QByteArray &bytes)
{
    QString text(bytes.size(), Qt::Uninitialized);
    QChar *out = text.data();
    for (const char each : bytes)
    {
        const uchar c = uchar(each);
        *out++ = QChar(c >= 0x80 && c <= 0x9F ? High1252[c - 0x80] : char16_t(c));
    }
    return text;
}

int bomSize(const QByteArray &start, toCsvReader::Encoding *encoding)
{
    if (start.startsWith("\xEF\xBB\xBF"))
    {
        *encoding = toCsvReader::Utf8;
        return 3;
    }
    if (start.startsWith("\xFF\xFE"))
    {
        *encoding = toCsvReader::Utf16LE;
        return 2;
    }
    if (start.startsWith("\xFE\xFF"))
    {
        *encoding = toCsvReader::Utf16BE;
        return 2;
    }
    return 0;
}

// The bytes of a file as text, a piece at a time
class Decoder
{
public:
    explicit Decoder(toCsvReader::Encoding encoding)
        : m_encoding(encoding)
        , m_decoder(encoding == toCsvReader::Utf16LE   ? QStringConverter::Utf16LE
                    : encoding == toCsvReader::Utf16BE ? QStringConverter::Utf16BE
                                                       : QStringConverter::Utf8)
    {
    }
    QString decode(const QByteArray &bytes)
    {
        m_total += bytes.size();
        m_tail = (m_tail + bytes).right(4);
        return m_encoding == toCsvReader::Windows1252 ? from1252(bytes) : QString(m_decoder.decode(bytes));
    }
    // Whether bytes so far were not text in this encoding
    bool invalid() const { return m_encoding != toCsvReader::Windows1252 && m_decoder.hasError(); }
    // Whether the file ends inside a character. QStringDecoder keeps such
    // bytes for the next piece and has no call that reports them at the end.
    bool cutAtEnd() const
    {
        if (m_encoding == toCsvReader::Utf16LE || m_encoding == toCsvReader::Utf16BE)
            return m_total % 2 != 0;
        if (m_encoding != toCsvReader::Utf8)
            return false;
        int continuation = 0;
        for (qsizetype i = m_tail.size() - 1; i >= 0; --i)
        {
            const uchar byte = uchar(m_tail.at(i));
            if ((byte & 0xC0) == 0x80)
            {
                ++continuation;
                continue;
            }
            const int length = byte >= 0xF0 ? 4 : byte >= 0xE0 ? 3 : byte >= 0xC0 ? 2 : 1;
            return continuation + 1 < length;
        }
        return false;
    }

private:
    toCsvReader::Encoding m_encoding;
    QStringDecoder m_decoder;
    QByteArray m_tail;
    qint64 m_total = 0;
};

// The records of delimited text: fed pieces of it, gives a record when one
// is whole. The one place that knows the rules.
class Splitter
{
public:
    enum Result
    {
        Record,    // one is whole: in row
        More,      // the text ran out inside one
        TooLong    // a field passed the limit
    };

    QChar delimiter = QLatin1Char(',');
    qsizetype fieldLimit = DefaultFieldLimit;

    void restart()
    {
        m_state = FieldStart;
        m_field.clear();
        m_quoted = false;
        m_any = false;
        m_skipLineFeed = false;
    }

    // Goes on in text from at, adding to row.values
    Result feed(const QString &text, qsizetype &at, toImportRow &row)
    {
        const qsizetype size = text.size();
        while (at < size)
        {
            const QChar c = text.at(at++);
            if (m_skipLineFeed)
            {
                m_skipLineFeed = false;
                if (c == QLatin1Char('\n'))
                    continue;
            }
            const bool lineEnd = c == QLatin1Char('\n') || c == QLatin1Char('\r');
            switch (m_state)
            {
            case FieldStart:
                if (c == QLatin1Char('"'))
                {
                    m_state = Quoted;
                    m_quoted = true;
                    m_any = true;
                }
                else if (c == delimiter)
                {
                    push(row);
                    m_any = true;
                }
                else if (lineEnd)
                {
                    // After a delimiter a last, empty field; on a line with nothing, no field at all
                    if (m_any)
                        push(row);
                    return ended(c);
                }
                else
                {
                    m_field += c;
                    m_state = Unquoted;
                    m_any = true;
                }
                break;
            case Unquoted:
                if (c == delimiter)
                    push(row);
                else if (lineEnd)
                {
                    push(row);
                    return ended(c);
                }
                else
                    m_field += c;  // a quote inside is a character like any other
                break;
            case Quoted:
                if (c == QLatin1Char('"'))
                    m_state = QuoteInQuoted;
                else
                    m_field += c;
                break;
            case QuoteInQuoted:
                if (c == QLatin1Char('"'))
                {
                    m_field += c;  // written twice: one quote
                    m_state = Quoted;
                }
                else if (c == delimiter)
                    push(row);
                else if (lineEnd)
                {
                    push(row);
                    return ended(c);
                }
                else
                {
                    m_field += c;  // text after the closing quote: kept, as spreadsheets do
                    m_state = Unquoted;
                }
                break;
            }
            if (m_field.size() > fieldLimit)
                return TooLong;
        }
        return More;
    }

    // The text is at its end: what is left is the last record, if anything is.
    // unclosed: it ends inside quotes.
    bool finish(toImportRow &row, bool *unclosed)
    {
        *unclosed = m_state == Quoted;
        if (!m_any)
            return false;
        push(row);
        m_any = false;
        return true;
    }

private:
    enum State
    {
        FieldStart,
        Unquoted,
        Quoted,
        QuoteInQuoted
    };

    void push(toImportRow &row)
    {
        toImportValue value;
        if (m_quoted || !m_field.isEmpty())
        {
            value.kind = toImportValue::Text;
            value.text = m_field;
        }
        row.values.append(value);
        m_field.clear();
        m_quoted = false;
        m_state = FieldStart;
    }

    Result ended(QChar c)
    {
        m_skipLineFeed = c == QLatin1Char('\r');  // CR LF is one line end
        m_any = false;
        m_state = FieldStart;
        return Record;
    }

    State m_state = FieldStart;
    QString m_field;
    bool m_quoted = false;
    bool m_any = false;
    bool m_skipLineFeed = false;
};

// UTF-16 without a byte order mark: the letters, digits, delimiters and line
// ends of such a text each have a zero byte, all on the same side of their
// pair. Zero bytes on both sides alike are padding, and one alone an accident.
bool utf16WithoutMark(const QByteArray &bytes, toCsvReader::Encoding *encoding)
{
    const qsizetype pairs = bytes.size() / 2;
    qsizetype first = 0, second = 0;
    for (qsizetype i = 0; i < pairs; ++i)
    {
        if (bytes.at(2 * i) == 0)
            ++first;
        if (bytes.at(2 * i + 1) == 0)
            ++second;
    }
    const qsizetype enough = qMax<qsizetype>(2, pairs / 50);
    if (second >= enough && second >= 3 * first)
        *encoding = toCsvReader::Utf16LE;
    else if (first >= enough && first >= 3 * second)
        *encoding = toCsvReader::Utf16BE;
    else
        return false;
    return true;
}

// How much of these bytes is UTF-8: the characters of several bytes that are
// well formed, and the places where bytes fit none. A character the end of
// the bytes cuts is neither.
struct Utf8Count
{
    qsizetype formed = 0, broken = 0;
};

Utf8Count utf8Count(const QByteArray &bytes)
{
    Utf8Count count;
    const qsizetype size = bytes.size();
    for (qsizetype i = 0; i < size;)
    {
        const uchar lead = uchar(bytes.at(i));
        if (lead < 0x80)
        {
            ++i;
            continue;
        }
        const int length = lead >= 0xF5 ? 0 : lead >= 0xF0 ? 4 : lead >= 0xE0 ? 3 : lead >= 0xC2 ? 2 : 0;
        int have = 1;
        while (have < length && i + have < size && (uchar(bytes.at(i + have)) & 0xC0) == 0x80)
            ++have;
        if (length && have == length)
            ++count.formed;
        else if (length && i + have == size)
            break;
        else
            ++count.broken;
        i += have;
    }
    return count;
}
}

struct toCsvReader::Private
{
    std::unique_ptr<QFile> file;
    QIODevice *device = nullptr;
    Format format;
    int bom = 0;
    QString error;

    std::unique_ptr<Decoder> decoder;
    Splitter splitter;
    QString text;
    qsizetype at = 0;
    qint64 number = 0;
    bool reading = false;

    bool fail(const QString &why)
    {
        error = why;
        reading = false;
        return false;
    }
};

toCsvReader::toCsvReader()
    : d(std::make_unique<Private>())
{
}

toCsvReader::~toCsvReader() = default;

toCsvReader::Format toCsvReader::detect(const QByteArray &start)
{
    Format format;
    const int bom = bomSize(start, &format.encoding);
    const QByteArray body = start.mid(bom);
    if (bom == 0 && !utf16WithoutMark(body, &format.encoding))
    {
        // Valid UTF-8 is UTF-8: other encodings' accented letters are not, but by rare chance.
        // A sequence cut by the end of the sample is no error.
        Decoder utf8(Utf8);
        utf8.decode(body);
        format.encoding = Utf8;
        if (utf8.invalid())
        {
            // A byte here and there that fits no character does not make
            // another encoding of a file that is plainly UTF-8 otherwise: read
            // as Windows-1252 every accented letter of it would come out as
            // two wrong ones. The record that holds such a byte says so.
            const Utf8Count count = utf8Count(body);
            if (count.formed < 10 * count.broken)
                format.encoding = Windows1252;
        }
    }
    Decoder decoder(format.encoding);
    const QString text = decoder.decode(body);

    // The delimiter that cuts the first records alike, into the most fields.
    // A few lines above them that it does not cut at all are a title: one
    // that cuts every record is taken before one that needs a title for it.
    int best = 1;
    bool bestTitled = true;
    QList<QChar> fits, fitsTitled;
    for (const QChar candidate : { QLatin1Char(','), QLatin1Char(';'), QLatin1Char('\t'), QLatin1Char('|') })
    {
        Splitter splitter;
        splitter.delimiter = candidate;
        qsizetype at = 0;
        QList<int> counts;
        toImportRow row;
        while (counts.size() < SampleRecords && splitter.feed(text, at, row) == Splitter::Record)
        {
            if (!row.values.isEmpty())  // an empty line says nothing
                counts.append(int(row.values.size()));
            row.values.clear();
        }
        int fields = -1;
        bool titled = false;
        if (counts.isEmpty())
        {
            // A file of one line without a line end
            if (!row.values.isEmpty())
                fields = int(row.values.size()) + 1;
        }
        else
        {
            // Where the records that are alike down to the last one begin
            qsizetype from = counts.size() - 1;
            while (from > 0 && counts.at(from - 1) == counts.last())
                --from;
            bool title = from > 0 && from <= TitleLines && counts.size() - from >= 2;
            for (qsizetype i = 0; title && i < from; ++i)
                title = counts.at(i) == 1;
            if (from == 0 || title)
            {
                fields = counts.last();
                titled = from > 0;
            }
        }
        if (fields > 1)
            (titled ? fitsTitled : fits).append(candidate);
        if (fields > 1 && (titled == bestTitled ? fields > best : bestTitled))
        {
            best = fields;
            bestTitled = titled;
            format.delimiter = candidate;
        }
    }
    // The others that fit as the one taken does
    format.alsoFits = bestTitled ? fitsTitled : fits;
    format.alsoFits.removeAll(format.delimiter);
    return format;
}

bool toCsvReader::open(const QString &file)
{
    d->file = std::make_unique<QFile>(file);
    if (!d->file->open(QIODevice::ReadOnly))
        return d->fail(tr("The file cannot be opened: %1").arg(d->file->errorString()));
    return open(d->file.get());
}

bool toCsvReader::open(QIODevice *device)
{
    d->device = device;
    d->error.clear();
    if (!device || !device->isReadable() || device->isSequential() || !device->seek(0))
        return d->fail(tr("The file cannot be read."));
    const QByteArray start = device->read(Sample);
    d->format = detect(start);
    Encoding ignored;
    d->bom = bomSize(start, &ignored);
    return select(0);
}

toCsvReader::Format toCsvReader::format() const
{
    return d->format;
}

void toCsvReader::setFormat(const Format &format)
{
    d->format = format;
    d->reading = false;
}

void toCsvReader::setFieldLimit(qsizetype characters)
{
    d->splitter.fieldLimit = characters;
}

QList<toImportReader::Sheet> toCsvReader::sheets() const
{
    return { Sheet() };
}

QString toCsvReader::error() const
{
    return d->error;
}

bool toCsvReader::select(int sheet)
{
    d->error.clear();
    if (sheet != 0)
        return d->fail(tr("A text file has one sheet."));
    if (!d->device || !d->device->seek(d->bom))
        return d->fail(tr("The file cannot be read."));
    d->decoder = std::make_unique<Decoder>(d->format.encoding);
    d->splitter.delimiter = d->format.delimiter;
    d->splitter.restart();
    d->text.clear();
    d->at = 0;
    d->number = 0;
    d->reading = true;
    return true;
}

bool toCsvReader::next(toImportRow &row)
{
    if (!d->reading)
        return false;
    row.values.clear();
    row.problem.clear();
    row.number = d->number + 1;
    auto done = [&] {
        ++d->number;
        // the decoder replaces bytes that are not text with U+FFFD; a record
        // holding one is not loaded as it is
        if (d->decoder->invalid() && row.problem.isEmpty())
            for (const toImportValue &value : std::as_const(row.values))
                if (value.text.contains(QChar::ReplacementCharacter))
                {
                    row.problem = tr("This record holds bytes that are not UTF-8 text: the file is in another encoding.");
                    break;
                }
        return true;
    };
    for (;;)
    {
        const Splitter::Result result = d->splitter.feed(d->text, d->at, row);
        if (result == Splitter::Record)
            return done();
        if (result == Splitter::TooLong)
            return d->fail(tr("Record %L1 has a field of over %L2 characters. A quote in it is probably never closed: "
                              "the file is not delimited text as TOra reads it, or the delimiter is another.")
                               .arg(row.number)
                               .arg(d->splitter.fieldLimit));
        const QByteArray bytes = d->device->read(Chunk);
        if (bytes.isEmpty())
        {
            if (!d->device->atEnd())
                return d->fail(tr("The file cannot be read: %1").arg(d->device->errorString()));
            d->reading = false;
            const bool cut = d->decoder->cutAtEnd();
            bool unclosed = false;
            if (!d->splitter.finish(row, &unclosed))
            {
                if (cut)
                    return d->fail(tr("The file ends inside a character: it is cut short."));
                return false;
            }
            if (unclosed)
                row.problem = tr("The record starts a quoted field that is never closed.");
            else if (cut)
                row.problem = tr("The file ends inside a character of this record: it is cut short.");
            return done();
        }
        d->text = d->decoder->decode(bytes);
        d->at = 0;
    }
}
