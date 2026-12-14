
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
#include "core/tosqlid.h"
#include "core/todatabaseconfig.h"
#include <QtGui/QAction>
#include <QtWidgets/QToolButton>
#include <QtGui/QGuiApplication>
#include <QtGui/QPalette>
#include <QPushButton>
#include <QAbstractButton>
#include <QtCore/QRegularExpression>
#include "core/tomainwindow.h"
#include "core/tosql.h"
#include "core/toconfiguration.h"
#include "core/toiconsizestyle.h"
#include "core/toglobalevent.h"
#include "core/toglobalconfiguration.h"
#include "core/toqvalue.h"
#include "core/toquery.h"

#include <QtCore/QThread>
#include <QApplication>
#include <QComboBox>
#include <QFileDialog>
#include <QToolBar>
#include <QtGui/QPixmapCache>
#include <QtGui/QPainter>
#include <QtGui/QKeyEvent>
#include <QDockWidget>
#include <QStyleFactory>
#include <QProxyStyle>
#include <QtCore/QCryptographicHash>

#include <stdlib.h>
#include <algorithm>

#ifdef Q_OS_WIN32
#   define NOMINMAX
#   include <windows.h>
#endif

#if defined(Q_OS_MAC)
#include <sys/param.h>
//#include <CoreServices/CoreServices.h>
#include <dlfcn.h>
#endif // Q_OS_MAC

#if defined(__linux__)
#include <sys/prctl.h>
#endif


#define CHUNK_SIZE 31

// A little magic to get lrefresh to work and get a check on qApp

#undef QT_TRANSLATE_NOOP
#define QT_TRANSLATE_NOOP(x,y) QTRANS(x,y)

// toSQL::TOSQL_USERLIST is used to populate toResultSchema

#if 0
namespace Utils
{

    static toTreeWidgetItem *FindItem(toTreeWidget *lst, toTreeWidgetItem *first, const QString &str)
    {
        while (first)
        {
            QString tmp = first->text(0);
            if (tmp == str)
                return first;
            else
            {
                tmp += QString::fromLatin1(":");
                if (str.startsWith(tmp))
                {
                    toTreeWidgetItem *ret = FindItem(lst, first->firstChild(), str.mid(tmp.length()));
                    if (ret)
                        return ret;
                }
            }
            first = first->nextSibling();
        }
        return NULL;
    }

    toTreeWidgetItem *toFindItem(toTreeWidget *lst, const QString &str)
    {
        return FindItem(lst, lst->firstChild(), str);
    }

    void toMapExport(std::map<QString, QString> &data, const QString &prefix,
                     std::map<QString, QString> &src)
    {
        std::map<QString, QString>::iterator i = src.begin();
        if (i != src.end())
        {
            data[prefix + ":First"] = QString((*i).first);
            QString key = prefix + ":d:";
            do
            {
                data[key + (*i).first] = (*i).second;
                i++;
            }
            while (i != src.end());
        }
    }

    void toMapImport(std::map<QString, QString> &data, const QString &prefix,
                     std::map<QString, QString> &dst)
    {
        dst.clear();
        std::map<QString, QString>::iterator i = data.find(prefix + ":First");
        if (i != data.end())
        {
            QString key = prefix + ":d:";
            i = data.find(key + (*i).second.toLatin1());
            while (i != data.end() && (*i).first.mid(0, key.length()) == key)
            {
                QString t = (*i).first.mid(key.length());
                if (t.isNull())
                    t = "";
                dst[t] = (*i).second;
                i++;
            }
        }
    }

    int countChars(const QString &source, const char find)
    {
        int found = 0;

        for (int i = 0; i < source.length(); i++)
        {
            if (source[i] == find)
                found++;
        }

        return found;
    }

}
#endif

namespace Utils
{

    static toSQL SQLUserNamesMySQL(toSQL::TOSQL_USERLIST,
                                   "SHOW DATABASES",
                                   "List users in the database",
                                   "0300",
                                   "QMYSQL");

    static toSQL SQLUserNames(toSQL::TOSQL_USERLIST,
                              "SELECT UserName FROM sys.All_Users ORDER BY UserName",
                              "");

