
/* BEGIN_COMMON_COPYRIGHT_HEADER
 *
 * TOra - An Oracle Toolkit for DBA's and developers
 *
 * Shared/mixed copyright is held throughout files in this product
 *
 * Portions Copyright (C) 2000-2001 Underscore AB
 * Portions Copyright (C) 2003-2005 Quest Software, Inc.
 * Portions Copyright (C) 2004-2013 Numerous Other Contributors
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation;  only version 3 of
 * the License is valid for this program.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program as the file COPYING.txt; if not, please see
 * https://www.gnu.org/licenses/.
 *
 *      As a special exception, you have permission to link this program
 *      with the Oracle Client libraries and distribute executables, as long
 *      as you follow the requirements of the GNU GPL in regard to all of the
 *      software in the executable aside from Oracle client libraries.
 *
 * All trademarks belong to their respective owners.
 *
 * END_COMMON_COPYRIGHT_HEADER */

#include "connection/tooraclequery.h"
#include "core/toconnection.h"
#include "core/toconnectionlife.h"

#define MAXTOMAXLONG 30000
#define MAXLOBSHOWN 64

#define ORA_CATCH                                 \
    catch (const ::trotl::OciException &exc)      \
    {                                             \
        ReThrowException(exc);                    \
    }                                             \

// These throw() accessors must contain LOB read errors to avoid termination.
// Display the error in the cell.
#define ORA_SHOWN(text)                                                     \
    catch (const ::trotl::OciException &exc)                                \
    {                                                                       \
        text += couldNotBeRead(exc);                                        \
        /* ORA-01013: kept for whoever reads the rows, see shown() */       \
        if (exc.get_code() == 1013)                                         \
            _canceled = QString::fromUtf8(exc.get_mesg());                  \
    }                                                                       \

static QString couldNotBeRead(const ::trotl::OciException &exc)
{
    // the first line of the message that says something
    const QStringList lines = QString::fromUtf8(exc.get_mesg()).split('\n', Qt::SkipEmptyParts);
    QString reason;
    for (const QString &line : lines)
        if (!line.trimmed().isEmpty())
        {
            reason = line.trimmed();
            break;
        }
    return QString("{could not be read: %1}").arg(reason.isEmpty() ? QString("ORA-%1").arg(exc.get_code(), 5, 10, QLatin1Char('0')) : reason);
}


QString const& toOracleClob::displayData() const throw()
{
    if (!_displayData.isNull())
        return _displayData;
    try
    {
        ::trotl::SqlOpenLob clob_open(data, OCI_LOB_READONLY);
        char buffer[MAXLOBSHOWN];
        oraub8 chars_read = 0;
        unsigned bytes_read = data.read(&buffer[0], sizeof(buffer), 1, sizeof(buffer), &chars_read);

        TLOG(4, toDecorator, __HERE__) << "Just read CLOB: \"" << buffer << "\"" << std::endl;

        if (data._dirname.empty())
            _displayData = QString("{clob}"); // CLOB is real CLOB
        else
            // CLOB is real CFILE (having dirname and filename)
            _displayData = QString("{cfile:%1/%2}").arg(data._dirname.c_str()).arg(data._filename.c_str());

        _displayData += QString::fromUtf8(buffer, bytes_read);
        if (chars_read != getLength())
            _displayData += "...<truncated>";
    }
    ORA_SHOWN(_displayData)
    return _displayData;
}

QString toOracleClob::editData() const throw()
{
    QString retval;
    try
    {
        ::trotl::SqlOpenLob clob_open(data, OCI_LOB_READONLY);

        if (data._dirname.empty())
            retval = QString(
                    "Datatype: Oracle [N]CLOB\n"
                    "Size: %1 Chars\n").arg(getLength());
        else
            retval = QString(
                    "Datatype: Oracle CFILE\n"
                    "Directory: %1\n"
                    "Filename: %2\n"
                    "Size: %3B\n")
                    .arg(data._dirname.c_str())
                    .arg(data._filename.c_str())
                    .arg(getLength());
        char buffer[524288];
        unsigned offset = 0;
        unsigned to_read = 16 * data.getChunkSize();
        oraub8 bytes_read = 0, chars_read = 0;

        while (offset < MAXTOMAXLONG)
        {
            oraub8 cr = 0, br = 0;
            br = data.read(&buffer[0], sizeof(buffer), offset + 1, to_read, &cr);
            offset += cr;
            chars_read += cr;
            bytes_read += br;
            if (br == 0) // end of LOB reached
                break;
            retval += QString::fromUtf8(buffer, br);
        }

        if (offset != data.length())
            retval += "\n...<TRUNCATED>";
    }
    ORA_SHOWN(retval)
    return retval;
}

QString toOracleClob::userData() const throw()
{
    QString retval;
    try
    {
        ::trotl::SqlOpenLob clob_open(data, OCI_LOB_READONLY);
        char buffer[524288];
        unsigned offset = 0;
        unsigned to_read = 16 * data.getChunkSize();
        oraub8 bytes_read = 0, chars_read = 0;

        while (true)
        {
            oraub8 cr = 0, br = 0;
            br = data.read(&buffer[0], sizeof(buffer), offset + 1, to_read, &cr);
            offset += cr;
            chars_read += cr;
            bytes_read += br;
            if (br == 0) // end of LOB reached
                break;
            retval += QString::fromUtf8(buffer, br);
        }

        if (offset != data.length())
            retval += "\n...<TRUNCATED>";
    }
    ORA_SHOWN(retval)
    return retval;
}


