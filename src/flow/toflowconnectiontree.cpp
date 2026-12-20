// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
#include "flow/toflowconnectiontree.h"
#include "tools/tobrowser.h"
#include "tools/todescribe.h"
#include "widgets/toconnectionwidget.h"
#include "core/utils.h"
#include "core/toconnectionsubloan.h"
#include "core/toquery.h"
#include "core/toextract.h"
#include "core/tosqlliteral.h"
#include "core/toquestion.h"
#include "tools/toobjectchange.h"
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
#include <QtGui/QGuiApplication>
#include <QtWidgets/QMenu>

#include "flow/toflowicons.h"
#include "core/tolooktokens.h"
#include "core/toconnection.h"
#include "core/toconnectionoptions.h"
#include "core/toconnectionregistry.h"
#include "core/tometadataindex.h"
#include "core/tometadataindexer.h"
#include "docklets/toviewconnections.h"

#include <QtCore/QAbstractItemModel>
#include <QtCore/QMap>
#include <QtCore/QPersistentModelIndex>
#include <QtCore/QPointer>
#include <QtCore/QTimer>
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
    enum Role { What = Qt::UserRole, Key, IconName, Row };
    enum { OpenConnection = 1, SavedConnection, KindRow, ObjectRow, NoteRow };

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

    QString nameOf(toConnection *connection)
    {
        return connection->description(false);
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
    down->addWidget(Tree, 1);
    connect(Filter, &QLineEdit::textChanged, this, &toFlowConnectionTree::filter);
    connect(Tree, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem *item, int) { activated(item); });
    Tree->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(Tree, &QWidget::customContextMenuRequested, this, &toFlowConnectionTree::menu);
    // the row that offers to list the objects takes one click
    connect(Tree, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem *item, int)
    {
        if (item && item->parent() && item->data(0, What).toInt() == NoteRow && !item->data(0, Row).toBool())
            activated(item);
    });
    const auto noted = [this](QTreeWidgetItem *item, bool open)
    {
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
    connect(open, qOverload<int>(&toConnectionRegistry::activeConnectionChanged), this, &toFlowConnectionTree::fill, Qt::QueuedConnection);
    restyle();
}

