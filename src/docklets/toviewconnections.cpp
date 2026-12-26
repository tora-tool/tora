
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

#include "core/toreturnactivates.h"
#include "docklets/toviewconnections.h"
#include "core/toicons.h"
#include "core/toconnectionmodel.h"
#include "core/toconnection.h"
#include "core/toconnectionregistry.h"
#include "core/tooracleconst.h"
#include "core/utils.h"
#include "core/toglobalevent.h"
#include "core/toconfiguration.h"
#include "core/toglobalconfiguration.h"
#include "core/tosavedpasswords.h"
#include "core/toproviderid.h"
#include "core/toconnectionprovider.h"

#include "core/tofilemenu.h"
#include "core/tolook.h"

#include <QtCore/QCoreApplication>
#include <algorithm>
#include <QtCore/QPointer>

#include <QAbstractItemView>
#include <QApplication>
#include <QHeaderView>
#include <QHelpEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QPainter>
#include <QPushButton>
#include <QSortFilterProxyModel>
#include <QStyledItemDelegate>
#include <QTableView>
#include <QToolTip>
#include <QVBoxLayout>
#include "main/tonewconnection.h"

REGISTER_VIEW("Connection", toViewConnections);

namespace
{
    toConnectionOptions optionsOf(const QAbstractItemModel *source, int row)
    {
        const int id = source->data(source->index(row, 0), Qt::DisplayRole).toInt();
        return toNewConnection::connectionModel()->availableConnections().value(id);
    }

    QString hostAndPort(const toConnectionOptions &opt)
    {
        return opt.port ? opt.host + QLatin1Char(':') + QString::number(opt.port) : opt.host;
    }

    // what a reader of the screen or a tooltip hears: the whole identity,
    // never a password
    QString identityOf(const toConnectionOptions &opt)
    {
        QStringList parts;
        parts << QCoreApplication::translate("toViewConnections", "%1 as %2").arg(opt.database, opt.username);
        if (!opt.host.isEmpty())
            parts << hostAndPort(opt);
        parts << opt.provider;
        if (!opt.schema.isEmpty())
            parts << QCoreApplication::translate("toViewConnections", "schema %1").arg(opt.schema);
        return parts.join(QStringLiteral(", "));
    }

    // The panel's own filter over the saved connections, in their saved
    // order: host, port, database, provider, user name and schema.
    class ConnectionFilter final : public QSortFilterProxyModel
    {
    public:
        using QSortFilterProxyModel::QSortFilterProxyModel;

        void setText(const QString &text)
        {
#if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
            beginFilterChange();
            m_text = text.trimmed();
            endFilterChange(Direction::Rows);
#else
            m_text = text.trimmed();
            invalidateFilter();
#endif
        }

        QVariant data(const QModelIndex &index, int role) const override
        {
            if (role == Qt::ToolTipRole || role == Qt::AccessibleTextRole)
                return identityOf(optionsOf(sourceModel(), mapToSource(index).row()));
            return QSortFilterProxyModel::data(index, role);
        }

    protected:
        bool filterAcceptsRow(int row, const QModelIndex &) const override
        {
            if (m_text.isEmpty())
                return true;
            const toConnectionOptions opt = optionsOf(sourceModel(), row);
            for (const QString &field : { opt.host, opt.port ? QString::number(opt.port) : QString(), opt.database,
                                          opt.provider, opt.username, opt.schema })
                if (field.contains(m_text, Qt::CaseInsensitive))
                    return true;
            return false;
        }

    private:
        QString m_text;
    };

    // Flow's compact row: the database and user first, host and port under
    // them (a long host is shortened, never its port), the provider and any
    // schema; the user's color as a small swatch.
    class ConnectionRow final : public QStyledItemDelegate
    {
    public:
        using QStyledItemDelegate::QStyledItemDelegate;

        // the width the text has in a row of the list
        static int textWidth(int rowWidth) { return rowWidth - 10 - 8 - 16; }

        QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override
        {
            const auto *view = qobject_cast<const QAbstractItemView*>(option.widget);
            const int width = view ? view->viewport()->width() : 240;
            const auto *proxy = static_cast<const QSortFilterProxyModel*>(index.model());
            const QStringList lines = toViewConnections::compactLines(optionsOf(proxy->sourceModel(), proxy->mapToSource(index).row()),
                                                                      option.font, textWidth(width));
            QFont strong = option.font;
            strong.setWeight(QFont::DemiBold);
            return QSize(120, QFontMetrics(strong).height() + (QFontMetrics(option.font).height() + 2) * (lines.size() - 1) + 12);
        }

        void paint(QPainter *painter, const QStyleOptionViewItem &given, const QModelIndex &index) const override
        {
            QStyleOptionViewItem option(given);
            initStyleOption(&option, index);
            option.text.clear();
            const QWidget *widget = option.widget;
            QStyle *style = widget ? widget->style() : QApplication::style();
            style->drawPrimitive(QStyle::PE_PanelItemViewItem, &option, painter, widget);

            const auto *proxy = static_cast<const QSortFilterProxyModel*>(index.model());
            const toConnectionOptions opt = optionsOf(proxy->sourceModel(), proxy->mapToSource(index).row());
            const bool selected = option.state & QStyle::State_Selected;
            const QPalette::ColorGroup group = option.state & QStyle::State_Enabled ? QPalette::Normal : QPalette::Disabled;
            const QColor text = option.palette.color(group, selected ? QPalette::HighlightedText : QPalette::Text);
            QColor muted = text;
            muted.setAlphaF(selected ? 0.85 : 0.62);

            QRect area = option.rect.adjusted(10, 6, -8, -6);
            painter->save();
            const QColor swatch(opt.color);
            if (!opt.color.isEmpty() && swatch.isValid())
            {
                const QFontMetrics fm(option.font);
                const QRect box(area.left(), area.top() + (fm.height() - 8) / 2, 8, 8);
                painter->setRenderHint(QPainter::Antialiasing);
                painter->setPen(Qt::NoPen);
                painter->setBrush(swatch);
                painter->drawRoundedRect(box, 2, 2);
            }
            area.setLeft(area.left() + 16);

            QFont strong = option.font;
            strong.setWeight(QFont::DemiBold);
            const QFontMetrics sfm(strong), fm(option.font);
            const QStringList lines = toViewConnections::compactLines(opt, option.font, area.width());
            painter->setFont(strong);
            painter->setPen(text);
            painter->drawText(QRect(area.left(), area.top(), area.width(), sfm.height()), Qt::AlignLeft | Qt::AlignVCenter, lines.value(0));
            painter->setFont(option.font);
            painter->setPen(muted);
            int top = area.top() + sfm.height() + 2;
            for (int i = 1; i < lines.size(); ++i, top += fm.height() + 2)
                painter->drawText(QRect(area.left(), top, area.width(), fm.height()), Qt::AlignLeft | Qt::AlignVCenter, lines.at(i));
            painter->restore();
        }
    };
}

