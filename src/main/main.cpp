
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

#include "main/tosmoketest.h"
#include "core/tolook.h"
#include "core/toeditortheme.h"
#include "core/tographviz.h"
#include "core/tooracleclientorder.h"
#include "core/topasswordkeychain.h"
#include "core/tosavedpasswords.h"
#include "core/topolicy.h"
#include "core/toicons.h"
#include "core/toconfiguration.h"
#include "core/tooracletns.h"
#include "core/totunnel.h"
#include "widgets/tosplash.h"
#include "core/toconnectionprovider.h"
#include "core/tooracleconst.h"
#include "core/tosql.h"
#include "core/tocache.h"
#include "core/toqvalue.h"
#include "core/toraversion.h"
#include "core/toconf.h"
#include "main/tomain.h"
#include "core/utils.h"
#include "core/tologger.h"
#include "core/tolog.h"
#include "debugger/todebuglog.h"
#include "core/toglobalconfiguration.h"
#include "core/todatabaseconfig.h"
#include "core/toresultstore.h"
#include "core/toupdater.h"

#ifndef Q_OS_WIN32
#include <unistd.h>
#endif

#include "dotgraph.h"

#include <stdio.h>
#include <stdlib.h>

#include <memory>
#include <typeinfo>

#include <QtGui/QPalette>
#include <QtCore/QTemporaryDir>
#include <QtCore/QThread>
#include <QtCore/QTimer>
#include <QtCore/QString>
#include <QtCore/QTranslator>
#include <QtCore/QLibrary>
#include <QtCore/QDir>
#include <QtCore/QDebug>
#include <QtCore/QDateTime>
#include <QtCore/QSettings>
#include <QProgressBar>
#include <QStyleFactory>
#include "core/toiconsizestyle.h"
#include <QApplication>
#include "main/toapplication.h"
#include "assistant/toassistantmcp.h"
#include "assistant/toassistantgui.h"
#include "core/toownlibrary.h"
#include <cstdlib>
#include <QMessageBox>
#include <QtNetwork/QNetworkProxyFactory>

