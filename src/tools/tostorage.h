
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

#ifndef TOSTORAGE_H
#define TOSTORAGE_H

#include "tools/toresultstorage.h"
#include "widgets/totoolwidget.h"
#include "core/toconfenum.h"

#include "ui_tostoragedatafileui.h"
#include "ui_tostoragedialogui.h"
#include "ui_tostoragetablespaceui.h"
#include "ui_todroptablespaceui.h"

#include <list>

#include <QDialog>
#include <QLabel>
#include "toresultextent.h"

class QCheckBox;
class QLabel;
class QLineEdit;
class QMenu;
class QPushButton;
class QRadioButton;
class QSpinBox;
class QSplitter;
class QTabWidget;
class toConnection;
class toFilesize;
class toResultStorage;
class toResultView;
class toStorageDefinition;
class toStorageDialog;
class QTableView;

namespace ToConfiguration
{
    class Storage : public ConfigContext
    {
            Q_OBJECT;
        public:
            Storage() : ConfigContext("Storage", ENUM_REF(Storage,OptionTypeEnum)) {};
            enum OptionTypeEnum
            {
                DispTablespacesBool  = 8000  // #define CONF_DISP_TABLESPACES
                                       , DispCoalescedBool          // #define CONF_DISP_COALESCED
                , DispExtentsBool            // #define CONF_DISP_EXTENTS
                , DispAvailableGraphBool         // #define CONF_DISP_AVAILABLEGRAPH
            };
            Q_ENUM(OptionTypeEnum)
            QVariant defaultValue(int option) const;
    };
};

class toStorageTablespace : public QWidget, public Ui::toStorageTablespaceUI
{
        Q_OBJECT

        bool Modify;
        bool LoggingOrig = false;
        bool OnlineOrig = false;
        bool PermanentOrig = false;

    public:
        toStorageTablespace(QWidget *parent = 0, const char *name = 0, toWFlags fl = {});

        std::list<QString> sql(void);
        bool allowStorage(void);

        friend class toStorageDialog;
    signals:
        void allowStorage(bool);
        void tempFile(bool);

    public slots:
        virtual void permanentToggle(bool);
        virtual void dictionaryToggle(bool);
        virtual void uniformToggle(bool);
        virtual void allowDefault(bool);
};

class toDropTablespace : public QWidget, public Ui::toDropTablespaceUI
{
        Q_OBJECT
    public:
        toDropTablespace(QWidget *parent = 0, const char *name = 0, toWFlags fl = {});
        std::list<QString> sql(void);
    signals:
        void validContent(bool);
};

class toStorageDatafile : public QWidget, public Ui::toStorageDatafileUI
{
        Q_OBJECT

        bool Modify;
        // what the file had when the window was filled, as the fields show it:
        // only what was changed since is sent
        qint64 InitialSizeOrig;
        qint64 NextSizeOrig;
        qint64 MaximumSizeOrig;
        bool AutoExtendOrig = false;
        bool UnlimitedMaxOrig = false;
        QString FilenameOrig;
        bool Tempfile;

    public:
        toStorageDatafile(bool tempFile, bool dispName,
                          QWidget *parent = 0, const char *name = 0, toWFlags fl = {});

        QString getName(void);
        std::list<QString> sql();

        friend class toStorageDialog;
    signals:
        void validContent(bool);

    public slots:
        virtual void browseFile(void);
        virtual void autoExtend(bool);
        virtual void setTempFile(bool temp)
        {
            Tempfile = temp;
        }

        virtual void maximumSize(bool);
        virtual void valueChanged(const QString &);
};

class toStorageDialog : public QDialog, public Ui::toStorageDialogUI
{
        Q_OBJECT
        enum
        {
            NewTablespace,
            NewDatafile,
            ModifyTablespace,
            ModifyDatafile,
            DropTablespace
        } Mode;
        QString TablespaceOrig;
        void Setup(void);
    public:
        toStorageDatafile *Datafile;
        toStorageTablespace *Tablespace;
        toStorageDefinition *Default;
        toDropTablespace *Drop;

