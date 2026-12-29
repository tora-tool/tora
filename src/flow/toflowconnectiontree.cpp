// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
#include "core/toreturnactivates.h"
#include "flow/toflowconnectiontree.h"
#include "tools/toroutinetest.h"
#include "tools/tobrowser.h"
#include "tools/todescribe.h"
#include "widgets/toconnectionwidget.h"
#include "core/utils.h"
#include "core/toconnectionsubloan.h"
#include "core/toquery.h"
#include "core/toextract.h"
#include "core/toeventquery.h"
#include "core/tosqlliteral.h"
#include "core/toquestion.h"
#include "tools/toobjectmenu.h"
#include <QtWidgets/QApplication>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QSpinBox>
#include "core/toconfiguration.h"
#include "core/todatabaseconfig.h"
#include "tools/toworksheet.h"
#include "tools/toimportdata.h"
#include "editor/toworksheettext.h"
#include "widgets/toworkspace.h"
#include "core/totool.h"
#include "core/toconnectiontraits.h"
#include <QtGui/QClipboard>
#include <QtGui/QPainter>
#include <QtWidgets/QStyledItemDelegate>
#include <QtGui/QGuiApplication>
#include <QtWidgets/QMenu>

#include "flow/toflowicons.h"
#include "core/tolooktokens.h"
#include "core/toconnection.h"
#include "core/toshellpart.h"
#include "core/tocache.h"
#include "core/toconnectionoptions.h"
#include "core/toconnectionregistry.h"
#include "core/tometadataindex.h"
#include "core/tometadataindexer.h"
#include "docklets/toviewconnections.h"

#include <QtCore/QAbstractItemModel>
#include <QtCore/QHash>
#include <QtCore/QMap>
#include <QtCore/QSet>
#include <QtCore/QPersistentModelIndex>
#include <QtCore/QPointer>
#include <QtCore/QTimer>

#include <functional>
#include <QtGui/QAction>
#include <QtGui/QPainter>
#include <QtWidgets/QHeaderView>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QTreeWidget>
#include <QtWidgets/QVBoxLayout>

namespace
{
    struct Kind { const char *type; const char *label; const char *icon; };
    // in the order they are listed; a type that is not here follows, under its own name
    const Kind Kinds[] = {
        { "TABLE", QT_TRANSLATE_NOOP("toFlowConnectionTree", "Tables"), "tables" },
        { "VIEW", QT_TRANSLATE_NOOP("toFlowConnectionTree", "Views"), "view" },
        { "INDEX", QT_TRANSLATE_NOOP("toFlowConnectionTree", "Indexes"), "index" },
        { "PACKAGE", QT_TRANSLATE_NOOP("toFlowConnectionTree", "Packages"), "box" },
        { "PROCEDURE", QT_TRANSLATE_NOOP("toFlowConnectionTree", "Procedures"), "proc" },
        { "FUNCTION", QT_TRANSLATE_NOOP("toFlowConnectionTree", "Functions"), "func" },
        { "TRIGGER", QT_TRANSLATE_NOOP("toFlowConnectionTree", "Triggers"), "trigger" },
        { "TYPE", QT_TRANSLATE_NOOP("toFlowConnectionTree", "Types"), "type" },
        { "SEQUENCE", QT_TRANSLATE_NOOP("toFlowConnectionTree", "Sequences"), "sequence" },
        { "MATERIALIZED VIEW", QT_TRANSLATE_NOOP("toFlowConnectionTree", "Materialized views"), "matview" },
        { "SYNONYM", QT_TRANSLATE_NOOP("toFlowConnectionTree", "Synonyms"), "synonym" },
    };

    // what a row is
    enum Role { What = Qt::UserRole, Key, IconName, Row, SchemaName, TypeText };
    enum { OpenConnection = 1, SavedConnection, KindRow, ObjectRow, NoteRow, ColumnRow };

    // kinds whose objects open to their columns
    bool hasColumns(const QString &type)
    {
        return type == QLatin1String("TABLE") || type == QLatin1String("VIEW") || type == QLatin1String("MATERIALIZED VIEW");
    }

    // The sheet's own branch background takes the style's arrows away: a row
    // that can be opened gets the workspace's chevron
    class Branches : public QTreeWidget
    {
        public:
            using QTreeWidget::QTreeWidget;
        protected:
            void drawBranches(QPainter *painter, const QRect &rect, const QModelIndex &index) const override
            {
                QTreeWidget::drawBranches(painter, rect, index);
                if (!model()->hasChildren(index))
                    return;
                const int extent = 13;
                const QPixmap arrow = toFlowIcons::pixmap(isExpanded(index) ? "down" : "next", toLook::tokens().soft, extent);
                painter->drawPixmap(QRect(rect.right() - indentation() + (indentation() - extent) / 2 + 1,
                                          rect.center().y() - extent / 2, extent, extent), arrow);
            }
    };

    // A column's type follows its name in the room the name leaves: the name is never cut for it
    class Rows : public QStyledItemDelegate
    {
        public:
            using QStyledItemDelegate::QStyledItemDelegate;
            void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
            {
                QStyledItemDelegate::paint(painter, option, index);
                const QString type = index.data(TypeText).toString();
                if (type.isEmpty() || index.column() != 0)
                    return;
                QStyleOptionViewItem o(option);
                initStyleOption(&o, index);
                const int used = o.decorationSize.width() + 14 + o.fontMetrics.horizontalAdvance(o.text) + 14;
                const QRect room = option.rect.adjusted(used, 0, -6, 0);
                if (room.width() < 30)
                    return;
                painter->save();
                painter->setPen(toLook::tokens().soft);
                painter->drawText(room, Qt::AlignRight | Qt::AlignVCenter,
                                  o.fontMetrics.elidedText(type, Qt::ElideRight, room.width()));
                painter->restore();
            }
    };

    // as people write them
    QString shortType(QString type)
    {
        type = type.toLower();
        type.replace(QLatin1String("character varying"), QLatin1String("varchar"));
        type.replace(QLatin1String(" without time zone"), QString());
        type.replace(QLatin1String(" with time zone"), QLatin1String("tz"));
        return type;
    }