QStringList toViewConnections::compactLines(const toConnectionOptions &opt, const QFont &font, int width)
{
    QFont strongFont = font;
    strongFont.setWeight(QFont::DemiBold);
    const QFontMetrics strong(strongFont), fm(font);
    const QString who = opt.username.isEmpty() ? opt.database : tr("%1 · %2").arg(opt.database, opt.username);
    QStringList lines { strong.elidedText(opt.name.isEmpty() ? who : opt.name, Qt::ElideRight, width) };
    if (!opt.name.isEmpty())
        lines << fm.elidedText(who, Qt::ElideRight, width);

    // the provider by its short name; the whole one is in the tooltip. A
    // connection may also name its Qt driver (QPSQL, QMYSQL, QODBC); only
    // the text here reads it, the saved-password keys keep toProviderId's.
    const QString driver = opt.provider == QLatin1String("QPSQL") ? QStringLiteral("postgresql")
                           : opt.provider == QLatin1String("QMYSQL") || opt.provider == QLatin1String("QMARIADB") ? QStringLiteral("mysql")
                           : opt.provider == QLatin1String("QODBC") ? QStringLiteral("odbc") : QString();
    const QString id = driver.isEmpty() ? toProviderId::id(opt.provider) : driver;
    const QString provider = id == QLatin1String("oracle") ? tr("Oracle")
                             : id == QLatin1String("oracle-tns") ? tr("Oracle TNS")
                             : id == QLatin1String("mysql") ? tr("MySQL")
                             : id == QLatin1String("postgresql") ? tr("PostgreSQL")
                             : id == QLatin1String("odbc") ? tr("ODBC") : opt.provider;
    const QString tail = opt.schema.isEmpty() ? provider : tr("%1 · schema %2").arg(provider, opt.schema);
    if (opt.host.isEmpty())
    {
        lines << fm.elidedText(tail, Qt::ElideRight, width);
        return lines;
    }

    // the host and port tell two rows apart: whole, on one line with the
    // provider when both fit, else on lines of their own, broken after a
    // dot or a dash; only a host longer than four lines is shortened
    const QString address = opt.port ? opt.host + QLatin1Char(':') + QString::number(opt.port) : opt.host;
    const QString together = tr("%1 · %2").arg(address, tail);
    if (fm.horizontalAdvance(together) <= width)
    {
        lines << together;
        return lines;
    }
    if (fm.horizontalAdvance(address) <= width)
        lines << address;
    else
    {
        QString rest = address;
        for (int line = 0; line < 3 && fm.horizontalAdvance(rest) > width; ++line)
        {
            // the longest start that fits, ended at a dot or a dash where one is
            int cut = 0, at = 0;
            for (int i = 1; i <= rest.size(); ++i)
            {
                if (fm.horizontalAdvance(rest.left(i)) > width)
                    break;
                cut = i;
                if (rest.at(i - 1) == QLatin1Char('.') || rest.at(i - 1) == QLatin1Char('-'))
                    at = i;
            }
            if (at > 0)
                cut = at;
            if (cut == 0)
                break;
            lines << rest.left(cut);
            rest = rest.mid(cut);
        }
        lines << fm.elidedText(rest, Qt::ElideMiddle, width);
    }
    lines << fm.elidedText(tail, Qt::ElideRight, width);
    return lines;
}

