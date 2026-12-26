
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

#include "docklets/toviewdirectory.h"
#include "core/tofiledialog.h"
#include <QtCore/QFileInfo>
#include <QtCore/QDir>
#include <QtCore/QJsonObject>
#include <QtCore/QJsonArray>
#include "core/toshellpart.h"
#include "core/toicons.h"
#include "tools/toworksheet.h"
#include "core/tomainwindow.h"
#include "core/toconfiguration.h"
#include "core/toglobalevent.h"
#include "core/toeditorconfiguration.h"

#include <QtCore/QRegularExpression>
#include <QtCore/QSettings>
#include <QtWidgets/QFileDialog>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QToolButton>
#include <QtWidgets/QVBoxLayout>
#include "editor/toworksheettext.h"

REGISTER_VIEW("Directory", toViewDirectory);

toViewDirectory::toViewDirectory(QWidget *parent,
                                 toWFlags flags)
    : toDocklet(tr("Directory"), parent, flags)
{
    using namespace ToConfiguration;
    setObjectName("Directory Docklet");
    // what it shows, as text: the folder and the names in it
    toShellPart *said = new toShellPart("files", tr("The folder the Files panel shows"), toShellPart::Panel, this);
    said->read = [this]()
    {
        const QString folder = Model ? Model->rootPath() : QString();
        QJsonArray entries;
        int left = 0, filtered = 0;
        const QStringList kinds = Model ? Model->nameFilters() : QStringList(); // none: every file
        if (!folder.isEmpty())
            for (const QFileInfo &each : QDir(folder).entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot, QDir::DirsFirst | QDir::Name))
            {
                if (!each.isDir() && !kinds.isEmpty() && !QDir::match(kinds, each.fileName()))
                    ++filtered;
                else if (entries.size() >= 500)
                    ++left;
                else
                    entries << (each.isDir() ? each.fileName() + QLatin1Char('/') : each.fileName());
            }
        QJsonObject result { { "folder", folder }, { "entries", entries } };
        if (left)
            result.insert("more_not_shown", left);
        if (filtered)
            result.insert("files_the_filter_hides", filtered);
        return result;
    };

    QWidget *panel = new QWidget(this);
    QVBoxLayout *layout = new QVBoxLayout(panel);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(2);

    // The folder shown, a button to choose another, and the switch between
    // SQL files and all files
    QHBoxLayout *top = new QHBoxLayout();
    top->setContentsMargins(2, 2, 2, 0);
    top->setSpacing(2);
    Path = new QLineEdit(panel);
    Path->setToolTip(tr("The folder shown. Type a path and press Enter to go there."));
    top->addWidget(Path, 1);
    QToolButton *choose = new QToolButton(panel);
    choose->setAutoRaise(true);
    choose->setIcon(toIcons::icon("fileopen"));
    choose->setToolTip(tr("Choose a folder"));
    top->addWidget(choose);
    AllFiles = new QToolButton(panel);
    AllFiles->setAutoRaise(true);
    AllFiles->setCheckable(true);
    AllFiles->setChecked(QSettings().value("Directory/AllFiles", false).toBool());
    AllFiles->setIcon(toIcons::icon("nofilter"));
    AllFiles->setToolTip(tr("Show all files, not only SQL files (the kinds are set in Preferences, Editor, File extensions)"));
    top->addWidget(AllFiles);
    layout->addLayout(top);

    ListView = new QListView(panel);
    layout->addWidget(ListView, 1);
    setFocusProxy(ListView);

    Model = new QFileSystemModel(this);
    // Folders whatever their name; no "." (it is the folder shown)
    Model->setFilter(QDir::AllDirs | QDir::Files | QDir::NoDot);
    Model->setNameFilterDisables(false); // files of other kinds are left out, not grayed
    applyFileFilter();
    ListView->setModel(Model);

    connect(Path, &QLineEdit::returnPressed, this, [this]()
    {
        const QFileInfo typed(QDir::fromNativeSeparators(Path->text().trimmed()));
        if (typed.isDir())
            findRoot(typed);
        else
            Path->setText(QDir::toNativeSeparators(Model->rootPath())); // no such folder: back to the one shown
    });
    connect(choose, &QToolButton::clicked, this, [this]()
    {
        const QString dir = TOFileDialog::getExistingDirectory(this, tr("Choose a folder"), Model->rootPath());
        if (!dir.isEmpty())
            findRoot(QFileInfo(dir));
    });
    connect(AllFiles, &QToolButton::toggled, this, [this](bool all)
    {
        QSettings().setValue("Directory/AllFiles", all);
        applyFileFilter();
    });

    connect(ListView,
            &QAbstractItemView::activated,
            this,
            &toViewDirectory::handleActivated);

    connect(&toGlobalEventSingle::Instance(),
            &toGlobalEvent::s_toolWidgetAdded,
            this,
            &toViewDirectory::handleToolAdded);

    setWidget(panel);

    // default to the default file in worksheet editor if specified
    QString autoload = toConfigurationNewSingle::Instance().option(Worksheet::AutoLoad).toString();
    if (!autoload.isEmpty())
        showFile(autoload);
    else
    {
        // no folder used yet, or one that is gone: the user's own, not the top of the file system
        const QString last = toConfigurationNewSingle::Instance().option(ToConfiguration::Main::LastDir).toString();
        findRoot(QFileInfo(!last.isEmpty() && QFileInfo(last).isDir() ? last : QDir::homePath()));
    }
}


