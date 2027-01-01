// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "core/toxlsxwriter.h"
#include "assistant/toassistantgui.h"
#include <QtCore/QSettings>
#include "core/toshellpart.h"
#include "widgets/toresultmodel.h"

#include "core/tolistviewformatter.h"
#include "core/tolistviewformatterfactory.h"
#include "core/tolistviewformatteridentifier.h"

#include <QtCore/QAbstractItemModel>
#include <QtCore/QPointer>
#include <QtCore/QFile>
#include <QtCore/QRegularExpression>
#include <QtCore/QSet>
#include <QtGui/QAction>
#include <QtWidgets/QAbstractItemView>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QAbstractSpinBox>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QLabel>
#include <QtWidgets/QGridLayout>
#include <QtWidgets/QFormLayout>
#include <QtWidgets/QDoubleSpinBox>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QRadioButton>
#include <QtWidgets/QSpinBox>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QHeaderView>
#include <QtWidgets/QTabWidget>
#include <QtWidgets/QMainWindow>
#include <QtWidgets/QMenu>
#include <QtWidgets/QMenuBar>
#include <QtWidgets/QTableView>
#include <QtWidgets/QToolBar>
#include <QtWidgets/QTreeView>

#include <algorithm>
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
            // one that is hidden is not there for the user either (Compile in
            // the Schema Browser of a database that has no such thing)
            if (!action || action->isSeparator() || !action->isVisible() || seen.contains(action))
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
            each.described.path = inApplicationMenu(action) ? QStringLiteral("TOra") : path;
            each.described.text = plain(action->text());
            each.described.tooltip = plain(action->toolTip()) == each.described.text ? QString() : plain(action->toolTip());
            each.described.shortcut = action->shortcut().toString(QKeySequence::PortableText);
            each.described.enabled = action->isEnabled();
            each.described.checkable = action->isCheckable();
            each.described.checked = action->isChecked();
            found << each;
        }

        // macOS moves Preferences, About and Quit to the application's own
        // menu: the user finds them there, whatever menu TOra put them in
        static bool inApplicationMenu(const QAction *action)
        {
#ifdef Q_OS_MACOS
            switch (action->menuRole())
            {
                case QAction::NoRole:
                    return false;
                case QAction::TextHeuristicRole:
                {
                    const QString text = plain(action->text()).toLower();
                    for (const char *word : {"preferences", "config", "options", "setup", "settings", "about", "quit", "exit"})
                        if (text.startsWith(QLatin1String(word)))
                            return true;
                    return false;
                }
                default:
                    return true;
            }
#else
            Q_UNUSED(action);
            return false;
#endif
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

    // A grid is known by its first column that shows (not the row number)
    QString gridName(const QAbstractItemView *view)
    {
        const QAbstractItemModel *model = view->model();
        const QTableView *table = qobject_cast<const QTableView*>(view);
        const QTreeView *tree = qobject_cast<const QTreeView*>(view);
        for (int column = 0; column < model->columnCount(); ++column)
        {
            if ((table && table->isColumnHidden(column)) || (tree && tree->isColumnHidden(column)))
                continue;
            const QString heading = model->headerData(column, Qt::Horizontal).toString().trimmed();
            if (!heading.isEmpty() && heading != "#")
                return heading;
        }
        return QString();
    }

    // The grids that show: tables or trees with a model, visible, the largest first
    QList<QAbstractItemView*> gridsOf(QWidget *tool)
    {
        QList<QAbstractItemView*> grids;
        if (!tool)
            return grids;
        for (QAbstractItemView *view : tool->findChildren<QAbstractItemView*>())
        {
            if (!view->isVisible() || !view->model() || view->model()->columnCount() == 0)
                continue;
            if (!qobject_cast<QTableView*>(view) && !qobject_cast<QTreeView*>(view))
                continue;
            grids << view;
        }
        std::stable_sort(grids.begin(), grids.end(), [](const QAbstractItemView *a, const QAbstractItemView *b)
        {
            return a->width() * a->height() > b->width() * b->height();
        });
        return grids;
    }

    // The grid of that name, or the largest that shows
    QAbstractItemView *gridOf(QWidget *tool, const QString &name = QString())
    {
        const QList<QAbstractItemView*> grids = gridsOf(tool);
        if (name.isEmpty())
            return grids.value(0);
        for (QAbstractItemView *view : grids)
            if (gridName(view).compare(name.trimmed(), Qt::CaseInsensitive) == 0)
                return view;
        return nullptr;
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
    // a menu that belongs to no menu bar and says so: of the row chosen in a tree of the window
    for (QMenu *menu : window->findChildren<QMenu*>())
    {
        const QString title = menu->property("assistantMenu").toString();
        if (!title.isEmpty() && menu->parentWidget() && menu->parentWidget()->isVisible())
            walk.menu(menu, slug(title), title);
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
            // a menu's own action (a toolbar button that opens it: Insert
            // saved) belongs where the menu sits, not to the menu, which
            // shows only while open
            if (const QMenu *menu = qobject_cast<const QMenu*>(owner))
                if (menu->menuAction() == action)
                    owner = menu->parentWidget();
            // a toolbar of the tool may be kept out of sight while another row
            // of buttons stands for it: its actions are the tool's all the same
            if (owner && owner != tool && !owner->isVisible() && !qobject_cast<const QToolBar*>(owner))
                continue;
            const QAbstractItemView *grid = qobject_cast<const QAbstractItemView*>(owner);
            // a tool may show several grids: each is known by its first column
            QString heading;
            if (grid && grid->model() && grid->model()->columnCount() > 0)
                for (int column = 0; column < grid->model()->columnCount() && heading.isEmpty(); ++column)
                {
                    const QString text = grid->model()->headerData(column, Qt::Horizontal).toString().trimmed();
                    if (!text.isEmpty() && text != "#")
                        heading = text;
                }
            walk.add(action, "tool." + slug(title),
                     !grid ? QString("Tool in front (%1)").arg(name)
                     : heading.isEmpty() ? QString("Tool in front (%1), menu of the grid that shows").arg(name)
                     : QString("Tool in front (%1), menu of the grid \"%2...\"").arg(name, heading));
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

toAssistantContext::Grid toAssistantGui::readGrid(QWidget *tool, int maxRows, const QString &name)
{
    toAssistantContext::Grid grid;
    QAbstractItemView *view = gridOf(tool, name);
    QStringList names;
    for (const QAbstractItemView *each : gridsOf(tool))
        names << gridName(each);
    if (!view)
    {
        grid.problem = name.isEmpty() ? QString("no grid of results shows in the tool in front; run a query in the worksheet first")
                       : QString("no grid \"%1\" shows in the tool in front; the grids that show: %2").arg(name, names.join(", "));
        return grid;
    }
    grid.name = gridName(view);
    for (const QAbstractItemView *each : gridsOf(tool))
        if (each != view)
            grid.others << gridName(each);
    const QAbstractItemModel *model = view->model();
    const int columns = model->columnCount();
    // the first column of TOra's result grids is the number of the row
    int first = 0;
    if (columns > 1 && (model->headerData(0, Qt::Horizontal).toString() == "#" || model->headerData(0, Qt::Horizontal).toString().isEmpty()))
        first = 1;
    // the columns the grid shows: some lists keep helpers out of sight
    const QTableView *table = qobject_cast<const QTableView*>(view);
    const QTreeView *tree = qobject_cast<const QTreeView*>(view);
    QList<int> shown;
    for (int column = first; column < columns; ++column)
        if (!(table && table->isColumnHidden(column)) && !(tree && tree->isColumnHidden(column)))
        {
            shown << column;
            grid.columns << model->headerData(column, Qt::Horizontal).toString().trimmed();
        }
    const int rows = model->rowCount();
    // Indent the first cell by tree depth. Use the edit value to identify NULL
    // regardless of its display label.
    bool cut = false;
    const std::function<void(const QModelIndex &, int)> read = [&](const QModelIndex &parent, int depth)
    {
        const int count = model->rowCount(parent);
        for (int row = 0; row < count; ++row)
        {
            // a row a filter of the tool keeps out of sight is not in what is shown
            if ((table && !parent.isValid() && table->isRowHidden(row)) || (tree && tree->isRowHidden(row, parent)))
                continue;
            if (grid.rows.size() >= maxRows)
            {
                cut = true;
                return;
            }
            QStringList values;
            for (int column : std::as_const(shown))
            {
                const QModelIndex index = model->index(row, column, parent);
                // A large object's edit value is the whole of it, read from
                // the database by whoever asks: not here, in the interface
                // thread, to learn that it is not empty. What it shows was
                // read with its row.
                const QVariant held = model->data(index, Qt::UserRole);
                const toQValue::complexType *object = held.userType() == qMetaTypeId<toQValue::complexType*>()
                                                      ? held.value<toQValue::complexType*>() : nullptr;
                const QVariant toEdit = object && object->isLarge() ? QVariant() : model->data(index, Qt::EditRole);
                QString value = toEdit.isValid() && toEdit.toString().isEmpty() ? QString("") : model->data(index, Qt::DisplayRole).toString();
                // a NULL of the database is given apart from an empty text (a text without content: the null QString)
                if (value.isEmpty() && toEdit.isValid() && (model->inherits("toResultModel") || model->inherits("toTableModelPriv")))
                {
                    const QVariant raw = model->data(index, Qt::ToolTipRole);
                    value = raw.isValid() && !raw.isNull() ? QString("") : QString();
                }
                else if (value.isNull())
                    value = QString("");
                if (column == shown.value(0) && depth > 0)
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
    grid.unread = model->canFetchMore(QModelIndex());
    grid.more = cut || grid.unread;
    grid.loaded = qMax(rows, int(grid.rows.size()));   // a tree has more rows than its top level
    grid.ok = true;
    return grid;
}

QString toAssistantGui::exportGrid(QWidget *tool, const QString &format, const QString &file, QString *notes, QString *partial)
{
    QAbstractItemView *view = gridOf(tool);
    if (!view)
        return "no grid of results shows in the tool in front; run a query in the worksheet first";
    if (!view->model() || gridName(view).isEmpty())
        return "There is no column to export";
    // the writers take rows of a table: of a tree (an execution plan) they
    // would write headings and little else
    if (!qobject_cast<QTableView*>(view))
    {
        // the page that shows, by the name on its tab
        QString page;
        for (QWidget *above = view; above && page.isEmpty(); above = above->parentWidget())
            if (const QTabWidget *tabs = qobject_cast<QTabWidget*>(above->parentWidget() ? above->parentWidget()->parentWidget() : nullptr))
                if (tabs->indexOf(above) >= 0)
                    page = tabs->tabText(tabs->indexOf(above)).remove('&');
        return QString("%1 no grid of rows but a list or tree (a log, an execution plan), which cannot be exported as rows: nothing was "
                       "written. For the rows of a query bring its Result page to the front (list_controls, set_control); read_results "
                       "gives the lines that show now.")
               .arg(page.isEmpty() ? QString("What shows in the tool in front is") : QString("The page in front, \"%1\", shows").arg(page));
    }
    // The rows the grid holds are the rows written. Where that is not the
    // whole result, the one who asked is told, with the number.
    if (partial)
    {
        const int rows = view->model()->rowCount();
        const toResultModel *result = qobject_cast<toResultModel*>(view->model());
        const QString failure = result ? result->failure() : QString();
        if (!failure.isEmpty())
            *partial = QString("The result in the grid is not whole (%1). The file holds the %2 rows that were read, not the result.")
                       .arg(failure.simplified()).arg(rows);
        else if (view->model()->canFetchMore(QModelIndex()))
            *partial = QString("The grid had read %1 rows of a result that has more, and the file holds only those. "
                               "For all of them the user reads the result to its end first (Export with \"All rows\" in the grid's menu does), "
                               "or you write a query for run_query.").arg(rows);
    }
    // a real workbook where TOra was built to write one
    // what the grid hides (the keys of the Data tab) is left out, as the user's Export does
    QList<int> hidden;
    if (auto *table = qobject_cast<QTableView*>(view))
        for (int column = 1; column < view->model()->columnCount(); column++)
            if (table->isColumnHidden(column))
                hidden.append(column);
    if (format == "xlsx")
    {
        toExportSettings whole(toExportSettings::RowsAll, toExportSettings::ColumnsAll, int(toListViewFormatterIdentifier::XLSX_BOOK),
                               false, true, QString(), QString());
        whole.hiddenColumns = hidden;
        // what was changed to fit a sheet goes to the agent too, which tells the user
        return toXlsxWriter::write(file, whole, view->model(), QString(), notes);
    }
    const bool csv = format == "csv";
    // TOra's own writers, as its Export does: for CSV with a comma and quotes, with the names of the columns
    toExportSettings settings(toExportSettings::RowsAll, toExportSettings::ColumnsAll,
                              csv ? int(toListViewFormatterIdentifier::CSV) : int(toListViewFormatterIdentifier::XLSX),
                              false, true, ",", "\"");
    settings.hiddenColumns = hidden;
    // as the user's own export of CSV: with the mark Excel needs to read the file as UTF-8, unless they switched it off
    settings.byteOrderMark = csv && QSettings().value("Export/CsvByteOrderMark", true).toBool();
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

// ---- The controls that choose what a tool shows

namespace
{
    // Prefer a visible name or object column over a leading type column. Fall
    // back to the first visible data column, skipping row numbers.
    int keyColumn(const QAbstractItemView *view)
    {
        const QAbstractItemModel *model = view->model();
        const QTableView *table = qobject_cast<const QTableView*>(view);
        const QTreeView *tree = qobject_cast<const QTreeView*>(view);
        int first = -1;
        QList<int> named;
        for (int column = 0; column < model->columnCount(); ++column)
        {
            if ((table && table->isColumnHidden(column)) || (tree && tree->isColumnHidden(column)))
                continue;
            const QString heading = model->headerData(column, Qt::Horizontal).toString().trimmed();
            if (column == 0 && model->columnCount() > 1 && (heading == "#" || heading.isEmpty()))
                continue;
            // or a heading that is the object itself ("Table" on PostgreSQL and MySQL)
            static const QStringList objects { "Table", "Index", "View", "Object", "Role", "Account", "Routine", "Parameter", "Setting" };
            if (heading.contains("name", Qt::CaseInsensitive) || objects.contains(heading, Qt::CaseInsensitive))
                named << column;
            if (first < 0)
                first = column;
        }
        // a name only where it tells the rows apart: the sessions of a list
        // share their user name, and are known by their first column (SID);
        // the indexes of a list share their table, and are known by their name
        for (int column : std::as_const(named))
        {
            QSet<QString> seen;
            bool unique = true;
            for (int row = 0; row < model->rowCount() && unique; ++row)
            {
                const QString value = model->data(model->index(row, column), Qt::DisplayRole).toString().trimmed();
                unique = !seen.contains(value);
                seen.insert(value);
            }
            if (unique)
                return column;
        }
        return qMax(0, first);
    }

    QString cell(const QAbstractItemModel *model, int row, int column, const QModelIndex &parent = QModelIndex())
    {
        return model->data(model->index(row, column, parent), Qt::DisplayRole).toString().trimmed();
    }

    // The row of a list whose key says this, among its rows and (in a tree)
    // those under them: a branch that is read when it is opened is read
    QModelIndex rowSaying(QAbstractItemModel *model, int column, const QString &value, const QModelIndex &parent, int depth,
                          Qt::CaseSensitivity how)
    {
        for (int row = 0; row < model->rowCount(parent); ++row)
            if (cell(model, row, column, parent).compare(value, how) == 0
                || (column != 0 && cell(model, row, 0, parent).compare(value, how) == 0)
                // a key that repeats is shown with the column after it (see list_controls)
                || (column + 1 < model->columnCount(parent)
                    && (cell(model, row, column, parent) + " | " + cell(model, row, column + 1, parent)).compare(value, how) == 0))
                return model->index(row, column, parent);
        if (depth < 3)
            for (int row = 0; row < model->rowCount(parent); ++row)
            {
                const QModelIndex under = model->index(row, 0, parent);
                if (model->hasChildren(under))
                {
                    if (model->canFetchMore(under))
                        model->fetchMore(under);
                    const QModelIndex found = rowSaying(model, column, value, under, depth + 1, how);
                    if (found.isValid())
                        return found;
                }
            }
        return QModelIndex();
    }

    struct ControlFound
    {
        toAssistantContext::Control described;
        QWidget *widget = nullptr;
    };

    // The label that names a box in a form: the one whose buddy it is, else
    // the one just before it in its row
    QString formLabel(QWidget *tool, QWidget *widget)
    {
        for (QLabel *label : tool->findChildren<QLabel*>())
            if (label->buddy() == widget && !label->text().isEmpty())
                return plain(label->text());
        QWidget *parent = widget->parentWidget();
        if (!parent || !parent->layout())
            return QString();
        if (QFormLayout *form = qobject_cast<QFormLayout*>(parent->layout()))
            if (QLabel *label = qobject_cast<QLabel*>(form->labelForField(widget)))
                return plain(label->text());
        if (QGridLayout *grid = qobject_cast<QGridLayout*>(parent->layout()))
        {
            const int at = grid->indexOf(widget);
            if (at < 0)
                return QString();
            int row, column, rows, columns;
            grid->getItemPosition(at, &row, &column, &rows, &columns);
            for (int left = column - 1; left >= 0; --left)
                if (QLayoutItem *item = grid->itemAtPosition(row, left))
                {
                    if (QLabel *label = qobject_cast<QLabel*>(item->widget()); label && !label->text().isEmpty())
                        return plain(label->text());
                    break;
                }
        }
        return QString();
    }

    // buttons: a dialog's own buttons (OK, Apply, Cancel) are controls too
    QList<ControlFound> findControls(QWidget *tool, int maxRows, bool buttons = false)
    {
        QList<ControlFound> found;
        if (!tool)
            return found;
        QSet<QString> ids;
        // its own name where it has one that is its own; else from what it is
        const auto idOf = [&ids](QWidget *widget, const QString &kind, const QString &label)
        {
            QString base = widget->objectName();
            // a note in parentheses at the end ("TABLE name (cached)") comes and
            // goes with the state of the list: it is no part of the id
            QString named = label;
            named.remove(QRegularExpression("\\s*\\([^)]*\\)\\s*$"));
            if (base.isEmpty() || base.startsWith("qt_") || ids.contains(base))
                base = toAssistantGui::slug(kind) + "." + toAssistantGui::slug(named.isEmpty() ? kind : named.left(40));
            QString id = base;
            for (int n = 2; ids.contains(id); ++n)
                id = QString("%1_%2").arg(base).arg(n);
            ids.insert(id);
            return id;
        };
        for (QWidget *widget : tool->findChildren<QWidget*>())
        {
            // (the tool's own schema list is kept out of sight, the main
            // toolbar's box standing for it: it is still the tool's control)
            // (and a control that something else on screen stands for, as it says itself)
            const bool stoodFor = widget->property("assistantShown").toBool() && tool->isVisible();
            if (!widget->isVisible() && !stoodFor && !(widget->inherits("toResultSchema") && tool->isVisible()))
                continue;
            // what is the user's alone to answer is no control of the agent's
            bool gate = false;
            for (QWidget *up = widget; up && up != tool && !gate; up = up->parentWidget())
                gate = up->property("assistantGate").toBool();
            if (gate)
                continue;
            ControlFound each;
            each.widget = widget;
            // (a toolbar switches a widget it keeps out of sight off as well:
            // the schema list still takes a choice, as the main toolbar's box gives it)
            each.described.enabled = widget->isEnabled() || (!widget->isVisible() && (stoodFor || widget->inherits("toResultSchema")));
            if (QComboBox *box = qobject_cast<QComboBox*>(widget))
            {
                if (box->count() == 0)
                    continue;
                each.described.kind = "drop-down";
                each.described.label = plain(box->toolTip());
                for (int i = 0; i < box->count(); ++i)
                    each.described.options << plain(box->itemText(i));
                each.described.current = plain(box->currentText());
            }
            else if (QTabWidget *tabs = qobject_cast<QTabWidget*>(widget))
            {
                if (tabs->count() < 2)
                    continue;
                each.described.kind = "tabs";
                each.described.label = plain(tabs->toolTip());
                for (int i = 0; i < tabs->count(); ++i)
                    if (tabs->isTabVisible(i))
                        each.described.options << plain(tabs->tabText(i));
                each.described.current = plain(tabs->tabText(tabs->currentIndex()));
            }
            else if (QAbstractItemView *view = qobject_cast<QAbstractItemView*>(widget))
            {
                // what the list shows starts at its root: a tree may show one branch of its model
                const QModelIndex root = view->rootIndex();
                if (qobject_cast<QHeaderView*>(view) || !view->model() || view->model()->columnCount(root) == 0
                    || view->model()->rowCount(root) == 0)
                    continue;
                const QAbstractItemModel *model = view->model();
                const int column = keyColumn(view);
                each.described.kind = "list";
                each.described.label = model->headerData(column, Qt::Horizontal).toString().trimmed();
                const int rows = model->rowCount(root);
                // a key that repeats (root on two hosts) with the column after
                // it: "root | localhost", which set_control takes as well
                QSet<QString> keys;
                bool repeats = false;
                for (int row = 0; row < rows && !repeats; ++row)
                {
                    const QString key = cell(model, row, column, root);
                    repeats = keys.contains(key);
                    keys.insert(key);
                }
                repeats = repeats && column + 1 < model->columnCount(root);
                if (repeats)
                    each.described.label += " | " + model->headerData(column + 1, Qt::Horizontal).toString().trimmed();
                const auto keyOf = [&](int row, const QModelIndex &parent)
                {
                    return repeats ? cell(model, row, column, parent) + " | " + cell(model, row, column + 1, parent)
                                   : cell(model, row, column, parent);
                };
                for (int row = 0; row < rows && row < maxRows; ++row)
                    each.described.options << keyOf(row, root);
                each.described.more = rows > maxRows || model->canFetchMore(root);
                // a model behind a view that shows it otherwise (as text) says nothing here
                bool said = false;
                for (const QString &option : std::as_const(each.described.options))
                    said = said || !option.isEmpty();
                if (!said)
                    continue;
                if (view->currentIndex().isValid())
                    each.described.current = keyOf(view->currentIndex().row(), view->currentIndex().parent());
            }
            else if (QLineEdit *line = qobject_cast<QLineEdit*>(widget))
            {
                // a box of its own, not the inside of a drop-down, a number
                // box or a cell being edited; never one that hides what is typed
                QWidget *holder = line->parentWidget();
                if (line->echoMode() != QLineEdit::Normal || line->isReadOnly() || qobject_cast<QComboBox*>(holder)
                    || qobject_cast<QAbstractSpinBox*>(holder) || (holder && qobject_cast<QAbstractItemView*>(holder->parentWidget())))
                    continue;
                each.described.kind = "text box";
                each.described.label = plain(line->toolTip().isEmpty() ? line->placeholderText() : line->toolTip());
                each.described.current = line->text();
            }
            else if (QCheckBox *check = qobject_cast<QCheckBox*>(widget))
            {
                each.described.kind = "check box";
                each.described.label = plain(check->text().isEmpty() ? check->toolTip() : check->text());
                each.described.options = QStringList { "on", "off" };
                each.described.current = check->isChecked() ? "on" : "off";
            }
            else if (QRadioButton *radio = qobject_cast<QRadioButton*>(widget))
            {
                each.described.kind = "option button";
                each.described.label = plain(radio->text().isEmpty() ? radio->toolTip() : radio->text());
                each.described.options = QStringList { "on" };
                each.described.current = radio->isChecked() ? "on" : "off";
            }
            else if (QAbstractSpinBox *number = qobject_cast<QAbstractSpinBox*>(widget))
            {
                if (number->isReadOnly())
                    continue;
                each.described.kind = "number box";
                each.described.label = plain(number->toolTip());
                each.described.current = number->text();
            }
            else if (QPushButton *button = buttons ? qobject_cast<QPushButton*>(widget) : nullptr)
            {
                if (button->text().isEmpty())
                    continue;
                each.described.kind = "button";
                each.described.label = plain(button->text());
                each.described.options = QStringList { "press" };
            }
            else
                continue;
            // a box with a label before it is known by that label, as the
            // user reads it, not by its hint
            if (each.described.kind != "check box" && each.described.kind != "option button" && each.described.kind != "button"
                && !qobject_cast<QAbstractItemView*>(widget))
                if (const QString named = formLabel(tool, widget); !named.isEmpty())
                    each.described.label = named;
            // a list is known by its grid (its first column), not by the
            // column that keys it, which follows the rows it shows
            QAbstractItemView *list = qobject_cast<QAbstractItemView*>(widget);
            each.described.id = idOf(widget, each.described.kind,
                                     list ? gridName(list)
                                     : each.described.label.isEmpty() && !each.described.options.isEmpty() ? each.described.options.first()
                                                                                                          : each.described.label);
            found << each;
        }
        return found;
    }
}

QList<toAssistantContext::Control> toAssistantGui::controls(QWidget *tool, int maxRows, const QObject *window, bool buttons)
{
    QList<toAssistantContext::Control> result;
    for (const toShellPart *part : toShellPart::of(window))
    {
        if (part->kind == toShellPart::Panel)
            continue;
        toAssistantContext::Control each;
        each.id = part->id;
        each.label = part->label;
        each.kind = part->kind == toShellPart::Choice ? "pages" : part->kind == toShellPart::Toggle ? "switch" : "list";
        if (part->kind == toShellPart::Toggle)
            each.options = QStringList { "on", "off" };
        else if (part->options)
        {
            // the limit is for rows of a list: the few pages of a choice are all told.
            // One more than asked for tells that there are more
            const bool rows = part->kind != toShellPart::Choice;
            each.options = part->options(rows ? maxRows + 1 : 1000);
            each.more = rows && each.options.size() > maxRows;
            if (each.more)
                each.options.removeLast();
        }
        if (part->current)
            each.current = part->current();
        each.enabled = bool(part->choose);
        result << each;
    }
    for (const ControlFound &each : findControls(tool, maxRows, buttons))
        result << each.described;
    return result;
}

QString toAssistantGui::setControl(QWidget *tool, const QString &id, const QString &value, const QObject *window, bool buttons,
                                   const std::function<bool(const toAssistantContext::Control &, const QString &)> &agrees)
{
    for (const toShellPart *part : toShellPart::of(window))
        if (part->id == id && part->kind != toShellPart::Panel)
            return part->choose ? part->choose(value.trimmed()) : QString("\"%1\" cannot be set").arg(id);
    if (!tool)
        return "no tool is open in TOra";
    QWidget *widget = nullptr;
    toAssistantContext::Control control;
    for (const ControlFound &each : findControls(tool, 50, buttons))
        if (each.described.id == id)
        {
            widget = each.widget;
            control = each.described;
        }
    if (!widget)
        return QString("there is no control \"%1\" in the tool in front now; they change with the tool and what it shows: call list_controls").arg(id);
    if (!control.enabled)
        return QString("\"%1\" is disabled now").arg(id);
    // The fields of the single record view are the row itself: what is typed
    // there is an UPDATE that goes out when the row is left. A row is
    // changed through edit_grid_row, which asks where it is the user's to decide.
    for (const QWidget *above = widget->parentWidget(); above; above = above->parentWidget())
        if (above->inherits("toResultDataSingle"))
            return QString("not done: \"%1\" belongs to the row shown in the single record view, and setting it changes that row in the table. "
                           "Use edit_grid_row, which asks the user where that is theirs to decide").arg(id);
    // what the assistant may do is the user's to widen, never the assistant's
    static const QStringList ownPermissions { "AssistantWebBool", "AssistantShellBool", "AssistantProviderBool" };
    if (ownPermissions.contains(widget->objectName()))
        return QString("not done: \"%1\" widens what the assistant may do; only the user sets it").arg(id);
    const QString wanted = value.trimmed();
    // A window of settings: its pages and tabs only show, and the buttons of
    // the dialog itself save or drop what is set. All else there is a
    // setting, and a setting changes only when the user says so.
    if (agrees && !qobject_cast<QTabWidget*>(widget) && !qobject_cast<QAbstractItemView*>(widget)
            && !(qobject_cast<QPushButton*>(widget) && widget->parentWidget() == tool))
    {
        const QPointer<QWidget> there(widget);
        if (!agrees(control, wanted))
            return QString("not done: the user did not agree to \"%1\" being changed. Leave it as it is unless they ask for the change").arg(id);
        if (!there)
            return "not done: the window was closed meanwhile";
    }

    if (QComboBox *box = qobject_cast<QComboBox*>(widget))
    {
        for (int i = 0; i < box->count(); ++i)
            if (plain(box->itemText(i)).compare(wanted, Qt::CaseInsensitive) == 0)
            {
                // as a choice of the user: a click says both, and tools listen
                // to one or the other (the Unit Tester to textActivated)
                box->setCurrentIndex(i);
                emit box->activated(i);
                emit box->textActivated(box->itemText(i));
                return QString();
            }
        return QString("\"%1\" has no entry \"%2\"; it has: %3").arg(id, wanted, control.options.join(", "));
    }
    if (QTabWidget *tabs = qobject_cast<QTabWidget*>(widget))
    {
        for (int i = 0; i < tabs->count(); ++i)
            if (tabs->isTabVisible(i) && plain(tabs->tabText(i)).compare(wanted, Qt::CaseInsensitive) == 0)
            {
                // greyed for the user: not opened behind their back either
                if (!tabs->isTabEnabled(i))
                    return QString("not done: the tab \"%1\" is switched off%2").arg(plain(tabs->tabText(i)),
                            tabs->tabToolTip(i).isEmpty() ? QString() : QString(" (%1)").arg(plain(tabs->tabToolTip(i))));
                tabs->setCurrentIndex(i);
                return QString();
            }
        return QString("\"%1\" has no tab \"%2\"; it has: %3").arg(id, wanted, control.options.join(", "));
    }
    if (QAbstractItemView *view = qobject_cast<QAbstractItemView*>(widget))
    {
        QAbstractItemModel *model = view->model();
        const int column = keyColumn(view);
        const QModelIndex root = view->rootIndex();
        // written exactly as asked, in all of the list, before a row that differs in capitals
        QModelIndex found = rowSaying(model, column, wanted, root, 0, Qt::CaseSensitive);
        // a list read as it is scrolled: the rows not read yet
        for (int fetched = 0; !found.isValid() && model->canFetchMore(root) && fetched < 50; ++fetched)
        {
            model->fetchMore(root);
            found = rowSaying(model, column, wanted, root, 0, Qt::CaseSensitive);
        }
        if (!found.isValid())
            found = rowSaying(model, column, wanted, root, 0, Qt::CaseInsensitive);
        if (!found.isValid())
            return QString("the list \"%1\" has no row \"%2\" in its column %3").arg(id, wanted, control.label);
        // the branches above it open, as the user would open them
        if (QTreeView *tree = qobject_cast<QTreeView*>(view))
            for (QModelIndex up = found.parent(); up.isValid() && up != root; up = up.parent())
                tree->expand(up);
        // as a click of the user: the tools show the object on "clicked"
        view->setCurrentIndex(found);
        view->scrollTo(found);
        emit view->clicked(found);
        return QString();
    }
    if (QLineEdit *line = qobject_cast<QLineEdit*>(widget))
    {
        // as typed and confirmed: tools listen to one or the other
        line->setText(value);
        emit line->textEdited(value);
        emit line->returnPressed();
        emit line->editingFinished();
        return QString();
    }
    if (QCheckBox *check = qobject_cast<QCheckBox*>(widget))
    {
        const bool on = wanted.compare("on", Qt::CaseInsensitive) == 0;
        if (!on && wanted.compare("off", Qt::CaseInsensitive) != 0)
            return QString("\"%1\" is a check box: on or off").arg(id);
        if (check->isChecked() != on)
            check->click();
        return QString();
    }
    if (QRadioButton *radio = qobject_cast<QRadioButton*>(widget))
    {
        if (wanted.compare("on", Qt::CaseInsensitive) != 0)
            return QString("\"%1\" is one of several options: it is chosen with \"on\", the others go off by themselves").arg(id);
        if (!radio->isChecked())
            radio->click();
        return QString();
    }
    if (QAbstractSpinBox *number = qobject_cast<QAbstractSpinBox*>(widget))
    {
        // as typed: the box says whether it takes it
        bool ok = false;
        if (QSpinBox *whole = qobject_cast<QSpinBox*>(number))
        {
            const int given = wanted.toInt(&ok);
            if (!ok || given < whole->minimum() || given > whole->maximum())
                return QString("\"%1\" takes a whole number from %2 to %3").arg(id).arg(whole->minimum()).arg(whole->maximum());
            whole->setValue(given);
        }
        else if (QDoubleSpinBox *real = qobject_cast<QDoubleSpinBox*>(number))
        {
            const double given = wanted.toDouble(&ok);
            if (!ok || given < real->minimum() || given > real->maximum())
                return QString("\"%1\" takes a number from %2 to %3").arg(id).arg(real->minimum()).arg(real->maximum());
            real->setValue(given);
        }
        else
            return QString("\"%1\" cannot be set").arg(id);
        emit number->editingFinished();
        return QString();
    }
    if (QPushButton *button = qobject_cast<QPushButton*>(widget))
    {
        if (wanted.compare("press", Qt::CaseInsensitive) != 0)
            return QString("\"%1\" is a button: \"press\"").arg(id);
        // after this call has answered: OK and Cancel end the dialog's own loop
        QMetaObject::invokeMethod(button, &QAbstractButton::click, Qt::QueuedConnection);
        return QString();
    }
    return QString("\"%1\" cannot be set").arg(id);
}