int main(int argc, char **argv)
{
    toSafeLibrarySearch();

    // Started by an agent as its MCP server: carry its messages to the TOra
    // that is running and back. No window, no settings, nothing else.
    if (argc == 3 && !qstrcmp(argv[1], "--assistant-mcp"))
    {
        QCoreApplication bridge(argc, argv);
        return toAssistantBridge(QString::fromLocal8Bit(argv[2]));
    }

    // Answered without a window, so they work with no display at all
    if (argc == 2 && (!qstrcmp(argv[1], "--version") || !qstrcmp(argv[1], "-v")))
    {
        printf("TOra %s\n", TORAVERSION);
        return EXIT_SUCCESS;
    }
    if (argc == 2 && (!qstrcmp(argv[1], "--help") || !qstrcmp(argv[1], "-h")))
    {
        printf("Usage: tora [--version | --help]\n"
               "TOra, a database client for Oracle, MySQL and MariaDB.\n\n"
               "  -v, --version  print the version and exit\n"
               "  -h, --help     print this help and exit\n");
        return EXIT_SUCCESS;
    }

    QNetworkProxyFactory::setUseSystemConfiguration(true);
    toConfiguration::setQSettingsEnv();

    /*! \warning: Keep the code before QApplication init as small
        as possible. There could be serious display issues when
        you construct some Qt classes before QApplication.
        It's the same for global static stuff - some instances can
        break it (e.g. qscintilla lexers etc.).
     */
    toApplication app(argc, argv);
#if !defined(Q_OS_MACOS) && !defined(Q_OS_WIN)
    // TOra's message boxes stay Qt's own: a desktop's box (Plasma's) is out of
    // reach of the assistant's gate and of toQuestion; file dialogs are let
    // through by TOFileDialog
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
#endif

    // Match tora.desktop so Wayland can resolve the application name and icon.
    QGuiApplication::setDesktopFileName(QStringLiteral("tora"));
    // the name of a window without a title of its own (a progress dialog):
    // the product, not TOAPPNAME ("TOra3"), which names the settings
    QGuiApplication::setApplicationDisplayName(QStringLiteral("TOra"));

    // The smoke test keeps its settings to itself, wherever the platform
    // keeps the user's (on macOS not under the home folder): a folder of
    // its own for this run, as files.
    if (QCoreApplication::arguments().contains("--smoke-test"))
    {
        static QTemporaryDir smokeSettings;
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, smokeSettings.path());
        QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, smokeSettings.path());
        // the rows of its result grids too; a test that needs two TOras
        // sharing one folder names it
        const QString results = qEnvironmentVariable("TORA_TEST_RESULT_ROOT");
        toResultStore::setRoot(results.isEmpty() ? smokeSettings.path() + QStringLiteral("/results") : results);
    }

    // The debugger's log goes where the Logging docklet reads; it is off
    // unless switched on there
    toDebugLog::setSink([](const QString &line) { toLog::instance().append(line); });
    toDebugLog::setEnabled(QSettings().value(QStringLiteral("Debugger/Log"), false).toBool());

    /*! Try to transfer some config options from Tora 2.x */
    {
        // Transfer connections
        QSettings oldSettings (TOORGNAME, "TOra");
        QSettings newSettings (TOORGNAME, TOAPPNAME);
        oldSettings.beginGroup("connections");
        newSettings.beginGroup("connections");
        for (const auto allKeys = oldSettings.allKeys(); const QString &key : allKeys)
        {
            newSettings.setValue(key, oldSettings.value(key));
        }
        oldSettings.endGroup();
        newSettings.endGroup();
        newSettings.sync();
        oldSettings.remove("connections");
        oldSettings.remove("helpdialog");
        oldSettings.remove("memoEditor");
        oldSettings.remove("toDescribe");
        oldSettings.remove("toWorksheet");
        oldSettings.remove("toWaitEvents");
        oldSettings.remove("toMessage");

        // Up to 4.0.0-alpha.2 the schema chosen in a schema list was
        // remembered from one start to the next; a connection now opens on
        // the schema it logged in as
        newSettings.remove("schema");
    }

    // The settings hold the saved passwords: their owner's alone, those of
    // an earlier version too, whose file anyone on the machine could read
    toConfiguration::protectSettingsFiles();

    // Tests use in-memory storage unless TORA_TEST_KEYCHAIN selects a separate
    // test namespace in the system keychain (docs/KEYCHAIN-PLAN.md).
    QString movedPasswords;
    {
        const bool testing = QCoreApplication::arguments().contains("--smoke-test") || QCoreApplication::arguments().contains("--check-actions");
        if (!testing)
            toPasswordStore::use(new toKeychainPasswordStore);
        else if (qEnvironmentVariableIsSet("TORA_TEST_KEYCHAIN"))
            toPasswordStore::use(new toKeychainPasswordStore(QStringLiteral("TOra smoke test")));
        else
            toPasswordStore::use(new toMemoryPasswordStore);

        // Migrate saved passwords before reading connections. Wait for keychain
        // unlock and retry outstanding entries at next startup.
        QSettings settings;
        if (!testing && toPolicy::passwordSavingDisabled())
        {
            // not to be saved on this machine at all: those in the settings go
            const int removed = toSavedPasswords::discard(settings);
            if (removed > 0)
                movedPasswords = qApp->translate("main", "Saving passwords is switched off by your administrator. %n password(s) saved by "
                                                 "an earlier version were removed from TOra's settings.", nullptr, removed);
        }
        else if (!testing && toSavedPasswords::waiting(settings) > 0)
        {
            // what the move came to, shared with its answer: an answer after
            // the wait was given up must not write into what is gone
            struct Wait
            {
                QEventLoop loop;
                bool over = false;
                toSavedPasswords::Moved result;
            };
            const auto wait = std::make_shared<Wait>();
            static QSettings moving;   // lives as long as an answer may come
            toSavedPasswords::migrate(moving, [wait](const toSavedPasswords::Moved &moved)
            {
                wait->result = moved;
                wait->over = true;
                wait->loop.quit();
            });
            QTimer::singleShot(120000, &wait->loop, &QEventLoop::quit);
            if (!wait->over)
                wait->loop.exec();
            const toSavedPasswords::Moved result = wait->result;
            if (result.moved > 0)
                movedPasswords = qApp->translate("main", "%n saved password(s) moved from TOra's settings into the keychain of the system. "
                                                 "TOra keeps no password in its settings any more.", nullptr, result.moved);
            if (result.left > 0)
                movedPasswords += (movedPasswords.isEmpty() ? QString() : QString("\n\n"))
                                  + qApp->translate("main", "%n password(s) saved by an earlier version could not be moved into a keychain and "
                                                    "are not used: %1", nullptr, result.left).arg(result.problem);
        }

        // The entries of a build that named them after the labels of the
        // connection dialog get the names of today, once
        if (!testing && !toPolicy::passwordSavingDisabled() && toSavedPasswords::renamePending(settings))
        {
            struct Wait
            {
                QEventLoop loop;
                bool over = false;
            };
            const auto wait = std::make_shared<Wait>();
            static QSettings renaming;   // lives as long as an answer may come
            toSavedPasswords::rename(renaming, [wait](const toSavedPasswords::Moved &)
            {
                wait->over = true;
                wait->loop.quit();
            });
            QTimer::singleShot(120000, &wait->loop, &QEventLoop::quit);
            if (!wait->over)
                wait->loop.exec();
        }
    }

