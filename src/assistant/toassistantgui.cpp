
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
 * as published by the Free Software Foundation;  only version 2 of
 * the License is valid for this program.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program as the file COPYING.txt; if not, please see
 * http://www.gnu.org/licenses/old-licenses/gpl-2.0.txt.
 *
 *      As a special exception, you have permission to link this program
 *      with the Oracle Client libraries and distribute executables, as long
 *      as you follow the requirements of the GNU GPL in regard to all of the
 *      software in the executable aside from Oracle client libraries.
 *
 * All trademarks belong to their respective owners.
 *
 * END_COMMON_COPYRIGHT_HEADER */

#include "core/toxlsxwriter.h"
#include "assistant/toassistantgui.h"

#include "core/tolistviewformatter.h"
#include "core/tolistviewformatterfactory.h"
#include "core/tolistviewformatteridentifier.h"

#include <QtCore/QAbstractItemModel>
#include <QtCore/QFile>
#include <QtCore/QRegularExpression>
#include <QtCore/QSet>
#include <QtGui/QAction>
#include <QtWidgets/QAbstractItemView>
#include <QtWidgets/QMainWindow>
#include <QtWidgets/QMenu>
#include <QtWidgets/QMenuBar>
#include <QtWidgets/QTableView>
#include <QtWidgets/QToolBar>
#include <QtWidgets/QTreeView>

#include <functional>
#include <memory>

namespace
{
    // what an action says, without the "&" of its key and the dots of "more follows"
    QString plain(const QString &text)
    {
        QString result = text;
        // "&&" is an ampersand that shows, "&x" a key
        result.remove(QRegularExpression("\\(&\\w\\)")).replace("&&", QString(QChar(1))).remove('&').replace(QChar(1), '&').remove("...");
        return result.simplified();
    }

    struct Walk
    {
        QList<toAssistantGui::Found> found;
        QSet<QAction*> seen;
        QSet<QString> names;

        void add(QAction *action, const QString &prefix, const QString &path)
        {
            if (!action || action->isSeparator() || seen.contains(action))
                return;
            // a name says something: an action without text and tooltip is a spacer or a widget's own
            const QString says = plain(action->text()).isEmpty() ? plain(action->toolTip()) : plain(action->text());
            if (says.isEmpty())
                return;
            seen.insert(action);
            if (action->objectName().isEmpty() || names.contains(action->objectName()))
            {
                // made from where it stands and what it says; a second of the same gets a number
                const QString base = prefix + "." + toAssistantGui::slug(says);
                QString name = base;
                for (int n = 2; names.contains(name); ++n)
                    name = QString("%1_%2").arg(base).arg(n);
                action->setObjectName(name);
            }
            names.insert(action->objectName());
            toAssistantGui::Found each;
            each.action = action;
            each.described.id = action->objectName();
            each.described.path = path;
            each.described.text = plain(action->text());
            each.described.tooltip = plain(action->toolTip()) == each.described.text ? QString() : plain(action->toolTip());
            each.described.shortcut = action->shortcut().toString(QKeySequence::PortableText);
            each.described.enabled = action->isEnabled();
            each.described.checkable = action->isCheckable();
            each.described.checked = action->isChecked();
            found << each;
        }

        void menu(QMenu *menu, const QString &prefix, const QString &path, int depth = 0)
        {
            if (!menu || depth > 6)
                return;
            // a menu fills itself when it is about to show: what it would hold then is wanted
            emit menu->aboutToShow();
            for (QAction *action : menu->actions())
            {
                if (action->menu())
                {
                    const QString title = plain(action->text());
                    this->menu(action->menu(), prefix + "." + toAssistantGui::slug(title), path + " > " + title, depth + 1);
                }
                else
                    add(action, prefix, path);
            }
        }
    };

    // The grid that shows: a table or tree with a model, visible, the largest of them
    QAbstractItemView *gridOf(QWidget *tool)
    {
        QAbstractItemView *best = nullptr;
        int size = 0;
        if (!tool)
            return nullptr;
        for (QAbstractItemView *view : tool->findChildren<QAbstractItemView*>())
        {
            if (!view->isVisible() || !view->model() || view->model()->columnCount() == 0)
                continue;
            if (!qobject_cast<QTableView*>(view) && !qobject_cast<QTreeView*>(view))
                continue;
            const int area = view->width() * view->height();
            if (area > size)
            {
                size = area;
                best = view;
            }
        }
        return best;
    }
}

