
/* BEGIN_COMMON_COPYRIGHT_HEADER
 *
 * TOra - An Oracle Toolkit for DBA's and developers
 *
 * Shared/mixed copyright is held throughout files in this product
 *
 * Portions Copyright (C) 2000-2001 Underscore AB
 * Portions Copyright (C) 2003-2005 Quest Software, Inc.
 * Portions Copyright (C) 2004-2009 Numerous Other Contributors
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation;  either version 2 of
 * the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.
 *
 *      As a special exception, you have permission to link this program
 *      with the Oracle Client libraries and distribute executables, as long
 *      as you follow the requirements of the GNU GPL in regard to all of the
 *      software in the executable aside from Oracle client libraries.
 *
 *      Specifically you are not permitted to link this program with the
 *      Qt/UNIX, Qt/Windows or Qt Non Commercial products of TrollTech.
 *      And you are not permitted to distribute binaries compiled against
 *      these libraries.
 *
 *      You may link this product with any GPL'd Qt library.
 *
 * All trademarks belong to their respective owners.
 *
 * END_COMMON_COPYRIGHT_HEADER */

#ifndef TOPROJECT_H
#define TOPROJECT_H

#include "config.h"
#include "totemplate.h"

#include <map>

#include <QString>
#include <QAction>


class toProjectTemplateItem : public toTemplateItem
{
    QString Filename;
    int Order;
    void setup(const QString &name, bool open);
    int order(bool asc);

public:
    toProjectTemplateItem(toTemplateItem *item,
                          toTreeWidgetItem *after,
                          QString name,
                          bool open = true);
    toProjectTemplateItem(toTreeWidget *item,
                          QString name = QString::null,
                          bool open = true);

    virtual QString key(int col, bool asc) const;

    const QString &filename(void) const
    {
        return Filename;
    }
    void setFilename(const QString &file);
    bool project(void);
    virtual void selected(void);
    toProjectTemplateItem *previousSibling(void);

    virtual QWidget *selectedWidget(QWidget *parent);
};

class toProject : public QWidget
{
    Q_OBJECT;

    toProjectTemplateItem *Root;
    QAction               *DelFile;
    toTreeWidget            *Project;

    std::map<toTreeWidgetItem *, toProjectTemplateItem *> ItemMap;

    void update(toProjectTemplateItem *sourceparent, toResultViewItem *parent);
    QString generateSQL(toProjectTemplateItem *item);

public:
    toProject(toProjectTemplateItem *top, QWidget *parent);
    ~toProject();

    void selectItem(toProjectTemplateItem *);

public slots:
    void update(void);
    void addFile(void);
    void delFile(void);
    void newProject(void);
    void saveProject(void);
    void generateSQL(void);
    void selectionChanged(void);
    void moveDown(void);
    void moveUp(void);
};


class toProjectTemplate : public QObject, public toTemplateProvider
{
    Q_OBJECT;

    toProjectTemplateItem *Root;
    std::map<QString, QString> Import;

    QAction *AddFile;
    QAction *DelFile;

    toProject *Details;

public:
    toProjectTemplate(void)
        : QObject(0)
    	, toTemplateProvider("project")
    	, Root(NULL)
    	, AddFile(NULL)
    	, DelFile(NULL)
    	, Details(NULL)
    {
        setObjectName("projecttemplate");
    }

    virtual void exportData(std::map<QString, QString> &data, const QString &prefix);
    virtual void importData(std::map<QString, QString> &data, const QString &prefix);

    virtual void insertItems(toTreeWidget *parent, QToolBar *toolbar);
    virtual void removeItems(toTreeWidgetItem *item);

    virtual toProject *selectedWidget(QWidget *parent);

    virtual toProjectTemplateItem *root(void)
    {
        return Root;
    }

    friend class toProject;

public slots:
    void addFile();
    void delFile();
    void changeItem(toTreeWidgetItem *item);
};

#endif