    // One way of naming a connection, open or saved: user@database. The place (host and port)
    // is kept beside it and shown only where two rows would read the same without it.
    struct Named
    {
        QString name, place;
    };
    Named named(const QString &user, QString database, QString host, int port)
    {
        Named n;
        // Oracle's //host:port/service
        if (database.startsWith(QLatin1String("//")))
        {
            const int cut = database.lastIndexOf(QLatin1Char('/'));
            if (cut > 1)
            {
                if (host.isEmpty())
                    host = database.mid(2, cut - 2);
                database = database.mid(cut + 1);
            }
        }
        n.name = database.isEmpty() ? user : user + QLatin1Char('@') + database;
        n.place = host;
        if (port > 0 && !host.isEmpty() && !host.contains(QLatin1Char(':')))
            n.place += QLatin1Char(':') + QString::number(port);
        return n;
    }
    // A connection the user named goes by that name alone
    Named named(toConnection *connection)
    {
        if (!connection->name().isEmpty())
            return Named { connection->name(), QString() };
        return named(connection->user(), connection->database(), connection->host(), 0);
    }
    Named named(const toConnectionOptions &saved)
    {
        if (!saved.name.isEmpty())
            return Named { saved.name, QString() };
        return named(saved.username, saved.database, saved.host, saved.port);
    }
    QString shown(const Named &n, const QHash<QString, QSet<QString>> &places)
    {
        return places.value(n.name).size() > 1 && !n.place.isEmpty() ? n.name + QStringLiteral(" · ") + n.place : n.name;
    }

    // What tells one saved connection from every other
    QString keyOf(const toConnectionOptions &saved)
    {
        return QStringLiteral("saved/%1/%2/%3/%4/%5/%6").arg(saved.provider, saved.host).arg(saved.port)
               .arg(saved.database, saved.username, saved.schema);
    }

    // Two sessions may show the same name: a row is known by the connection itself
    QString keyOf(toConnection *connection)
    {
        return QStringLiteral("open/%1").arg(quintptr(connection), 0, 16);
    }
}

toFlowConnectionTree::toFlowConnectionTree(toViewConnections *panel, QAction *browser, QWidget *parent)
    : QWidget(parent)
    , Panel(panel)
    , Browser(browser)
{
    setObjectName("flowConnections");
    QVBoxLayout *down = new QVBoxLayout(this);
    down->setContentsMargins(11, 13, 11, 8);
    down->setSpacing(9);
    Filter = new QLineEdit(this);
    Filter->setObjectName("flowConnectionsFilter");
    Filter->setPlaceholderText(tr("Filter connections and objects"));
    Filter->setClearButtonEnabled(true);
    down->addWidget(Filter);
    Tree = new Branches(this);
    Tree->setObjectName("flowConnectionsTree");
    Tree->setHeaderHidden(true);
    Tree->setColumnCount(2);
    Tree->header()->setStretchLastSection(false);
    Tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    Tree->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    Tree->setIndentation(18);
    Tree->setIconSize(QSize(17, 17));
    Tree->setUniformRowHeights(true);
    Tree->setFrameShape(QFrame::NoFrame);
    Tree->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    Tree->setExpandsOnDoubleClick(false);
    Tree->setItemDelegate(new Rows(Tree));
    down->addWidget(Tree, 1);
    connect(Filter, &QLineEdit::textChanged, this, &toFlowConnectionTree::filter);
    connect(Tree, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem *item, int) { activated(item); });
    new toReturnActivates(Tree);
    Tree->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(Tree, &QWidget::customContextMenuRequested, this, &toFlowConnectionTree::menu);
    // the same menu for the assistant, of the row that is chosen: filled when it is read
    RowMenu = new QMenu(Tree);
    RowMenu->setProperty("assistantMenu", tr("Connections tree, the row chosen"));
    connect(RowMenu, &QMenu::aboutToShow, this, [this]()
    {
        if (RowMenu->isVisible())
            return;
        RowMenu->clear();
        qDeleteAll(RowMenu->findChildren<toObjectMenu*>(QString(), Qt::FindDirectChildrenOnly));
        if (QTreeWidgetItem *item = Tree->currentItem())
            fillMenu(*RowMenu, item);
    });
    toShellPart *rows = new toShellPart("shell.connections", tr("The connections and their objects, each row by its path"), toShellPart::List, this);
    rows->shown = [this]() { return Tree->isVisible(); };
    rows->options = [this](int most) { return paths(most); };
    rows->current = [this]() { return Tree->currentItem() ? pathOf(Tree->currentItem()) : QString(); };
    rows->choose = [this](const QString &path) { return choosePath(path); };
    // the row that offers to list the objects takes one click
    connect(Tree, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem *item, int)
    {
        if (item && item->parent() && item->data(0, What).toInt() == NoteRow && !item->data(0, Row).toBool())
            activated(item);
        // The connection whose row is chosen is the one in front: what is
        // opened next (an editor, a tool) is opened on it. After the click:
        // the rows are read anew when the connection changes.
        QTimer::singleShot(0, this, [this]() { takeChosen(); });
    });
    const auto noted = [this](QTreeWidgetItem *item, bool open)
    {
        // a table opens to its columns, with a filter in effect as well
        if (!Filling && item->data(0, What).toInt() == ObjectRow)
        {
            const QString key = item->data(0, Key).toString();
            (open ? Open : Closed) << key;
            (open ? Closed : Open).remove(key);
            if (open)
                fillColumns(item);
            return;
        }
        if (Filling || !Filter->text().trimmed().isEmpty())
            return;
        if (open && item->data(0, What).toInt() == SavedConnection)
        {
            // nothing under it until it is connected
            QTimer::singleShot(0, this, [this, item = QPointer<QTreeWidget>(Tree), key = item->data(0, Key).toString()]()
            {
                if (!item)
                    return;
                for (int i = 0; i < Tree->topLevelItemCount(); ++i)
                    if (Tree->topLevelItem(i)->data(0, Key).toString() == key)
                    {
                        Filling = true;
                        Tree->topLevelItem(i)->setExpanded(false);
                        Filling = false;
                        activated(Tree->topLevelItem(i));
                        break;
                    }
            });
            return;
        }
        const QString key = item->data(0, Key).toString();
        (open ? Open : Closed) << key;
        (open ? Closed : Open).remove(key);
        // The user opened a connection's row: that asks for its objects
        if (open && item->data(0, What).toInt() == OpenConnection)
        {
            Asked << key;
            QTimer::singleShot(0, this, &toFlowConnectionTree::fill);
        }
    };
    connect(Tree, &QTreeWidget::itemExpanded, this, [noted](QTreeWidgetItem *item) { noted(item, true); });
    connect(Tree, &QTreeWidget::itemCollapsed, this, [noted](QTreeWidgetItem *item) { noted(item, false); });

    // the same rows as the panel, and the connections that are open
    if (Panel && Panel->rows())
    {
        QAbstractItemModel *rows = Panel->rows();
        connect(rows, &QAbstractItemModel::modelReset, this, &toFlowConnectionTree::fill);
        connect(rows, &QAbstractItemModel::rowsInserted, this, &toFlowConnectionTree::fill);
        connect(rows, &QAbstractItemModel::rowsRemoved, this, &toFlowConnectionTree::fill);
        connect(rows, &QAbstractItemModel::layoutChanged, this, &toFlowConnectionTree::fill);
        connect(rows, &QAbstractItemModel::dataChanged, this, &toFlowConnectionTree::fill);
    }
    toConnectionRegistry *open = &toConnectionRegistrySing::Instance();
    connect(open, &QAbstractItemModel::rowsInserted, this, &toFlowConnectionTree::fill, Qt::QueuedConnection);
    connect(open, &QAbstractItemModel::rowsRemoved, this, &toFlowConnectionTree::fill, Qt::QueuedConnection);
    // Another connection in front: the rows are made anew, but not between
    // the two clicks of a double click on the row that brought it there.
    QTimer *front = new QTimer(this);
    front->setSingleShot(true);
    front->setInterval(QApplication::doubleClickInterval() + 50);
    connect(front, &QTimer::timeout, this, [this]()
    {
        fill();
        // the row in front is the front connection's: what + opens next is opened on it
        try
        {
            if (toConnectionRegistrySing::Instance().isEmpty())
                return;
            toConnection *now = &toConnectionRegistrySing::Instance().currentConnection();
            QTreeWidgetItem *at = Tree->currentItem();
            if (at && at->data(0, What).toInt() == SavedConnection)
                return;
            if (at && connectionOf(at) == now)
                return;
            for (int i = 0; i < Tree->topLevelItemCount(); ++i)
                if (Tree->topLevelItem(i)->data(0, What).toInt() == OpenConnection && connectionOf(Tree->topLevelItem(i)) == now)
                {
                    Tree->setCurrentItem(Tree->topLevelItem(i));
                    break;
                }
        }
        catch (...)
        {
        }
    });
    connect(open, qOverload<int>(&toConnectionRegistry::activeConnectionChanged), front, qOverload<>(&QTimer::start));
    restyle();
}

