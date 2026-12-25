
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

#include "core/tolook.h"
#include "core/tooracletns.h"
#include "core/toupdater.h"
#include "widgets/toglobalsetting.h"
#include "core/toglobalconfiguration.h"
#include "core/utils.h"
#include "core/toconfenum.h"
#include "core/toconfiguration.h"
#include "core/toconf.h"
#include "core/tomainwindow.h"
#include "core/tocache.h"
#include "core/toqvalue.h"
#include "core/totool.h"
#include "ts_log/ts_log_utils.h"

#include <QComboBox>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QtCore/QString>
#include <QtCore/QDebug>
#include <QColorDialog>
#include <QFileDialog>
#include <QStyleFactory>

ConnectionColorsDialog::ConnectionColorsDialog(QWidget * parent)
    : QDialog(parent)
{
    setupUi(this);

    const QMap<QString, QVariant> ColorsMap(toConfigurationNewSingle::Instance().option(ToConfiguration::Global::ColorizedConnectionsMap).toMap());
    QMapIterator<QString, QVariant> it(ColorsMap);
    while (it.hasNext())
    {
        it.next();
        newItem(it.key(), it.value().toString());
    }
    treeWidget->hideColumn(2);

    connect(addButton, &QAbstractButton::clicked, this, &ConnectionColorsDialog::addItem);
    connect(deleteButton, &QAbstractButton::clicked, this, &ConnectionColorsDialog::deleteItem);
}

void ConnectionColorsDialog::newItem(const QString & color, const QString & desc)
{
    QTreeWidgetItem * item = new QTreeWidgetItem(treeWidget);
    item->setIcon(0, Utils::connectionColorPixmap(color));
    item->setText(1, desc);
    item->setText(2, color);
    item->setFlags(Qt::ItemIsSelectable | Qt::ItemIsEnabled | Qt::ItemIsEditable);
}

void ConnectionColorsDialog::addItem()
{
    QColor c(QColorDialog::getColor());
    if (!c.isValid())
        return;

    newItem(c.name(), c.name());
}

void ConnectionColorsDialog::deleteItem()
{
    int index = treeWidget->indexOfTopLevelItem(treeWidget->currentItem());
    delete treeWidget->takeTopLevelItem(index);
}

void ConnectionColorsDialog::accept()
{
    // in the type the option has, a map of values: a map of strings was
    // read back as an empty one, and was never written to the settings, so
    // a color added was gone when the dialog opened again (issue #88)
    QMap<QString, QVariant> newMap;
    QTreeWidgetItemIterator it(treeWidget);
    while (*it)
    {
        newMap[(*it)->text(2)] = QVariant((*it)->text(1));
        ++it;
    }
    toConfigurationNewSingle::Instance().setOption(ToConfiguration::Global::ColorizedConnectionsMap, QVariant(newMap));
    QDialog::accept();
}



