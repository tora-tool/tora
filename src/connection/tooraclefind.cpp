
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

#include "core/toconnectionprovider.h"
#include "core/tologger.h"
#include "core/utils.h"
#include "core/tooracleconst.h"
#include "core/toconfiguration.h"
#include "core/toglobalconfiguration.h"
#include "core/toconf.h"

#include <QtCore/QtGlobal>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QList>
#include <QtCore/QSet>
#include <QtCore/QSettings>
#include <QtCore/QTextStream>

#include <oci.h>
#if defined(Q_OS_LINUX) || defined (Q_OS_MAC)
#include <unistd.h>
#endif

#if defined(Q_OS_LINUX)
#include <dlfcn.h>
#include <link.h>
#   define PROVIDER_LIB "libporacle.so"
#   define TROTL_LIB    "libtrotl.so"

// The client asks for libaio.so.1, which Debian 13 and Ubuntu 24.04 name
// libaio.so.1t64. A link of the old name among the client's links serves it
// (trotl's DT_RPATH holds for the client's own dependencies), so the user
// needs no link in a system folder.
static void linkLibaio(const QDir &links)
{
    if (void *aio = dlopen("libaio.so.1", RTLD_LAZY | RTLD_LOCAL))
    {
        dlclose(aio);
        return;
    }
    void *renamed = dlopen("libaio.so.1t64", RTLD_LAZY | RTLD_LOCAL);
    if (!renamed)
        return;
    struct link_map *map = nullptr;
    if (dlinfo(renamed, RTLD_DI_LINKMAP, &map) == 0 && map && map->l_name && *map->l_name)
    {
        const QString found = QString::fromLocal8Bit(map->l_name);
        TLOG(5, toNoDecorator, __HERE__) << "libaio.so.1 links to " << found << std::endl;
        QFile::link(found, links.absoluteFilePath("libaio.so.1"));
    }
    dlclose(renamed);
}
#elif defined(Q_OS_WIN32)
#   define PROVIDER_LIB "libporacle.dll"
#   define TROTL_LIB    "trotl.dll"
#elif defined(Q_OS_MAC)
#   define PROVIDER_LIB "libporacle.so"
#   define TROTL_LIB    "libtrotl.dylib"
#endif

class toOracleInstantFinder : public  toConnectionProviderFinder
{
    public:
        inline toOracleInstantFinder(unsigned int i) : toConnectionProviderFinder(i) {};

        virtual QString name() const
        {
            return QString::fromLatin1(ORACLE_INSTANTCLIENT);
        };

        /** Return list of possible client locations
         */
        virtual QList<ConnectionProvirerParams> find();

        /**
         * Load connection providers library
         */
        virtual void load(ConnectionProvirerParams const&);

    protected:
        static QList<QString> const m_libname;
        static bool m_OCILoaded;

        static QString clientVersion(QFileInfo path);

        void check(ConnectionProvirerParams const&);
        void setEnv(ConnectionProvirerParams const&);
        void loadLib(ConnectionProvirerParams const&);

    private:
        static QStringList m_paths;   // in the order they are tried
};

QStringList toOracleInstantFinder::m_paths = QStringList()
#if defined(Q_OS_LINUX)
        // the user's own (beside the others in a folder "oracle", as on the
        // Mac), Oracle's documented place, the Instant Client RPMs (one
        // folder for each version: the newest first), and older places
        << QDir::homePath() + QString::fromLatin1("/oracle/instantclient*")
        << QDir::homePath() + QString::fromLatin1("/instantclient*")
        << QString::fromLatin1("/opt/oracle/instantclient*")
        << QString::fromLatin1("/usr/lib/oracle/*/client64/lib")
        << QString::fromLatin1("/usr/lib/oracle/*/client/lib")
        << QString::fromLatin1("/opt/instantclient*")
        << QString::fromLatin1("/usr/lib")