void toFlowConnectionTree::setSchema(const QString &schema)
{
    if (schema == Schema)
        return;
    Schema = schema;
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
    try
    {
        if (!Schema.isEmpty() && connection == &toConnectionRegistrySing::Instance().currentConnection())
            return Schema;
    }
    catch (...)
    {
    }
    const QString own = toMetadataIndexer::of(*connection).ownSchema();
    return own.isEmpty() ? connection->defaultSchema() : own;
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
            if (!schema.isEmpty() && !extra.contains(schema, Qt::CaseInsensitive)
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
    for (toConnection *connection : open)
    {
        QTreeWidgetItem *row = new QTreeWidgetItem(Tree);
        const QString name = nameOf(connection);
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
        row->setIcon(0, QIcon(toFlowIcons::pixmap("db", t.live, 17)));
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
            // the host, port and provider tell rows of one database and user apart
            row->setText(0, lines.join(tr(" · ")));
            row->setToolTip(0, lines.join(QLatin1Char('\n')) + QLatin1Char('\n') + tr("Double click to connect"));
            row->setData(0, What, SavedConnection);
            row->setData(0, Key, keyOf(saved));
            row->setIcon(0, QIcon(toFlowIcons::pixmap("db", t.soft, 17)));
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
        item->setIcon(0, QIcon(toFlowIcons::pixmap(icon, t.soft, 17)));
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
        item->setIcon(0, QIcon(toFlowIcons::pixmap(parent->data(0, IconName).toString(), t.blue, 17)));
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
                if (front)
                    item->setExpanded(!item->isExpanded());
                else
                {
                    Open << item->data(0, Key).toString();
                    toConnectionRegistrySing::Instance().changeConnection(*connection);
                }
            }
            break;
        case KindRow:
            item->setExpanded(!item->isExpanded());
            break;
        case ObjectRow:
            browse(item);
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
        "QTreeWidget#flowConnectionsTree::item { height: 29px; border: none; padding-left: 2px; }"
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

void toFlowConnectionTree::browse(QTreeWidgetItem *item)
{
    toConnection *connection = connectionOf(item);
    if (!connection || !Browser || !item->parent())
        return;
    toConnectionRegistrySing::Instance().changeConnection(*connection);
    Browser->trigger();
    const QString kind = item->parent()->data(0, Key).toString().section('/', -1);
    if (toBrowser *browser = qobject_cast<toBrowser*>(toWorkSpaceSingle::Instance().currentTool()))
        browser->showObject(kind, item->text(0));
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

void toFlowConnectionTree::tableMenu(QMenu *menu, toConnection *connection, const QString &name)
{
    menu->setObjectName("flowTreeTable");
    const bool oracle = connection->providerIs("Oracle"), mysql = connection->providerIs("QMYSQL"),
               postgres = connection->providerIs("QPSQL");
    if (!oracle && !mysql && !postgres)
    {
        menu->menuAction()->setVisible(false);
        return;
    }
    // a name as typed: quoted only where the database would not take it bare
    const auto quoted = [connection](const QString &bare) { return connection->getTraits().quote(bare); };
    const QString schema = schemaOf(connection);
    const QString owner = quoted(schema) + QLatin1Char('.');
    const QString full = owner + quoted(name);
    const toSqlLiteral::Dialect dialect = oracle ? toSqlLiteral::Oracle : mysql ? toSqlLiteral::MySql : toSqlLiteral::PostgreSql;
    // each entry: a window with its fields, shown until the statements are done
    const auto ask = [this, connection, schema](toObjectChange &window, bool listChanges)
    {
        if (toQuestion::exec(&window) != QDialog::Accepted)
            return;
        Utils::toStatusMessage(tr("Done: %1").arg(window.statements().join("; ").simplified().left(200)), false, false);
        if (listChanges)
            read(connection, schema);
    };

    menu->addAction(tr("&Rename..."), this, [=, this]()
    {
        toObjectChange window(*connection, tr("Rename table %1").arg(name), tr("Rename"), this);
        QLineEdit *to = window.addText(tr("New name"), name);
        to->selectAll();
        window.setStatements([=]() -> QStringList
        {
            const QString wanted = to->text().trimmed();
            if (wanted.isEmpty() || wanted == name)
                return {};
            if (mysql)
                return { QStringLiteral("RENAME TABLE %1 TO %2%3").arg(full, owner, quoted(wanted)) };
            return { QStringLiteral("ALTER TABLE %1 RENAME TO %2").arg(full, quoted(wanted)) };
        });
        ask(window, true);
    })->setObjectName("flowTableRename");

    menu->addAction(tr("&Copy..."), this, [=, this]()
    {
        toObjectChange window(*connection, tr("Copy table %1").arg(name), tr("Copy"), this);
        QLineEdit *to = window.addText(tr("Name of the copy"), name + (oracle ? "_COPY" : "_copy"));
        QCheckBox *rows = window.addCheck(tr("With its rows"), true);
        window.setCaution(tr("The copy gets the columns and, if chosen, the rows. Keys, indexes, triggers and grants are not copied."));
        window.setStatements([=]() -> QStringList
        {
            const QString wanted = to->text().trimmed();
            if (wanted.isEmpty() || wanted == name)
                return {};
            return { QStringLiteral("CREATE TABLE %1%2 AS SELECT * FROM %3%4")
                     .arg(owner, quoted(wanted), full, rows->isChecked() ? QString() : QStringLiteral(" WHERE 1 = 0")) };
        });
        ask(window, true);
    })->setObjectName("flowTableCopy");

    menu->addAction(tr("C&omment..."), this, [=, this]()
    {
        toObjectChange window(*connection, tr("Comment on table %1").arg(name), tr("Set Comment"), this);
        QString had;
        try
        {
            // the comment there is now: a start for the new one
            Utils::toBusy busy;
            toConnectionSubLoan session(*connection);
            const QString sql = oracle ? QStringLiteral("select comments from sys.all_tab_comments where owner = :o<char[128]> and table_name = :t<char[128]>")
                                : mysql ? QStringLiteral("select table_comment from information_schema.tables where table_schema = :o<char[128]> and table_name = :t<char[128]>")
                                : QStringLiteral("select obj_description(c.oid) from pg_catalog.pg_class c join pg_catalog.pg_namespace n on n.oid = c.relnamespace where n.nspname = :o<char[128]> and c.relname = :t<char[128]>");
            toQuery read(session, sql, toQueryParams() << schema << name);
            if (!read.eof())
                had = (QString) read.readValue();
        }
        catch (...)
        {
        }
        QLineEdit *text = window.addText(tr("Comment"), had);
        window.setStatements([=]() -> QStringList
        {
            if (mysql)
                return { QStringLiteral("ALTER TABLE %1 COMMENT = %2").arg(full, toSqlLiteral::text(dialect, text->text())) };
            return { QStringLiteral("COMMENT ON TABLE %1 IS %2").arg(full, toSqlLiteral::text(dialect, text->text())) };
        });
        ask(window, false);
    })->setObjectName("flowTableComment");

    if (oracle)
    {
        menu->addAction(tr("&Parallel..."), this, [=, this]()
        {
            toObjectChange window(*connection, tr("Parallel degree of table %1").arg(name), tr("Set"), this);
            QComboBox *how = window.addChoice(tr("Queries on it run"), { tr("One process (NOPARALLEL)"), tr("In parallel, the degree left to the database"), tr("In parallel, with this degree") });
            QSpinBox *degree = window.addNumber(tr("Degree"), 2, 512, 4);
            window.setStatements([=]() -> QStringList
            {
                degree->setEnabled(how->currentIndex() == 2);
                return { QStringLiteral("ALTER TABLE %1 %2").arg(full, how->currentIndex() == 0 ? QStringLiteral("NOPARALLEL")
                         : how->currentIndex() == 1 ? QStringLiteral("PARALLEL") : QStringLiteral("PARALLEL %1").arg(degree->value())) };
            });
            ask(window, false);
        })->setObjectName("flowTableParallel");

        menu->addAction(tr("Lo&gging..."), this, [=, this]()
        {
            toObjectChange window(*connection, tr("Logging of table %1").arg(name), tr("Set"), this);
            QComboBox *how = window.addChoice(tr("Changes to it are"), { tr("Written to the redo log (LOGGING)"), tr("Not logged where the database allows (NOLOGGING)") });
            window.setStatements([=]() -> QStringList
            {
                return { QStringLiteral("ALTER TABLE %1 %2").arg(full, how->currentIndex() ? QStringLiteral("NOLOGGING") : QStringLiteral("LOGGING")) };
            });
            ask(window, false);
        })->setObjectName("flowTableLogging");
    }

    menu->addSeparator();
    menu->addAction(tr("&Truncate..."), this, [=, this]()
    {
        toObjectChange window(*connection, tr("Truncate table %1").arg(name), tr("Truncate"), this);
        QCheckBox *keep = oracle ? window.addCheck(tr("Keep the space for the table (REUSE STORAGE)")) : nullptr;
        QCheckBox *cascade = postgres ? window.addCheck(tr("Also the tables whose foreign keys point here (CASCADE)")) : nullptr;
        window.setCaution(tr("Every row of %1 is removed. This cannot be rolled back%2.").arg(name, postgres ? tr(" once it is sent: it is committed at once") : QString()));
        window.setStatements([=]() -> QStringList
        {
            return { QStringLiteral("TRUNCATE TABLE %1%2%3").arg(full, keep && keep->isChecked() ? QStringLiteral(" REUSE STORAGE") : QString(),
                     cascade && cascade->isChecked() ? QStringLiteral(" CASCADE") : QString()) };
        });
        ask(window, false);
    })->setObjectName("flowTableTruncate");

    menu->addAction(tr("&Drop..."), this, [=, this]()
    {
        toObjectChange window(*connection, tr("Drop table %1").arg(name), tr("Drop"), this);
        QCheckBox *cascade = mysql ? nullptr : window.addCheck(oracle ? tr("Also the foreign keys that point here (CASCADE CONSTRAINTS)")
                                                               : tr("Also what depends on it (CASCADE)"));
        QCheckBox *purge = oracle ? window.addCheck(tr("Not to the recycle bin (PURGE)")) : nullptr;
        window.setCaution(tr("The table %1 and its rows are removed.").arg(name));
        window.setStatements([=]() -> QStringList
        {
            return { QStringLiteral("DROP TABLE %1%2%3").arg(full,
                     cascade && cascade->isChecked() ? (oracle ? QStringLiteral(" CASCADE CONSTRAINTS") : QStringLiteral(" CASCADE")) : QString(),
                     purge && purge->isChecked() ? QStringLiteral(" PURGE") : QString()) };
        });
        ask(window, true);
    })->setObjectName("flowTableDrop");
}

void toFlowConnectionTree::menu(const QPoint &where)
{
    QTreeWidgetItem *item = Tree->itemAt(where);
    if (!item)
        return;
    toConnection *connection = connectionOf(item);
    const int what = item->data(0, What).toInt();
    QMenu menu(this);
    if (what == ObjectRow && connection && item->parent())
    {
        const QString kind = item->parent()->data(0, Key).toString().section('/', -1), name = item->text(0);
        const toConnectionTraits &traits = connection->getTraits();
        const QString full = traits.quote(schemaOf(connection)) + QLatin1Char('.') + traits.quote(name);
        const bool rows = kind == "TABLE" || kind == "VIEW" || kind == "MATERIALIZED VIEW";
        QAction *open = menu.addAction(tr("&Open in Schema Browser"), this, [this, item]() { browse(item); });
        open->setObjectName("flowTreeOpen");
        menu.setDefaultAction(open);
        menu.addAction(tr("&Describe"), this, [this, connection, name]()
        {
            toConnectionRegistrySing::Instance().changeConnection(*connection);
            toCache::ObjectRef object;
            object.first = schemaOf(connection);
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
                // on a session of its own, as the browser's own small questions are asked
                try
                {
                    Utils::toBusy busy;
                    toConnectionSubLoan session(*connection);
                    toQuery count(session, QStringLiteral("select count(*) from %1").arg(full), toQueryParams());
                    const QString rows = (QString) count.readValue();
                    Utils::toStatusMessage(tr("%1 has %L2 rows").arg(full).arg(rows.toLongLong()), false, false);
                }
                catch (const QString &why)
                {
                    Utils::toStatusMessage(why, false, false);
                }
            })->setObjectName("flowTreeCount");
        const bool code = kind == "PACKAGE" || kind == "PROCEDURE" || kind == "FUNCTION" || kind == "TYPE";
        if (code && connection->providerIs("Oracle"))
        {
            const auto act = [this, item, connection, kind, name](toBrowser::CodeAct what)
            {
                // the Code page's own compile, load and debug, for this unit
                toConnectionRegistrySing::Instance().changeConnection(*connection);
                if (!Browser)
                    return;
                Browser->trigger();
                if (toBrowser *browser = qobject_cast<toBrowser*>(toWorkSpaceSingle::Instance().currentTool()))
                    browser->actOnCode(what, kind, name);
            };
            menu.addAction(tr("Co&mpile"), this, [act]() { act(toBrowser::CodeAct::Compile); })->setObjectName("flowTreeCompile");
            menu.addAction(tr("Open in &PL/SQL Editor"), this, [act]() { act(toBrowser::CodeAct::Load); })->setObjectName("flowTreeLoad");
            if (kind != "TYPE")
                menu.addAction(tr("De&bug..."), this, [act]() { act(toBrowser::CodeAct::Debug); })->setObjectName("flowTreeDebug");
        }
        if (kind == "TABLE")
            menu.addAction(tr("&Import Data..."), this, [connection, full]()
            {
                toConnectionRegistrySing::Instance().changeConnection(*connection);
                for (toTool *tool : ToolsRegistrySing::Instance())
                    if (tool->menuItem() && QString::fromLatin1(tool->menuItem()) == "Import Table Data" && tool->canHandle(*connection))
                        if (toImportData *window = qobject_cast<toImportData*>(tool->createWindow()))
                            window->setTable(full);
            })->setObjectName("flowTreeImport");
        if (kind == "TABLE")
            tableMenu(menu.addMenu(tr("&Table")), connection, name);
        if (connection->providerIs("Oracle"))
        {
            // made when asked for: reading it takes a moment on a large table
            const QString owner = schemaOf(connection);
            const auto made = [connection, owner, kind, name](QString &text) -> bool
            {
                try
                {
                    text = ddlOf(*connection, owner, kind, name);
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
        menu.addSeparator();
        menu.addAction(tr("&Copy Name"), this, [name]() { QGuiApplication::clipboard()->setText(name); })->setObjectName("flowTreeCopy");
        menu.addAction(tr("Copy Name with &Schema"), this, [full]() { QGuiApplication::clipboard()->setText(full); })->setObjectName("flowTreeCopyFull");
    }
    else if (what == SavedConnection)
        menu.addAction(tr("&Connect"), this, [this, item]() { activated(item); });
    if (connection && what != SavedConnection)
    {
        if (!menu.isEmpty())
            menu.addSeparator();
        menu.addAction(tr("&Read the Objects Again"), this, [this, connection]() { read(connection, schemaOf(connection)); })
            ->setObjectName("flowTreeRefresh");
    }
    if (!menu.isEmpty())
        menu.exec(Tree->viewport()->mapToGlobal(where));
}