void toFlowConnectionTree::setSchema(const QString &schema, toConnection *connection)
{
    if (schema == Schema && connection == SchemaIn)
        return;
    Schema = schema;
    SchemaIn = connection;
    fill();
}

void toFlowConnectionTree::reload()
{
    // brings an index that is there up to date; it does not make one
    try
    {
        if (!toConnectionRegistrySing::Instance().isEmpty())
        {
            toMetadataIndexer &indexer = toMetadataIndexer::of(toConnectionRegistrySing::Instance().currentConnection());
            if (indexer.index() && !indexer.busy())
                indexer.refresh();
        }
    }
    catch (...)
    {
    }
    fill();
}

void toFlowConnectionTree::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    fill();
}

void toFlowConnectionTree::progressed(int, int, const QString &what)
{
    // the row that says a schema is being read says what of it
    for (QTreeWidgetItemIterator it(Tree); *it; ++it)
        if ((*it)->data(0, What).toInt() == NoteRow && (*it)->data(0, Row).toBool())
            (*it)->setText(0, what);
}

QString toFlowConnectionTree::schemaOf(toConnection *connection) const
{
    if (!Schema.isEmpty() && connection == SchemaIn)
        return Schema;
    const QString own = toMetadataIndexer::of(*connection).ownSchema();
    return own.isEmpty() ? connection->defaultSchema() : own;
}

QString toFlowConnectionTree::schemaOf(const QTreeWidgetItem *object)
{
    return object->data(0, SchemaName).toString();
}

QString toFlowConnectionTree::kindOf(const QTreeWidgetItem *object)
{
    return object->parent()->data(0, Key).toString().section('/', -1);
}

toConnection *toFlowConnectionTree::connectionOf(QTreeWidgetItem *item) const
{
    while (item && item->parent())
        item = item->parent();
    if (!item || item->data(0, What).toInt() != OpenConnection)
        return nullptr;
    // only one that is still open
    const QString key = item->data(0, Key).toString();
    const QList<toConnection*> open = toConnectionRegistrySing::Instance().connections();
    for (toConnection *connection : open)
        if (keyOf(connection) == key)
            return connection;
    return nullptr;
}

void toFlowConnectionTree::read(toConnection *connection, const QString &schema)
{
    try
    {
        toMetadataIndexer &indexer = toMetadataIndexer::of(*connection);
        if (indexer.busy())
            return;
        if (!indexer.index())
            indexer.build();
        else
        {
            QStringList extra = indexer.extraSchemas();
            // the text beside "Schema" is a tool's own choice at times ("All", "(no schema)"):
            // only a name the database has as a user is a schema to read
            toCache &cache = connection->getCache();
            const bool real = cache.userList(toCache::USERS).contains(schema, Qt::CaseInsensitive)
                              || cache.userList(toCache::DATABASES).contains(schema, Qt::CaseInsensitive);
            // such a text an earlier build took for a schema is dropped again
            const QStringList known = cache.userList(toCache::USERS) + cache.userList(toCache::DATABASES);
            {
                QStringList kept;
                for (const QString &one : std::as_const(extra))
                    // a word in brackets is never a schema, whether the list of users has been read or not
                    if (!one.startsWith(QLatin1Char('(')) && (known.isEmpty() || known.contains(one, Qt::CaseInsensitive)))
                        kept << one;
                if (kept != extra)
                {
                    extra = kept;
                    indexer.setExtraSchemas(extra);
                }
            }
            if (real && !extra.contains(schema, Qt::CaseInsensitive)
                    && schema.compare(indexer.ownSchema(), Qt::CaseInsensitive))
            {
                extra << schema;
                indexer.setExtraSchemas(extra);
            }
            indexer.refresh();
        }
    }
    catch (...)
    {
    }
}