#elif defined(Q_OS_WIN32)
        << QString::fromLatin1("C:\\instantclient*")
        << QString::fromLatin1("D:\\instantclient*")
        << QString::fromLatin1("E:\\instantclient*")
        << QString::fromLatin1("C:\\oracle\\instantclient*")
        << QString::fromLatin1("D:\\oracle\\instantclient*")
        << QString::fromLatin1("E:\\oracle\\instantclient*")
        << QString::fromLatin1("D:\\devel\\instantclient*")
#elif defined(Q_OS_MAC)
        // where a user of a Mac has an Instant Client: beside the others in a
        // folder "oracle" of their own, where Oracle's script unpacks it
        // (Downloads), in their home, under /opt, or put into the application
        << QDir::homePath() + QString::fromLatin1("/oracle/instantclient*")
        << QDir::homePath() + QString::fromLatin1("/Downloads/instantclient*")
        << QDir::homePath() + QString::fromLatin1("/instantclient*")
        << QString::fromLatin1("/Applications/Oracle_Instant_Client_*")
        << QString::fromLatin1("/opt/oracle/instantclient*")
        << QString::fromLatin1("/opt/instantclient*")
        << QString::fromLatin1("../PlugIns/")
#endif
        << QDir::currentPath()
        ;

QList<QString> const toOracleInstantFinder::m_libname = QList<QString>()
#if defined(Q_OS_LINUX)
        << QString::fromLatin1("libclntsh.so*")
#elif defined(Q_OS_MAC)
        << QString::fromLatin1("libclntsh.dylib*")
#elif defined(Q_OS_WIN32) // Note both 32 and 64 bit build
        << QString::fromLatin1("OCI.dll")
#endif
        ;

bool toOracleInstantFinder::m_OCILoaded = false;

QString toOracleInstantFinder::clientVersion(QFileInfo path)
{
    QFileInfo ocilib(path);
    typedef sword (*tpOCIClientVersion) ( sword*, sword *, sword *, sword *, sword*);
    tpOCIClientVersion pOCIClientVersion = 0;
    sword ret, major, minor, update, patch, port;
    QString retval;
    QTextStream s(&retval);

    Utils::toLibrary::LHandle hmodule = Utils::toLibrary::loadLibrary(path); // TODO this one thows, the others don't
    if ( !hmodule)
        return QString();

    pOCIClientVersion = (tpOCIClientVersion)  Utils::toLibrary::lookupSymbol( hmodule, "OCIClientVersion");
    if ( !pOCIClientVersion)
    {
        retval = "pre-10g client";
        goto EXIT;
    }

    ret = pOCIClientVersion(&major, &minor, &update, &patch, &port);
    if ( ret == OCI_ERROR)
    {
        retval = "error calling OCIClientVersion";
        goto EXIT;
    }

    s << major << '.' << minor << '.' << update << '.' << patch << '.' << port;
EXIT:
    bool success = Utils::toLibrary::unLoadLibrary(path, hmodule);
    Q_UNUSED(success);
    return retval;
};

