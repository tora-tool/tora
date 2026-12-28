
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

#include "core/toquestion.h"
#include "core/utils.h"
#include "core/totextfile.h"
#include <QtCore/QPointer>
#include <QtCore/QSaveFile>
#include <QtCore/QEventLoop>
#include <QtCore/QTimer>
#include <QtCore/QRegularExpression>
#include "core/toconfiguration.h"
#include "core/toglobalevent.h"
#include "core/tomainwindow.h"
#include <QtCore/QDir>
#include <QtCore/QString>
#include <QtCore/QCoreApplication>
#include <QtCore/QDebug>
#include <QtGui/QGuiApplication>
#include <QtCore/QStringConverter>
#include <QFileDialog>
#include <QMessageBox>
#include <QtCore/QFileInfo>
#include <QtCore/QFile>
#include "core/toeditorconfiguration.h"

// A little magic to get lrefresh to work and get a check on qApp
#undef QT_TRANSLATE_NOOP
#define QT_TRANSLATE_NOOP(x,y) QTRANS(x,y)

namespace Utils
{

    QMainWindow* toQMainWindow()
    {
        static QMainWindow *main = NULL;
        if (main)
            return main;

        QWidgetList widgets = qApp->topLevelWidgets();
        for (QWidgetList::iterator it = widgets.begin(); it != widgets.end(); it++)
        {
            main = dynamic_cast<QMainWindow *>((*it));
            if (main)
                return main;
        }
        return NULL;
        // TODO: throw something here
    }

// This code is taken from (Q)Scintilla source
#define T_EOL_CRLF 0
#define T_EOL_CR 1
#define T_EOL_LF 2
    void changeLineEnds(QByteArray * text, int eolModeSet)
    {
        for (int pos = 0; pos < text->length(); pos++)
        {
            if (text->at(pos) == '\r')
            {
                if (text->at(pos + 1) == '\n')
                {
                    // CRLF
                    if (eolModeSet == T_EOL_CR)
                    {
                        text->remove(pos + 1, 1); // Delete the LF
                    }
                    else if (eolModeSet == T_EOL_LF)
                    {
                        text->remove(pos, 1); // Delete the CR
                    }
                    else
                    {
                        pos++;
                    }
                }
                else
                {
                    // CR
                    if (eolModeSet == T_EOL_CRLF)
                    {
                        text->insert(pos + 1, "\n"); // Insert LF
                        pos++;
                    }
                    else if (eolModeSet == T_EOL_LF)
                    {
                        text->insert(pos, "\n"); // Insert LF
                        text->remove(pos + 1, 1); // Delete CR
                    }
                }
            }
            else if (text->at(pos) == '\n')
            {
                // LF
                if (eolModeSet == T_EOL_CRLF)
                {
                    text->insert(pos, "\r"); // Insert CR
                    pos++;
                }
                else if (eolModeSet == T_EOL_CR)
                {
                    text->insert(pos, "\r"); // Insert CR
                    text->remove(pos + 1, 1); // Delete LF
                }
            }
        }
    } // changeLineEnds

    QString GetExtensions(void)
    {
        static QRegularExpression repl(QString::fromLatin1("\\s*,\\s*"));
        QString t(toConfigurationNewSingle::Instance().option(ToConfiguration::Editor::Extensions).toString());
        t.replace(repl, QString::fromLatin1(";;")); // multiple filters are separated by double semicolons
        return t;
    }

    static QString AddExt(QString t, const QString &filter)
    {
        static QRegularExpression hasext(QString::fromLatin1("\\.[^\\/]*$"));
        if (t.isEmpty())
            return t;

        toConfigurationNewSingle::Instance().setOption(ToConfiguration::Main::LastDir, QVariant(t));

        if (!hasext.match(t).hasMatch())
        {
            static QRegularExpression findext(QString::fromLatin1("\\.[^ \t\r\n\\)\\|]*"));
            int len = 0;
            QRegularExpressionMatch extMatch = findext.match(filter);
            int pos = extMatch.capturedStart();
            len = extMatch.capturedLength();
            if (pos >= 0)
                t += filter.mid(pos, len);
            else
            {
                QFile file(t);
                if (!file.exists())
                    t += QString::fromLatin1(".sql");
            }
        }
        return t;
    }

    QDir toProvidersDir()
    {
        return QDir(QDir::cleanPath(QCoreApplication::applicationDirPath() + QLatin1String("/" PROVIDERS_RELATIVE_PATH)));
    }

