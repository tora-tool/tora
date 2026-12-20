// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
#include "flow/toflowschematree.h"

#include "flow/toflowicons.h"
#include "core/tolooktokens.h"
#include "core/toconnection.h"
#include "core/toconnectionregistry.h"
#include "core/tometadataindex.h"
#include "core/tometadataindexer.h"

#include <QtCore/QMap>
#include <QtCore/QSet>
#include <QtGui/QAction>
#include <QtWidgets/QHeaderView>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QTreeWidget>
#include <QtWidgets/QVBoxLayout>

namespace
{
    struct Kind { const char *type; const char *label; const char *icon; };
    // in the order they are listed; a type that is not here follows, under its own name
    const Kind Kinds[] = {
        { "TABLE", QT_TRANSLATE_NOOP("toFlowSchemaTree", "Tables"), "tables" },
        { "VIEW", QT_TRANSLATE_NOOP("toFlowSchemaTree", "Views"), "layers" },
        { "MATERIALIZED VIEW", QT_TRANSLATE_NOOP("toFlowSchemaTree", "Materialized views"), "layers" },
        { "PACKAGE", QT_TRANSLATE_NOOP("toFlowSchemaTree", "Packages"), "box" },
        { "PROCEDURE", QT_TRANSLATE_NOOP("toFlowSchemaTree", "Procedures"), "code" },
        { "FUNCTION", QT_TRANSLATE_NOOP("toFlowSchemaTree", "Functions"), "code" },
        { "TRIGGER", QT_TRANSLATE_NOOP("toFlowSchemaTree", "Triggers"), "code" },
        { "TYPE", QT_TRANSLATE_NOOP("toFlowSchemaTree", "Types"), "box" },
        { "SEQUENCE", QT_TRANSLATE_NOOP("toFlowSchemaTree", "Sequences"), "more" },
        { "SYNONYM", QT_TRANSLATE_NOOP("toFlowSchemaTree", "Synonyms"), "next" },
        { "INDEX", QT_TRANSLATE_NOOP("toFlowSchemaTree", "Indexes"), "tables" },
    };
}

toFlowSchemaTree::toFlowSchemaTree(QAction *browser, QWidget *parent)
    : QWidget(parent)
    , Browser(browser)
{
    setObjectName("flowSchema");
    QVBoxLayout *down = new QVBoxLayout(this);
    down->setContentsMargins(11, 13, 11, 8);
    down->setSpacing(9);
    Where = new QLabel(this);
    Where->setObjectName("flowSchemaWhere");
    Where->setTextFormat(Qt::RichText);
    down->addWidget(Where);
    Filter = new QLineEdit(this);
    Filter->setObjectName("flowSchemaFilter");
    Filter->setPlaceholderText(tr("Filter objects"));
    Filter->setClearButtonEnabled(true);
    down->addWidget(Filter);
    Tree = new QTreeWidget(this);
    Tree->setObjectName("flowSchemaTree");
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
    down->addWidget(Tree, 1);
    Note = new QLabel(this);
    Note->setObjectName("flowSchemaNote");
    Note->setWordWrap(true);
    Note->setAlignment(Qt::AlignCenter);
    down->addWidget(Note, 1);
    Open = new QPushButton(tr("Open the Schema Browser"), this);
    Open->setObjectName("flowSchemaOpen");
    down->addWidget(Open);
    connect(Open, &QPushButton::clicked, this, [this]() { if (Browser) Browser->trigger(); });
    connect(Filter, &QLineEdit::textChanged, this, &toFlowSchemaTree::filter);
    // an object: the full browser is where it is worked on
    connect(Tree, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem *item, int)
    {
        if (item && item->parent() && Browser)
            Browser->trigger();
    });
    restyle();
}

void toFlowSchemaTree::show(const QString &connection, const QString &schema)
{
    if (connection == Connection && schema == Schema)
        return;
    Connection = connection;
    Schema = schema;
    fill();
}

void toFlowSchemaTree::reload()
{
    fill();
}