toViewConnections::toViewConnections(QWidget *parent,
                                     toWFlags flags)
    : toDocklet(tr("Connections"), parent, flags)
{
    setObjectName("Connections Docklet");

    toNewConnection::connectionModel()->readConfig();
    // not the connection dialog's proxy: its search must not change this list
    auto *filter = new ConnectionFilter(this);
    filter->setSourceModel(toNewConnection::connectionModel());
    Model = filter;

    auto *box = new QWidget(this);
    auto *layout = new QVBoxLayout(box);
    layout->setContentsMargins(4, 4, 4, 0);
    layout->setSpacing(4);

    Filter = new QLineEdit(box);
    Filter->setObjectName("connectionsFilter");
    Filter->setPlaceholderText(tr("Filter connections"));
    Filter->setClearButtonEnabled(true);
    Filter->setAccessibleName(tr("Filter connections"));
    connect(Filter, &QLineEdit::textChanged, this, [this, filter](const QString &text)
    {
        filter->setText(text);
        showEmpty();
    });
    layout->addWidget(Filter);

    TableView = new QTableView(box);
    TableView->setObjectName("connectionsTable");
    TableView->setModel(Model);
    TableView->horizontalHeader()->setStretchLastSection(true);
    TableView->horizontalHeader()->setHighlightSections(false);
    TableView->verticalHeader()->setVisible(false);
    TableView->hideColumn(0);
    TableView->hideColumn(5);
    // the name given to a connection first, then what it reaches and how,
    // the kind of database last
    {
        QHeaderView *header = TableView->horizontalHeader();
        int place = 0;
        for (int column : { 6, 3, 4, 2, 1 })
            header->moveSection(header->visualIndex(column), place++);
    }
    // the name column only while some connection has a name
    const auto named = [this]()
    {
        bool any = false;
        for (int row = 0; row < Model->rowCount() && !any; ++row)
            any = !Model->index(row, 6).data().toString().trimmed().isEmpty();
        TableView->setColumnHidden(6, !any);
    };
    connect(Model, &QAbstractItemModel::modelReset, this, named);
    connect(Model, &QAbstractItemModel::rowsInserted, this, named);
    connect(Model, &QAbstractItemModel::rowsRemoved, this, named);
    connect(Model, &QAbstractItemModel::dataChanged, this, named);
    named();
    TableView->setSelectionBehavior(QAbstractItemView::SelectRows);
    TableView->setSelectionMode(QAbstractItemView::ContiguousSelection);
    TableView->setAlternatingRowColors(true);
    toNewConnection::styleHistory(TableView);
    layout->addWidget(TableView, 1);

    ListView = new QListView(box);
    ListView->setObjectName("connectionsList");
    ListView->setModel(Model);
    ListView->setModelColumn(3);
    ListView->setItemDelegate(new ConnectionRow(ListView));
    ListView->setSelectionMode(QAbstractItemView::SingleSelection);
    ListView->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    // rows are as high as their lines at the panel's width
    ListView->setUniformItemSizes(false);
    ListView->setResizeMode(QListView::Adjust);
    layout->addWidget(ListView, 1);

    // nothing saved yet, or nothing that matches the filter
    Empty = new QWidget(box);
    Empty->setObjectName("connectionsEmpty");
    auto *empty = new QVBoxLayout(Empty);
    empty->setContentsMargins(8, 8, 8, 8);
    EmptyText = new QLabel(Empty);
    EmptyText->setWordWrap(true);
    EmptyButton = new QPushButton(Empty);
    EmptyButton->setObjectName("connectionsEmptyButton");
    empty->addWidget(EmptyText);
    empty->addWidget(EmptyButton, 0, Qt::AlignLeft);
    empty->addStretch(1);
    layout->addWidget(Empty, 1);
    connect(EmptyButton, &QPushButton::clicked, this, [this]()
    {
        if (Model->sourceModel()->rowCount() == 0)
            toFileMenuSingle::Instance().newConnAct->trigger();
        else
            Filter->clear();
    });
    connect(Model, &QAbstractItemModel::modelReset, this, &toViewConnections::showEmpty);
    connect(Model, &QAbstractItemModel::rowsInserted, this, &toViewConnections::showEmpty);
    connect(Model, &QAbstractItemModel::rowsRemoved, this, &toViewConnections::showEmpty);

    for (QAbstractItemView *view : { static_cast<QAbstractItemView*>(TableView), static_cast<QAbstractItemView*>(ListView) })
    {
        connect(view, &QAbstractItemView::activated, this, &toViewConnections::handleActivated);
        new toReturnActivates(view);
    }

    setWidget(box);
    Flow = !(toLook::theme() == toLook::Theme::Flow);
    applyLook();
    showEmpty();
}

void toViewConnections::changeEvent(QEvent *event)
{
    toDocklet::changeEvent(event);
    if (event->type() == QEvent::StyleChange)
        QMetaObject::invokeMethod(this, &toViewConnections::applyLook, Qt::QueuedConnection);
}

// Which of the two views shows the rows; both stand on the same filter and
// connect the same way, the chosen row kept across a change.
void toViewConnections::applyLook()
{
    const bool flow = toLook::theme() == toLook::Theme::Flow;
    if (flow == Flow)
        return;
    Flow = flow;
    QAbstractItemView *from = flow ? static_cast<QAbstractItemView*>(TableView) : ListView;
    QAbstractItemView *to = flow ? static_cast<QAbstractItemView*>(ListView) : TableView;
    const int row = from->currentIndex().isValid() ? from->currentIndex().row() : -1;
    const bool focused = from->hasFocus();
    if (row >= 0)
    {
        const QModelIndex at = Model->index(row, flow ? 3 : 1);
        to->setCurrentIndex(at);
        to->selectionModel()->select(at, QItemSelectionModel::ClearAndSelect
                                         | (flow ? QItemSelectionModel::NoUpdate : QItemSelectionModel::Rows));
    }
    setFocusProxy(to);
    showEmpty();
    if (focused)
        to->setFocus();
}