    static toSQL SQLUserNamesPgSQL(toSQL::TOSQL_USERLIST,
                                   // without the sessions' temporary schemas and TOAST's
                                   "SELECT nspname AS UserName FROM pg_namespace\n"
                                   " WHERE left(nspname, 8) <> 'pg_temp_' AND left(nspname, 14) <> 'pg_toast_temp_'\n"
                                   "   AND nspname <> 'pg_toast'\n"
                                   " ORDER BY nspname",
                                   "",
                                   "0701",
                                   "QPSQL");

    static toSQL SQLUserNamesSapDB(toSQL::TOSQL_USERLIST,
                                   "SELECT username \"UserName\" FROM users ORDER BY username",
                                   "",
                                   "",
                                   "SapDB");

    static toSQL SQLUserNamesTD(toSQL::TOSQL_USERLIST,
                                "SELECT trim ( databasename )\n"
                                "  FROM dbc.UserRights\n"
                                " UNION\n"
                                "SELECT trim ( databasename )\n"
                                "  FROM dbc.UserRoleRights\n"
                                " GROUP BY 1",
                                "",
                                "",
                                "Teradata");

    static toSQL SQLNowMySQL("Global:Now",
                             "SELECT now()",
                             "Get current date/time from database",
                             "0300",
                             "QMYSQL");
    static toSQL SQLNow("Global:Now",
                        "SELECT TO_CHAR(SYSDATE) FROM sys.DUAL",
                        "");

    static toSQL SQLNowPgSQL("Global:Now",
                             "SELECT now()",
                             "",
                             "0701",
                             "QPSQL");

    static toSQL SQLNowTD("Global:Now",
                          "SELECT CURRENT_DATE",
                          "",
                          "",
                          "Teradata");

    QString toNow(toConnection &conn)
    {
        try
        {
            toQList vals = toQuery::readQuery(conn, SQLNow, toQueryParams());
            return (QString)toPop(vals);
        }
        catch (...)
        {
            return qApp->translate("toNow", "Unexpected error");
        }
    }

    toSQL SQLTextPiece("Global:SQLTextSQLID",
                       "SELECT SQL_Text\n"
                       "  FROM V$SQLText_With_Newlines\n"
                       " WHERE SQL_ID = :f1<char[100]>\n"
                       " ORDER BY Piece",
                       "Get text of SQL statement.");

    /** Get the full SQL of an address (See @ref toSQLToAddress) from the
     * SGA.
     * @param conn Connection to get address from
     * @param sql Address of SQL.
     * @return String with SQL of statement.
     * @exception QString if address not found.
     */
    QString toSQLString(toConnection &conn, const QString &address)
    {
        QString sql;

        toQList vals = toQuery::readQuery(conn, SQLTextPiece, toQueryParams() << address);

        for (toQList::iterator i = vals.begin(); i != vals.end(); i++)
        {
            sql.append((QString)*i);
        }
        if (sql.isEmpty())
            throw qApp->translate("toSQLString", "SQL Address not found in SGA");
        return sql;
    }

    /** Get hash of SQL statement using Oracles' internal algorithm
     * @param sql statement
     * @return sql_id
     */
    QString toSQLToSql_Id(const QString &sql)
    {
        return toSqlId(sql);
    }

    int toAskUser(QWidget *parent, QMessageBox::Icon icon, const QString &title, const QString &text,
                  const QStringList &buttons, int defaultButton, int escapeButton)
    {
        QMessageBox box(icon, title, text, QMessageBox::NoButton, parent);
        QList<QAbstractButton*> added;
        for (const QString &label : buttons)
            added.append(box.addButton(label, QMessageBox::ActionRole));
        if (defaultButton >= 0 && defaultButton < added.size())
            box.setDefaultButton(qobject_cast<QPushButton*>(added.at(defaultButton)));
        if (escapeButton >= 0 && escapeButton < added.size())
            box.setEscapeButton(added.at(escapeButton));
        // (asked so that the Assistant stays usable meanwhile: see toquestion.h)
        toQuestion::exec(&box);
        return added.indexOf(box.clickedButton());
    }

    void toHighlightAction(QAction *action, bool highlight)