void toFlowConnectionTree::fill()
{
    if (Filling)
        return;
    Filling = true;
    const toLookTokens &t = toLook::tokens();
    const QString selected = Tree->currentItem() ? Tree->currentItem()->data(0, Key).toString() : QString();
    Tree->clear();

    toConnection *front = nullptr;
    const QList<toConnection*> open = toConnectionRegistrySing::Instance().connections();
    try
    {
        if (!open.isEmpty())
            front = &toConnectionRegistrySing::Instance().currentConnection();
    }
    catch (...)
    {
    }
    QFont strong = Tree->font();
    strong.setWeight(QFont::DemiBold);
    QHash<QString, QSet<QString>> places;
    for (toConnection *connection : open)
        places[named(connection).name] << named(connection).place;
    if (Panel && Panel->rows())
        for (int i = 0; i < Panel->rows()->rowCount(); ++i)
        {
            const Named n = named(Panel->optionsAt(Panel->rows()->index(i, 0)));
            places[n.name] << n.place;
        }
    for (toConnection *connection : open)
    {
        QTreeWidgetItem *row = new QTreeWidgetItem(Tree);
        const QString name = shown(named(connection), places);
        row->setText(0, name);
        row->setFont(0, strong);
        row->setData(0, What, OpenConnection);
        const QString key = keyOf(connection);
        if (Wanted && connection == front && !Known.contains(key))
        {
            Wanted = false;
            Asked << key;
        }
        Known << key;
        row->setData(0, Key, key);
        row->setIcon(0, toFlowIcons::shown("db", t.live, 17));
        row->setToolTip(0, tr("%1, connected. Schema %2").arg(connection->description(true), schemaOf(connection)));
        if (connection == front)
            row->setForeground(0, t.mint);
        // the one in front is open unless the user closed it; the others when the user opened them
        const bool shown = connection == front ? !Closed.contains(key) : Open.contains(key);
        if (shown)
            fillObjects(row, connection);
        else
        {
            QTreeWidgetItem *note = new QTreeWidgetItem(row);
            note->setData(0, What, NoteRow);
        }
        row->setExpanded(shown);
    }
    if (Panel && Panel->rows())
    {
        QAbstractItemModel *rows = Panel->rows();
        for (int i = 0; i < rows->rowCount(); ++i)
        {
            const QModelIndex index = rows->index(i, 0);
            const toConnectionOptions saved = Panel->optionsAt(index);
            if (toViewConnections::openOne(saved))
                continue;
            QTreeWidgetItem *row = new QTreeWidgetItem(Tree);
            const QStringList lines = toViewConnections::compactLines(saved, Tree->font(), 4000);
            row->setText(0, shown(named(saved), places));
            row->setToolTip(0, lines.join(QLatin1Char('\n')) + QLatin1Char('\n') + tr("Double click to connect"));
            row->setData(0, What, SavedConnection);
            row->setData(0, Key, keyOf(saved));
            row->setIcon(0, toFlowIcons::shown("dbsaved", t.soft, 17));
            // it can be opened like the others: opening it connects
            QTreeWidgetItem *below = new QTreeWidgetItem(row);
            below->setData(0, What, NoteRow);
        }
    }
    if (Tree->topLevelItemCount() == 0)
    {
        QTreeWidgetItem *note = new QTreeWidgetItem(Tree);
        note->setText(0, tr("No connections yet: + above makes one"));
        note->setForeground(0, t.soft);
        note->setData(0, What, NoteRow);
    }
    if (!selected.isEmpty())
        for (QTreeWidgetItemIterator it(Tree); *it; ++it)
            if ((*it)->data(0, Key).toString() == selected)
            {
                Tree->setCurrentItem(*it);
                break;
            }
    Filling = false;
    if (!Filter->text().isEmpty())
        filter(Filter->text());
}

void toFlowConnectionTree::fillObjects(QTreeWidgetItem *row, toConnection *connection)
{
    const toLookTokens &t = toLook::tokens();
    const QString name = keyOf(connection);
    QString schema = schemaOf(connection), why, more;
    bool reading = false;
    QList<toMetadataIndex::Object> objects;
    try
    {
        toMetadataIndexer &indexer = toMetadataIndexer::of(*connection);
        connect(&indexer, &toMetadataIndexer::changed, this, &toFlowConnectionTree::fill, Qt::UniqueConnection);
        connect(&indexer, &toMetadataIndexer::finished, this, &toFlowConnectionTree::fill, Qt::UniqueConnection);
        connect(&indexer, &toMetadataIndexer::progress, this, &toFlowConnectionTree::progressed, Qt::UniqueConnection);
        toMetadataIndex *index = indexer.index();
        if (index && !index->covers(schema) && index->covers(schema.toUpper()))
            schema = schema.toUpper();
        if (index && index->covers(schema))
        {
            objects = index->objects(schema);
            if (objects.isEmpty())
                why = tr("The schema %1 has no objects").arg(schema);
        }
        else if (indexer.busy())
            reading = true;
        // The objects of an open row are read, once, and kept in the local
        // index. Not where the user has said never to build one for this
        // connection: there only their click on the row below does it.
        else if (isVisible() && !indexer.neverAsk() && !Tried.contains(name + QLatin1Char('/') + schema))
        {
            Tried << name + QLatin1Char('/') + schema;
            QPointer<toConnection> target(connection);
            QTimer::singleShot(0, this, [this, target, schema]()
            {
                if (target)
                    read(target, schema);
                fill();
            });
            reading = true;
        }
        else if (!index)
        {
            why = tr("Click to list the objects");
            more = tr("The objects of %1 are listed from a local index: its structure only, no data, kept in a file on this computer. "
                      "There is none yet. A click builds it.").arg(schema);
        }
        else
        {
            why = tr("Click to list the objects");
            more = tr("The local index does not hold the schema %1. A click adds it.").arg(schema);
        }
    }
    catch (...)
    {
        why = tr("The objects of this schema cannot be read now");
    }
    if (reading)
        why = tr("Reading the objects of %1...").arg(schema);
    if (!why.isEmpty())
    {
        QTreeWidgetItem *note = new QTreeWidgetItem(row);
        note->setText(0, why);
        note->setToolTip(0, more.isEmpty() ? why : more);
        note->setForeground(0, t.soft);
        note->setData(0, What, NoteRow);
        note->setData(0, Row, reading);
        return;
    }
    QMap<QString, QTreeWidgetItem*> kinds;
    const auto kind = [&](const QString &type, const QString &label, const QString &icon)
    {
        QTreeWidgetItem *item = new QTreeWidgetItem(row);
        item->setText(0, label);
        item->setIcon(0, toFlowIcons::shown(icon, t.soft, 17));
        item->setData(0, What, KindRow);
        item->setData(0, Key, name + QLatin1Char('/') + type);
        item->setData(0, IconName, icon);
        item->setTextAlignment(1, Qt::AlignRight | Qt::AlignVCenter);
        item->setForeground(1, t.soft);
        kinds.insert(type, item);
        return item;
    };
    for (const Kind &one : Kinds)
        for (const toMetadataIndex::Object &object : std::as_const(objects))
            if (object.type == QLatin1String(one.type))
            {
                kind(object.type, tr(one.label), one.icon);
                break;
            }
    for (const toMetadataIndex::Object &object : std::as_const(objects))
    {
        if (object.type.endsWith(QLatin1String(" BODY")))
            continue;
        QTreeWidgetItem *parent = kinds.value(object.type);
        if (!parent)
            parent = kind(object.type, object.type.left(1) + object.type.mid(1).toLower(), "file");
        QTreeWidgetItem *item = new QTreeWidgetItem(parent);
        item->setText(0, object.name);
        item->setData(0, What, ObjectRow);
        item->setData(0, Key, parent->data(0, Key).toString() + QLatin1Char('/') + object.name);
        item->setData(0, SchemaName, schema);
        item->setIcon(0, toFlowIcons::shown(parent->data(0, IconName).toString(), t.blue, 17));
        if (hasColumns(object.type))
        {
            // the columns are looked up when the row is opened
            item->setChildIndicatorPolicy(QTreeWidgetItem::ShowIndicator);
            if (Open.contains(item->data(0, Key).toString()))
            {
                fillColumns(item);
                item->setExpanded(true);
            }
        }
        if (object.status == QLatin1String("INVALID"))
        {
            item->setForeground(0, t.gold);
            item->setToolTip(0, tr("Invalid"));
        }
        else if (!object.comment.isEmpty())
            item->setToolTip(0, object.comment);
    }
    for (int i = 0; i < row->childCount(); ++i)
    {
        QTreeWidgetItem *item = row->child(i);
        item->setText(1, QString::number(item->childCount()));
        item->setExpanded(Open.contains(item->data(0, Key).toString()));
    }
}