toGlobalSetting::toGlobalSetting(QWidget *parent, const char *name, toWFlags fl)
    : QWidget(parent, fl)
    , toSettingTab("preferences.html#global")
{
    if (name)
        setObjectName(name);

    setupUi(this);
    // the size is relative to the program's font: "+0 pt", never "0 pt"
    const auto signedSize = [this](int value)
    {
        AssistantFontSizeInt->setPrefix(value < 0 ? QString() : QStringLiteral("+"));
    };
    connect(AssistantFontSizeInt, &QSpinBox::valueChanged, this, signedSize);
    signedSize(AssistantFontSizeInt->value());
    connect(CacheBrowse, &QPushButton::clicked, this, &toGlobalSetting::cacheBrowse);
    connect(SQLBrowse, &QPushButton::clicked, this, &toGlobalSetting::sqlBrowse);
    connect(HelpBrowse, &QPushButton::clicked, this, &toGlobalSetting::helpBrowse);
    connect(HelpBrowse_2, &QPushButton::clicked, this, &toGlobalSetting::sessionBrowse);
    connect(OracleHomeBrowse, &QPushButton::clicked, this, &toGlobalSetting::oracleBrowse);
    connect(TnsAdminBrowse, &QPushButton::clicked, this, [this]()
    {
        const QString folder = TOFileDialog::getExistingDirectory(this, tr("Select the folder with tnsnames.ora"), TnsAdminDirectory->text());
        if (!folder.isEmpty())
            TnsAdminDirectory->setText(folder);
    });
    connect(MySQLHomeBrowse, &QPushButton::clicked, this, &toGlobalSetting::mysqlBrowse);
    connect(PgSQLHomeBrowse, &QPushButton::clicked, this, &toGlobalSetting::pqsqlBrowse);
    connect(GraphvizHomeBrowse, &QPushButton::clicked, this, &toGlobalSetting::graphvizBrowse);
    UpdatesCheckBool->setVisible(toUpdater::Enabled);

    // style (load fields into ComboBox)
    Style->addItems(QStyleFactory::keys());

    // Keep the theme independent of the style and the panel layout.
    Theme = new QComboBox(this);
    Theme->setObjectName("Theme");
    Theme->setProperty(toSettingTab::OwnSetting, true);   // kept by toLook, not an option
    Theme->addItem(tr("Modern"), int(toLook::Theme::Modern));
    Theme->addItem(tr("Classic"), int(toLook::Theme::System));
    Theme->addItem(tr("Flow"), int(toLook::Theme::Flow));
    Theme->setCurrentIndex(Theme->findData(int(toLook::savedTheme())));
    Appearance = new QComboBox(this);
    Appearance->setObjectName("Appearance");
    Appearance->setProperty(toSettingTab::OwnSetting, true);
    Appearance->addItem(tr("System"), int(toLook::Appearance::System));
    Appearance->addItem(tr("Light"), int(toLook::Appearance::Light));
    Appearance->addItem(tr("Dark"), int(toLook::Appearance::Dark));
    Appearance->setCurrentIndex(Appearance->findData(int(toLook::appearance())));
    Appearance->setToolTip(tr("Light or dark for all of TOra: as the system has it, or TOra's own Light or Dark."));
    Theme->setToolTip(tr("Modern: flat toolbars with room around their buttons, thin lines between the panels, "
                         "light or dark as the system is.\nClassic: the look of the style chosen beside it.\n"
                         "Flow: navy or pale blue panels with teal controls and an amber tab marker.\n"
                         "A change of theme shows when TOra is started again."));
    if (QGridLayout *grid = qobject_cast<QGridLayout*>(Style->parentWidget()->layout()))
    {
        int row = 0, column = 0, rows = 1, columns = 1;
        grid->getItemPosition(grid->indexOf(Style), &row, &column, &rows, &columns);
        grid->removeWidget(Style);
        QWidget *both = new QWidget(Style->parentWidget());
        QHBoxLayout *line = new QHBoxLayout(both);
        line->setContentsMargins(0, 0, 0, 0);
        line->addWidget(Theme);
        line->addWidget(Appearance);
        line->addWidget(Style, 1);
        grid->addWidget(both, row, column, rows, columns);
        StyleLabel->setText(tr("Theme and &style"));
        StyleLabel->setToolTip(tr("The theme, and the style of the system's look."));
    }
    // with the Modern theme the style is TOra's to choose where it names one
    const auto styleFollows = [this]()
    {
        Style->setEnabled(Theme->currentData().toInt() != int(toLook::Theme::Modern) || toLook::modernStyle().isEmpty());
    };
    connect(Theme, &QComboBox::currentIndexChanged, this, styleFollows);
    styleFollows();

    // load values from toConfigurationNewSingle into Widgets  (if widget name == Config Option Name)
    toSettingTab::loadSettings(this);

#ifdef Q_OS_WIN
    MysqlHomeDirectory->setEnabled(true);
    MySQLHomeBrowse->setEnabled(true);
    PgsqlHomeDirectory->setEnabled(true);
    PgSQLHomeBrowse->setEnabled(true);
    GraphvizHomeDirectory->setEnabled(true);
    GraphvizHomeBrowse->setEnabled(true);
#endif
    connect(ColorizedConnectionsMap, &QAbstractButton::clicked,
            this, &toGlobalSetting::ColorizedConnectionsConfigure_clicked);

    int samples = toConfigurationNewSingle::Instance().option(ToConfiguration::Global::ChartSamplesInt).toInt();
    if (samples < 0)
    {
        UnlimitedSamples->setChecked(true);
        ChartSamplesInt->setValue(100); // 100 is the default value (max "unlimited" value?)
    }
    UnlimitedSamples->setEnabled(true);

    samples = toConfigurationNewSingle::Instance().option(ToConfiguration::Global::DisplaySamplesInt).toInt();
    if (samples < 0)
    {
        AllSamples->setChecked(true);
        DisplaySamplesInt->setValue(0); // 0 is the default value (max "unlimited" value?)
    }
    AllSamples->setEnabled(true);
}

void toGlobalSetting::sqlBrowse(void)
{
    QString str = Utils::toOpenFilename(CustomSQL->text(), QString(), this);
    if (!str.isEmpty())
        CustomSQL->setText(str);
}

void toGlobalSetting::sessionBrowse(void)
{
    QString str = Utils::toOpenFilename(DefaultSession->text(), QString::fromLatin1("*.tse"), this);
    if (!str.isEmpty())
        DefaultSession->setText(str);
}

void toGlobalSetting::helpBrowse(void)
{
    QString str = Utils::toOpenFilename(HelpDirectory->text(), QString::fromLatin1("toc.htm*"), this);
    if (!str.isEmpty())
        HelpDirectory->setText(str);
}