    {

        // A tint of the amber the icons use for "needs attention", with the text

        // left in the palette's color so that it reads in light and dark schemes

        static const QString style("QToolButton { background-color: rgba(246, 116, 0, 70); border: 1px solid #f67400; border-radius: 3px; font-weight: bold; }");

        const QList<QObject*> users = action->associatedObjects();

        for (QObject *user : users)

            if (QToolButton *button = qobject_cast<QToolButton*>(user))

                button->setStyleSheet(highlight ? style : QString());

    }


    QColor toNullColor()
    {
        const QString name = toConfigurationNewSingle::Instance().option(ToConfiguration::Database::IndicateEmptyColor).toString();
        const QColor color = name.isEmpty() ? QColor() : QColor::fromString(name);
        return color.isValid() ? color : QGuiApplication::palette().color(QPalette::PlaceholderText);
    }

    qint64 toSizeDecode(const QString &str)
    {
        const qint64 K = 1024;
        if (str == QString::fromLatin1("KB"))
            return K;
        else if (str == QString::fromLatin1("MB"))
            return K * K;
        else if (str == QString::fromLatin1("GB"))
            return K * K * K;
        else if (str == QString::fromLatin1("TB"))
            return K * K * K * K;
        else if (str == QString::fromLatin1("PB"))
            return K * K * K * K * K;
        return 1;
    }

    bool toCheckModal(QWidget *widget)
    {
        QWidget *parent = QApplication::activeModalWidget();
        if (!parent)
            return true;
        while (widget && widget != parent)
            widget = widget->parentWidget();
        if (widget == parent)
            return true;
        return false;
    }

#define COLORS 2
#define TYPES 7
#define STYLES 5

    QBrush toChartBrush(int index)
    {
        index %= (COLORS * TYPES * STYLES);
        index = COLORS * TYPES * STYLES - 1 - index;
        int type = index % TYPES;
        int color = (index / TYPES) % COLORS;
        int style = (index / TYPES / COLORS);
        int r = 0, g = 0, b = 0;
        int offset = 1;
        switch (type)
        {
            case 6:
                r = 1;
                break;
            case 5:
                g = 1;
                break;
            case 4:
                b = 1;
                break;
            case 3:
                r = g = 1;
                break;
            case 2:
                r = b = 1;
                break;
            case 1:
                b = g = 1;
                break;
            case 0:
                r = b = g = 1;
                offset = 0;
                break;
        }

        Qt::BrushStyle rets;

        switch (style)
        {
            default:
                rets = Qt::SolidPattern;
                break;
            case 3:
                rets = Qt::BDiagPattern;
                break;
            case 2:
                rets = Qt::FDiagPattern;
                break;
            case 1:
                rets = Qt::DiagCrossPattern;
                break;
            case 0:
                rets = Qt::CrossPattern;
                break;
        }

        color += offset;

        QBrush brush(QColor((std::min)(255, r * color * 256 / (COLORS)),
                            (std::min)(255, g * color * 256 / (COLORS)),
                            (std::min)(255, b * color * 256 / (COLORS))),
                     rets);
        return brush;
    }

    QString toTranslateMayby(const QString &ctx, const QString &text)
    {
        if (ctx.contains(QString::fromLatin1(" ")) ||
                ctx.toLatin1() != ctx.toUtf8() ||
                text.toLatin1() != text.toUtf8() ||
                ctx.isEmpty() ||
                text.isEmpty()
           )
            return text;
        return QT_TRANSLATE_NOOP(ctx.toLatin1(), text.toLatin1());
    }

    void toReadableColumn(QString &name)
    {
        bool inWord = false;
        for (int i = 0; i < name.length(); i++)
        {
            if (name.at(i) == '_')
            {
                name[i] = ' ';
                inWord = false;
            }
            else if (name.at(i).isSpace())
            {
                inWord = false;
            }
            else if (name.at(i).isLetter())
            {
                if (inWord)
                    name[i] = name.at(i).toLower();
                else
                    name[i] = name.at(i).toUpper();
                inWord = true;
            }
        }
    }


