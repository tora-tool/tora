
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

#include <QtCore/QSettings>
#include <QtGui/QScreen>
#include <QtWidgets/QScrollBar>
#include "main/topreferences.h"
#include "core/toproviderid.h"

#include "widgets/toglobalsetting.h"
#include "widgets/todatabasesetting.h"
#include "core/toconfiguration.h"
#include "core/toconnectionprovider.h"
#include "core/tomainwindow.h"
#include "core/utils.h"
#include "core/tolook.h"
#include <QMessageBox>
#include <QPushButton>
#include <QtCore/QString>
#include <QFrame>
#include <QLayout>
#include <QVBoxLayout>
#include <QListWidget>
#include <QScrollArea>
#include <QGroupBox>
#include <QStyle>

#include "main/tosyntaxsetup.h"
#include "widgets/tohelp.h"


void toPreferences::addWidget(QListWidgetItem *item, QWidget *widget)
{
    // a page taller than the screen scrolls: the buttons below stay in reach
    QScrollArea *scroll = new QScrollArea(Parent);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setWidget(widget);
    Parent->layout()->addWidget(scroll);
    // Every page starts at the same place: the same room around it, and a
    // frame around all of a page, repeating its name, taken away.
    if (QLayout *whole = widget->layout())
    {
        whole->setContentsMargins(12, 10, 12, 10);
        QGroupBox *only = nullptr;
        int others = 0;
        for (int i = 0; i < whole->count(); ++i)
            if (QWidget *part = whole->itemAt(i)->widget())
            {
                if (QGroupBox *box = qobject_cast<QGroupBox*>(part); box && !only)
                    only = box;
                else
                    ++others;
            }
        if (only && !others)
        {
            const bool named = only->title().remove('&').compare(item->text().trimmed(), Qt::CaseInsensitive) != 0;
            if (!named)
                only->setTitle(QString());
            only->setFlat(true);
            only->setProperty("wholePage", named ? "named" : "bare");
            // a style sheet reads the property when it dresses the box, which may have been done
            only->style()->unpolish(only);
            only->style()->polish(only);
            if (only->layout())
                only->layout()->setContentsMargins(0, named ? 6 : 0, 0, 0);
        }
    }
    Tabs[item] = widget;
    Scrolls[item] = scroll;
    if (!Shown)
        Shown = scroll;
    else
        scroll->hide();
}

void toPreferences::selectTab(QListWidgetItem *item)
{
    QWidget *tab = Scrolls[item];
    if (tab)
    {
        if (Shown)
            Shown->hide();
        tab->show();
        Shown = tab;
    }
}

void toPreferences::displayPreferences(QWidget *parent)
{
    toPreferences dialog(parent, "Options", true);
    const toLook::Theme chosenBefore = toLook::savedTheme();     // (Apply saves too: taken before the dialog)
    if (!dialog.exec())
        return;
    dialog.saveSetting();
    // a window is built for one theme: another one shows when TOra starts again, now if the user says
    // so. Asked when the choice was made, not at every OK after a "Later".
    if (toLook::savedTheme() == toLook::theme() || toLook::savedTheme() == chosenBefore)
        return;
    QMessageBox ask(QMessageBox::Question, tr("Theme"), tr("The theme changes when TOra is started again."),
                    QMessageBox::NoButton, parent);
    ask.setObjectName("themeRestartQuestion");
    ask.setProperty("assistantGate", true);
    ask.setInformativeText(tr("Restarting closes the open tools and connections; unsaved work is asked about first."));
    QPushButton *now = ask.addButton(tr("Restart Now"), QMessageBox::AcceptRole);
    QPushButton *later = ask.addButton(tr("Later"), QMessageBox::RejectRole);
    ask.setDefaultButton(later);
    ask.setEscapeButton(later);
    ask.exec();
    if (ask.clickedButton() != now)
        return;
    if (toMainWindow *window = toMainWindow::lookup())
    {
        toLook::askRestart(true);
        // (after this function has returned: the window may go at once)
        QMetaObject::invokeMethod(window, [window]() { window->close(); }, Qt::QueuedConnection);
    }
}

void toPreferences::saveSetting(void)
{
    for (std::map<QListWidgetItem *, QWidget *>::iterator i = Tabs.begin(); i != Tabs.end(); i++)
    {
        toSettingTab *tab = dynamic_cast<toSettingTab *>((*i).second);
        if (tab)
            tab->saveSetting();
    }
    toConfigurationNewSingle::Instance().saveAll();
}

