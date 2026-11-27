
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

#ifndef TOTEMPLATE_H
#define TOTEMPLATE_H

#include "core/tohelpcontext.h"
#include "core/tosettingtab.h"
// due the TODock
#include "core/utils.h"
#include "tools/toresultview.h"

#include <QtCore/QString>
#include <QWidget>
#include <QtGui/QShowEvent>
#include <QtGui/QHideEvent>

#include <list>
#include <map>


#include "ui_totemplateeditui.h"
#include "ui_totemplateaddfileui.h"
#include "ui_totemplatesetupui.h"

// Complete types for the signatures moc generates code for
Q_MOC_INCLUDE("core/toeventquery.h")
Q_MOC_INCLUDE("widgets/totreewidget.h")

class toTool;
class toTreeWidget;
class toTreeWidgetItem;
class QSplitter;
class QToolBar;
class toConnection;
class toListView;
class toTemplateItem;
class toTemplateProvider;
class toEventQuery;

namespace ToConfiguration
{
    class Template : public ConfigContext
    {
            Q_OBJECT;
            Q_ENUMS(OptionTypeEnum);
        public:
            Template() : ConfigContext("Template", ENUM_REF(Template,OptionTypeEnum)) {};
            enum OptionTypeEnum
            {
                TemplateMap = 15000
            };
            QVariant defaultValue(int option) const;
    };
};

class toTemplate : public QWidget, public toHelpContext
{
        Q_OBJECT;

        QToolBar   *Toolbar;
        toListView *List;
        QWidget    *WidgetExtra;
        QWidget    *Result;
        QWidget    *Frame;

    public:
        toTemplate(TODock *parent);
        virtual ~toTemplate();
        void setWidget(QWidget *widget);
        QWidget *widget(void)
        {
            return WidgetExtra;
        }
        QWidget *frame(void);

        static QWidget *parentWidget(toTreeWidgetItem *item);
        static toTemplate *templateWidget(toTreeWidgetItem *item);
        static toTemplate *templateWidget(toTreeWidget *obj);
        static bool templateShown();

        virtual bool canHandle(const toConnection &)
        {
            return true;
        }

        void closeFrame(void);
        void showResult(bool show);

        void hideEvent(QHideEvent *);
        void showEvent(QShowEvent *);

    public slots:
        void expand(toTreeWidgetItem *item);
        void collapse(toTreeWidgetItem *item);
        void selected(toTreeWidgetItem *item);
        void hideTemplates();
};

/**
 * This is the base class of a provider of template items. Usually it is created with
 * a static object just like the tools. It can also be assumed that a maximum of one
 * template window will be opened.
 */

class toTemplateProvider
{
        /** List of currently available template providers.
         */
        static std::list<toTemplateProvider *> *Providers;
        static bool Shown;
        static QString *ToolKey;

        QString Name;
        //bool Open;

    public:
        toTemplateProvider(const QString &name);
        virtual ~toTemplateProvider()
        { }

        /** Get name of this template provider.
         */
        const QString name()
        {
            return Name;
        }

        /** Insert a parent item for this template provider into a list view.
         * @param parent The list into which to insert the item.
         * @param toolbar The template toolbar if any buttons are to be added on it.
         */
        virtual void insertItems(toTreeWidget *parent, QToolBar *toolbar) = 0;

        /** Save settings for this template provider.
         * @param data Map of data.
         * @param prefix Prefix of where to save info.
         */
        virtual void exportData(std::map<QString, QString> &data, const QString &prefix);
        /** Save settings for all template providers.
         * @param data Map of data.
         * @param prefix Prefix of where to save info.
         */
        static void exportAllData(std::map<QString, QString> &data, const QString &prefix);
        /** Import data
         * @param data Data to read from a map.
         * @param prefix Prefix to read data from.
         */
        virtual void importData(std::map<QString, QString> &data, const QString &prefix);
        /** Import data for all template providers.
         * @param data Data to read from a map.
         * @param prefix Prefix to read data from.
         */
        static void importAllData(std::map<QString, QString> &data, const QString &prefix);

        /** Used internally to indicate if template help is shown.
         */
        static void setShown(bool shown);
        /** Used internally to indicate tool key string
         */
        static void setToolKey(const QString &key);

        friend class toTemplate;
};

/** This is an item that is contained in a template. It is different in the expand and
 * collapse methods that are called when this item is expanded or collapsed from the
 * template widget.
 */