        toStorageDialog(toConnection &conn, const QString &Tablespace, QWidget *parent);
        toStorageDialog(toConnection &conn, const QString &Tablespace,
                        const QString &file, QWidget *parent);
        toStorageDialog(const QString &tablespace, QWidget *parent, bool drop = false);

        std::list<QString> sql(void);
    public slots:
        void validContent(bool val);
        void allowStorage(bool val);
        virtual void displaySQL(void);
};


/*! \brief Display Tablespace content.
This class is used in Qt4 MVC architecture as a replacement
for too much slow toListView item based widget - it's about
70% faster.
toStorageObjectModel is read only model - there are no user
iteractions required.
See toStorage Objects and ObjectsModel.
See Qt4 docs to understand its MVC architecture.
\author Petr Vanek <petr@scribus.info>
*/
class toStorageObjectModel : public QAbstractTableModel
{
        Q_OBJECT

    public:
        toStorageObjectModel(QObject * parent = 0);
        ~toStorageObjectModel();

        /*! Set new data to display. Model is re-validated too.
        Values are converted from std::list to QList due the faster
        access with at() */
        void setValues(std::list<toStorageExtent::extentTotal> const& values);
        //! Current values
        QList<toStorageExtent::extentTotal> values()
        {
            return m_values;
        };

        int rowCount(const QModelIndex & parent = QModelIndex()) const;
        int columnCount(const QModelIndex & parent = QModelIndex()) const;

        //! Handle DisplayRole and AlignRole.
        QVariant data(const QModelIndex & index,
                      int role = Qt::DisplayRole) const;
        //! Readonly flags are set here.
        Qt::ItemFlags flags(const QModelIndex & index) const;
        //! Heading for horizontal and verticals labels. See HeaderData.
        QVariant headerData(int section,
                            Qt::Orientation orientation,
                            int role = Qt::DisplayRole) const;

    private:
        //! Summary of extents etc.
        QList<toStorageExtent::extentTotal> m_values;
        //! Strings to display as horizontal headers.
        QStringList HeaderData;
};


class toStorageAllocation;
class toStorageReader;

class toStorage : public toToolWidget
{
        Q_OBJECT

        toResultStorage *Storage;

        QTableView *Objects;
        toStorageObjectModel * ObjectsModel;
        toStorageExtent *Extents;
        QSplitter *ExtentParent;       // the map of extents this view had: kept, no longer shown

        toStorageAllocation *Allocation;
        toStorageReader *Reader;
        int WantedFile = 0;            // the file of the row chosen in the list, to be chosen in the view

        void showAllocation();
        bool fileAgrees();
        bool stillFile(const QString &file);
        void fileDisagrees();
        void showFile(int file);
        void forgetAllocation(const QString &said);

        QMenu *ToolMenu;

        QAction * UpdateAct;
        QAction *OnlineAct;
        QAction *OfflineAct;
        QAction *CoalesceAct;
        QAction *LoggingAct;
        QAction *EraseLogAct;
        QAction *ModTablespaceAct;
        QAction *ReadOnlyAct;
        QAction *ReadWriteAct;
        QAction *NewFileAct;
        QAction *MoveFileAct;
        QAction *ModFileAct;
        QAction *ExtentAct;
        QAction *TablespaceAct;
        QAction *DropTablespaceAct;
        QAction * CreateTablespaceAct;

    public:
        toStorage(QWidget *parent, toConnection &connection);
    private:
        /** Show the dialog; on OK run what it says then */
        void runDialog(class toStorageDialog &dialog, const QString &file = QString());
    public:

    public slots:
        void refresh(void);

        void coalesce(void);

        void online(void);
        void offline(void);

        void logging(void);
        void noLogging(void);

        void readWrite(void);
        void readOnly(void);

        void newDatafile(void);
        void newTablespace(void);
        void modifyTablespace(void);
        void modifyDatafile(void);
        void moveFile(void);
        void dropTablespace(void);

        void showExtent(bool);
        void showTablespaces(bool);
        void selectionChanged(void);
        void selectObject(const QModelIndex & current, const QModelIndex &);
        virtual void slotWindowActivated(toToolWidget* widget);
};

#endif