void toFlowSchemaTree::fill()
{
    const toLookTokens &t = toLook::tokens();
    // what was open stays open over a reading
    QSet<QString> open;
    for (int i = 0; i < Tree->topLevelItemCount(); ++i)
        if (Tree->topLevelItem(i)->isExpanded())
            open << Tree->topLevelItem(i)->data(0, Qt::UserRole).toString();
    const bool first = Tree->topLevelItemCount() == 0;
    Tree->clear();
    Where->setText(Connection.isEmpty() ? tr("Not connected")
                   : QStringLiteral("<span style='color:%1'>&#9679;</span>&nbsp; <b>%2</b> &nbsp;<span style='color:%3'>%4</span>")
                     .arg(t.live.name(), Connection.toHtmlEscaped(), t.soft.name(), Schema.toHtmlEscaped()));
    QString why;
    QList<toMetadataIndex::Object> objects;
    if (Connection.isEmpty())
        why = tr("Connect to a database to see the objects of its schema here.");
    else
        try
        {
            toConnection &connection = toConnectionRegistrySing::Instance().currentConnection();
            toMetadataIndexer &indexer = toMetadataIndexer::of(connection);
            connect(&indexer, &toMetadataIndexer::changed, this, &toFlowSchemaTree::reload, Qt::UniqueConnection);
            toMetadataIndex *index = indexer.index();
            QString schema = Schema;
            if (index && !index->covers(schema) && index->covers(schema.toUpper()))
                schema = schema.toUpper();
            if (!index)
                why = indexer.busy() ? tr("The local index of this database is being built.")
                                     : tr("This database has no local index yet (File, Local Index).");
            else if (!index->covers(schema))
                why = tr("The local index does not hold the schema %1 (File, Local Index).").arg(Schema);
            else
                objects = index->objects(schema);
        }
        catch (...)
        {
            why = tr("The objects of this schema cannot be read now.");
        }
    QMap<QString, QTreeWidgetItem*> groups;
    const auto group = [&](const QString &type, const QString &label, const QString &icon)
    {
        QTreeWidgetItem *item = new QTreeWidgetItem(Tree);
        item->setText(0, label);
        item->setIcon(0, QIcon(toFlowIcons::pixmap(icon, t.soft, 17)));
        item->setData(0, Qt::UserRole, type);
        item->setData(0, Qt::UserRole + 1, icon);
        item->setTextAlignment(1, Qt::AlignRight | Qt::AlignVCenter);
        item->setForeground(1, t.soft);
        groups.insert(type, item);
        return item;
    };
    for (const Kind &kind : Kinds)
        for (const toMetadataIndex::Object &object : std::as_const(objects))
            if (object.type == QLatin1String(kind.type))
            {
                group(object.type, tr(kind.label), kind.icon);
                break;
            }
    for (const toMetadataIndex::Object &object : std::as_const(objects))
    {
        if (object.type.endsWith(QLatin1String(" BODY")))
            continue;
        QTreeWidgetItem *parent = groups.value(object.type);
        if (!parent)
            parent = group(object.type, object.type.left(1) + object.type.mid(1).toLower(), "file");
        QTreeWidgetItem *item = new QTreeWidgetItem(parent);
        item->setText(0, object.name);
        item->setIcon(0, QIcon(toFlowIcons::pixmap(parent->data(0, Qt::UserRole + 1).toString(), t.blue, 17)));
        if (object.status == QLatin1String("INVALID"))
        {
            item->setForeground(0, t.gold);
            item->setToolTip(0, tr("Invalid"));
        }
        else if (!object.comment.isEmpty())
            item->setToolTip(0, object.comment);
    }
    for (int i = 0; i < Tree->topLevelItemCount(); ++i)
    {
        QTreeWidgetItem *item = Tree->topLevelItem(i);
        item->setText(1, QString::number(item->childCount()));
        item->setExpanded(first ? i == 0 : open.contains(item->data(0, Qt::UserRole).toString()));
    }
    const bool listed = Tree->topLevelItemCount() > 0;
    if (!listed && why.isEmpty())
        why = tr("The schema %1 has no objects in the local index.").arg(Schema);
    Tree->setVisible(listed);
    Filter->setVisible(listed);
    Note->setVisible(!listed);
    Note->setText(why);
    Open->setVisible(!listed && !Connection.isEmpty());
    if (!Filter->text().isEmpty())
        filter(Filter->text());
}

void toFlowSchemaTree::filter(const QString &text)
{
    const QString wanted = text.trimmed();
    for (int i = 0; i < Tree->topLevelItemCount(); ++i)
    {
        QTreeWidgetItem *group = Tree->topLevelItem(i);
        int shown = 0;
        for (int j = 0; j < group->childCount(); ++j)
        {
            QTreeWidgetItem *item = group->child(j);
            const bool fits = wanted.isEmpty() || item->text(0).contains(wanted, Qt::CaseInsensitive);
            item->setHidden(!fits);
            shown += fits ? 1 : 0;
        }
        group->setHidden(shown == 0);
        group->setText(1, QString::number(shown));
        if (!wanted.isEmpty() && shown)
            group->setExpanded(true);
    }
}

void toFlowSchemaTree::restyle()
{
    const toLookTokens &t = toLook::tokens();
    const auto c = [](const QColor &color) { return color.name(); };
    setStyleSheet(QStringLiteral(
        "QWidget#flowSchema { background: %1; }"
        "QLabel#flowSchemaWhere { background: %2; color: %3; border-radius: 5px; padding: 9px 10px; }"
        "QLabel#flowSchemaNote { color: %4; background: transparent; padding: 12px; }"
        "QLineEdit#flowSchemaFilter { background: %5; color: %3; border: 1px solid %6; border-radius: 6px; padding: 7px 9px; }"
        "QLineEdit#flowSchemaFilter:focus { border-color: %7; }"
        "QTreeWidget#flowSchemaTree { background: %1; color: %3; border: none; outline: none; show-decoration-selected: 1; }"
        "QTreeWidget#flowSchemaTree::item { height: 29px; border: none; padding-left: 2px; }"
        "QTreeWidget#flowSchemaTree::item:hover { background: %8; }"
        "QTreeWidget#flowSchemaTree::item:selected { background: %9; color: %10; }"
        "QTreeWidget#flowSchemaTree::branch { background: %1; }"
        "QPushButton#flowSchemaOpen { background: %5; color: %3; border: 1px solid %6; border-radius: 5px; padding: 7px 10px; }"
        "QPushButton#flowSchemaOpen:hover { background: %8; }")
        .arg(c(t.panel), c(t.sub), c(t.ink), c(t.soft), c(t.paper), c(t.line), c(t.blue), c(t.hover), c(t.on))
        .arg(c(t.mint)));
    if (Tree->topLevelItemCount() || !Connection.isEmpty())
        fill();
}