QList<toConnectionProviderFinder::ConnectionProvirerParams>  toOracleInstantFinder::find()
{
    using namespace ToConfiguration;

    QList<ConnectionProvirerParams> retval;
    // Use the first loadable client in order of precedence. Try bundled,
    // configured, ORACLE_HOME, library paths, then platform defaults.
    struct
    {
        QStringList list;
        bool contains(const QString &path) const { return list.contains(path); }
        void insert(const QString &path) { if (!list.contains(path)) list << path; }
        QStringList::const_iterator begin() const { return list.constBegin(); }
        QStringList::const_iterator end() const { return list.constEnd(); }
    } possibleOracleHomes;
    ConnectionProvirerParams ohome;

    QDir cwdDir(QDir::currentPath());
    QDir::setCurrent(QCoreApplication::applicationDirPath());

    // Tester builds place the client beside providers. On macOS use Resources
    // because the client includes non-code files that cannot go in Frameworks.
    const QDir bundledIn(QCoreApplication::applicationDirPath() +
#if defined(Q_OS_MAC)
                         "/../Resources"
#else
                         "/" PROVIDERS_RELATIVE_PATH
#endif
                        );
    {
        const QStringList bundled = bundledIn.entryList({ "instantclient*" }, QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::Reversed);
        for (const QString &name : bundled)
            possibleOracleHomes.insert(QDir(bundledIn.absoluteFilePath(name)).absolutePath());
    }

    do
    {
        QString cHome = toConfigurationNewSingle::Instance().option(Global::OracleHomeDirectory).toString();
        if ( cHome.isEmpty())
            continue;
        QDir dHome(cHome);
        if ( !dHome.exists())
            continue;
        if ( possibleOracleHomes.contains(dHome.absolutePath()))
            continue;
        TLOG(5, toNoDecorator, __HERE__) << "searching " << dHome.absolutePath() << std::endl;
        possibleOracleHomes.insert(dHome.absolutePath());
    }
    while (false);

    do
    {
        QString sHome = getenv("ORACLE_HOME");
        if ( sHome.isEmpty())
            continue;
        QDir dHome(sHome);
        if ( !dHome.exists())
            continue;
        if ( possibleOracleHomes.contains(dHome.absolutePath()))
            continue;
        TLOG(5, toNoDecorator, __HERE__) << "searching " << dHome.absolutePath() << std::endl;
        possibleOracleHomes.insert(dHome.absolutePath());
    }
    while (false);

    {
        QStringList slEnvPaths;
#if defined(Q_OS_WIN32)
        QStringList slPath = QString(getenv("PATH")).split(';', Qt::SkipEmptyParts );
        slEnvPaths.append(slPath);
#elif defined(Q_OS_LINUX)
        // the loader's paths are separated by colons (they were split at semicolons, which found nothing in a path of several)
        QStringList slLDPath = QString(getenv("LD_LIBRARY_PATH")).split(':', Qt::SkipEmptyParts );
        slEnvPaths.append(slLDPath);
        QStringList slLDPath32 = QString(getenv("LD_LIBRARY_PATH32")).split(':', Qt::SkipEmptyParts );
        slEnvPaths.append(slLDPath32);
        QStringList slLDPath64 = QString(getenv("LD_LIBRARY_PATH64")).split(':', Qt::SkipEmptyParts );
        slEnvPaths.append(slLDPath64);
#endif
        for (const QString &sHome : std::as_const(slEnvPaths))
        {
            if ( sHome.isEmpty())
                continue;
            QDir dHome(sHome);
            if ( !dHome.exists())
                continue;
            if ( possibleOracleHomes.contains(dHome.absolutePath()))
                continue;
            /* we not want Oracle instalation to be listed between instant clients */
#if defined(Q_OS_WIN32)
            if ( dHome.exists("sqlldr.exe"))
                continue;
#endif
            TLOG(5, toNoDecorator, __HERE__) << "searching " << dHome.absolutePath() << std::endl;
            possibleOracleHomes.insert(dHome.absolutePath());
        }
    }

#if defined(Q_OS_WIN32)
    //
    {
        QFileInfo ToraDir(QCoreApplication::applicationDirPath() + QDir::separator() + "instantclient*");
        if (!m_paths.contains(ToraDir.absoluteFilePath()))
            m_paths.prepend(ToraDir.absoluteFilePath());
    }
#endif

    // populate the list of the possible oracle homes
    for (const auto paths = m_paths; const QString &p : paths)
    {
        /** special case, path contains a wildcard
         */
        if ( p.contains("*"))
        {
            // a wildcard in any part of the path (/usr/lib/oracle/*/client64/lib):
            // each part in turn, of several versions side by side the newest first
            QStringList found { p.startsWith('/') ? QString("/") : QString() };
            for (const QString &part : p.split('/', Qt::SkipEmptyParts))
            {
                QStringList next;
                for (const QString &base : std::as_const(found))
                {
                    const QString dir = base.isEmpty() ? QString(".") : base;
                    if (!part.contains('*'))
                    {
                        const QString path = QDir(dir).filePath(part);
                        if (QFileInfo(path).isDir())
                            next << path;
                        continue;
                    }
                    for (const QString &name : QDir(dir).entryList({ part }, QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::Reversed))
                        next << QDir(dir).filePath(name);
                }
                found = next;
            }
            for (const QString &dir : std::as_const(found))
            {
                TLOG(5, toNoDecorator, __HERE__) << "searching " << QDir(dir).absolutePath() << std::endl;
                possibleOracleHomes.insert(QDir(dir).absolutePath());
            }
        }
        else     // dir path not contains wildcard
        {
            QDir dLibPath(p);
            if ( !dLibPath.exists() && !dLibPath.isReadable())
                continue;
            TLOG(5, toNoDecorator, __HERE__) << "searching " << dLibPath.absolutePath() << std::endl;
            possibleOracleHomes.insert(dLibPath.absolutePath());
        }
    }

    for (const QString &s : std::as_const(possibleOracleHomes))
    {
        QDir d(s);
        QStringList sLibraries = d.entryList( m_libname);
        QString version;
        for (const QString &sLibrary : std::as_const(sLibraries))
        {
            QString sLibPath = QDir::toNativeSeparators(d.canonicalPath()) + QDir::separator() + sLibrary;

            QString why;
            if (!Utils::toLibrary::isValidLibrary(QFileInfo(sLibPath), &why))
            {
                TLOG(5, toNoDecorator, __HERE__) << "skipping " << sLibPath << ": " << why << std::endl;
                continue;
            }

            //version = clientVersion(sLibPath);
            TLOG(5, toNoDecorator, __HERE__) << "found " << sLibPath << std::endl;
            ohome.insert("PATH", QDir::toNativeSeparators(d.canonicalPath()));
            ohome.insert("ORACLE_HOME", QDir::toNativeSeparators(d.canonicalPath()));
            ohome.insert("LIBPATH", sLibPath);
            ohome.insert("VERSION", version);
            ohome.insert("KEY", name());
            ohome.insert("IS INSTANT", true);
            ohome.insert("PROVIDER", ORACLE_PROVIDER);
            // a client that came with TOra is the one it was tested with: it goes first
            ohome.insert("BUNDLED", bundledIn.exists() && d.canonicalPath().startsWith(bundledIn.canonicalPath() + "/instantclient"));
            retval.append(ohome);
            ohome.clear();
        }
    }

    QDir::setCurrent(cwdDir.absolutePath());
    return retval;
}