void toFlowConnectionTree::activated(QTreeWidgetItem *item)
{
    if (!item)
        return;
    switch (item->data(0, What).toInt())
    {
        case SavedConnection:
            // the panel opens it, with the saved password, as a double click there does
            // The row is looked up when it is wanted: the panel's list may have been read anew since
            if (Panel && Panel->rows())
            {
                const QString key = item->data(0, Key).toString();
                QAbstractItemModel *rows = Panel->rows();
                for (int i = 0; i < rows->rowCount(); ++i)
                {
                    const QModelIndex index = rows->index(i, 0);
                    if (keyOf(Panel->optionsAt(index)) == key)
                    {
                        // a connection opened here is opened to see its objects
                        Wanted = true;
                        Panel->handleActivated(index);
                        break;
                    }
                }
            }
            break;
        case OpenConnection:
            if (toConnection *connection = connectionOf(item))
            {
                bool front = false;
                try
                {
                    front = connection == &toConnectionRegistrySing::Instance().currentConnection();
                }
                catch (...)
                {
                }
                Q_UNUSED(front);
                // to work on it: its editor. The arrow opens and closes its objects.
                Open << item->data(0, Key).toString();
                editorOn(connection, false);
            }
            break;
        case KindRow:
            item->setExpanded(!item->isExpanded());
            break;
        case ObjectRow:
            if (item->parent())
                browse(connectionOf(item), schemaOf(item), kindOf(item), item->text(0));
            break;
        case ColumnRow:
            break;
        case NoteRow:
            // the user's own act: the index is built, or this schema added to it
            if (toConnection *connection = connectionOf(item))
            {
                read(connection, schemaOf(connection));
                fill();
            }
            break;
    }
}

bool toFlowConnectionTree::connectChosen()
{
    QTreeWidgetItem *item = Tree ? Tree->currentItem() : nullptr;
    if (!item || item->data(0, What).toInt() != SavedConnection)
        return false;
    activated(item);
    return true;
}

toConnection *toFlowConnectionTree::takeChosen()
{
    QTreeWidgetItem *item = Tree ? Tree->currentItem() : nullptr;
    if (!item || item->data(0, What).toInt() == SavedConnection)
        return nullptr;
    toConnection *connection = connectionOf(item);
    if (connection)
        try
        {
            if (connection != &toConnectionRegistrySing::Instance().currentConnection())
                toConnectionRegistrySing::Instance().changeConnection(*connection);
            // The connection's own row: its editor comes to the front, if it
            // has one and a tab of another connection is there. The keyboard
            // stays in the tree.
            toToolWidget *front = toWorkSpaceSingle::Instance().currentTool();
            if (item->data(0, What).toInt() == OpenConnection && !(front && &front->connection() == connection))
                for (toToolWidget *tool : toWorkSpaceSingle::Instance().toolWindowList())
                    if (toWorksheet *sheet = qobject_cast<toWorksheet*>(tool); sheet && &sheet->connection() == connection)
                    {
                        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
                        break;
                    }
        }
        catch (...)
        {
            return nullptr;
        }
    return connection;
}

void toFlowConnectionTree::editorOn(toConnection *connection, bool another)
{
    if (!connection)
        return;
    try
    {
        toConnectionRegistrySing::Instance().changeConnection(*connection);
        if (!another)
            for (toToolWidget *tool : toWorkSpaceSingle::Instance().toolWindowList())
                if (toWorksheet *sheet = qobject_cast<toWorksheet*>(tool); sheet && &sheet->connection() == connection)
                {
                    toWorkSpaceSingle::Instance().setCurrentTool(sheet);
                    sheet->editor()->setFocus();
                    return;
                }
        for (toTool *tool : ToolsRegistrySing::Instance())
            if (tool->menuItem() && QString::fromLatin1(tool->menuItem()) == "SQL Editor" && tool->canHandle(*connection))
            {
                if (toWorksheet *sheet = qobject_cast<toWorksheet*>(tool->createWindow()))
                    sheet->editor()->setFocus();
                return;
            }
    }
    TOCATCH
}

void toFlowConnectionTree::fillColumns(QTreeWidgetItem *row)
{
    if (row->childCount() > 0)
        return;
    toConnection *connection = connectionOf(row);
    if (!connection)
        return;
    const toLookTokens &t = toLook::tokens();
    QList<toMetadataIndex::Column> columns;
    QSet<QString> keys;
    try
    {
        // from the local index: nothing is asked of the database for a row
        if (toMetadataIndex *index = toMetadataIndexer::of(*connection).index())
        {
            const QString schema = schemaOf(row);
            columns = index->columns(schema, row->text(0));
            const QList<toMetadataIndex::Constraint> constraints = index->constraints(schema, row->text(0));
            for (const toMetadataIndex::Constraint &one : constraints)
                if (one.type == QLatin1Char('P'))
                    keys.unite(QSet<QString>(one.columns.begin(), one.columns.end()));
        }
    }
    catch (...)
    {
    }
    const bool was = Filling;
    Filling = true;
    if (columns.isEmpty())
    {
        QTreeWidgetItem *none = new QTreeWidgetItem(row);
        none->setText(0, tr("No columns in the local index"));
        none->setForeground(0, t.soft);
        none->setData(0, What, ColumnRow);
    }
    for (const toMetadataIndex::Column &column : std::as_const(columns))
    {
        QTreeWidgetItem *item = new QTreeWidgetItem(row);
        const bool key = keys.contains(column.name);
        item->setText(0, column.name);
        item->setData(0, TypeText, shortType(column.type));
        item->setIcon(0, toFlowIcons::shown(key ? "key" : "column", key ? t.gold : t.soft, 15));
        item->setData(0, What, ColumnRow);
        QString tip = column.name + QLatin1Char(' ') + column.type + (column.nullable ? QString() : tr(", required"));
        if (key)
            tip += tr(", primary key");
        if (!column.comment.isEmpty())
            tip += QLatin1Char('\n') + column.comment;
        item->setToolTip(0, tip);
        item->setToolTip(1, tip);
    }
    Filling = was;
}