    /* Get encoding used to read/write files.
    */
    template <class Converter>
    static Converter toGetConverter(void)
    {
        QString codecConf = toConfigurationNewSingle::Instance().option(ToConfiguration::Main::Encoding).toString();
        if (codecConf != "Default")
        {
            Converter converter(codecConf.toLatin1().constData());
            if (converter.isValid())
                return converter;
        }
        return Converter(QStringConverter::System);
    } // toGetConverter

    QString toExpandFile(const QString &file)
    {
        QString ret(file);
        QString home;

//#ifdef Q_OS_WIN32
//
//      CRegistry registry;
//      DWORD siz = 1024;
//      char buffer[1024];
//      try
//      {
//          if (registry.GetStringValue(HKEY_LOCAL_MACHINE,
//              "Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Shell Folders",
//              "Personal",
//              buffer, siz))
//          {
//              if (siz > 0)
//                  home = buffer;
//          }
//      }
//      catch (...)
//      {
//          TLOG(1,toDecorator,__HERE__) << "   Ignored exception." << std::endl;
//      }
//
//#else
        home = QDir::homePath();
//#endif

        ret.replace(QRegularExpression(QString::fromLatin1("\\$HOME")), home);
        return ret;
    }

    QString toOpenFilename(const QString &filename, const QString &filter, QWidget *parent)
    {
        QString t = filter;
        QString retval;

        if (t.isEmpty())
            t = GetExtensions();

        QFileInfo fi(filename);
        if (!filename.isEmpty() && fi.absoluteDir().exists())
            retval = AddExt(TOFileDialog::getOpenFileName(parent, QObject::tr("Open File", "utils/toOpenFilename"), fi.absoluteFilePath(), t), t);
        else
        {
            QString lastDir = toConfigurationNewSingle::Instance().option(ToConfiguration::Main::LastDir).toString();
            retval = AddExt(TOFileDialog::getOpenFileName(parent, QObject::tr("Open File", "utils/toOpenFilename"), lastDir, t), t);
        }
        if (!retval.isEmpty())
            toConfigurationNewSingle::Instance().setOption(ToConfiguration::Main::LastDir, QVariant(retval));
        return retval;
    }

    QString toOpenFilename(const QString &filter, QWidget *parent)
    {
        QFileInfo fi(toConfigurationNewSingle::Instance().option(ToConfiguration::Main::LastDir).toString());
        if ( fi.isDir())
            return toOpenFilename( fi.absoluteFilePath(), filter, parent);
        return toOpenFilename(QDir::currentPath(), filter, parent);
    }

    // Made on the heap: the parent may go while the question is open, and
    // takes the box with it. A box gone that way is a No.
    static bool confirmOverwrite(const QString &path, QWidget *parent)
    {
        QPointer<QMessageBox> prompt = new QMessageBox(QMessageBox::Question,
            QObject::tr("Save File", "utils/toSaveFilename"),
            QObject::tr("%1 already exists.\nDo you want to replace it?", "utils/toSaveFilename")
                .arg(QDir::toNativeSeparators(path)),
            QMessageBox::Yes | QMessageBox::No, parent);
        prompt->setDefaultButton(QMessageBox::No);
        toQuestion::destroys(prompt->button(QMessageBox::Yes));
        const int result = prompt->exec();
        if (!prompt)
            return false;
        delete prompt.data();
        return result == QMessageBox::Yes;
    }