void toOracleInstantFinder::check(ConnectionProvirerParams const &params)
{
    if ( params.value("KEY") != name())
        throw QString("toOracleInstantFinder::load - invalid key");

    if ( m_OCILoaded == true)
        throw QString("toOracleInstantFinder::load - Oracle client libs are already loaded");
}

void toOracleInstantFinder::setEnv(ConnectionProvirerParams const &params)
{
    QString ohome = params.value("ORACLE_HOME").toString();
    qputenv("ORACLE_HOME", ohome.toLocal8Bit());
    TLOG(5, toNoDecorator, __HERE__) << "export ORACLE_HOME=" << ohome << std::endl;

    qputenv("NLS_LANG", "AMERICAN_AMERICA.AL32UTF8"); // TODO hardcoded ATM
    TLOG(5, toNoDecorator, __HERE__) << "export NLS_LANG=AMERICAN_AMERICA.AL32UTF8" << std::endl;
}

void toOracleInstantFinder::loadLib(ConnectionProvirerParams const &params)
{
    QFileInfo libPath(params.value("LIBPATH").toString());
#if defined(Q_OS_WIN32)
    TLOG(5, toNoDecorator, __HERE__) << "loading " << libPath.absoluteFilePath() << std::endl;
    Utils::toLibrary::LHandle hmoduleOCI = Utils::toLibrary::loadLibrary(libPath);
    if ( hmoduleOCI)
        TLOG(5, toNoDecorator, __HERE__) << "  loaded" << std::endl;

    TLOG(5, toNoDecorator, __HERE__) << "loading " TROTL_LIB << std::endl;
    Utils::toLibrary::LHandle hmoduleTrotl = Utils::toLibrary::loadLibrary(QFileInfo(QDir(QCoreApplication::applicationDirPath()), TROTL_LIB));
    if ( hmoduleTrotl)
        TLOG(5, toNoDecorator, __HERE__) << "  loaded" << std::endl;

    TLOG(5, toNoDecorator, __HERE__) << "loading " PROVIDER_LIB << std::endl;
    Utils::toLibrary::LHandle hmodulePOracle = Utils::toLibrary::loadLibrary(QFileInfo(Utils::toProvidersDir(), PROVIDER_LIB));
    if ( hmodulePOracle)
        TLOG(5, toNoDecorator, __HERE__) << "  loaded" << std::endl;
    else
        TLOG(5, toNoDecorator, __HERE__) << "  failed" << std::endl;
#elif defined(Q_OS_MAC)
    // Load by absolute path. Instant Client resolves its siblings via
    // @loader_path. The wrapper and provider use the same @rpath install name,
    // so dyld reuses the loaded client without DYLD_ variables.
    TLOG(5, toNoDecorator, __HERE__) << "loading " << libPath.absoluteFilePath() << std::endl;
    Utils::toLibrary::LHandle hmoduleOCI = Utils::toLibrary::loadLibrary(libPath);
    if ( hmoduleOCI)
        TLOG(5, toNoDecorator, __HERE__) << "  loaded" << std::endl;

    const QDir providers(Utils::toProvidersDir());
    TLOG(5, toNoDecorator, __HERE__) << "loading " TROTL_LIB " from " << providers.absolutePath() << std::endl;
    Utils::toLibrary::LHandle hmoduleTrotl = Utils::toLibrary::loadLibrary(QFileInfo(providers, TROTL_LIB));
    if ( hmoduleTrotl)
        TLOG(5, toNoDecorator, __HERE__) << "  loaded" << std::endl;

    TLOG(5, toNoDecorator, __HERE__) << "loading " PROVIDER_LIB << std::endl;
    Utils::toLibrary::LHandle hmodulePOracle = Utils::toLibrary::loadLibrary(QFileInfo(providers, PROVIDER_LIB));
    if ( hmodulePOracle)
        TLOG(5, toNoDecorator, __HERE__) << "  loaded" << std::endl;
    else
        TLOG(5, toNoDecorator, __HERE__) << "  failed" << std::endl;
#else
    /* Steps to load libclntsh.so on Linux
    All these approaches fail:
    - setenv("LD_LIBRARY_PATH", ..);
      does not work. glibc preserves copy of this variable and ignores any further changes
    - dlopen("/opt/instantclient_11_1/libclntsh.so.11.1");
      fails. libclntsh.so.11.1 depends on libnnz.so
    - dlopen("/opt/instantclient_11_1/libnns.so");
      fails. libnnz.so depends on libclntsh.so.11.1. There is cyclic dependency between these libraries.
    - chdir("/opt/instantclient_11_1");
      dlopen("/opt/instantclient_11_1/libclntsh.so.11.1");
      This succeeds, but further call to OCIEnvInit fails with: ORA-01804.
      For some courious reason Oracle client thinks, that it is a thick one and searches for "rdbms" subdir.

     This approach works correctly:
    - libtrotl.so has compiled in this library search path: "$ORIGIN/instantclient:$$ORIGIN/instantclient".
    - libtrotl.so has dependency on libclntsh.so.11.1.
    - ln -sf /opt/instantclient_11_1 ./instantclient
    - dlopen("libtrotl.so")
    */
    int retval;
    QDir toraHome(QDir::homePath() + QDir::separator() + QChar('.') + QString::fromLatin1(TOAPPNAME));
    QString providerPath(toraHome.absolutePath() + QDir::separator() + QString::fromLatin1("poracle"));
    TLOG(5, toNoDecorator, __HERE__) << "provider folder " << providerPath << std::endl;
    if ( !toraHome.mkpath(providerPath))
        throw QString("Could not create: %1").arg(providerPath);

    if ( !QDir::setCurrent(providerPath))
        throw QString("Could change cwd: %1").arg(toraHome.absolutePath());

    // trotl needs libclntsh.so even when the client ships only a versioned file.
    // Link the selected library under that name and keep sibling links for
    // dependencies such as libociei.so (extlibs/trotl/CMakeLists.txt).
    TLOG(5, toNoDecorator, __HERE__) << "linking the client " << libPath.absoluteFilePath() << std::endl;
    {
        const QDir here(QDir::currentPath());
        const QString linksPath = here.absoluteFilePath("instantclient");
        if (QFileInfo(linksPath).isSymLink())
            QFile::remove(linksPath); // a link to the client's folder, as before 4.0
        here.mkpath("instantclient");
        const QDir links(linksPath);
        for (const QFileInfo &old : links.entryInfoList(QDir::AllEntries | QDir::System | QDir::Hidden | QDir::NoDotAndDotDot))
            if (old.isSymLink())
                QFile::remove(old.absoluteFilePath());
        const QDir client(libPath.absolutePath());
        for (const QString &name : client.entryList(QDir::AllEntries | QDir::System | QDir::Hidden | QDir::NoDotAndDotDot))
            QFile::link(client.absoluteFilePath(name), links.absoluteFilePath(name));
        QFile::remove(links.absoluteFilePath("libclntsh.so"));
        if (!QFile::link(libPath.absoluteFilePath(), links.absoluteFilePath("libclntsh.so")))
            TLOG(5, toNoDecorator, __HERE__) << "could not link " << libPath.absoluteFilePath() << std::endl;
        linkLibaio(links);
    }

    retval = unlink(TROTL_LIB);
    retval = symlink(Utils::toProvidersDir().filePath(TROTL_LIB).toStdString().c_str(), TROTL_LIB);
    if (retval)
        TLOG(5, toNoDecorator, __HERE__) << "could not link " TROTL_LIB ": " << strerror(errno) << std::endl;

    TLOG(5, toNoDecorator, __HERE__) << "loading " TROTL_LIB << std::endl;
    Utils::toLibrary::LHandle hmoduleTrotl;
    try
    {
        hmoduleTrotl = Utils::toLibrary::loadLibrary(QFileInfo(TROTL_LIB));
    }
    catch (const QString &why)
    {
        // which client it was, for the user: the loader's message names only a file
        QDir::setCurrent(toraHome.absolutePath());
        QString told = QCoreApplication::translate("toOracleInstantFinder", "The Oracle client %1 could not be loaded: %2")
                       .arg(libPath.absoluteFilePath(), why);
        if (why.contains("libaio"))
            told += (told.endsWith('.') ? " " : ". ") + QCoreApplication::translate("toOracleInstantFinder",
                                                      "The client needs libaio: install the package libaio1t64 on Debian and Ubuntu, libaio on Fedora.");
        throw told;
    }
    if ( hmoduleTrotl)
        TLOG(5, toNoDecorator, __HERE__) << "  loaded" << std::endl;

    TLOG(5, toNoDecorator, __HERE__) << "loading " PROVIDER_LIB << std::endl;
    Utils::toLibrary::LHandle hmodulePOracle = Utils::toLibrary::loadLibrary(QFileInfo(Utils::toProvidersDir(), PROVIDER_LIB));
    if ( hmodulePOracle)
        TLOG(5, toNoDecorator, __HERE__) << "  loaded" << std::endl;
    else
        TLOG(5, toNoDecorator, __HERE__) << "  failed" << std::endl;

    if ( !QDir::setCurrent(toraHome.absolutePath()))
        throw QString("Could change cwd: %1").arg(toraHome.absolutePath());

#endif
}