    bool toCheckKeyEvent(QKeyEvent *event, const QKeySequence &key)
    {
        int state = 0;
        if (key.count() != 1)
            return false;
        int val = key[0].toCombined();
        if ((val & Qt::META) == Qt::META)
            state |= Qt::META;
        if ((val & Qt::SHIFT) == Qt::SHIFT)
            state |= Qt::SHIFT;
        if ((val & Qt::CTRL) == Qt::CTRL)
            state |= Qt::CTRL;
        if ((val & Qt::ALT) == Qt::ALT)
            state |= Qt::ALT;

        val &= ~Qt::KeyboardModifierMask;

        return (event->modifiers() == state && event->key() == val);
    }

    QKeySequence toKeySequence(const QString &key)
    {
        QKeySequence ret = key;
        // TODO printf? use logging
        if (key.isEmpty() && ret.isEmpty())
            printf("Key sequence %s is not valid\n", key.toLatin1().constData());
        return ret;
    }

    toBusy::toBusy()
    {
        if (m_mainThread == NULL)
            m_mainThread = qApp->thread();
        if (m_mainThread == QThread::currentThread() && m_busyCount.fetchAndAddAcquire(1) == 0 && m_enabled)
            qApp->setOverrideCursor(Qt::WaitCursor);
    }

    toBusy::~toBusy()
    {
        if (m_mainThread == QThread::currentThread() && m_busyCount.deref() == false)
            qApp->restoreOverrideCursor();
    }

    bool toBusy::m_enabled(true);
    QAtomicInt toBusy::m_busyCount(0);
    QThread *toBusy::m_mainThread(NULL);

    QToolBar *toAllocBar(QWidget *parent, const QString &str)
    {
        QString db;
        try
        {
            db = toConnection::currentConnection(parent).description(false);
        }
        catch (QString const& e)
        {
            TLOG(1, toDecorator, __HERE__) << "	Ignored exception: " << e << std::endl;
        }
        catch (...)
        {
            TLOG(1, toDecorator, __HERE__) << "	Ignored exception." << std::endl;
        }

        QString name = str;
        if (!db.isEmpty() && toConfigurationNewSingle::Instance().option(ToConfiguration::Global::IncludeDbCaptionBool).toBool())
        {
            name += QString::fromLatin1(" ");
            name += db;
        }

        QToolBar *tool;

        QMainWindow *main = dynamic_cast<QMainWindow *>(parent);
        if (main)
            tool = toMainWindow::lookup()->addToolBar(name);
        else
            tool = new QToolBar(parent);

        tool->setSizePolicy(QSizePolicy(QSizePolicy::Preferred,
                                        QSizePolicy::Fixed));
        tool->setFocusPolicy(Qt::NoFocus);
        return tool;
    }

    TODock *toAllocDock(const QString &name,
                        const QString &db,
                        const QIcon &icon)
    {
        QString str = name;
        if (!db.isEmpty() && toConfigurationNewSingle::Instance().option(ToConfiguration::Global::IncludeDbCaptionBool).toBool())
        {
            str += QString::fromLatin1(" ");
            str += db;
        }
        QDockWidget *dock = new QDockWidget(str, toMainWindow::lookup());
        dock->setFeatures(QDockWidget::DockWidgetClosable |
                          QDockWidget::DockWidgetMovable |
                          QDockWidget::DockWidgetFloatable);
        if (!icon.isNull())
            dock->setWindowIcon(icon);
        return dock;
    }

    void toAttachDock(TODock *dock, QWidget *container, Qt::DockWidgetArea area)
    {
        QDockWidget *d = dynamic_cast<QDockWidget *>(dock);
        if (d)
        {
            toMainWindow::lookup()->addDockWidget(area, d);
            d->setWidget(container);
            container->show();
        }
    }

    QString toGetSessionType(void)
    {
        QStyle  *style = qApp->style();
        // TOra's style wraps the chosen one, to set icon sizes
        if (QProxyStyle *proxy = qobject_cast<QProxyStyle*>(style))
            style = proxy->baseStyle();
        QString  sname = style->metaObject()->className();

        // This is probably really slow, but who cares.

        QStringList keys = QStyleFactory::keys();
        for (int i = 0; i < keys.size(); i++)
        {
            QString name = keys[i];
            QStyle *t = QStyleFactory::create(name);
            if (!t)
                continue;
            if (sname == t->metaObject()->className())
            {
                delete t;
                return name;
            }
            delete t;
        }

        // Weird should never get here.
        return sname;
    }