QIcon toViewDirectory::icon() const
{
    return toIcons::icon("directory");
}


QString toViewDirectory::name() const
{
    return tr("Directory");
}


void toViewDirectory::applyFileFilter()
{
    QStringList patterns;
    if (!AllFiles->isChecked())
    {
        // "SQL (*.sql *.pkb), Text (*.txt), All (*)": the patterns but "*"
        static const QRegularExpression pattern(QStringLiteral("\\*\\.[^\\s,()]+"));
        const QString kinds = toConfigurationNewSingle::Instance().option(ToConfiguration::Editor::Extensions).toString();
        for (QRegularExpressionMatchIterator it = pattern.globalMatch(kinds); it.hasNext(); )
            patterns << it.next().captured();
        // TOra's own file of a specification and its body, which the PL/SQL Editor saves
        patterns << QStringLiteral("*.pls");
        patterns.removeDuplicates();
    }
    Model->setNameFilters(patterns); // none: every file
}

void toViewDirectory::findRoot(QFileInfo dir)
{
    if (!dir.isDir())
        dir = QFileInfo(dir.absoluteDir().absolutePath());
    // ".." of a folder is its parent
    dir = QFileInfo(QDir::cleanPath(dir.absoluteFilePath()));

    QPersistentModelIndex parent = Model->setRootPath(dir.absoluteFilePath());
    ListView->setRootIndex(parent);
    //ListView->setCurrentIndex(parent);
    // TODO this causes
    // "QPersistentModelIndex::~QPersistentModelIndex: "persistent model indexes corrupted"
    // Model->refresh(parent);

    toConfigurationNewSingle::Instance().setOption(ToConfiguration::Main::LastDir, dir.absoluteFilePath());
    Path->setText(QDir::toNativeSeparators(dir.absoluteFilePath()));
    Path->setCursorPosition(0);
    emit rootChanged(dir.absoluteFilePath());
}

bool toViewDirectory::allFiles() const
{
    return AllFiles->isChecked();
}

void toViewDirectory::setAllFiles(bool all)
{
    AllFiles->setChecked(all);
}


void toViewDirectory::handleActivated(const QModelIndex &index)
{
    if (!index.isValid())
        return;

    QFileInfo info = Model->fileInfo(index);
    if (info.isDir())
        findRoot(info);
    else if (info.isFile())
    {
        toGlobalEventSingle::Instance().editOpenFile(info.absoluteFilePath());
        emit activated();
    }
}


void toViewDirectory::handleToolAdded(toToolWidget *tool)
{
    toWorksheet *sheet = dynamic_cast<toWorksheet *>(tool);
    if (!sheet)
        return;

    // just in case we already connected to this one
    disconnect(sheet->editor(),
               0,
               this,
               0);

    connect(sheet->editor(),
            qOverload<QString>(&toWorksheetText::fileOpened),
            this,
            &toViewDirectory::showFile);

    connect(sheet->editor(),
            &toWorksheetText::fileSaved,
            this,
            &toViewDirectory::showFile);
}


void toViewDirectory::showFile(QString file)
{
    QFileInfo info(file);

    findRoot(info);
    if (!info.exists())
        return;

    QModelIndex index = Model->index(file);
    if (!index.isValid())
        return;

    ListView->selectionModel()->select(QItemSelection(index, index),
                                       QItemSelectionModel::ClearAndSelect);
    ListView->setCurrentIndex(index);
}