void toFlowConnectionTree::filter(const QString &text)
{
    const QString wanted = text.trimmed();
    Filling = true;
    for (int i = 0; i < Tree->topLevelItemCount(); ++i)
    {
        QTreeWidgetItem *row = Tree->topLevelItem(i);
        const bool rowFits = wanted.isEmpty() || row->text(0).contains(wanted, Qt::CaseInsensitive);
        int below = 0;
        for (int j = 0; j < row->childCount(); ++j)
        {
            QTreeWidgetItem *kind = row->child(j);
            if (kind->data(0, What).toInt() != KindRow)
                continue;
            int shown = 0;
            for (int k = 0; k < kind->childCount(); ++k)
            {
                QTreeWidgetItem *item = kind->child(k);
                const bool fits = wanted.isEmpty() || item->text(0).contains(wanted, Qt::CaseInsensitive);
                item->setHidden(!fits);
                shown += fits ? 1 : 0;
            }
            kind->setHidden(shown == 0);
            kind->setText(1, QString::number(shown));
            kind->setExpanded(wanted.isEmpty() ? Open.contains(kind->data(0, Key).toString()) : shown > 0);
            below += shown;
        }
        row->setHidden(!rowFits && below == 0);
    }
    Filling = false;
}

void toFlowConnectionTree::restyle()
{
    const toLookTokens &t = toLook::tokens();
    const auto c = [](const QColor &color) { return color.name(); };
    setStyleSheet(QStringLiteral(
        "QWidget#flowConnections { background: %1; }"
        "QLineEdit#flowConnectionsFilter { background: %2; color: %3; border: 1px solid %4; border-radius: 6px; padding: 7px 9px; }"
        "QLineEdit#flowConnectionsFilter:focus { border-color: %5; }"
        "QTreeWidget#flowConnectionsTree { background: %1; color: %3; border: none; outline: none; show-decoration-selected: 1; }"
        "QTreeWidget#flowConnectionsTree::item { height: 29px; border: none; padding-left: 2px; padding-right: 0; }"
        "QTreeWidget#flowConnectionsTree::item:hover { background: %6; }"
        "QTreeWidget#flowConnectionsTree::item:selected { background: %7; color: %8; }"
        "QTreeWidget#flowConnectionsTree::branch { background: %1; }")
        .arg(c(t.panel), c(t.paper), c(t.ink), c(t.line), c(t.blue), c(t.hover), c(t.on), c(t.mint)));
    fill();
}

namespace
{
    // Stands between the main window and a Describe dialog opened from the
    // tree: the dialog belongs to the connection of the row, whichever is in
    // front, and goes when that connection closes
    class DescribeHost : public QWidget, public toConnectionWidget
    {
        public:
            DescribeHost(toConnection &connection, QWidget *parent)
                : QWidget(parent)
                , toConnectionWidget(connection, this)
            {
                hide();
                // not one of the connection's tools: it is not asked to close, it is taken away
                connection.delWidget(this);
                // its dialog is asked as the tools are: rows not committed are the user's to decide on
                connection.askBeforeClose(this, [this]()
                {
                    for (QDialog *dialog : findChildren<QDialog*>(QString(), Qt::FindDirectChildrenOnly))
                        if (dialog->isVisible() && !dialog->close())
                            return false;
                    return true;
                });
                connect(&connection, &toConnection::closing, this, [this]() { delete this; });
            }
    };
}

void toFlowConnectionTree::browse(toConnection *connection, const QString &schema, const QString &kind, const QString &name)
{
    if (!connection || !Browser)
        return;
    toConnectionRegistrySing::Instance().changeConnection(*connection);
    Browser->trigger();
    if (toBrowser *browser = qobject_cast<toBrowser*>(toWorkSpaceSingle::Instance().currentTool()))
        browser->showObject(schema, kind, name);
}

namespace
{
    // The statements that make an object, as the Schema Browser's own DDL pages write them
    QString ddlOf(toConnection &connection, const QString &owner, const QString &kind, const QString &name)
    {
        Utils::toBusy busy;
        const toCache::ObjectRef object(owner, name, kind);
        toExtract::ObjectList objects;
        if (kind == "TABLE")
        {
            objects.append({ "TABLE FAMILY", object });
            objects.append({ "TABLE REFERENCES", object });
        }
        else if (kind == "PACKAGE" || kind == "TYPE")
        {
            objects.append({ kind, object });
            objects.append({ kind + " BODY", object });
        }
        else
            objects.append({ kind, object });
        toExtract extract(connection, nullptr);
        extract.setCode(true);
        extract.setHeading(false);
        extract.setPrompt(false);
        extract.setReplace(true);
        extract.setParallel(toConfigurationNewSingle::Instance().option(ToConfiguration::Database::IncludeParallelBool).toBool());
        return extract.create(objects);
    }
}

void toFlowConnectionTree::menu(const QPoint &where)
{
    QTreeWidgetItem *item = Tree->itemAt(where);
    if (!item)
        return;
    QMenu menu(this);
    fillMenu(menu, item);
    if (!menu.isEmpty())
        menu.exec(Tree->viewport()->mapToGlobal(where));
}