    void toSetSessionType(const QString &str)
    {
        if (!toIconSizeStyle::setStyle(str))
            toStatusMessage(qApp->translate("toSetSessionType", "Failed to find style %1").arg(str));
    }

    QPixmap connectionColorPixmap(const QString & name)
    {
        QPixmap pm;
        if (name.isNull() || name.isEmpty())
            return pm;
        if (!QPixmapCache::find(name, &pm))
        {
            // draw a "cool 3d" bullet here
            pm = QPixmap(16, 16);
            pm.fill(Qt::transparent);
            QColor col(name);

            QPainter painter(&pm);
            painter.setRenderHints(QPainter::Antialiasing);
            QRadialGradient brush(16 / 2, 16 / 2, 16 * 1.5, 16 / 2, 16 / 4);
            brush.setColorAt(0, col.lighter());
            brush.setColorAt(0.2, col);
            brush.setColorAt(0.6, col.darker());
            brush.setColorAt(1, Qt::black);
            painter.setBrush(brush);

            QPen pen(Qt::black);
            pen.setWidth(1);
            pen.setCosmetic(true);
            painter.setPen(pen);

            painter.drawEllipse(1, 1, 14, 14);
            painter.end();

            QPixmapCache::insert(name, pm);
        }
        return pm;
    }

    QString toObfuscate(const QString &str)
    {
        if (str.isEmpty())
            return str;

        QByteArray arr = qCompress(str.toUtf8());
        QString ret = "\002";

        char buf[100]; // Just to be on the safe side
        for (int i = 0; i < arr.size(); i++)
        {
            // "& 0xff", not "% 0xff": the modulo wrote the byte 0xff as 00
            sprintf(buf, "%02x", ((unsigned int)arr.at(i)) & 0xff);
            ret += buf;
        }
        return ret;
    }

    QString toUnobfuscate(const QString &str)
    {
        if (str.isEmpty())
            return str;

        if (str.at(0) != '\001' && str.at(0) != '\002')
            return str;

        QByteArray arr;
        arr.resize(str.length());
        for (int i = 1; i < str.length(); i += 2)
            // qt4        arr.at(i / 2) = str.mid(i, 2).toInt(0, 16);
            arr[i / 2] = str.mid(i, 2).toInt(0, 16);
        if (str.at(0) == '\002')
        {
            QByteArray ret = qUncompress(arr);
            if (ret.isEmpty())
            {
                // Versions before 4.0.0-alpha.6 wrote every byte 0xff of the
                // compressed text as 00. Such a value does not uncompress:
                // put 0xff back in place of its zero bytes, in each
                // combination, until zlib's checksum says the text is whole
                // again. The first four bytes are the length, never 0xff here
                const int length = (str.length() - 1) / 2;
                QList<int> zeros;
                for (int i = 4; i < length; i++)
                    if (arr.at(i) == 0)
                        zeros << i;
                if (!zeros.isEmpty() && zeros.size() <= 12)
                    for (int set = 1; set < (1 << zeros.size()) && ret.isEmpty(); set++)
                    {
                        QByteArray tried = arr;
                        for (int bit = 0; bit < zeros.size(); bit++)
                            if (set & (1 << bit))
                                tried[zeros.at(bit)] = char(0xff);
                        ret = qUncompress(tried);
                    }
            }
            return QString::fromUtf8(ret);
        }
        else
            return QString::fromUtf8(arr);
    }

    void toSetThreadName(QThread const& p)
    {
        // This was copied from QT trunk - as of 4.8.2 it is not used yet
        QByteArray objectName = p.objectName().toLatin1();
        if (objectName.isEmpty())
            objectName = p.metaObject()->className();
#if defined(__linux__)
        prctl(PR_SET_NAME, (unsigned long)objectName.constData(), 0, 0, 0);
#elif defined(Q_OS_MAC)
        pthread_setname_np(objectName.constData());
#endif
    }