QString toAssistantGui::slug(const QString &text)
{
    QString result = plain(text).toLower();
    result.replace(QRegularExpression("[^a-z0-9]+"), "_");
    result.remove(QRegularExpression("^_+|_+$"));
    return result.isEmpty() ? QString("action") : result;
}

QList<toAssistantGui::Found> toAssistantGui::actions(QMainWindow *window, QWidget *tool)
{
    Walk walk;
    if (!window)
        return walk.found;
    for (QAction *top : window->menuBar()->actions())
        if (top->menu())
        {
            const QString title = plain(top->text());
            walk.menu(top->menu(), slug(title), title);
        }
    for (QToolBar *bar : window->findChildren<QToolBar*>())
    {
        if (tool && tool->isAncestorOf(bar))
            continue; // with the tool, below
        if (!bar->isVisible() && window->isVisible())
            continue; // of a tool that is not in front, or of a pane that does not show
        const QString title = plain(bar->windowTitle()).isEmpty() ? plain(bar->objectName()) : plain(bar->windowTitle());
        for (QAction *action : bar->actions())
            walk.add(action, title.isEmpty() ? QString("toolbar") : "toolbar." + slug(title),
                     title.isEmpty() ? QString("Toolbar") : QString("Toolbar %1").arg(title));
    }
    if (tool)
    {
        const QString title = plain(tool->metaObject()->className()).remove(QRegularExpression("^to"));
        const QString name = plain(tool->windowTitle()).isEmpty() ? title : plain(tool->windowTitle());
        for (QAction *action : tool->findChildren<QAction*>())
        {
            // An action belongs to the widget it was made for: the menu of a
            // grid to that grid. A tool has many grids, one for each of its
            // tabs; only what shows is listed, and a grid's menu says so.
            const QWidget *owner = nullptr;
            for (QObject *parent = action->parent(); parent && !owner; parent = parent->parent())
                owner = qobject_cast<QWidget*>(parent);
            if (owner && owner != tool && !owner->isVisible())
                continue;
            const bool grid = owner && qobject_cast<const QAbstractItemView*>(owner);
            walk.add(action, "tool." + slug(title), grid ? QString("Tool in front (%1), menu of the grid that shows").arg(name)
                                                         : QString("Tool in front (%1)").arg(name));
        }
    }
    return walk.found;
}

void toAssistantGui::check(QMainWindow *window, QStringList &unnamed, QStringList &duplicates, int &count)
{
    QHash<QString, int> names;
    QSet<QAction*> seen;
    count = 0;
    const std::function<void(QMenu*, const QString&, int)> menu = [&](QMenu *each, const QString &path, int depth)
    {
        if (!each || depth > 6)
            return;
        emit each->aboutToShow();
        for (QAction *action : each->actions())
        {
            if (action->menu())
                menu(action->menu(), path + " > " + plain(action->text()), depth + 1);
            else if (!action->isSeparator() && !plain(action->text()).isEmpty() && !seen.contains(action))
            {
                seen.insert(action);
                ++count;
                if (action->objectName().isEmpty())
                    unnamed << path + " > " + plain(action->text());
                else
                    ++names[action->objectName()];
            }
        }
    };
    for (QAction *top : window->menuBar()->actions())
        menu(top->menu(), plain(top->text()), 0);
    for (QToolBar *bar : window->findChildren<QToolBar*>())
        for (QAction *action : bar->actions())
        {
            const QString says = plain(action->text()).isEmpty() ? plain(action->toolTip()) : plain(action->text());
            if (action->isSeparator() || says.isEmpty() || seen.contains(action))
                continue;
            seen.insert(action);
            ++count;
            if (action->objectName().isEmpty())
                unnamed << QString("Toolbar %1").arg(plain(bar->windowTitle())) + " > " + says;
            else
                ++names[action->objectName()];
        }
    for (auto it = names.constBegin(); it != names.constEnd(); ++it)
        if (it.value() > 1)
            duplicates << it.key();
}