void toViewConnections::showEmpty()
{
    const bool none = Model->rowCount() == 0;
    const bool nothingSaved = Model->sourceModel()->rowCount() == 0;
    EmptyText->setText(nothingSaved ? tr("No saved connections yet.") : tr("No saved connection matches the filter."));
    EmptyButton->setText(nothingSaved ? tr("New Connection...") : tr("Clear Filter"));
    Empty->setVisible(none);
    TableView->setVisible(!none && !Flow);
    ListView->setVisible(!none && Flow);
}


QIcon toViewConnections::icon() const
{
    return toIcons::icon("connections");
}


QString toViewConnections::name() const
{
    return tr("Connections");
}


namespace
{
    // What a saved connection is opened with: the provider, host and database as toConnection names them
    void target(const toConnectionOptions &opt, QString &provider, QString &host, QString &database)
    {
        database = opt.database;
        host = opt.host;
        provider = opt.provider;
        if (opt.port)
            host += ":" + QString::number(opt.port);
        if (provider == ORACLE_INSTANTCLIENT)
        {
            // the whole connect string: this works without an ORACLE_HOME
            database = "//" + host + "/" + database;
            host = "";
        }
        if (opt.provider.startsWith("Oracle"))
            provider = "Oracle";
        else
        {
            // saved under the name the dialog shows; a provider is opened by its own
            toConnectionProviderRegistry &known = toConnectionProviderRegistrySing::Instance();
            const QList<QString> names = known.providers();
            for (const QString &name : names)
                if (known.get(name).displayName() == opt.provider)
                {
                    provider = name;
                    break;
                }
        }
    }
}

QAbstractItemModel *toViewConnections::rows() const
{
    return Model;
}

toConnection *toViewConnections::openOne(const toConnectionOptions &opt)
{
    QString database, host, provider;
    target(opt, provider, host, database);
    const QList<toConnection*> connections = toConnectionRegistrySing::Instance().connections();
    for (toConnection *conn : connections)
    {
        try
        {
            if (conn->user() == opt.username &&
                    conn->provider() == provider &&
                    conn->host() == host &&
                    conn->database() == database &&
                    (opt.schema.isEmpty() || (conn->defaultSchema() == opt.schema)))
                return conn;
        }
        catch (...) {}
    }
    return nullptr;
}

toConnectionOptions toViewConnections::optionsAt(const QModelIndex &index) const
{
    if (!index.isValid() || index.model() != Model)
        return toConnectionOptions();
    return optionsOf(Model->sourceModel(), Model->mapToSource(index).row());
}


void toViewConnections::handleActivated(const QModelIndex &index)
{
    if (!index.isValid())
        return;

    // the row as this panel lists it, whatever the dialog's search
    const toConnectionOptions opt = optionsAt(index);

    QString database, host, provider;
    target(opt, provider, host, database);

    if (openOne(opt))
    {
        toGlobalEventSingle::Instance().createDefaultTool();
        emit activated();
        return;
    }

    // with the password the keychain holds for it, which answers later (it
    // may ask the user first); without one saved, as before, with none
    QPointer<toViewConnections> self(this);
    const auto connectWith = [self, provider, opt, host, database](const QString &password)
    {
        try
        {
            toConnectionOptions login(provider, host, database, opt.username, password, opt.schema, opt.color, 0, opt.options);
            login.savedAs = toSavedPasswords::key(opt.provider, opt.username, opt.host, opt.port, opt.database);
            toConnection *retCon = new toConnection(login);

            if (retCon)
                retCon->setName(opt.name);
            if (retCon)
                toGlobalEventSingle::Instance().addConnection(retCon, true);
            if (self)
                emit self->activated();
        }
        TOCATCH;
    };
    if (toConfigurationNewSingle::Instance().option(ToConfiguration::Global::SavePasswordBool).toBool() && toSavedPasswords::possible())
        toPasswordStore::instance().read(toSavedPasswords::key(opt.provider, opt.username, opt.host, opt.port, opt.database),
                                         [connectWith](const toPasswordStore::Outcome &read)
        {
            if (!read.ok && !read.missing)
                Utils::toStatusMessage(QCoreApplication::translate("toViewConnections", "The saved password could not be read from the keychain: %1").arg(read.error));
            connectWith(read.ok ? read.password : QString());
        });
    else
        connectWith(QString());
}