    bool toLibrary::isValidLibrary(QFileInfo path, QString *why)
    {
        const auto no = [why](const QString &reason)
        {
            if (why)
                *why = reason;
            return false;
        };
        if ( !path.exists())
            return no(QStringLiteral("it does not exist"));

        QFile lib(path.absoluteFilePath());
        if ( !lib.open(QIODevice::ReadOnly))
            return no(QStringLiteral("it cannot be read: %1").arg(lib.errorString()));

#ifdef Q_OS_LINUX
        char ident[16];
        if ( lib.read(ident, sizeof(ident)) != sizeof(ident))
            return no(QStringLiteral("it is too short for a library"));
        if ( ident[0] != 0x7f || ident[1] != 'E' || ident[2] != 'L' || ident[3] != 'F')
            return no(QStringLiteral("it is not a library (no ELF header)"));
#ifdef __x86_64__
        if ( ident[4] != 0x2)
            return no(QStringLiteral("it is a 32-bit library; TOra is 64-bit"));
#else
        if ( ident[4] != 0x1)
            return no(QStringLiteral("it is a 64-bit library; TOra is 32-bit"));
#endif
#endif

#ifdef Q_OS_WIN32
        char coff[68];
        quint32 offset;
        char pe[6];
        quint16 machine;

        if ( lib.read(coff, sizeof(coff)) != sizeof(coff))
            return no(QStringLiteral("it is too short for a DLL"));
        if ( coff[0] != 'M' || coff[1] != 'Z')
            return no(QStringLiteral("it is not a DLL (no MZ header)"));
        memcpy(&offset, coff + 60, sizeof(offset));
        if ( !lib.seek(offset) || lib.read(pe, sizeof(pe)) != sizeof(pe) || pe[0] != 'P' || pe[1] != 'E')
            return no(QStringLiteral("it is not a DLL (no PE header)"));
        memcpy(&machine, pe + 4, sizeof(machine));
#ifdef Q_OS_WIN64
        if ( machine != 0x8664)
            return no(machine == 0x014c ? QStringLiteral("it is a 32-bit DLL; TOra is 64-bit")
                                        : QStringLiteral("it is a DLL for another processor (machine 0x%1)").arg(machine, 4, 16, QLatin1Char('0')));
#else
        if ( machine != 0x014c)
            return no(QStringLiteral("it is not a 32-bit DLL (machine 0x%1)").arg(machine, 4, 16, QLatin1Char('0')));
#endif
#endif

#ifdef Q_OS_MAC
        // dlopen_preflight fails for a library whose dependencies are not
        // found yet; TOra loads the client by its full path, so that is not
        // a reason to refuse it. Its answer is only reported.
        if (!dlopen_preflight(path.absoluteFilePath().toStdString().c_str()))
            TLOG(5, toNoDecorator, __HERE__) << "  dlopen_preflight " << path.absoluteFilePath() << ": " << dlerror() << " (not a reason to skip it)" << std::endl;
#endif
        return true;
    }

    toLibrary::LHandle toLibrary::loadLibrary(QFileInfo const& path)
    {
        LHandle handle;
        QString oldDir = QDir::currentPath();
        QDir::setCurrent(path.absolutePath());
#ifndef Q_OS_WIN32
        QString libFilename = path.absoluteFilePath();
        handle = dlopen(libFilename.toStdString().c_str(), RTLD_NOW | RTLD_GLOBAL);
        if ( !handle)
        {
            QDir::setCurrent(oldDir);
            throw QString(dlerror());
        }
#else
        QString libpath;
        if (path.exists()) // lib is in CWD or has absolute opath
            libpath = QDir::toNativeSeparators(path.absoluteFilePath()).toStdString().c_str();
        else              // only filename was provided.
            libpath = path.fileName();

        handle = LoadLibraryExW(reinterpret_cast<LPCWSTR>(libpath.utf16()), NULL, 0);
        if ( !handle)
        {
            LPVOID lpMsgBuf;
            DWORD dw = GetLastError();

            FormatMessage(
                FORMAT_MESSAGE_ALLOCATE_BUFFER |
                FORMAT_MESSAGE_FROM_SYSTEM |
                FORMAT_MESSAGE_IGNORE_INSERTS,
                NULL,
                dw,
                MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
                (LPTSTR) &lpMsgBuf,
                0, NULL );
            QString errmsg((char*)lpMsgBuf);
            LocalFree(lpMsgBuf);
            QDir::setCurrent(oldDir);
            throw errmsg.append("\nLoading: %1").arg(libpath);
        }
#endif
        QDir::setCurrent(oldDir);
        return handle;
    }