    QString toSaveFilename(const QString &filename, const QString &filter, QWidget *parent)
    {
        QString t = filter;
        if (t.isEmpty())
            t = GetExtensions();

        QString dir = filename;
        if (dir.isNull())
            dir = toSaveFolder(toConfigurationNewSingle::Instance().option(ToConfiguration::Main::LastDir).toString());

        // A name typed without an extension takes that of the file type
        // chosen in the dialog (it took the first of the whole list: a name
        // saved as "Spec & Body (*.pls)" became a .sql file)
        QString chosen;
        // only with --smoke-test: the name as if typed into the dialog
        // ("<cancel>": Cancel; Windows removes a variable set to nothing)
        const bool asTest = QCoreApplication::arguments().contains(QStringLiteral("--smoke-test")) && qEnvironmentVariableIsSet("TORA_TEST_SAVE_FILE_AS");
        const QPointer<QWidget> owner(parent);
        QString typed = asTest ? qEnvironmentVariable("TORA_TEST_SAVE_FILE_AS")
                        : TOFileDialog::getSaveFileName(parent, QObject::tr("Save File", "utils/toSaveFilename"), dir, t, &chosen);
        if (asTest && qEnvironmentVariableIntValue("TORA_TEST_SAVE_DIALOG_MS") > 0)
        {
            // the dialog's own event loop: the rest of the program goes on meanwhile
            QEventLoop open;
            QTimer::singleShot(qEnvironmentVariableIntValue("TORA_TEST_SAVE_DIALOG_MS"), &open, &QEventLoop::quit);
            open.exec();
        }
        if (parent && !owner)
            return QString();
        if (asTest && typed == QLatin1String("<cancel>"))
            typed.clear();
        if (typed.isEmpty())
            return QString();
        toConfigurationNewSingle::Instance().setOption(ToConfiguration::Main::LastDir, QVariant(typed));
        // No type chosen (the type box of the dialog emptied by hand): the
        // one type there is (an export's format) still names the extension;
        // of several none does, and the name stays as typed
        const QString file = toSaveName(typed, !chosen.isEmpty() ? chosen : t.contains(QLatin1String(";;")) ? QString() : t);
        // The dialog asks before it replaces the file of the name typed. With
        // the extension added the name is another one, whose file was
        // replaced without a word.
        if (toSaveReplacesUnasked(typed, file)
                && !confirmOverwrite(file, parent))
            return QString();
        return file;
    }

    // An export adds its extension to a name that ends otherwise
    // ("report.v2" for a workbook): that is another file than the dialog
    // asked about, and one that is there is asked about here.
    QString toExportFilename(const QString &given, const QString &extension, QWidget *parent)
    {
        if (given.isEmpty() || given.endsWith(extension, Qt::CaseInsensitive))
            return given;
        const QString file = given + extension;
        if (QFile::exists(file)
                && !confirmOverwrite(file, parent))
            return QString();
        return file;
    }

    // Where a save dialog starts when no name is proposed: the folder last
    // used, not the file last opened or saved there, whose name was put into
    // the dialog as if it were the name to save to.
    QString toSaveFolder(const QString &last)
    {
        if (last.isEmpty())
            return last;
        const QFileInfo info(last);
        return info.isDir() ? last : info.absolutePath();
    }

    // Append the selected file type's extension only when the name lacks one.
    // Wildcard filters leave names unchanged.
    QString toSaveName(const QString &typed, const QString &filter)
    {
        static QRegularExpression hasext(QString::fromLatin1("\\.[^\\/]*$"));
        if (typed.isEmpty() || hasext.match(typed).hasMatch())
            return typed;
        static QRegularExpression findext(QString::fromLatin1("\\.[^ \t\r\n\\)\\|;]*"));
        QRegularExpressionMatchIterator all = findext.globalMatch(filter);
        while (all.hasNext())
        {
            const QString ext = all.next().captured();
            if (ext.size() > 1 && !ext.contains('*') && !ext.contains('?'))
                return typed + ext;
            if (ext.contains('*'))
                break;      // "*.*": any name, so no extension to add
        }
        return typed;
    }

    bool toSaveReplacesUnasked(const QString &typed, const QString &file)
    {
        return !file.isEmpty() && file != typed && QFile::exists(file);
    }

    QString toReadFile(const QString &filename)
    {
        return toTextFile::decode(toReadFileB(filename), toConfigurationNewSingle::Instance().option(ToConfiguration::Main::Encoding).toString());
    }