QByteArray toOracleClob::read(unsigned offset) const
{
    unsigned chunksize = data.getChunkSize();
    char *buffer = (char*)malloc( chunksize ); // TODO use alloc here(or _alloc on MSVC)
    unsigned int bytes_read;
    try
    {
        ::trotl::SqlOpenLob clob_open(data, OCI_LOB_READONLY);
        bytes_read = data.read(buffer, chunksize, offset + 1, chunksize);
    }
    catch (const ::trotl::OciException &exc)
    {
        //if (exc.is_critical())
        //    conn->Broken = true;
        free(buffer);
        ReThrowException(exc);
    }
    QByteArray retval(buffer, bytes_read);
    free(buffer);
    return retval;
}

// Oracle places a read in a text LOB by characters, and says how many
// characters the bytes it gave hold.
QByteArray toOracleClob::readNext(quint64 &position) const
{
    QByteArray buffer(524288, Qt::Uninitialized);
    oraub8 bytes = 0, characters = 0;
    toTestBarrier::failAt(position ? "oracle.lobread.later" : "oracle.lobread.first");
    try
    {
        toTestBarrier::failAt("oracle.lobread.short");
    }
    catch (...)
    {
        return QByteArray();
    }
    try
    {
        ::trotl::SqlOpenLob clob_open(data, OCI_LOB_READONLY);
        bytes = data.read(buffer.data(), buffer.size(), position + 1, qMin<oraub8>(16 * data.getChunkSize(), buffer.size()), &characters);
    }
    catch (const ::trotl::OciException &exc)
    {
        ReThrowException(exc);
    }
    position += characters;
    buffer.truncate(qsizetype(bytes));
    return buffer;
}

void toOracleClob::shown() const
{
    displayData();
    if (_canceled.isNull())
        tooltipData();
    if (!_canceled.isNull())
        throw toConnection::exception(_canceled);
}

void toOracleBlob::shown() const
{
    displayData();
    if (_canceled.isNull())
        tooltipData();
    if (!_canceled.isNull())
        throw toConnection::exception(_canceled);
}

QString const& toOracleBlob::displayData() const throw()
{
    if (!_displayData.isNull())
        return _displayData;
    try
    {
        ::trotl::SqlOpenLob blob_open(data, OCI_LOB_READONLY);
        unsigned char buffer[MAXLOBSHOWN / 2];
        if (data._dirname.empty())
            _displayData = QString("{blob}"); // BLOB is real BLOB
        else
            // BLOB is BFILE (having dirname and filename)
            _displayData = QString("{bfile:%1/%2}").arg(data._dirname.c_str()).arg(data._filename.c_str());

        unsigned bytes_read = data.read(&buffer[0], sizeof(buffer), 1, sizeof(buffer));

        for (unsigned i = 0; i < bytes_read; ++i)
        {
            char sbuff[4];
            snprintf(sbuff, sizeof(sbuff), " %.2X", buffer[i]);
            _displayData += sbuff;
        }

        if (bytes_read >= MAXLOBSHOWN / 2)
            _displayData += "...<truncated>";
    }
    ORA_SHOWN(_displayData)
    return _displayData;
}

QString toOracleBlob::editData() const throw()
{
    QString retval;
    try
    {
        ::trotl::SqlOpenLob clob_open(data, OCI_LOB_READONLY);
        if (data._dirname.empty())
            retval = QString(
                    "Datatype: Oracle BLOB\n"
                    "Size: %1B\n").arg(getLength());
        else
            retval = QString(
                    "Datatype: Oracle BFILE\n"
                    "Directory: %1\n"
                    "Filename: %2\n"
                    "Size: %3B\n")
                    .arg(data._dirname.c_str())
                    .arg(data._filename.c_str())
                    .arg(getLength());
        unsigned char buffer[MAXTOMAXLONG];
        ub4 chunk_size = data.getChunkSize();
        unsigned offset = 0;

        while (offset < MAXTOMAXLONG)
        {
            unsigned to_read = (std::min)(MAXTOMAXLONG - offset, chunk_size);
            unsigned bytes_read = data.read(&buffer[offset], MAXTOMAXLONG - offset, offset + 1, to_read);

            if (bytes_read == 0) // end of LOB reached
                break;

            for (unsigned i = 0; i < bytes_read; ++i)
            {
                char sbuff[4];
                snprintf(sbuff, sizeof(sbuff), " %.2X", buffer[i]);
                retval += sbuff;
                if ( (offset + i) % 32 == 31)
                    retval += "\n";
            }

            offset += bytes_read;
        }

        if (offset == MAXTOMAXLONG)
            retval += "\n...<TRUNCATED>";
    }
    ORA_SHOWN(retval)
    return retval;
}

QString toOracleBlob::userData() const throw()
{
    QString retval;
    try
    {
        retval = QString("Datatype: Oracle BLOB\nSize: %1B\n").arg(data.length());
    }
    ORA_SHOWN(retval)
    return retval;
}

QByteArray toOracleBlob::read(unsigned offset) const
{
    unsigned chunksize = data.getChunkSize();
    char *buffer = (char*)malloc( chunksize ); // TODO use alloc here(or _alloc on MSVC)
    unsigned int bytes_read;
    try
    {
        ::trotl::SqlOpenLob blob_open(data, OCI_LOB_READONLY);
        bytes_read = data.read(buffer, chunksize, offset + 1, chunksize);
    }
    catch (const ::trotl::OciException &exc)
    {
        //if (exc.is_critical())
        //    conn->Broken = true;
        free(buffer);
        ReThrowException(exc);
    }
    QByteArray retval(buffer, bytes_read);
    free(buffer);
    return retval;
}