    bool toLibrary::unLoadLibrary(QFileInfo const& path, LHandle const& hmodule)
    {
#ifndef Q_OS_WIN32
        return dlclose(hmodule);
#else
        return FreeLibrary(hmodule);
        // Once the thick client OCI.dll is loaded, it can not be unloaded and no other OCI.dll can be used.
        //{
        //  HANDLE hProc;
        //  HANDLE hHeap = GetProcessHeap();
        //  HMODULE * hmodules = NULL;
        //  DWORD cb = 0;

        //  hProc= GetCurrentProcess(); //OpenProcess( PROCESS_QUERY_INFORMATION |  PROCESS_VM_READ, FALSE, _getpid() );

        //  typedef BOOL (WINAPI *t_EnumProcessModules) (HANDLE, HMODULE*, DWORD, LPDWORD);
        //  static t_EnumProcessModules p_EnumProcessModules = NULL;
        //  if( p_EnumProcessModules == NULL)
        //      p_EnumProcessModules = (t_EnumProcessModules) GetProcAddress (LoadLibrary ("kernel32.dll"), "EnumProcessModules");
        //  if( p_EnumProcessModules == NULL)
        //      p_EnumProcessModules = (t_EnumProcessModules) GetProcAddress (LoadLibrary ("Psapi.dll"), "EnumProcessModules");

        //  typedef BOOL (WINAPI *t_GetModuleInformation) (HANDLE, HMODULE, LPMODULEINFO, DWORD);
        //  static t_GetModuleInformation p_GetModuleInformation = NULL;
        //  if(  p_GetModuleInformation == NULL)
        //      p_GetModuleInformation = (t_GetModuleInformation) GetProcAddress (LoadLibrary ("kernel32.dll"), "GetModuleInformation");
        //  if(  p_GetModuleInformation == NULL)
        //      p_GetModuleInformation = (t_GetModuleInformation) GetProcAddress (LoadLibrary ("Psapi.dll"), "GetModuleInformation");

        //  typedef BOOL (WINAPI *t_GetModuleFileNameEx) (HANDLE, HMODULE, LPTSTR, DWORD);
        //  static t_GetModuleFileNameEx p_GetModuleFileNameExA = NULL;
        //  if(  p_GetModuleFileNameExA == NULL)
        //      p_GetModuleFileNameExA = (t_GetModuleFileNameEx) GetProcAddress (LoadLibrary ("kernel32.dll"), "GetModuleFileNameExA");
        //  if(  p_GetModuleFileNameExA == NULL)
        //      p_GetModuleFileNameExA = (t_GetModuleFileNameEx) GetProcAddress (LoadLibrary ("Psapi.dll"), "GetModuleFileNameExA");
        //  for(;;)
        //  {
        //      DWORD cbNeeded = 0;

        //      if(!p_EnumProcessModules(hProc, hmodules, cb, &cbNeeded))
        //          return NULL;

        //      if(cb >= cbNeeded)
        //      {
        //          cb = cbNeeded;
        //          break;
        //      }

        //      PVOID p = HeapAlloc(hHeap, 0, cbNeeded);
        //      HeapFree(hHeap, 0, hmodules);

        //      if(p == NULL)
        //          return NULL;

        //      hmodules = (HMODULE *)p;
        //      cb = cbNeeded;
        //  }

        //  DWORD i = 0;
        //  DWORD ccModules = cb / sizeof(HMODULE);
        //  HMODULE hm = NULL;

        //  for(; i < ccModules; ++ i)
        //  {
        //      MODULEINFO modinfo;
        //      TCHAR szModName[MAX_PATH];

        //      if(!p_GetModuleInformation(hProc, hmodules[i], &modinfo, sizeof(modinfo)))
        //          continue;

        //      if (!p_GetModuleFileNameExA( hProc, hmodules[i], szModName, sizeof(szModName) / sizeof(TCHAR)))
        //          continue;

        //      printf( TEXT("\t%s (0x%08X)\n"), szModName, hmodules[i] );

        //      hm = (HMODULE)modinfo.lpBaseOfDll;

        //      QFileInfo lib(szModName);
        //      if( ocilib.dir() == lib.dir())
        //      {
        //          bool ret;
        //          ret = FreeLibrary(hm);
        //          TLOG(5, toNoDecorator, __HERE__) << "freeing lib: " << lib.absoluteFilePath()  << ' ' << ret << std::endl;
        //      }
        //      QString fn = lib.fileName();
        //      if( lib.fileName().startsWith("oracommon", Qt::CaseInsensitive))
        //          break;
        //  }
        //}
#endif
    }

