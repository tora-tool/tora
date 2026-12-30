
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

#include "tools/todescribe.h"

#include "core/utils.h"
#include "core/toconnection.h"
#include "core/toconnectionsub.h"
#include "core/toconnectionsubloan.h"
#include <QtCore/QSettings>
#include <QtGui/QHideEvent>
#include <QtGui/QCloseEvent>
#include <QMessageBox>
#include <QtCore/QList>

#include "tools/tobrowserbasewidget.h"
#include "widgets/toconnectionwidget.h"

namespace
{
    // Stands between the main window and a Describe dialog: the dialog and
    // what it shows ask their parents for the connection, and this one
    // answers with the connection the dialog was opened on, whichever is in
    // front. It goes when that connection closes.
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

toDescribe *toDescribe::open(toConnection &connection, QWidget *above, const toCache::ObjectRef &object)
{
    DescribeHost *host = new DescribeHost(connection, above ? above->window() : nullptr);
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
        return nullptr;
    }
    if (!shown->isVisible())
    {
        // (an object that cannot be shown: said, and no window)
        delete host;
        return nullptr;
    }
    return shown;
}

toDescribe::toDescribe(QWidget * parent)
    : QDialog(parent)
{
    setupUi(this);

    QSettings s;
    s.beginGroup("toDescribe");
    restoreGeometry(s.value("geometry", QByteArray()).toByteArray());
    s.endGroup();
}

void toDescribe::hideEvent(QHideEvent * event)
{
    QSettings s;
    s.beginGroup("toDescribe");
    s.setValue("geometry", saveGeometry());
    s.endGroup();
    event->accept();
}

void toDescribe::closeEvent(QCloseEvent *event)
{
    if (widget && !widget->mayClose())
    {
        event->ignore();
        return;
    }
    QDialog::closeEvent(event);
}

void toDescribe::reject()
{
    if (widget && !widget->mayClose())
        return;
    QDialog::reject();
}

void toDescribe::changeParams(const toCache::ObjectRef &obj)
{
    if (widget)
    {
        // rows posted in its Data tab are asked about before it goes
        if (!widget->mayClose())
            return;
        delete widget;
        widget = NULL;
    }
    QString schema(obj.first), object(obj.second);

    toCache::CacheEntryType objectType = toCache::NO_TYPE;
    toCache::CacheEntry const* cacheEntry; // was object found in cache?
    bool addedNewObject = false; // did we actually add new objects to cache during rereading?

    {
        Utils::toBusy busy;
        // Get a cached list of objects and then search in it without querying
        // the database in order to improve performance
        cacheEntry = toConnection::currentConnection(this).getCache().findEntry(obj);
        if ( cacheEntry)
        {
            // Possibly toCache did call toConnectionSub::resolve and object name was re-resolved (was synonym)
            schema = cacheEntry->name.first;
            object = cacheEntry->name.second;
            objectType = cacheEntry->type;
        }
        else
        {
            objectType = toCache::TABLE;
            // On a cache miss, still resolve synonyms and qualify bare names
            // with the active schema (#118).
            try
            {
                toConnectionSubLoan conn(toConnection::currentConnection(this));
                const toCache::ObjectRef target = conn->resolve(obj);
                if (!target.second.isEmpty())
                {
                    schema = target.first;
                    object = target.second;
                }
            }
            catch (...)
            {
            }
            if (schema.isEmpty())
                schema = obj.context;
        }
        // TODO emit signal to request object description (if it was not found)
        // if ( !cacheEntry) // only check if object was not found in already cached list
        // {
        // // If object was not found in cache, then try updating the cache
        // //conn addedNewObject = toConnection::currentConnection(this).rereadObject(owner, object);
        // }
    }

    widget = toBrowserWidgetFactory::Instance().createPtr(objectType, this);
    if (widget == NULL)
    {
        QString objectTypeStr;
        try
        {
            objectTypeStr = toCache::cacheEntryTypeToString(objectType);
        }
        catch (...)
        {
            objectTypeStr = "UNKNOWN";
        }

        QMessageBox::information(this, "Describe",
                                 tr("Object %1.%2 (%3) cannot be described").arg(obj.first, obj.second).arg(objectTypeStr));
        return;
    }

    layout()->addWidget(widget);
    widget->changeParams(schema, object);
    // which object, and where: the window stays beside tabs of other connections
    setWindowTitle(tr("Describe %1 : %2").arg(schema.isEmpty() ? object : schema + QLatin1Char('.') + object,
                                               toConnection::currentConnection(this).description()));
    show();
}