#pragma message WARN( "TODO/FIXME: hicolor theme is broken for Docklet icons. But we need to resolve X11 themes one day" )
    if (QIcon::themeName() == "hicolor")
        QIcon::setThemeName("oxygen");

    try
    {
        // A new profile has the Flow workspace in Dark and the compact layout;
        // one that has been in use keeps its look until its user says otherwise
        toEditorTheme::mendSavedCodeFont();
        toLook::settle(!toConfigurationNewSingle::Instance().option(ToConfiguration::Main::MainWindowState).toByteArray().isEmpty());
        // TORA_TEST_THEME=modern|system|flow: the whole smoke test under that
        // look. The suites run under each one; their results must not differ.
        if (QCoreApplication::arguments().contains("--smoke-test") && qEnvironmentVariableIsSet("TORA_TEST_THEME"))
        {
            const QString theme = qEnvironmentVariable("TORA_TEST_THEME");
            toLook::setTheme(theme == QLatin1String("flow") ? toLook::Theme::Flow
                             : theme == QLatin1String("modern") ? toLook::Theme::Modern : toLook::Theme::System);
        }
        // TORA_TEST_ICONS=classic|modern: the icon set, with the smoke test alone
        if (QCoreApplication::arguments().contains("--smoke-test") && qEnvironmentVariableIsSet("TORA_TEST_ICONS"))
            toConfigurationNewSingle::Instance().setOption(ToConfiguration::Global::IconSetInt,
                                                           qEnvironmentVariable("TORA_TEST_ICONS") == QLatin1String("modern") ? 1 : 0);
        // TORA_TEST_APPEARANCE=system|light|dark, with the smoke test alone;
        // not set, the run has what a new profile has
        if (QCoreApplication::arguments().contains("--smoke-test") && qEnvironmentVariableIsSet("TORA_TEST_APPEARANCE"))
        {
            const QString wanted = qEnvironmentVariable("TORA_TEST_APPEARANCE");
            toLook::setAppearance(wanted == QLatin1String("dark") ? toLook::Appearance::Dark
                                  : wanted == QLatin1String("light") ? toLook::Appearance::Light : toLook::Appearance::System);
        }
        QString style(toConfigurationNewSingle::Instance().option(ToConfiguration::Global::Style).toString());
        if (!toIconSizeStyle::setStyle(style))
            toIconSizeStyle::setStyle();  // no such style: keep the default one, with TOra's icon sizes
        toLook::apply();
        // The smoke test's pictures in the dark (TORA_TEST_DARK): off screen
        // there is no system whose dark setting could be followed, so the
        // test brings a dark palette, in place before any window is made
        if (QCoreApplication::arguments().contains("--smoke-test") && qEnvironmentVariableIsSet("TORA_TEST_DARK"))
        {
            QPalette dark;
            const QColor window(0x2b, 0x2d, 0x30), base(0x1e, 0x1f, 0x22), text(0xdf, 0xe1, 0xe5);
            dark.setColor(QPalette::Window, window);
            dark.setColor(QPalette::WindowText, text);
            dark.setColor(QPalette::Base, base);
            dark.setColor(QPalette::AlternateBase, window);
            dark.setColor(QPalette::Text, text);
            dark.setColor(QPalette::Button, window);
            dark.setColor(QPalette::ButtonText, text);
            dark.setColor(QPalette::ToolTipBase, window);
            dark.setColor(QPalette::ToolTipText, text);
            dark.setColor(QPalette::Mid, QColor(0x4e, 0x51, 0x57));
            dark.setColor(QPalette::Midlight, QColor(0x3c, 0x3f, 0x41));
            dark.setColor(QPalette::Dark, QColor(0x1a, 0x1b, 0x1d));
            dark.setColor(QPalette::Light, QColor(0x45, 0x48, 0x4c));
            dark.setColor(QPalette::Highlight, QColor(0x35, 0x74, 0xf0));
            dark.setColor(QPalette::HighlightedText, Qt::white);
            dark.setColor(QPalette::PlaceholderText, QColor(0x86, 0x8a, 0x91));
            dark.setColor(QPalette::Disabled, QPalette::Text, QColor(0x6f, 0x73, 0x7a));
            dark.setColor(QPalette::Disabled, QPalette::WindowText, QColor(0x6f, 0x73, 0x7a));
            dark.setColor(QPalette::Disabled, QPalette::ButtonText, QColor(0x6f, 0x73, 0x7a));
            qApp->setPalette(dark);
            toLook::apply();   // the look's sheet is made from the palette
        }


// qt4        if (getenv("LANG"))
//             qApp->setDefaultCodec(QTextCodec::codecForName(getenv("LANG")));

        QTranslator torats(0);
        QString qmDir = toConfigurationNewSingle::Instance().sharePath();
        if (torats.load(qmDir + QString("tora_") + toConfigurationNewSingle::Instance().option(ToConfiguration::Global::Translation).toString(), "."))
            qApp->installTranslator(&torats);

        if (toConfigurationNewSingle::Instance().option(ToConfiguration::Global::ToadBindingsBool).toBool())
        {
            QTranslator toadbindings(0);
            // qt4 - hot candidate for a builtin resource
//             if (!toadbindings.load(tora_toad, sizeof(tora_toad)))
//                 printf("Internal error, couldn't load TOAD bindings");
            if (toadbindings.load(qmDir + "tora_toad.qm"))
                qApp->installTranslator(&toadbindings);
        }

        {
            toSplash splash(NULL);
            splash.show();

            QList<QString> plugins;
            // The smoke test, for the client folder set in Preferences: its
            // settings are its own and empty, so the folder comes this way
            if (QCoreApplication::arguments().contains("--smoke-test") && qEnvironmentVariableIsSet("TORA_TEST_ORACLE_HOME_PREFERENCE"))
                toConfigurationNewSingle::Instance().setOption(ToConfiguration::Global::OracleHomeDirectory,
                                                              QString::fromLocal8Bit(qgetenv("TORA_TEST_ORACLE_HOME_PREFERENCE")));
#ifdef Q_OS_WIN
            // As Ivan Březina observed, Windows can reuse a loaded DLL by name.
            // Load bundled OpenSSL DLLs by absolute path before database
            // clients. Clients may bundle incompatible versions. Log missing
            // files and continue.
            for (const QString &line : toLoadOwnLibraries({ QStringLiteral("libcrypto-3-x64.dll"), QStringLiteral("libssl-3-x64.dll") }))
                TLOG(5, toDecoratorNC, __HERE__) << "OpenSSL, " << line << std::endl;
            // (the smoke test, for a MySQL client folder set in Preferences)
            if (QCoreApplication::arguments().contains("--smoke-test") && qEnvironmentVariableIsSet("TORA_TEST_MYSQL_HOME_PREFERENCE"))
                toConfigurationNewSingle::Instance().setOption(ToConfiguration::Global::MysqlHomeDirectory,
                                                              QString::fromLocal8Bit(qgetenv("TORA_TEST_MYSQL_HOME_PREFERENCE")));
#if 1
            QString mysqlHome(toConfigurationNewSingle::Instance().option(ToConfiguration::Global::MysqlHomeDirectory).toString());
            QDir mysqlHomeDir(mysqlHome);
            QFileInfo mysqllib(mysqlHomeDir, "libmysql.dll");
            if (!mysqlHome.isEmpty() && mysqlHomeDir.exists() && Utils::toLibrary::isValidLibrary(mysqllib))
            {
                plugins << mysqllib.absoluteFilePath();
            }

            QString pgsqlHome(toConfigurationNewSingle::Instance().option(ToConfiguration::Global::PgsqlHomeDirectory).toString());
            QDir pgsqlHomeDir(pgsqlHome);
            if (!pgsqlHome.isEmpty() && pgsqlHomeDir.exists())
            {
                QCoreApplication::addLibraryPath(pgsqlHome + QDir::separator() + "bin"); // libeay32.dll
                QCoreApplication::addLibraryPath(pgsqlHome + QDir::separator() + "lib");  // libpq.dll
                plugins << pgsqlHome + QDir::separator() + "bin" + QDir::separator() + "LIBICONV-2.DLL";
                plugins << pgsqlHome + QDir::separator() + "bin" + QDir::separator() + "LIBINTL-8.DLL";
                //plugins << pgsqlHome + QDir::separator() + "bin" + QDir::separator() + "libeay32.dll";
                //plugins << pgsqlHome + QDir::separator() + "bin" + QDir::separator() + "ssleay32.dll";
                plugins << pgsqlHome + QDir::separator() + "bin" + QDir::separator() + "libpq.dll";
                plugins << pgsqlHome + QDir::separator() + "lib" + QDir::separator() + "libpq.dll";
            }
#endif
#endif

#ifdef PROVIDERS_RELATIVE_PATH
            QCoreApplication::addLibraryPath(Utils::toProvidersDir().absolutePath());
#endif

            // List of all connection provider finders
            std::vector<std::string> finders = ConnectionProviderFinderFactory::Instance().keys();
            // Resulting list of all the providers found
            toProvidersList &allProviders = toProvidersListSing::Instance();

            QProgressBar *progress = splash.progress();
            QLabel *label = splash.label();
            progress->setRange(1, plugins.size() + finders.size()*2);
            qApp->processEvents();
            for (const QString &path : std::as_const(plugins))
            {
                label->setText(qApp->translate("main", "Loading plugin %1").arg(path));
                qApp->processEvents();
                bool success = false;
                try
                {
                    QLibrary library(path);
                    success = library.load();
                }
                TOCATCH;

                if (success)
                {
                    label->setText(qApp->translate("main", "Loaded plugin %1").arg(path));
                    TLOG(5, toDecoratorNC, __HERE__) << "Loaded plugin " << path << std::endl;
                }
                else
                {
                    label->setText(qApp->translate("main", "Failed loading plugin %1").arg(path));
                    TLOG(5, toDecoratorNC, __HERE__) << "Failed loading plugin " << path << std::endl;
                }
                progress->setValue(progress->value()+1);
                qApp->processEvents();
            }

            // Loop over all finders and call their "find" method, each of them can return several locations
            for (std::vector<std::string>::const_iterator i = finders.begin(); i != finders.end(); ++i)
            {
                QString finderName(i->c_str());
                label->setText(qApp->translate("main", "Looking for %1").arg(finderName));
                qApp->processEvents();
                TLOG(5, toDecoratorNC, __HERE__) << "Looking for client: " << *i << std::endl;
                try
                {
                    std::unique_ptr<toConnectionProviderFinder> finder = ConnectionProviderFinderFactory::Instance().create(*i, 0);
                    QList<toConnectionProviderFinder::ConnectionProvirerParams> l = finder->find();
                    allProviders.append(l);
                    finderName = finder->name();
                }
                TOCATCH;
                progress->setValue(progress->value()+1);
                qApp->processEvents();
            }

            label->setText(qApp->translate("main", "Examinating Oracle clients..."));
            qApp->processEvents();

            // Use the first loadable Oracle client in the order defined by
            // core/tooracleclientorder.h.
            {
                const QString preferred = toConfigurationNewSingle::Instance().option(ToConfiguration::Global::OracleHomeDirectory).toString();
                const QString oracleHome = QString::fromLocal8Bit(qgetenv("ORACLE_HOME"));
                const QList<toConnectionProviderFinder::ConnectionProvirerParams> clients(allProviders.begin(), allProviders.end());
                for (const toOracleClientOrder::Choice &choice : toOracleClientOrder::order(clients, ORACLE_PROVIDER, preferred, oracleHome))
                {
                    const toConnectionProviderFinder::ConnectionProvirerParams &params = clients.at(choice.Index);
                    const QString providerName = params.value("PROVIDER").toString();
                    if (toConnectionProviderRegistrySing::Instance().providers().contains(providerName))
                        break;
                    try
                    {
                        label->setText(qApp->translate("main", "Loading provider %1").arg(providerName));
                        qApp->processEvents();
                        TLOG(5, toDecoratorNC, __HERE__) << "Loading (" << choice.Why << "): " << params.value("PATH").toString() << std::endl;
                        toConnectionProviderRegistrySing::Instance().load(params);
                        toLog::instance().append(QString::fromLatin1("Oracle client: %1, chosen as %2")
                                                 .arg(QDir::toNativeSeparators(params.value("LIBPATH").toString()), choice.Why));
                        progress->setValue(progress->value()+1);
                        qApp->processEvents();
                        break;
                    }
                    TOCATCH;
                }
            }
            // Load all remaining providers
            for (const toConnectionProviderFinder::ConnectionProvirerParams &provider : std::as_const(allProviders))
            {
                QString providerName = provider.value("PROVIDER").toString();
                if (toConnectionProviderRegistrySing::Instance().providers().contains(providerName))
                    continue;
                try
                {
                    label->setText(qApp->translate("main", "Loading provider %1").arg(providerName));
                    qApp->processEvents();
                    toConnectionProviderRegistrySing::Instance().load(provider);
                    progress->setValue(progress->value()+1);
                    qApp->processEvents();
                }
                TOCATCH;
            }

        } // end splash

        // Where the client finds tnsnames.ora: looked for and told to it
        // before the first connection (see core/tooracletns.h)
        toOracleTns::apply();
        // a build for testers may carry a tunnel to its test database: started here, stopped with TOra
        toTunnelProcess::instance().startIfBundled();

        const QString graphviz = toGraphviz::folderFor(toConfigurationNewSingle::Instance().option(ToConfiguration::Global::GraphvizHomeDirectory).toString());
        // the copy inside TOra has its plugins beside it, not where it was built for
        DotGraph::setLayoutCommandPath(graphviz, graphviz == toGraphviz::bundledFolder() ? graphviz : QString());

        try
        {
            toSQL::loadSQL(toConfigurationNewSingle::Instance().option(ToConfiguration::Global::CustomSQL).toString());
        }
        catch (QString const& e)
        {
            TLOG(1, toDecorator, __HERE__) << "	Ignored exception:" << e << std::endl;
        }
        catch (...)
        {
            TLOG(1, toDecorator, __HERE__) << "	Ignored exception." << std::endl;
        }

        // Compare only the release portion of the version so development builds
        // show the notice once per release.
        const QString release = QString::fromLatin1(TORAVERSION).section('-', 0, 0);
        const bool checkActions = QCoreApplication::arguments().contains("--check-actions");
        const bool smokeTest = QCoreApplication::arguments().contains("--smoke-test");
        if (!checkActions && !smokeTest && toConfigurationNewSingle::Instance().option(ToConfiguration::Main::LastVersion).toString().section('-', 0, 0) != release)
        {
            QMessageBox notice(QMessageBox::NoIcon, QString::fromLatin1("TOra"),
                               QString::fromLatin1("<h3>TOra %1</h3><p>%2</p><p>%3</p><p>%4</p>")
                               .arg(QString::fromLatin1(TORAVERSION),
                                    qApp->translate("main", "Copyright the TOra authors."),
                                    qApp->translate("main", "TOra is free software under the GNU General Public License, version 3, with no warranty."),
                                    qApp->translate("main", "See Help > About for the authors and the license.")),
                               QMessageBox::Ok);
            notice.setTextFormat(Qt::RichText);
            notice.setIconPixmap(toIcons::application().pixmap(64));
            notice.exec();
            toConfigurationNewSingle::Instance().setOption(ToConfiguration::Main::LastVersion, QString(TORAVERSION));
        }


        if (toConfigurationNewSingle::Instance().option(ToConfiguration::Main::FirstInstall).toString().isEmpty())
            toConfigurationNewSingle::Instance().setOption(ToConfiguration::Main::FirstInstall, QDateTime::currentDateTime().toString());

        toQValue::setNumberFormat(
            toConfigurationNewSingle::Instance().option(ToConfiguration::Database::NumberFormatInt).toInt()
            , toConfigurationNewSingle::Instance().option(ToConfiguration::Database::NumberDecimalsInt).toInt()
        );

        qRegisterMetaType<toQColumnDescriptionList>("toQColumnDescriptionList&");
        qRegisterMetaType<ValuesList>("ValuesList&");
        qRegisterMetaType<toConnection::exception>("toConnection::exception");
        qRegisterMetaType<toDictionary>("toDictionary");

        // Rows left on disk by TOras that ended without closing their
        // results; off the UI thread, as it may wait for another TOra
        QThread *sweep = QThread::create([]
        {
            const QStringList left = toResultStore::cleanUp();
            for (const QString &line : left)
                toLog::instance().append(QStringLiteral("Result files: %1").arg(line));
        });
        QObject::connect(sweep, &QThread::finished, sweep, &QObject::deleteLater);
        sweep->start();

        toMain *mainWindow = new toMain;
        if (!movedPasswords.isEmpty())
            QTimer::singleShot(0, mainWindow, [mainWindow, movedPasswords]()
            {
                QMessageBox::information(mainWindow, qApp->translate("main", "Saved passwords"), movedPasswords);
            });

        // "tora --smoke-test": the program goes through itself against a
        // database, with the login from the environment (see tosmoketest.h)
        if (smokeTest)
        {
            toSmokeTest *smoke = new toSmokeTest(mainWindow);
            QTimer::singleShot(1500, smoke, &toSmokeTest::runGuarded);
        }

        // --check-actions lists menu and toolbar actions and exits with 1 for
        // missing or duplicate assistant identifiers.
        if (checkActions)
        {
            qApp->processEvents();
            const QList<toAssistantGui::Found> actions = toAssistantGui::actions(mainWindow, nullptr);
            QStringList unnamed, duplicates;
            int count = 0;
            toAssistantGui::check(mainWindow, unnamed, duplicates, count);
            for (const toAssistantGui::Found &found : actions)
                printf("%s\t%s > %s\n", qPrintable(found.described.id), qPrintable(found.described.path), qPrintable(found.described.text));
            for (const QString &each : std::as_const(unnamed))
                printf("NO NAME: %s\n", qPrintable(each));
            for (const QString &each : std::as_const(duplicates))
                printf("NAME USED TWICE: %s\n", qPrintable(each));
            printf("%d actions of menus and toolbars, %d without a name, %d names used twice\n", count, int(unnamed.size()), int(duplicates.size()));
            fflush(stdout);
            // without the tidying up of a program that was never used
            std::_Exit(unnamed.isEmpty() && duplicates.isEmpty() && count > 20 ? 0 : 1);
        }

        int ret = qApp->exec();
        toLook::restartIfAsked();
        return ret;
    }
    catch (QString const& str)
    {
        fprintf(stderr, "Unhandled exception:\n\n%s\n", (const char *) str.toLatin1());
        Utils::toAskUser(NULL, QMessageBox::Critical, qApp->translate("main", "Unhandled exception:"), str, QStringList() << qApp->translate("main", "Exit"));
    }
    catch (std::exception const& exc)
    {
        fprintf(stderr, "Unhandled exception: %s\n\n%s\n", typeid(exc).name(), exc.what());
        Utils::toAskUser(NULL, QMessageBox::Critical, qApp->translate("main", "Unhandled exception: %1").arg(typeid(exc).name()), exc.what(), QStringList() << qApp->translate("main", "Exit"));
    }
    catch (...)
    {
        fprintf(stderr, "Unhandled exception");
        Utils::toAskUser(NULL, QMessageBox::Critical, qApp->translate("main", "Unhandled exception"), "Unknown exception class type", QStringList() << qApp->translate("main", "Exit"));
    }

    return 1;
}