    void * toLibrary::lookupSymbol(LHandle const& handle, char const* symbol)
    {
#ifndef Q_OS_WIN32
        void *retval = dlsym(handle, symbol);
        const char *dlsym_error = dlerror();
        if ( !retval || dlsym_error)
        {
            // TODO throw here?
            return NULL;
        }
        return retval;
#else
        return GetProcAddress (handle, symbol);
#endif
    }

    bool toCompareLists(QStringList &lsta, QStringList &lstb, int len)
    {
        if (lsta.count() < len || lstb.count() < len)
            return false;
        for (int i = 0; i < len; i++)
            if (lsta[i] != lstb[i])
                return false;
        return true;
    }


    void toLoadMap(const QString &filename, std::map<QString, QString> &pairs)
    {
        QByteArray data = Utils::toReadFile(filename).toUtf8();

        int pos = 0;
        int bol = 0;
        int endtag = -1;
        int wpos = 0;
        int size = data.length();
        while (pos < size)
        {
            switch (data[pos])
            {
                case '\n':
                    data[wpos] = 0;
                    if (endtag == -1)
                        throw QT_TRANSLATE_NOOP("toTool", "Malformed tag in config file. Missing = on row. (%1)").arg(QString(data.mid(bol, wpos - bol)));
                    {
                        QString tag = ((const char *)data) + bol;
                        QString val = ((const char *)data) + endtag + 1;
                        pairs[tag] = val;
                    }
                    bol = pos + 1;
                    endtag = -1;
                    wpos = pos;
                    break;
                case '=':
                    if (endtag == -1)
                    {
                        endtag = pos;
                        data[wpos] = 0;
                        wpos = pos;
                    }
                    else
                        data[wpos] = data[pos];
                    break;
                case '\\':
                    pos++;
                    switch (data[pos])
                    {
                        case 'n':
                            data[wpos] = '\n';
                            break;
                        case '\\':
                            if (endtag >= 0)
                                data[wpos] = '\\';
                            else
                                data[wpos] = ':';
                            break;
                        default:
                            throw QT_TRANSLATE_NOOP("toTool", "Unknown escape character in string (Only \\\\ and \\n recognised)");
                    }
                    break;
                default:
                    data[wpos] = data[pos];
                    break;
            }
            wpos++;
            pos++;
        }

        return;
    }


    bool toSaveMap(const QString &file, std::map<QString, QString> &pairs)
    {
        QString data;

        {
            // qt4        QRegularExpression newline(QString::fromLatin1("\n"));
            // qt4        QRegularExpression backslash(QString::fromLatin1("\\"));
            QString newline("\n");
            QString backslash("\\");
            for (std::map<QString, QString>::iterator i = pairs.begin(); i != pairs.end(); i++)
            {
                QString str = (*i).first;
                str.append(QString::fromLatin1("="));
                str.replace(backslash, QString::fromLatin1("\\\\"));
                str.replace(newline, QString::fromLatin1("\\n"));
                QString line = (*i).second;
                line.replace(backslash, QString::fromLatin1("\\\\"));
                line.replace(newline, QString::fromLatin1("\\n"));
                str += line.toUtf8();
                str += QString::fromLatin1("\n");
                data += str;
            }
        }
        return Utils::toWriteFile(file, data);
    }

} // namespace utils
