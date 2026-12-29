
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

#include "tools/tobrowserschemawidget.h"
#include "core/tonamefilter.h"
#include "core/tocodemodel.h"
#include "core/utils.h"

#include <QtCore/QCoreApplication>

toBrowserSchemaTableView::toBrowserSchemaTableView(QWidget * parent, const QString &type)
    : toResultTableView(true, false, parent),
      toBrowserSchemaBase()
{
    ObjectType = type;
    ForceRequery = false;
    // Only kinds the object cache holds; directories and the untyped lists
    // (synonyms, database links) are read from the database each time
    if (toCache::cacheEntryType(type) != toCache::OTHER)
        connect(this, &toResultTableView::done, this, &toBrowserSchemaTableView::updateCache);
    connect(this, qOverload<>(&toResultTableView::selectionChanged), this, [this]()
    {
        const QString name = objectName();
        if (!name.isEmpty())
        {
            Kept = name;
            KeptSchema = ListSchema;
        }
    });
    connect(this, &toResultTableView::done, this, &toBrowserSchemaTableView::chooseKept);
}

void toBrowserSchemaTableView::chooseKept()
{
    if (Kept.isEmpty() || !model() || !selectionModel() || !objectName().isEmpty())
        return;
    if (KeptSchema != ListSchema)
    {
        Kept.clear();
        return;
    }
    if (!chooseRow(Kept))
        Kept.clear();   // it is no longer there: nothing is chosen
}