void toGlobalSetting::cacheBrowse(void)
{
    QString str = Utils::toOpenFilename(CacheDirectory->text(), QString::fromLatin1(".tora_cache"), this);
    if (!str.isEmpty())
        CacheDirectory->setText(str);
}

void toGlobalSetting::oracleBrowse(void)
{
    QString str = TOFileDialog::getExistingDirectory(this, tr("Select ORACLE_HOME"), OracleHomeDirectory->text());
    if (!str.isEmpty())
        OracleHomeDirectory->setText(str);
}

void toGlobalSetting::mysqlBrowse(void)
{
    QString str = TOFileDialog::getExistingDirectory(this, tr("MySQL client installation"), MysqlHomeDirectory->text());
    if (str.isEmpty())
        return;
    QFileInfo mysqllibopt(str + QDir::separator() + "lib" + QDir::separator() + "opt", "libmysql.dll");
    QFileInfo mysqllib(str + QDir::separator() + "lib", "libmysql.dll");
    QFileInfo mysql(str, "libmysql.dll");
    if ( Utils::toLibrary::isValidLibrary(mysqllibopt))
        MysqlHomeDirectory->setText(mysqllibopt.absolutePath());
    else if ( Utils::toLibrary::isValidLibrary(mysqllib))
        MysqlHomeDirectory->setText(mysqllib.absolutePath());
    else if ( Utils::toLibrary::isValidLibrary(mysql))
        MysqlHomeDirectory->setText(mysql.absolutePath());
    else
        TOMessageBox::warning(
            toMainWindow::lookup(),
            QT_TRANSLATE_NOOP("toLibraryErrorA", "Library error"),
            QT_TRANSLATE_NOOP("toLibraryErrorA", QString("Couldn't validate library file: %1").arg("libmysql.dll"))
        );
}

void toGlobalSetting::pqsqlBrowse(void)
{
    QString str = TOFileDialog::getExistingDirectory(this, tr("PgSQL client installation"), PgsqlHomeDirectory->text());
    if (str.isEmpty())
        return;
    QFileInfo libpq(str + QDir::separator() + "lib", "libpq.dll");
    if ( Utils::toLibrary::isValidLibrary(libpq))
        PgsqlHomeDirectory->setText(str);
    else
        TOMessageBox::warning(
            toMainWindow::lookup(),
            QT_TRANSLATE_NOOP("toLibraryErrorB", "Library error"),
            QT_TRANSLATE_NOOP("toLibraryErrorB", QString("Couldn't validate library file: %1").arg(libpq.absoluteFilePath()))
        );
}

#ifdef Q_OS_WIN
#define DOT "dot.exe"
#else
#define DOT "dot"
#endif

void toGlobalSetting::graphvizBrowse(void)
{
    QString defaultGvHome;
#if defined(Q_OS_WIN32)
    defaultGvHome = "C:/Program Files/Graphviz 2.28/bin";
#elif defined(Q_OS_WIN64)
    defaultGvHome = "C:/Program Files(x86)/Graphviz 2.28/bin";
#else
    defaultGvHome = "/usr/bin";
#endif

    QDir gvDir(GraphvizHomeDirectory->text());
    if (GraphvizHomeDirectory->text().isEmpty() || !gvDir.exists() || !gvDir.isReadable())
        gvDir = defaultGvHome;
    QString str = TOFileDialog::getExistingDirectory(this, tr("Graphviz installation"), gvDir.absolutePath());
    if (str.isEmpty())
        return;
    QFileInfo bindot(str + QDir::separator() + "bin", DOT);
    QFileInfo dot(str + QDir::separator(), DOT);
    if ( bindot.isExecutable() && bindot.isFile())
        GraphvizHomeDirectory->setText(bindot.absoluteDir().absolutePath());
    else if ( dot.isExecutable() && dot.isFile())
        GraphvizHomeDirectory->setText(dot.absoluteDir().absolutePath());
    else
        TOMessageBox::warning(
            toMainWindow::lookup(),
            QT_TRANSLATE_NOOP("toLibraryErrorB", "Executable error"),
            QT_TRANSLATE_NOOP("toLibraryErrorB", QString("Couldn't validate executable file: %1").arg(bindot.absoluteFilePath()))
        );
}

void toGlobalSetting::ColorizedConnectionsConfigure_clicked()
{
    ConnectionColorsDialog dia(this);
    dia.exec();
}