toPreferences::toPreferences(QWidget* parent, const char* name, bool modal, toWFlags fl)
    : QDialog(parent)
    , toHelpContext(QString::fromLatin1("preferences.html"))
{

    setupUi(this);
    connect(TabSelection, &QListWidget::currentItemChanged, this, &toPreferences::selectTab);
    connect(HelpButton, &QPushButton::clicked, this, &toPreferences::help);
    connect(PushButton2_2, &QPushButton::clicked, this, &toPreferences::saveSetting);

    try
    {
        toHelp::connectDialog(this);
        Shown = NULL;

//         QVBoxLayout *vbox = new QVBoxLayout;
//         vbox->setSpacing(0);
//         vbox->setContentsMargins(0, 0, 0, 0);
//         setLayout(vbox);

        QListWidgetItem *item;
        item = new QListWidgetItem(tr("Global Settings"), TabSelection);
        addWidget(item, new toGlobalSetting(Parent));

        item = new QListWidgetItem(tr("Editor Settings"), TabSelection);
        addWidget(item, new toSyntaxSetup(Parent));

        item = new QListWidgetItem(tr("Database Settings"), TabSelection);
        addWidget(item, new toDatabaseSetting(Parent));

        QList<QString> providers = toConnectionProviderRegistrySing::Instance().providers();
        for (QString const &provider : std::as_const(providers))
        {
            QWidget *tab = toConnectionProviderRegistrySing::Instance().get(provider).configurationTab(Parent);
            if (tab)
            {
                // a page for people: the database's name, not its driver's key
                const QString id = toProviderId::id(toConnectionProviderRegistrySing::Instance().get(provider).displayName());
                const QString title = id == QLatin1String("mysql") ? tr("MySQL and MariaDB")
                                      : id == QLatin1String("postgresql") ? tr("PostgreSQL")
                                      : id == QLatin1String("odbc") ? tr("ODBC")
                                      : id.startsWith(QLatin1String("oracle")) ? tr("Oracle")
                                      : provider;
                addWidget(new QListWidgetItem(QString::fromLatin1(" ") + title, TabSelection), tab);
            }
        }

        item = new QListWidgetItem(tr("Tools"), TabSelection);
        addWidget(item, new toToolSetting(Parent));

        TabSelection->setCurrentRow(0);

        for (ToolsRegistrySing::ObjectType::iterator i = ToolsRegistrySing::Instance().begin();
                i != ToolsRegistrySing::Instance().end();
                ++i)
        {
            QWidget *tab = i.value()->configurationTab(Parent);
            if (tab)
            {
                QString str(QString::fromLatin1(" "));
                str.append(i.value()->name());
                addWidget(new QListWidgetItem(str, TabSelection), tab);
            }
        }
    }
    TOCATCH;
    fitToPages();
}

// Fit pages and list labels within the screen on first use. Preserve the user's
// size thereafter.
void toPreferences::fitToPages()
{
    const int listWidth = TabSelection->sizeHintForColumn(0) + 2 * TabSelection->frameWidth()
                          + TabSelection->verticalScrollBar()->sizeHint().width() + 8;
    TabSelection->setMinimumWidth(listWidth);
    // the list takes what its longest name needs, the page the rest: also of a window made wider
    splitter->setStretchFactor(0, 0);
    splitter->setStretchFactor(1, 1);
    splitter->setSizes({ listWidth, 100000 });
    QSize need;
    for (const auto &page : Tabs)
        if (page.second)
            need = need.expandedTo(page.second->sizeHint());
    // the pages report less than their own layout needs while hidden: at
    // least the size at which Global Settings shows all of its labels
    QSize wanted = QSize(listWidth + need.width() + 48, need.height() + 96).expandedTo(QSize(1100, 820));
    if (const QScreen *screen = this->screen())
        wanted = wanted.boundedTo(screen->availableGeometry().size() * 0.9);
    resize(wanted.expandedTo(size()));
    const QByteArray kept = QSettings().value("toPreferences/geometry").toByteArray();
    if (!kept.isEmpty())
        restoreGeometry(kept);
    splitter->setSizes({ listWidth, 100000 });
}

void toPreferences::done(int result)
{
    QSettings().setValue("toPreferences/geometry", saveGeometry());
    QDialog::done(result);
}

void toPreferences::help(void)
{
    if (Shown)
        Shown->setFocus();
    toHelp::displayHelp(this);
}