void toFlowConnectionTree::fillMenu(QMenu &menu, QTreeWidgetItem *item)
{
    toConnection *connection = connectionOf(item);
    const int what = item->data(0, What).toInt();
    if (what == ColumnRow)
    {
        // the line that says there are none has no type beside it
        if (!item->data(0, TypeText).toString().isEmpty() && item->parent())
        {
            const QString name = item->text(0), table = item->parent()->text(0);
            menu.addAction(tr("&Copy Name"), this, [name]() { QApplication::clipboard()->setText(name); })
                ->setObjectName("flowTreeColumnCopy");
            menu.addAction(tr("Copy Name with &Table"), this, [name, table]() { QApplication::clipboard()->setText(table + QLatin1Char('.') + name); })
                ->setObjectName("flowTreeColumnCopyFull");
        }
        return;
    }
    if (what == ObjectRow && connection && item->parent())
    {
        const QString schema = schemaOf(item), kind = kindOf(item), name = item->text(0);
        const toConnectionTraits &traits = connection->getTraits();
        const QString full = traits.quote(schema) + QLatin1Char('.') + traits.quote(name);
        const bool rows = kind == "TABLE" || kind == "VIEW" || kind == "MATERIALIZED VIEW";
        QAction *open = menu.addAction(tr("&Open in Schema Browser"), this,
                                       [this, connection, schema, kind, name]() { browse(connection, schema, kind, name); });
        open->setObjectName("flowTreeOpen");
        menu.setDefaultAction(open);
        menu.addAction(tr("&Describe"), this, [this, connection, schema, name]()
        {
            toConnectionRegistrySing::Instance().changeConnection(*connection);
            toCache::ObjectRef object;
            object.first = schema;
            object.second = name;
            object.context = object.first;
            // the dialog and what it shows ask their parents for the connection
            DescribeHost *host = new DescribeHost(*connection, this->window());
            toDescribe *shown = new toDescribe(host);
            connect(shown, &QDialog::finished, host, &QObject::deleteLater);
            try
            {
                shown->changeParams(object);
            }
            catch (const QString &why)
            {
                delete host;
                Utils::toStatusMessage(why, false, false);
            }
        })->setObjectName("flowTreeDescribe");
        if (rows)
        {
            // written, not run: the user decides when
            menu.addAction(tr("&Query in a New Editor Tab"), this, [connection, full]()
            {
                toConnectionRegistrySing::Instance().changeConnection(*connection);
                for (toTool *tool : ToolsRegistrySing::Instance())
                    if (tool->menuItem() && QString::fromLatin1(tool->menuItem()) == "SQL Editor" && tool->canHandle(*connection))
                        if (toWorksheet *sheet = qobject_cast<toWorksheet*>(tool->createWindow()))
                        {
                            sheet->editor()->setText(QStringLiteral("select * from %1;\n").arg(full));
                            sheet->editor()->setFocus();
                        }
            })->setObjectName("flowTreeQuery");
        }
        if (rows)
            menu.addAction(tr("Count &Rows"), this, [this, connection, full]()
            {
                // in the background: a large table takes its time
                try
                {
                    toEventQuery *count = new toEventQuery(this, *connection, QStringLiteral("select count(*) from %1").arg(full),
                                                           toQueryParams(), toEventQuery::READ_ALL);
                    Utils::toStatusMessage(tr("Counting the rows of %1...").arg(full), true, false);
                    connect(count, &toEventQuery::dataAvailable, this, [full](toEventQuery *query)
                    {
                        try
                        {
                            if (query->hasMore())
                                Utils::toStatusMessage(tr("%1 has %2").arg(full, Utils::toRows(((QString) query->readValue()).toLongLong())), true, false);
                        }
                        TOCATCH
                    });
                    connect(count, &toEventQuery::error, this, [](toEventQuery *, const toConnection::exception &why)
                    {
                        Utils::toStatusMessage(why, true, false);
                    });
                    connect(count, &toEventQuery::done, this, [](toEventQuery *query) { query->deleteLater(); });
                    count->start();
                }
                catch (const QString &why)
                {
                    Utils::toStatusMessage(why, false, false);
                }
            })->setObjectName("flowTreeCount");
        const bool code = kind == "PACKAGE" || kind == "PROCEDURE" || kind == "FUNCTION" || kind == "TYPE";
        if (code && connection->providerIs("Oracle"))
        {
            const auto act = [this, connection, schema, kind, name](toBrowser::CodeAct what)
            {
                // the Code page's own compile, load and debug, for this unit
                toConnectionRegistrySing::Instance().changeConnection(*connection);
                if (!Browser)
                    return;
                Browser->trigger();
                if (toBrowser *browser = qobject_cast<toBrowser*>(toWorkSpaceSingle::Instance().currentTool()))
                    browser->actOnCode(what, schema, kind, name);
            };
            menu.addAction(tr("Open in &PL/SQL Editor"), this, [act]() { act(toBrowser::CodeAct::Load); })->setObjectName("flowTreeLoad");
            menu.addAction(tr("Co&mpile"), this, [act]() { act(toBrowser::CodeAct::Compile); })->setObjectName("flowTreeCompile");
            if (kind != "TYPE")
                menu.addAction(tr("De&bug..."), this, [act]() { act(toBrowser::CodeAct::Debug); })->setObjectName("flowTreeDebug");
            // run it with values typed in, in a tab of its own
            if (kind == "PROCEDURE" || kind == "FUNCTION" || kind == "PACKAGE")
            {
                menu.addAction(kind == "PACKAGE" ? tr("&Test a Routine...") : tr("&Test"), this, [connection, schema, kind, name]()
                {
                    toConnectionRegistrySing::Instance().changeConnection(*connection);
                    if (kind == "PACKAGE")
                        toRoutineTest::choose(*connection, schema, name);
                    else
                        toRoutineTest::open(*connection, schema, QString(), name);
                })->setObjectName("flowTreeTest");
            }
        }
        menu.addSeparator();
        if (kind == "TABLE")
            menu.addAction(tr("&Import Data..."), this, [connection, full]()
            {
                toConnectionRegistrySing::Instance().changeConnection(*connection);
                for (toTool *tool : ToolsRegistrySing::Instance())
                    if (tool->menuItem() && QString::fromLatin1(tool->menuItem()) == "Import Table Data" && tool->canHandle(*connection))
                        if (toImportData *window = qobject_cast<toImportData*>(tool->createWindow()))
                            window->setTable(full);
            })->setObjectName("flowTreeImport");
        if (connection->providerIs("Oracle"))
        {
            // made when asked for: reading it takes a moment on a large table
            const auto made = [connection, schema, kind, name](QString &text) -> bool
            {
                try
                {
                    text = ddlOf(*connection, schema, kind, name);
                }
                catch (const QString &why)
                {
                    Utils::toStatusMessage(why, false, false);
                    return false;
                }
                if (!text.trimmed().isEmpty())
                    return true;
                Utils::toStatusMessage(tr("No DDL came back for %1").arg(name), false, false);
                return false;
            };
            QMenu *ddl = menu.addMenu(tr("Quick DD&L"));
            ddl->setObjectName("flowTreeDdl");
            ddl->addAction(tr("To the &Clipboard"), this, [made, name]()
            {
                QString text;
                if (!made(text))
                    return;
                QGuiApplication::clipboard()->setText(text);
                Utils::toStatusMessage(tr("The DDL of %1 is on the clipboard").arg(name), false, false);
            })->setObjectName("flowTreeDdlCopy");
            ddl->addAction(tr("To a New &Editor Tab"), this, [made, connection]()
            {
                QString text;
                if (!made(text))
                    return;
                toConnectionRegistrySing::Instance().changeConnection(*connection);
                for (toTool *tool : ToolsRegistrySing::Instance())
                    if (tool->menuItem() && QString::fromLatin1(tool->menuItem()) == "SQL Editor" && tool->canHandle(*connection))
                        if (toWorksheet *sheet = qobject_cast<toWorksheet*>(tool->createWindow()))
                        {
                            sheet->editor()->setText(text);
                            sheet->editor()->setFocus();
                        }
            })->setObjectName("flowTreeDdlEditor");
            ddl->addAction(tr("Save to a &File..."), this, [this, made, name]()
            {
                const QString file = Utils::toSaveFilename(name.toLower() + ".sql", QStringLiteral("*.sql"), this);
                if (file.isEmpty())
                    return;
                QString text;
                if (made(text) && Utils::toWriteFile(file, text))
                    Utils::toStatusMessage(tr("The DDL of %1 is in %2").arg(name, file), false, false);
            })->setObjectName("flowTreeDdlFile");
        }
        if (kind == "TABLE")
            menu.addSeparator();
        if (kind == "TABLE")
        {
            // the changes to a table and to what belongs to it, each behind a window that shows its statements
            toObjectMenu *changes = new toObjectMenu(*connection, schema, name, this, &menu);
            connect(changes, &toObjectMenu::listChanged, this, [this, connection, schema]() { read(connection, schema); });
            changes->table(menu.addMenu(tr("&Table")));
            changes->columns(menu.addMenu(tr("Col&umn")));
            changes->constraints(menu.addMenu(tr("Co&nstraint")));
            changes->indexes(menu.addMenu(tr("Inde&x")));
            changes->triggers(menu.addMenu(tr("Tri&gger")));
            changes->statistics(menu.addMenu(tr("&Statistics")));
            connect(changes, &toObjectMenu::scriptWanted, this, [connection](const QString &text)
            {
                // written, not run: the user sends it
                toConnectionRegistrySing::Instance().changeConnection(*connection);
                for (toTool *tool : ToolsRegistrySing::Instance())
                    if (tool->menuItem() && QString::fromLatin1(tool->menuItem()) == "SQL Editor" && tool->canHandle(*connection))
                        if (toWorksheet *sheet = qobject_cast<toWorksheet*>(tool->createWindow()))
                        {
                            sheet->editor()->setText(text);
                            sheet->editor()->setFocus();
                        }
            });
        }
        menu.addSeparator();
        menu.addAction(tr("&Copy Name"), this, [name]() { QGuiApplication::clipboard()->setText(name); })->setObjectName("flowTreeCopy");
        menu.addAction(tr("Copy Name with &Schema"), this, [full]() { QGuiApplication::clipboard()->setText(full); })->setObjectName("flowTreeCopyFull");
    }
    else if (what == SavedConnection)
        menu.addAction(tr("&Connect"), this, [this, item]() { activated(item); });
        // connecting opens the connection's editor: the entry is here under the name it has on an open row
        menu.addAction(tr("Open SQL &Editor"), this, [this, item]() { activated(item); })->setObjectName("flowTreeEditor");
    if (connection && what != SavedConnection)
    {
        if (!menu.isEmpty())
            menu.addSeparator();
        menu.addAction(tr("Open SQL &Editor"), this, [this, connection]() { editorOn(connection, true); })->setObjectName("flowTreeEditor");
        menu.addAction(tr("&Read the Objects Again"), this, [this, connection]() { read(connection, schemaOf(connection)); })
            ->setObjectName("flowTreeRefresh");
        // on the connection's own row: this one, whichever tab is in front
        if (what == OpenConnection)
        {
            menu.addSeparator();
            const QPointer<toConnection> guarded(connection);
            menu.addAction(tr("&Disconnect %1").arg(connection->label()), this, [guarded]()
            {
                // as File, Close Connection: its tools are asked first, and a no leaves all open
                if (guarded && guarded->closeWidgets())
                    toConnectionRegistrySing::Instance().removeConnection(guarded.data());
            })->setObjectName("flowTreeDisconnect");
        }
    }
}