toAssistantContext::Grid toAssistantGui::readGrid(QWidget *tool, int maxRows)
{
    toAssistantContext::Grid grid;
    QAbstractItemView *view = gridOf(tool);
    if (!view)
    {
        grid.problem = "no grid of results shows in the tool in front; run a query in the worksheet first";
        return grid;
    }
    const QAbstractItemModel *model = view->model();
    const int columns = model->columnCount();
    // the first column of TOra's result grids is the number of the row
    int first = 0;
    if (columns > 1 && (model->headerData(0, Qt::Horizontal).toString() == "#" || model->headerData(0, Qt::Horizontal).toString().isEmpty()))
        first = 1;
    for (int column = first; column < columns; ++column)
        grid.columns << model->headerData(column, Qt::Horizontal).toString();
    const int rows = model->rowCount();
    // A tree (a plan, a list by kind) is read with what is under each row,
    // the first cell set in by its depth. A cell is what it shows; a model
    // of query results says with an empty value to edit that the cell is
    // null, whatever word the grid shows for that.
    bool cut = false;
    const std::function<void(const QModelIndex &, int)> read = [&](const QModelIndex &parent, int depth)
    {
        const int count = model->rowCount(parent);
        for (int row = 0; row < count; ++row)
        {
            if (grid.rows.size() >= maxRows)
            {
                cut = true;
                return;
            }
            QStringList values;
            for (int column = first; column < columns; ++column)
            {
                const QModelIndex index = model->index(row, column, parent);
                const QVariant toEdit = model->data(index, Qt::EditRole);
                QString value = toEdit.isValid() && toEdit.toString().isEmpty() ? QString() : model->data(index, Qt::DisplayRole).toString();
                if (column == first && depth > 0)
                    value.prepend(QString(depth * 2, ' '));
                values << value;
            }
            // a row with nothing in it that only holds others (the root of a
            // plan) is not a row of the result
            const QModelIndex self = model->index(row, 0, parent);
            const bool holds = model->hasChildren(self);
            bool blank = true;
            for (const QString &value : std::as_const(values))
                blank = blank && value.trimmed().isEmpty();
            if (!(blank && holds))
                grid.rows << values;
            if (depth < 64 && holds)
                read(self, blank ? depth : depth + 1);
        }
    };
    read(QModelIndex(), 0);
    grid.more = cut || rows > maxRows || model->canFetchMore(QModelIndex());
    grid.loaded = qMax(rows, int(grid.rows.size()));   // a tree has more rows than its top level
    grid.ok = true;
    return grid;
}

QString toAssistantGui::exportGrid(QWidget *tool, const QString &format, const QString &file)
{
    QAbstractItemView *view = gridOf(tool);
    if (!view)
        return "no grid of results shows in the tool in front; run a query in the worksheet first";
    // a real workbook where TOra was built to write one
    if (format == "xlsx")
    {
        toExportSettings whole(toExportSettings::RowsAll, toExportSettings::ColumnsAll, int(toListViewFormatterIdentifier::XLSX_BOOK),
                               false, true, QString(), QString());
        return toXlsxWriter::write(file, whole, view->model());
    }
    const bool csv = format == "csv";
    // TOra's own writers, as its Export does: for CSV with a comma and quotes, with the names of the columns
    toExportSettings settings(toExportSettings::RowsAll, toExportSettings::ColumnsAll,
                              csv ? int(toListViewFormatterIdentifier::CSV) : int(toListViewFormatterIdentifier::XLSX),
                              false, true, ",", "\"");
    QString text;
    try
    {
        std::unique_ptr<toListViewFormatter> formatter(toListViewFormatterFactory::Instance().CreateObject(settings.type));
        text = formatter->getFormattedString(settings, view->model());
    }
    catch (...)
    {
        return "TOra's export failed";
    }
    QFile out(file);
    if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate) || out.write(text.toUtf8()) < 0)
        return "the file could not be written: " + out.errorString();
    return QString();
}