void toOracleInstantFinder::load(ConnectionProvirerParams const &params)
{
    check(params);
    setEnv(params);
    loadLib(params);
    m_OCILoaded = true;
}

toRegisterInFactory<toOracleInstantFinder, ConnectionProviderFinderFactory> regToOracleInstantFind(ORACLE_INSTANTCLIENT);


class toOracleFinder : public  toOracleInstantFinder
{
    public:
        inline toOracleFinder(unsigned int i) : toOracleInstantFinder(i) {};

        virtual QString name() const
        {
            return QString::fromLatin1(ORACLE_TNSCLIENT);
        };

        /** Return list of possible client locations
         */
        virtual QList<ConnectionProvirerParams> find();

        /**
           Load connection providers library
        */
        virtual void load(ConnectionProvirerParams const&);
        void loadLib(ConnectionProvirerParams const &params);
};

QList<toConnectionProviderFinder::ConnectionProvirerParams> toOracleFinder::find()
{
    using namespace ToConfiguration;

    QList<ConnectionProvirerParams> retval;
    QSet<QString> possibleOracleHomes;
    ConnectionProvirerParams ohome;

    do
    {
        QString cHome = toConfigurationNewSingle::Instance().option(Global::OracleHomeDirectory).toString();
        if ( cHome.isEmpty())
            continue;
        QDir dHome(cHome);
        if ( !dHome.exists())
            continue;
        if ( possibleOracleHomes.contains(dHome.absolutePath()))
            continue;
        TLOG(5, toNoDecorator, __HERE__) << "searching " << dHome.absolutePath() << std::endl;
        possibleOracleHomes.insert(dHome.absolutePath());
    }
    while (false);

    do
    {
        QString sHome = qgetenv("ORACLE_HOME");
        if ( sHome.isEmpty())
            continue;
        QDir dHome(sHome);
        if ( !dHome.exists())
            continue;
        if ( possibleOracleHomes.contains(dHome.absolutePath()))
            continue;
        TLOG(5, toNoDecorator, __HERE__) << "searching " << dHome.absolutePath() << std::endl;
        possibleOracleHomes.insert(dHome.absolutePath());
    }
    while (false);

#ifdef Q_OS_WIN32
    QSettings settings("HKEY_LOCAL_MACHINE\\Software\\ORACLE", QSettings::NativeFormat);
    // (the smoke test can leave the registered clients out: a full client is
    // taken before an Instant Client, so on a machine that has one the ways
    // an Instant Client is found, PATH and ORACLE_HOME, could not be tested)
    const bool registered = !(QCoreApplication::arguments().contains("--smoke-test") && qEnvironmentVariableIsSet("TORA_TEST_SKIP_REGISTERED_CLIENTS"));
    for (const auto childGroups = registered ? settings.childGroups() : QStringList(); const QString &key : childGroups)
    {
        QString sHome = settings.value(key + '/' + "ORACLE_HOME").toString();
        if ( sHome.isEmpty())
            continue;

        QString sHomeName = settings.value(key + '/' + "ORACLE_HOME_NAME").toString();
        QString version = settings.value(key + '/' + "VERSION").toString();

        QDir dHome(sHome);
        if ( !dHome.exists())
            continue;
        if ( possibleOracleHomes.contains(dHome.absolutePath()))
            continue;

        TLOG(5, toNoDecorator, __HERE__) << "searching Oracle home " << dHome.absolutePath() << std::endl;

        QString sLibPath = QDir::toNativeSeparators(dHome.absolutePath() + "/bin/" + m_libname.first());
        QString why;
        if ( !Utils::toLibrary::isValidLibrary(QFileInfo(sLibPath), &why))
        {
            TLOG(5, toNoDecorator, __HERE__) << "skipping " << sLibPath << ": " << why << std::endl;
            continue;
        }

        TLOG(5, toNoDecorator, __HERE__) << "found " << sLibPath << std::endl;

        ohome.insert("PATH", sHome);
        ohome.insert("ORACLE_HOME", sHome);
        ohome.insert("LIBPATH", sLibPath);
        ohome.insert("NAME", sHomeName);
        ohome.insert("VERSION", version);
        ohome.insert("KEY", name());
        ohome.insert("IS INSTANT", false);
        ohome.insert("PROVIDER", ORACLE_PROVIDER);
        possibleOracleHomes.insert(sHome);
        retval.append(ohome);
        ohome.clear();
    }
#endif

    for (const QString &s : std::as_const(possibleOracleHomes))
    {
        QDir ohDir(s);
#ifdef Q_OS_WIN32
        QDir ohLibDir(s + QDir::separator() + QString::fromLatin1("bin"));
#else
        QDir ohLibDir(s + QDir::separator() + QString::fromLatin1("lib"));
#endif
        QStringList sLibraries = ohLibDir.entryList( m_libname);
        QString version;
        for (const QString &sLibrary : std::as_const(sLibraries))
        {
            QString sLibPath = QDir::toNativeSeparators(ohLibDir.canonicalPath()) + QDir::separator() + sLibrary;

            QString why;
            if (!Utils::toLibrary::isValidLibrary(QFileInfo(sLibPath), &why))
            {
                TLOG(5, toNoDecorator, __HERE__) << "skipping " << sLibPath << ": " << why << std::endl;
                continue;
            }

            //version = clientVersion(sLibPath);
            TLOG(5, toNoDecorator, __HERE__) << "found " << sLibPath << std::endl;
            ohome.insert("PATH", QDir::toNativeSeparators(ohDir.canonicalPath()));
            ohome.insert("ORACLE_HOME", QDir::toNativeSeparators(ohDir.canonicalPath()));
            ohome.insert("LIBPATH", sLibPath);
            ohome.insert("VERSION", version);
            ohome.insert("KEY", name());
            ohome.insert("IS INSTANT", false);
            ohome.insert("PROVIDER", ORACLE_PROVIDER);
            retval.append(ohome);
            ohome.clear();
        }
    }

    return retval;
}