class toTemplateItem : public toResultViewItem
{
        /** The provider responsible for this item.
         */
        toTemplateProvider &Provider;
    public:
        /** Create an item.
         * @param prov Provider for this item.
         * @param parent Parent of this item.
         * @param name Contents of the first column of the item.
         */
        toTemplateItem(toTemplateProvider &prov, toTreeWidget *parent, const QString &name)
            : toResultViewItem(parent, NULL, name), Provider(prov)
        { }
        /** Create an item.
         * @param parent Parent of this item.
         * @param name Contents of the first column of the item.
         * @param after The item to put this item after.
         */
        toTemplateItem(toTemplateItem *parent, const QString &name, toTreeWidgetItem *after = NULL)
            : toResultViewItem(parent, after, name), Provider(parent->provider())
        { }
        /** Get a reference to the provider of this item.
         * @return Reference to provider.
         */
        toTemplateProvider &provider(void)
        {
            return Provider;
        }
        /** This function is called when the item is expanded and can be used to fill up the
         * list when needed.
         */
        virtual void expand(void)
        { }
        /** This function is called when the item is selected by doubleclicking or pressing return.
         */
        virtual void selected(void)
        { }
        /** This function is called when the item is collapsed.
         */
        virtual void collapse(void)
        { }
        /** This function can be used to return a widget that is displays extra information for
         * this item. Return NULL if no widget is to be displayed. The widget will be deleted
         * when this item is no longer shown.
         */
        virtual QWidget *selectedWidget(QWidget *parent);
        /** Reimplemented for internal reasons.
         */
        virtual void setSelected(bool sel);
};

/** This class represent a template item that have an extra text to describe it if it is
 * selected.
 */

class toTemplateText : public toTemplateItem
{
        /** The note to display.
         */
        const QString Note;
    public:
        /** Create an item.
         * @param parent Parent of this item.
         * @param name Contents of the first column of the item.
         * @param note Extra text to display if item is selected.
         */
        toTemplateText(toTemplateItem *parent, const QString &name, const QString &note)
            : toTemplateItem(parent, name), Note(note)
        { }
        /** Reimplemented for internal reasons.
         */
        virtual QWidget *selectedWidget(QWidget *parent);
};

class toTemplateSQL;

/** Used by toTemplateSQL. Only for internal use.
 * @internal
 */

class toTemplateSQLObject : public QObject
{
        Q_OBJECT;

        toEventQuery *Query;
        toTemplateSQL *Parent;
        toTemplateSQLObject(toTemplateSQL *parent);
        virtual ~toTemplateSQLObject();
        void expand(void);

        friend class toTemplateSQL;
    private slots:
        void receiveData(toEventQuery*);
        void queryDone(void);
};

/** This class represent an item that when expanded will execute an SQL statement
 * and create child items which are the result of the query.
 */

class toTemplateSQL : public toTemplateItem
{
        toTemplateSQLObject Object;

        /** Connection to run statement in
         */
        toConnection *Connection;
        /** Statement to run.
         */
        QString SQL;

    protected:
        /** Create an item.
         * @param conn Connection to query.
         * @param parent Parent of this item.
         * @param name Contents of the first column of the item.
         * @param sql SQL statement.
         */
        toTemplateSQL(toTemplateItem *parent,
                      const QString &name, const QString &sql);

    public:
        /** Create an item.
         * @param conn Connection to query.
         * @param parent Parent of this item.
         * @param name Contents of the first column of the item.
         * @param sql SQL statement.
         */
        toTemplateSQL(toConnection &conn, toTemplateItem *parent,
                      const QString &name, const QString &sql);
        /** Get connection of this item.
         * @return Reference to connection.
         */
        virtual toConnection &connection()
        {
            return *Connection;
        }
        /** Create a child of this item.
         * @param name Name of the child.
         * @return A newly created item.
         */
        virtual toTemplateItem *createChild(const QString &name)
        {
            return new toTemplateItem(this, name);
        }
        /** Reimplemented for internal reasons.
         */
        virtual void expand(void);
        friend class toTemplateSQLObject;
};


class toTemplateSetting
    : public QWidget
    , public Ui::toTemplateSetupUI
    , public toSettingTab
{
        Q_OBJECT;
        toTool *Tool;
    public:
        toTemplateSetting(toTool *tool, QWidget *parent, const char *name = 0);

    public slots:
        virtual void saveSetting(void);
        virtual void addFile(void);
        virtual void editFile(void);
        virtual void delFile(void);
};


class toTemplateAddFile : public QDialog, public Ui::toTemplateAddFileUI
{
        Q_OBJECT;

    public:
        toTemplateAddFile(QWidget *parent, const char *name = 0);

    public slots:
        virtual void browse(void);
        virtual void valid(void);
};

class toTemplateEdit : public QDialog,
    public Ui::toTemplateEditUI,
    public toHelpContext
{
        Q_OBJECT;

        std::map<QString, QString> &TemplateMap;
        std::map<QString, QString>::iterator LastTemplate;

    public:
        void connectList(bool conn);
        toTreeWidgetItem *findLast(void);
        void allocateItem(void);
        bool clearUnused(toTreeWidgetItem *first, const QString &pre);
        toTemplateEdit(std::map<QString, QString> &pairs, QWidget *parent, const char *name = 0);
        QString name(toTreeWidgetItem *item);

    public slots:
        virtual void updateFromMap(void);
        virtual void remove(void);
        virtual void preview(void);
        virtual void newTemplate(void);
        virtual void changeSelection(void);

};

#endif