bool toBrowserSchemaTableView::chooseRow(const QString &name)
{
    const QModelIndexList found = model()->match(model()->index(0, 1), Qt::EditRole, name, 1, Qt::MatchExactly | Qt::MatchCaseSensitive);
    if (found.isEmpty() || !found.first().isValid())
        return false;
    selectionModel()->setCurrentIndex(found.first(), QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    scrollTo(found.first());
    return true;
}

void toBrowserSchemaTableView::choose(const QString &name)
{
    Kept = name;
    KeptSchema = ListSchema;
    if (model() && selectionModel() && objectName() != name)
        chooseRow(name);
}

QString toBrowserSchemaTableView::objectName()
{
    // The object chosen stays the one shown when the name filter hides its
    // row: the view's own list of chosen cells leaves hidden rows out.
    if (selectionModel() && model())
    {
        const QModelIndexList chosen = selectionModel()->selectedIndexes();
        if (!chosen.isEmpty())
            return model()->index(chosen.first().row(), 1).data(Qt::EditRole).toString();
    }
    return QString();
}

bool toBrowserSchemaTableView::namesOfAnotherKind()
{
    // MySQL's and MariaDB's list of indexes names the tables that have one.
    // The cache knows an object by owner and name alone: kept there as
    // indexes, those names would take the place of the tables.
    try
    {
        return ObjectType == QLatin1String("INDEX") && toConnection::currentConnection(this).providerIs("QMYSQL");
    }
    catch (...)
    {
        return false;
    }
}

void toBrowserSchemaTableView::refreshWithParams(const QString & schema, const QString & filter)
{
    ListSchema = schema;
    // If all objects of a specific type are to be displayed, try displaying them from the cache
    // This cannot work for filtered objects yet as we do not want to re-impelement the "like" operator.
    if (filter == "%" &&
            !ObjectType.isEmpty() &&
            !namesOfAnotherKind() &&
            !ForceRequery
            /* && toConnection::currentConnection(this).cacheAvailable(false)*/)
    {
        if (toConnection::currentConnection(this).getCache().findEntry(toCache::ObjectRef(schema, ObjectType, ""))) // search for entry of type TORA_SCHEMA_LIST
        {
            this->queryFromCache(schema, ObjectType);
            chooseKept();
            return;
        }
    }

    ForceRequery = false;
    Schema = schema;
    toResultTableView::refreshWithParams(toQueryParams() << schema << filter);
}

void toBrowserSchemaTableView::updateCache(void)
{
    // if toEventQuery creation thrown an exception, Model == NULL
    if (this->Model == NULL)
        return;
    if (namesOfAnotherKind())
        return;

    // Update list of objects
    QList<toCache::CacheEntry*> rows;
    toCache::CacheEntry *obj;
    // TODO: Check that result model rows are NOT sorted in descending order as that would break updating of cache!!!
    toQueryAbstr::RowList modelRows = this->Model->getRawData();
    for (QList<toQueryAbstr::Row>::iterator i = modelRows.begin(); i != modelRows.end(); i++)
    {
        obj = toCache::createCacheEntry(Schema, (QString)(*i)[1], ObjectType, "");
        if (obj != NULL) // Some objects (like DBLINKs are not held in the toCache => obj == NULL
            rows.append(obj);
    }
    toConnection::currentConnection(this).getCache().upsertSchemaEntries(Schema, ObjectType, rows);

    // Update information when list of this type of objects in this schema was updated
    // NOTE: Type is placed in the name field in order not to
    // mix this meta-information with actual list of objects.
    toConnection::currentConnection(this).getCache().upsertEntry(new toCache::CacheEntry(Schema, ObjectType, toCache::TORA_SCHEMA_LIST, ""));
} // updateCache

toBrowserSchemaCodeBrowser::toBrowserSchemaCodeBrowser(QWidget * parent)
    : QTreeView(parent)
    , toBrowserSchemaBase()
    , m_filter(NULL)
{
    m_model = new toCodeModel(this);
    setModel(m_model);

    setAlternatingRowColors(true);

    connect(this, &QAbstractItemView::clicked,
            m_model, &toCodeModel::addChildContent);
    connect(m_model, &toCodeModel::dataReady, this, &QTreeView::expandAll);
    connect(m_model, &toCodeModel::dataReady, this, &toBrowserSchemaCodeBrowser::applyNameFilter);
    // the headings are made anew with the list: the one shown is found again
    connect(m_model, &QAbstractItemModel::modelReset, this, &toBrowserSchemaCodeBrowser::applyCategory);
    connect(m_model, &toCodeModel::dataReady, this, &toBrowserSchemaCodeBrowser::chooseKept);
}

void toBrowserSchemaCodeBrowser::chooseKept()
{
    if (m_keptName.isEmpty() || currentIndex().isValid())
        return;
    for (int heading = 0; heading < m_model->rowCount(); heading++)
    {
        const QModelIndex parent = m_model->index(heading, 0);
        for (int row = 0; row < m_model->rowCount(parent); row++)
        {
            QModelIndex found = m_model->index(row, 0, parent);
            const toCodeModelItem *item = static_cast<const toCodeModelItem*>(found.internalPointer());
            if (!item || item->type() != m_keptType || item->display() != m_keptName)
                continue;
            if (!m_keptPart.isEmpty())
            {
                // a package's parts are read when it is opened
                m_model->addChildContent(found);
                found = m_model->index(row, 0, parent);
                for (int part = 0; part < m_model->rowCount(found); part++)
                {
                    const QModelIndex below = m_model->index(part, 0, found);
                    const toCodeModelItem *one = static_cast<const toCodeModelItem*>(below.internalPointer());
                    if (one && one->type() == m_keptPart)
                    {
                        expand(found);
                        found = below;
                        break;
                    }
                }
            }
            setCurrentIndex(found);
            scrollTo(found);
            return;
        }
    }
}

void toBrowserSchemaCodeBrowser::showCategory(const QString &type)
{
    if (m_category == type)
        return;
    m_category = type;
    applyCategory();
}

void toBrowserSchemaCodeBrowser::applyCategory()
{
    setRootIndex(m_category.isEmpty() ? QModelIndex() : m_model->categoryIndex(m_category));
}

void toBrowserSchemaCodeBrowser::setNameFilter(const QRegularExpression &pattern)
{
    m_nameFilter = pattern;
    applyNameFilter();
}

void toBrowserSchemaCodeBrowser::applyNameFilter()
{
    // The first level is the headings (Packages, Procedures ...), the second the objects.
    setUpdatesEnabled(false);
    for (int heading = 0; heading < m_model->rowCount(); heading++)
    {
        const QModelIndex parent = m_model->index(heading, 0);
        for (int row = 0; row < m_model->rowCount(parent); row++)
            setRowHidden(row, parent, !toNameFilter::shows(m_nameFilter, m_model->index(row, 0, parent).data().toString()));
    }
    setUpdatesEnabled(true);
}

bool toBrowserSchemaCodeBrowser::chosenCode(QString &name, QString &type, bool &whole)
{
    toCodeModelItem *item = static_cast<toCodeModelItem*>(currentIndex().internalPointer());
    if (!item || !item->parent())
        return false;
    const QString kind = item->type();
    whole = false;
    if ((kind == "SPEC" || kind == "BODY") && item->parent()->parent())
    {
        name = item->parent()->display();
        type = kind == "SPEC" ? QString("PACKAGE") : QString("PACKAGE BODY");
        return true;
    }
    if (kind == "PACKAGE" || kind == "PROCEDURE" || kind == "FUNCTION" || kind == "TYPE")
    {
        name = item->display();
        type = kind;
        whole = kind == "PACKAGE" || kind == "TYPE";
        return true;
    }
    return false;
}

void toBrowserSchemaCodeBrowser::setChosenStatus(const QMap<QString, QString> &status)
{
    toCodeModelItem *item = static_cast<toCodeModelItem*>(currentIndex().internalPointer());
    if (!item || !item->parent() || status.isEmpty())
        return;
    // the object: invalid when one of its parts is
    toCodeModelItem *object = item->type() == "SPEC" || item->type() == "BODY" ? item->parent() : item;
    bool valid = true;
    for (const QString &each : status)
        valid = valid && each == "VALID";
    object->setStatus(valid ? QString("VALID") : QString("INVALID"));
    // its parts, where they are listed: SPEC and BODY of a package
    for (int i = 0; i < object->childCount(); ++i)
    {
        toCodeModelItem *part = object->child(i);
        const QString key = part->type() == "SPEC" ? QString("PACKAGE") : part->type() == "BODY" ? QString("PACKAGE BODY") : QString();
        if (status.contains(key))
            part->setStatus(status.value(key));
    }
    viewport()->update();
}

QString toBrowserSchemaCodeBrowser::objectName()
{
    toCodeModelItem *item = static_cast<toCodeModelItem*>(currentIndex().internalPointer());

    if (!item || item->type() == "NULL")
        return "";

    if (item->type() == "PACKAGE"
            || item->type() == "FUNCTION"
            || item->type() == "MACRO"
            || item->type() == "PROCEDURE"
            || item->type() == "TYPE")
    {
        return item->display();
    }

    if (item->type() == "SPEC" || item->type() == "BODY")
        return item->parent()->display();

    return "";
}

QString toBrowserSchemaCodeBrowser::objectType()
{
    toCodeModelItem *item = static_cast<toCodeModelItem*>(currentIndex().internalPointer());
    if (item && item->parent())
    {
        return item->type();
    }
    return "";
}

void toBrowserSchemaCodeBrowser::refreshWithParams(const QString & schema, const QString & filter)
{
    // WARNING: QCoreApplication::processEvents() is mandatory here
    //          to prevent random crashing on parent-tab widget switching
    //          in toBrowser. Dunno why...
    QCoreApplication::processEvents();
    // the list is made anew: what was chosen in this schema is chosen again
    toCodeModelItem *item = static_cast<toCodeModelItem*>(currentIndex().internalPointer());
    if (schema != m_keptSchema)
        m_keptName.clear();
    if (item && item->parent() && item->type() != "NULL")
    {
        const bool part = item->type() == "SPEC" || item->type() == "BODY";
        const toCodeModelItem *object = part ? item->parent() : item;
        m_keptName = object->display();
        m_keptType = object->type();
        m_keptPart = part ? item->type() : QString();
    }
    m_keptSchema = schema;
    m_model->refresh(toConnection::currentConnection(this), schema);
}

void toBrowserSchemaCodeBrowser::setFilter(toViewFilter *filter)
{
    m_filter  = filter;
};