    QByteArray toReadFileB(const QString &filename)
    {
        QString expanded = toExpandFile(filename);
        // for some reason qrc:/ urls fail with QFile but are required for
        // QTextBrowser
        if (expanded.startsWith("qrc"))
            expanded = expanded.right(expanded.length() - 3);

        QFile file(expanded);
        if (!file.open(QIODevice::ReadOnly))
            throw QT_TRANSLATE_NOOP("toReadFile", "Couldn't open file %1.").arg(expanded);

        return file.readAll();
    }

// saves a QString to filename,
// encoded according to the configured file encoding
    bool toWriteFile(const QString &filename, const QString &data)
    {
        // a text the encoding cannot hold is written as UTF-8: its characters
        // became question marks (an export of Chinese on Windows, issue #61)
        // The line ends of the preference are set in the text, before it is
        // encoded: in the bytes of UTF-16 a line end's byte is also half of
        // other characters.
        QString text = data;
        const QString lineEnds = toConfigurationNewSingle::Instance().option(ToConfiguration::Main::LineEnd).toString();
        if (lineEnds == "Linux" || lineEnds == "Windows" || lineEnds == "Mac")
        {
            text.replace(QLatin1String("\r\n"), QLatin1String("\n"));
            text.replace(QLatin1Char('\r'), QLatin1Char('\n'));
            if (lineEnds == "Windows")
                text.replace(QLatin1Char('\n'), QLatin1String("\r\n"));
            else if (lineEnds == "Mac")
                text.replace(QLatin1Char('\n'), QLatin1Char('\r'));
        }
        bool asUtf8 = false;
        const QByteArray bytes = toTextFile::encode(text, toConfigurationNewSingle::Instance().option(ToConfiguration::Main::Encoding).toString(), &asUtf8);
        const bool written = toWriteFile(filename, bytes);
        if (written && asUtf8)
            toStatusMessage(qApp->translate("toWriteFile", "%1 was written as UTF-8: the text has characters the file encoding of this system cannot hold").arg(filename), false, false);
        return written;
    }

// saves a QByteArray (binary data) to filename
    bool toWriteFile(const QString &filename, const QByteArray &data)
    {
        QString expanded = toExpandFile(filename);
        // Stage writes beside the destination to preserve the original on
        // failure. Fall back to direct writes if the directory disallows new
        // files.
        QSaveFile file(expanded);
        file.setDirectWriteFallback(true);
        if (!file.open(QIODevice::WriteOnly))
        {
            TOMessageBox::warning(
                toQMainWindow(),
                QT_TRANSLATE_NOOP("toWriteFile", "File error"),
                QT_TRANSLATE_NOOP(
                    "toWriteFile",
                    QString("Couldn't open %1 for writing").arg(filename).toLatin1().constData()));
            return false;
        }
        // bytes are written as they are: the line ends of a text are set
        // before it is encoded
        const bool whole = file.write(data) == data.size();

        // a write that took only a part is no error to Qt: the new file is
        // given up, the old one stays
        if (!whole)
            file.cancelWriting();
        // commit() writes what is still in the buffer: asked right after
        // write(), the error of a full disk was not there yet
        if (!file.commit())
        {
            TOMessageBox::warning(
                toQMainWindow(),
                QT_TRANSLATE_NOOP("toWriteFile", "File error"),
                QT_TRANSLATE_NOOP("toWriteFile", "Couldn't write data to file"));
            return false;
        }
        toStatusMessage(QT_TRANSLATE_NOOP("toWriteFile", "File saved successfully"), false, false);
        return true;
    }

    QString toRows(qint64 rows)
    {
        return rows == 1 ? QObject::tr("1 row") : QObject::tr("%L1 rows").arg(rows);
    }

    void toStatusMessage(const QString &str, bool save, bool log)
    {
        // If there is no main widget yet (e.g. style init error)
        // display error message in standard dialog.
        if (toMainWindow::lookup())
            toGlobalEventSingle::Instance().showMessage(str, save, log);
        else if (str.isEmpty())
            return;
        // nobody can answer a box when TOra runs without a screen (the tests,
        // the smoke test): there the message goes to the error output
        else if (QGuiApplication::platformName() == QLatin1String("offscreen")
                 || QGuiApplication::platformName() == QLatin1String("minimal")
                 || QCoreApplication::arguments().contains(QLatin1String("--check-actions"))
                 || QCoreApplication::arguments().contains(QLatin1String("--smoke-test")))
            qWarning().noquote() << "TOra:" << str;
        else
            QMessageBox::warning(toQMainWindow(), qApp->translate("toStatusMessage", "TOra Message"), str );
    }

    QString toFontToString(const QFont &fnt)
    {
        return fnt.toString();
    }

    QFont toStringToFont(const QString &str)
    {
        if (str.isEmpty())
            return QFont(QString::fromLatin1("Courier New"), 12);
        QFont fnt;
        if (fnt.fromString(str))
            return fnt;

        return QFont(QString::fromLatin1("Courier New"), 12);
    }

    /** Return next power of two for positive integer( 1=>2, 2=>4, 3=>4, 4=>8, 5=>8) */
    unsigned toNextPowerOfTwo(unsigned len)
    {
        unsigned retval = 2;
        while ( len >>= 1)
            retval <<= 1;
        return retval;
    }

} // namespace utils