// A row by the texts from its connection down to it
static const QString PathStep = QStringLiteral(" \u203a ");

QString toFlowConnectionTree::pathOf(const QTreeWidgetItem *item) const
{
    QStringList steps;
    for (; item; item = item->parent())
        steps.prepend(item->text(0));
    return steps.join(PathStep);
}

QStringList toFlowConnectionTree::paths(int most) const
{
    // the rows as they show: those under a closed row are not listed
    QStringList all;
    const std::function<void(const QTreeWidgetItem *)> under = [&](const QTreeWidgetItem *row)
    {
        for (int i = 0; i < row->childCount() && all.size() < most; ++i)
        {
            const QTreeWidgetItem *child = row->child(i);
            if (child->isHidden() || child->data(0, What).toInt() == NoteRow)
                continue;
            all << pathOf(child);
            if (child->isExpanded())
                under(child);
        }
    };
    under(Tree->invisibleRootItem());
    return all;
}

QString toFlowConnectionTree::choosePath(const QString &path)
{
    const QStringList steps = path.split(PathStep.trimmed(), Qt::SkipEmptyParts);
    QTreeWidgetItem *at = Tree->invisibleRootItem();
    for (int step = 0; step < steps.size(); ++step)
    {
        const QString wanted = steps.at(step).trimmed();
        QTreeWidgetItem *next = nullptr;
        for (int i = 0; i < at->childCount() && !next; ++i)
            if (at->child(i)->data(0, What).toInt() != NoteRow && at->child(i)->text(0).compare(wanted, Qt::CaseInsensitive) == 0)
                next = at->child(i);
        if (!next)
        {
            if (at != Tree->invisibleRootItem() && !at->isExpanded() && at->data(0, What).toInt() != SavedConnection)
            {
                // opened as the user opens it; what is under it is read then
                at->setExpanded(true);
                Tree->setCurrentItem(at);
                return QString("\"%1\" was closed and is open now: its rows are being read. Call list_controls and choose again.").arg(at->text(0));
            }
            return QString("there is no row \"%1\"%2; list_controls gives the rows that show").arg(wanted,
                           at == Tree->invisibleRootItem() ? QString() : QString(" under \"%1\"").arg(at->text(0)));
        }
        at = next;
    }
    if (at == Tree->invisibleRootItem())
        return "give the row as list_controls names it";
    // a saved connection is chosen, not opened: opening it connects, which is the user's to do
    if (at->data(0, What).toInt() != SavedConnection && at->childCount() > 0)
        at->setExpanded(true);
    Tree->setCurrentItem(at);
    Tree->scrollToItem(at);
    QTimer::singleShot(0, this, [this]() { takeChosen(); });
    return QString();
}