void toOracleFinder::load(ConnectionProvirerParams const &params)
{
    check(params);
    setEnv(params);
    loadLib(params);
    m_OCILoaded = true;
}

void toOracleFinder::loadLib(ConnectionProvirerParams const &params)
{
#ifdef Q_OS_WIN32
    QFileInfo libPath(params.value("LIBPATH").toString());
    TLOG(5, toNoDecorator, __HERE__) << "loading " << libPath.absoluteFilePath() << std::endl;
    Utils::toLibrary::LHandle hmoduleOCI = Utils::toLibrary::loadLibrary(libPath);
    if ( hmoduleOCI)
        TLOG(5, toNoDecorator, __HERE__) << "  loaded" << std::endl;

    TLOG(5, toNoDecorator, __HERE__) << "loading " TROTL_LIB << std::endl;
    Utils::toLibrary::LHandle hmoduleTrotl = Utils::toLibrary::loadLibrary(QFileInfo(QDir(QCoreApplication::applicationDirPath()), TROTL_LIB));
    if ( hmoduleTrotl)
        TLOG(5, toNoDecorator, __HERE__) << "  loaded" << std::endl;

    TLOG(5, toNoDecorator, __HERE__) << "loading " PROVIDER_LIB << std::endl;
    Utils::toLibrary::LHandle hmodulePOracle = Utils::toLibrary::loadLibrary(QFileInfo(Utils::toProvidersDir(), PROVIDER_LIB));
    if ( hmodulePOracle)
        TLOG(5, toNoDecorator, __HERE__) << "  loaded" << std::endl;
    else
        TLOG(5, toNoDecorator, __HERE__) << "  failed" << std::endl;
#else
    // Use the Instant Client loader so trotl can resolve libclntsh.so even with
    // only a versioned library. Keep ORACLE_HOME as set by setEnv.
    toOracleInstantFinder::loadLib(params);
#endif
}

toRegisterInFactory<toOracleFinder, ConnectionProviderFinderFactory> regToOracleFind(ORACLE_TNSCLIENT);