void toGlobalSetting::saveSetting(void)
{
    toSettingTab::saveSettings(this);
    // the folder of tnsnames.ora may have changed: for the connections made from now on
    toOracleTns::apply();

    if (UnlimitedSamples->isChecked())
        toConfigurationNewSingle::Instance().setOption(ToConfiguration::Global::ChartSamplesInt, -1);
    else
        toConfigurationNewSingle::Instance().setOption(ToConfiguration::Global::ChartSamplesInt, ChartSamplesInt->value());

    if (AllSamples->isChecked())
        toConfigurationNewSingle::Instance().setOption(ToConfiguration::Global::DisplaySamplesInt, -1);
    else
        toConfigurationNewSingle::Instance().setOption(ToConfiguration::Global::DisplaySamplesInt, DisplaySamplesInt->value());

    toLook::chooseTheme(static_cast<toLook::Theme>(Theme->currentData().toInt()));
    if (toLook::savedTheme() != toLook::theme())
        Utils::toStatusMessage(tr("The theme changes when TOra is started again."), true, false);
    toLook::setAppearance(static_cast<toLook::Appearance>(Appearance->currentData().toInt()));
    Utils::toSetSessionType(Style->currentText());
    toLook::apply();
    if (toMainWindow *window = toMainWindow::lookup())
        window->lookChanged();
}

toToolSetting::toToolSetting(QWidget *parent, const char *name, toWFlags fl)
    : QWidget(parent/*, name, fl*/)
    , toSettingTab("toolsetting.html")
{
    setupUi(this);
    // a check box says whether a tool is on: a highlighted row said it
    // before, which read as "the row I am on" and was switched by any click
    Enabled->setSelectionMode(QAbstractItemView::NoSelection);
    Enabled->setSorting(0);
    QMap<QString, QVariant> tMap = toConfigurationNewSingle::Instance().option(ToConfiguration::Main::ToolsMap).toMap();
    // loop over all registered tool names and check if they are enabled
    for (ToolsRegistrySing::ObjectType::iterator i = ToolsRegistrySing::Instance().begin();
            i != ToolsRegistrySing::Instance().end();
            ++i)
    {
        toTool *pTool = i.value();
        // a tool that is switched off as a whole (Rollback Segments; the
        // PL/SQL Debugger until it is enabled) has no entry to tick here
        if (pTool && pTool->menuItem() && !pTool->switchedOff())
        {
            QString menuName = qApp->translate("toTool", pTool->menuItem());
            DefaultTool->addItem(menuName);
            toTreeWidgetItem *item = new toTreeWidgetItem(Enabled,
                    menuName,
                    pTool->name(),
                    i.key());
            item->setFlags((item->flags() | Qt::ItemIsUserCheckable) & ~Qt::ItemIsSelectable);
            item->setCheckState(0, tMap[i.key()].toBool() ? Qt::Checked : Qt::Unchecked);
        }
    }
    connect(Enabled, &QTreeWidget::itemChanged, this, &toToolSetting::changeEnable);

    // The tool that opens with a connection is saved by its key; the list
    // shows the menu names. (It was looked up by another name, never found,
    // so the list stood on its first entry and Ok saved that one.)
    const QString defKey(toConfigurationNewSingle::Instance().option(ToConfiguration::Main::DefaultTool).toString());
    for (QTreeWidgetItemIterator it(Enabled); (*it); it++)
        if ((*it)->text(2) == defKey)
            Wanted = (*it)->text(0);
    // what the user picks is kept while tools are switched off and on
    connect(DefaultTool, &QComboBox::activated, this, [this]() { Wanted = DefaultTool->currentText(); });
    changeEnable();
}

void toToolSetting::changeEnable(void)
{
    // the list offers the tools that are on; the chosen one stays chosen,
    // and comes back when its tool is switched on again
    DefaultTool->clear();
    int id = 0;
    int sel = 0;
    for (QTreeWidgetItemIterator it(Enabled); (*it); it++)
    {
        if ((*it)->checkState(0) == Qt::Checked)
        {
            DefaultTool->insertItem(id, (*it)->text(0));
            if ((*it)->text(0) == Wanted)
                sel = id;
            id++;
        }
    }
    DefaultTool->setCurrentIndex(sel);
}

void toToolSetting::saveSetting(void)
{
    QMap<QString, QVariant> tMap = toConfigurationNewSingle::Instance().option(ToConfiguration::Main::ToolsMap).toMap();
    for (QTreeWidgetItemIterator it(Enabled); (*it); it++)
    {
        tMap[(*it)->text(2)] = (*it)->checkState(0) == Qt::Checked;
        if (DefaultTool->currentText() == (*it)->text(0))
            toConfigurationNewSingle::Instance().setOption(ToConfiguration::Main::DefaultTool, (*it)->text(2));

    }
    //toSettingTab::saveSettings(this);
    // as a QVariant: setOption() takes no map as such and dropped it without
    // a word, so which tools are on was never saved
    toConfigurationNewSingle::Instance().setOption(ToConfiguration::Main::ToolsMap, QVariant(tMap));
}
