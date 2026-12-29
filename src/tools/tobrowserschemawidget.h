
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

#ifndef TOBROWSERSCHEMAWIDGET_H
#define TOBROWSERSCHEMAWIDGET_H

#include <QtCore/QRegularExpression>
#include <QTreeView>

#include "toresulttableview.h"

class toCodeModel;


/*! \brief A base class for "object schema browsers" used in toBrowser m_objectsMap.
It's inherited in toBrowserSchemaTableView and toBrowserSchemaCodeBrowser.
toBrowser is using toBrowserSchemaTableView as a wrapper for toResultTableView
and toBrowserSchemaCodeBrowser as a common widget with QTreeView with its toCodeModel.
All inherited classes *must* implement pure virtual method to behave correctly
in the toBrowser.
\author Petr Vanek <petr@scribus.info>
*/
class toBrowserSchemaBase
{
    protected:
        bool ForceRequery; // Next query MUST be from database rather than from cache

    public:
        toBrowserSchemaBase() : ForceRequery(false) {};
        virtual ~toBrowserSchemaBase() {};

        //! \brief Return currently selected object name.
        virtual QString objectName() = 0;

        //! \brief Reset widget data depending on new schema and/or filter.
        virtual void refreshWithParams(const QString & schema, const QString & filter) = 0;

        void forceRequery(void)
        {
            ForceRequery = true;
        }
};


/*! \brief Wrapper for toResultTableView to display plain SQL results in the
toBrowser as a table.
\author Petr Vanek <petr@scribus.info>
*/
class toBrowserSchemaTableView : public toResultTableView,
    public toBrowserSchemaBase
{
        Q_OBJECT

        QString ObjectType; // What type of object is displayed (TABLE, VIEW etc.)
        QString Schema;
        // The object last chosen here, and the schema it is of: a list read
        // again has no row chosen, and what the pages beside it show would
        // have no name.
        QString Kept, KeptSchema, ListSchema;
        void chooseKept();
        bool chooseRow(const QString &name);
        bool namesOfAnotherKind();

    public:
        toBrowserSchemaTableView(QWidget * parent = 0, const QString &type = 0);

        QString objectName();

        void refreshWithParams(const QString & schema, const QString & filter);

        //! \brief The schema whose objects are listed.
        QString shownSchema() const
        {
            return ListSchema;
        }

        //! \brief Choose an object of the list; when the list is still being read, once it is there.
        void choose(const QString &name);

    private slots:
        void updateCache(void);
};


/*! \brief This widget implements DB Code Objects tree structure for
toBrowser. All Code objects are displayed as a tree items with
improved functionality of its leafs (e.g. for packages etc.).
QTreeView is joined with toCodeModel for display.
\author Petr Vanek <petr@scribus.info>
*/
class toBrowserSchemaCodeBrowser : public QTreeView,
    public toBrowserSchemaBase
{
        Q_OBJECT

    public:
        toBrowserSchemaCodeBrowser(QWidget * parent = 0);
        QString objectName();
        //! \brief Returns uppercased item's db object type.
        QString objectType();
        /** The code object chosen: its name, and its type as ALL_OBJECTS has it
         *  ("PACKAGE BODY" for the body of a package); whole when a package or a
         *  type itself is chosen, spec and body. False when a heading is chosen. */
        bool chosenCode(QString &name, QString &type, bool &whole);
        /** After a compile: the statuses of the chosen object's parts, by type
         *  as ALL_OBJECTS has them, for the marks in the list */
        void setChosenStatus(const QMap<QString, QString> &status);
        void refreshWithParams(const QString & schema, const QString & filter);

        /**
         * Set a filter to this list.
         *
         * @param filter The new filter or NULL if no filter is to be used.
         */
        void setFilter(toViewFilter *filter);

        /** Show only the objects whose name fits the pattern of the filter
         * field (see core/tonamefilter.h). The headings and what is under an
         * object (a package's parts) stay. */
        void setNameFilter(const QRegularExpression &pattern);

        /** Show the code of one kind only, as a list without its heading:
         *  "PACKAGE", "PROCEDURE", "FUNCTION", "TYPE"; empty for all of them
         *  under their headings */
        void showCategory(const QString &type);

    private:
        void applyNameFilter();
        void applyCategory();
        void chooseKept();
        QString m_category;
        // the object chosen when the list was last read anew, to choose it again
        QString m_keptSchema, m_keptName, m_keptType, m_keptPart;

        toCodeModel *m_model;
        toViewFilter *m_filter;
        QRegularExpression m_nameFilter;
};

#endif
