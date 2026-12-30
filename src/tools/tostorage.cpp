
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

#include "core/toquestion.h"
#include "tools/tostorage.h"
#include "core/toicons.h"
#include <QtCore/QRegularExpression>
#include "ui_tostorageprefsui.h"
#include "tools/tostoragedefinition.h"
#include "tools/tostoragedata.h"
#include "tools/tostorageview.h"
#include "core/tolook.h"
#include "core/tochangeconnection.h"
#include "core/toconnectionsub.h"
#include "core/utils.h"
#include "core/totool.h"
#include "core/tosettingtab.h"
#include "editor/tomemoeditor.h"
#include "core/toglobalevent.h"
#include "core/toconfiguration.h"

#include <QTableView>
#include <QToolBar>
#include <QFileDialog>
#include <QSortFilterProxyModel>


#include "widgets/tohelp.h"

QVariant ToConfiguration::Storage::defaultValue(int option) const
{
    switch (option)
    {
        case DispTablespacesBool:
            return QVariant((bool)true);
        case DispCoalescedBool:
            return QVariant((bool)false);
        case DispExtentsBool:
            return QVariant((bool)true);    // what takes the space: quick to read, so there from the start
        case DispAvailableGraphBool:
            return QVariant((bool)true);
        default:
            Q_ASSERT_X( false, qPrintable(__QHERE__), qPrintable(QString("Context Storage un-registered enum value: %1").arg(option)));
            return QVariant();
    }
}

class toStorageSetting
    : public QWidget
    , public Ui::toStoragePrefsUI
    , public toSettingTab
{
        toTool *Tool;

    public:
        toStorageSetting(toTool *tool, QWidget* parent = 0, const char* name = 0);
        virtual void saveSetting(void);
};

toStorageSetting::toStorageSetting(toTool *tool, QWidget* parent, const char* name)
    : QWidget(parent)
    , toSettingTab("storage.html")
    , Tool(tool)
{
    setupUi(this);
    if (name)
        setObjectName(name);
    toSettingTab::loadSettings(this);
}

void toStorageSetting::saveSetting(void)
{
    toSettingTab::saveSettings(this);
}

class toStorageTool : public toTool
{
    protected:
        const char *iconName(void) override
        {
            return "tostorage";
        }
    public:
        toStorageTool()
            : toTool(50, "Storage Manager")
        { }
        bool canHandle(const toConnection &conn) override
        {
            return conn.providerIs("Oracle");
        }
        const char *menuItem() override
        {
            return "Storage Manager";
        }
        toToolWidget* toolWindow(QWidget *parent, toConnection &connection) override
        {
            return new toStorage(parent, connection);
        }
        QWidget *configurationTab(QWidget *parent) override
        {
            return new toStorageSetting(this, parent);
        }
        void closeWindow(toConnection &connection) override {};
    private:
        static ToConfiguration::Storage s_storageConf;
};

toDropTablespace::toDropTablespace(QWidget* parent, const char* name, toWFlags fl)
    : QWidget(parent, fl)
{
    setupUi(this);
    if (!name)
        setObjectName("toDropTablespace");
    else
        setObjectName(name);
}

std::list<QString> toDropTablespace::sql()
{
    std::list<QString> ret;
    if (IncludingObjectsCheck->isChecked())
    {
        Utils::toPush(ret, QString::fromLatin1("INCLUDING CONTENTS "));
        if (dataFileCheck->isChecked())
            Utils::toPush(ret, QString::fromLatin1("AND DATAFILES "));
        if (CascadeCheck->isChecked())
            Utils::toPush(ret, QString::fromLatin1("CASCADE CONSTRAINTS "));
    }
    else
        Utils::toPush(ret, QString::fromLatin1(""));
    return ret;
}


toStorageTablespace::toStorageTablespace(QWidget* parent, const char* name, toWFlags fl)
    : QWidget(parent, fl)
{
    setupUi(this);
    connect(DefaultStorage, &QCheckBox::toggled, this, &toStorageTablespace::allowDefault);
    connect(Permanent, &QCheckBox::toggled, this, &toStorageTablespace::permanentToggle);
    connect(Dictionary, &QRadioButton::toggled, this, &toStorageTablespace::dictionaryToggle);
    connect(LocalSelect, &QRadioButton::toggled, this, &toStorageTablespace::uniformToggle);
    Modify = false;

    if (!name)
        setObjectName("toStorageTablespace");
    else
        setObjectName(name);

    MinimumExtent->setTitle(tr("&Minimum Extent"));
    LocalUniform->setTitle(tr("Extent &Size"));
    LocalUniform->setValue(1024);
}

void toStorageTablespace::permanentToggle(bool val)
{
    try
    {
        emit tempFile(!val && !Dictionary->isChecked());
    }
    TOCATCH
}

void toStorageTablespace::dictionaryToggle(bool val)
{
    try
    {
        emit tempFile(!Permanent->isChecked() && !val);
        DefaultStorage->setEnabled(val);
        emit allowStorage(val);
    }
    TOCATCH
}

void toStorageTablespace::allowDefault(bool val)
{
    LocalAuto->setEnabled(!val);
    LocalSelect->setEnabled(!val);
    emit allowStorage(val);
}

bool toStorageTablespace::allowStorage(void)
{
    return DefaultStorage->isChecked();
}

void toStorageTablespace::uniformToggle(bool val)
{
    LocalUniform->setEnabled(val);
}

std::list<QString> toStorageTablespace::sql()
{
    std::list<QString> ret;
    QString str;
    if (ExtentGroup->isEnabled() && Dictionary->isChecked())
        Utils::toPush(ret, QString::fromLatin1("MINIMUM EXTENT ") + MinimumExtent->sizeString());

    if (Logging->isChecked() != LoggingOrig || !Modify)
    {
        if (Logging->isChecked())
            str = QString::fromLatin1("LOGGING");
        else
            str = QString::fromLatin1("NOLOGGING");
        Utils::toPush(ret, str);
    }
    if (Online->isChecked() != OnlineOrig || !Modify)
    {
        if (Online->isChecked())
            str = QString::fromLatin1("ONLINE");
        else
            str = QString::fromLatin1("OFFLINE");
        Utils::toPush(ret, str);
    }
    if (Permanent->isChecked() != PermanentOrig || !Modify)
    {
        if (Permanent->isChecked())
            str = QString::fromLatin1("PERMANENT");
        else
            str = QString::fromLatin1("TEMPORARY");
        Utils::toPush(ret, str);
    }
    if (ExtentGroup->isEnabled())
    {
        str = QString::fromLatin1("EXTENT MANAGEMENT ");
        if (Dictionary->isChecked())
            str.append(QString::fromLatin1("DICTIONARY"));
        else
        {
            str.append(QString::fromLatin1("LOCAL "));
            if (LocalAuto->isChecked())
                str.append(QString::fromLatin1("AUTOALLOCATE"));
            else
            {
                str.append(QString::fromLatin1("UNIFORM SIZE "));
                str.append(LocalUniform->sizeString());
            }
        }
        Utils::toPush(ret, str);
    }
    return ret;
}

toStorageDatafile::toStorageDatafile(bool temp, bool dispName, QWidget* parent, const char* name, toWFlags fl)
    : QWidget(parent, fl),
      Tempfile(temp)
{

    setupUi(this);
    connect(AutoExtend, &QCheckBox::toggled, this, &toStorageDatafile::autoExtend);
    connect(UnlimitedMax, &QCheckBox::toggled, this, &toStorageDatafile::maximumSize);
    connect(PushButton1, &QPushButton::clicked, this, &toStorageDatafile::browseFile);
    connect(Filename, &QLineEdit::textChanged, this, &toStorageDatafile::valueChanged);

    Modify = false;
    InitialSizeOrig = NextSizeOrig = MaximumSizeOrig = 0;

    if (!name)
        setObjectName("DataFile");
    else
        setObjectName(name);

    setWindowTitle(tr("Create datafile"));

    if (!dispName)
    {
        Name->hide();
        NameLabel->hide();
        Filename->setFocus();
    }
    else
        Name->setFocus();

    InitialSize->setTitle(tr("&Size"));
    NextSize->setTitle(tr("&Next"));
    MaximumSize->setTitle(tr("&Maximum size"));
}

std::list<QString> toStorageDatafile::sql(void)
{
    std::list<QString> ret;
    if (!Modify)
    {
        QString str;
        if (Tempfile)
            str = QString::fromLatin1("TEMPFILE '");
        else
            str = QString::fromLatin1("DATAFILE '");
        QString filename(Filename->text());
        filename.replace(QRegularExpression(QString::fromLatin1("'")), QString::fromLatin1("''"));
        str.append(filename);
        str.append(QString::fromLatin1("' SIZE "));
        str.append(InitialSize->sizeString());
        // (no REUSE: a file that is there already is not written over, the database refuses)
        str.append(QString::fromLatin1(" AUTOEXTEND "));
        if (AutoExtend->isChecked())
        {
            str.append(QString::fromLatin1("ON NEXT "));
            str.append(NextSize->sizeString());
            str.append(QString::fromLatin1(" MAXSIZE "));
            if (UnlimitedMax->isChecked())
                str.append(QString::fromLatin1("UNLIMITED"));
            else
            {
                str.append(MaximumSize->sizeString());
            }
        }
        else
            str.append(QString::fromLatin1("OFF"));
        Utils::toPush(ret, str);
    }
    else
    {
        QString str;
        if (Filename->text() != FilenameOrig)
        {
            // a quote in a file name doubled, as for a new file above
            str = QString::fromLatin1("RENAME FILE '");
            str += QString(FilenameOrig).replace(QChar('\''), QLatin1String("''"));
            str += QString::fromLatin1("' TO '");
            str += Filename->text().replace(QChar('\''), QLatin1String("''"));
            str += "'";
            Utils::toPush(ret, str);
        }
        if (InitialSize->value() != InitialSizeOrig)
        {
            if (Tempfile)
                str = QString::fromLatin1("TEMPFILE '");
            else
                str = QString::fromLatin1("DATAFILE '");
            str += Filename->text().replace(QChar('\''), QLatin1String("''"));
            str += QString::fromLatin1("' RESIZE ");
            str += InitialSize->sizeString();
            Utils::toPush(ret, str);
        }
        // the growth of the file, where any of it was changed
        const bool grows = AutoExtend->isChecked();
        if (grows != AutoExtendOrig
                || (grows && (NextSize->value() != NextSizeOrig || UnlimitedMax->isChecked() != UnlimitedMaxOrig
                              || (!UnlimitedMax->isChecked() && MaximumSize->value() != MaximumSizeOrig))))
        {
            if (Tempfile)
                str = QString::fromLatin1("TEMPFILE '");
            else
                str = QString::fromLatin1("DATAFILE '");
            str += Filename->text().replace(QChar('\''), QLatin1String("''"));
            str += QString::fromLatin1("' AUTOEXTEND ");
            if (grows)
            {
                str.append(QString::fromLatin1("ON NEXT "));
                str.append(NextSize->sizeString());
                str.append(QString::fromLatin1(" MAXSIZE "));
                if (UnlimitedMax->isChecked())
                    str.append(QString::fromLatin1("UNLIMITED"));
                else
                {
                    str.append(MaximumSize->sizeString());
                }
            }
            else
                str.append(QString::fromLatin1("OFF"));
            Utils::toPush(ret, str);
        }
    }
    return ret;
}

void toStorageDatafile::browseFile(void)
{
    QString str = TOFileDialog::getSaveFileName(this, tr("Open Storage File"), Filename->text(), QString::fromLatin1("*.dbf"));
    if (!str.isEmpty())
        Filename->setText(str);
}

void toStorageDatafile::autoExtend(bool val)
{
    if (val)
        MaximumSize->setEnabled(!UnlimitedMax->isChecked());
    else
        MaximumSize->setEnabled(false);
    UnlimitedMax->setEnabled(val);
    NextSize->setEnabled(val);
}

void toStorageDatafile::maximumSize(bool val)
{
    MaximumSize->setEnabled(!val);
}

QString toStorageDatafile::getName(void)
{
    if (!Name)
        throw tr("No name available");
    return Name->text();
}

void toStorageDatafile::valueChanged(const QString &)
{
    if ((Name->isHidden() || !Name->text().isEmpty()) &&
            !Filename->text().isEmpty())
        emit validContent(true);
    else
        emit validContent(false);
}

void toStorageDialog::Setup(void)
{
    // every constructor ends up here
    connect(ToolButton1, &QToolButton::clicked, this, &toStorageDialog::displaySQL);

    DialogTab->removeTab(DialogTab->indexOf(DefaultPage));
    toHelp::connectDialog(this);
}

// A size in KB as the dictionary's arithmetic gives it, whole: 64 bits, since
// a file of 2 TB has more KB than an int holds
static qint64 kilobytes(const toQValue &value)
{
    return qRound64(value.toDouble());
}

static toSQL SQLTablespaceInfo("toStorage:TablespaceInfo",
                               "SELECT min_extlen/1024,\n"
                               "       extent_management,\n"
                               "       contents,\n"
                               "       logging,\n"
                               "       status,\n"
                               "       initial_extent/1024,\n"
                               "       next_extent/1024,\n"
                               "       min_extents,\n"
                               "       max_extents,\n"
                               "       pct_increase\n"
                               "  FROM sys.dba_tablespaces\n"
                               " WHERE tablespace_name = :nam<char[70]>",
                               "Get information about a tablespace for the modify dialog, "
                               "must have same columns and bindings");

toStorageDialog::toStorageDialog(const QString &tablespace, QWidget *parent, bool drop)
    : QDialog(parent)//, "Storage Dialog", true)
{
    setupUi(this);

    Setup();
    OkButton->setEnabled(false);

    if (!tablespace.isNull())
    {
        TablespaceOrig = tablespace;
        if (!drop)
        {
            try
            {
                toQList result;
                result = toQuery::readQuery(toConnection::currentConnection(this), SQLTablespaceInfo, toQueryParams() << tablespace);
                if (result.size() != 10)
                    throw tr("Invalid response from query");

                Utils::toShift(result);
                QString dict = (QString)Utils::toShift(result);
                QString temp = (QString)Utils::toShift(result);

                Mode = NewDatafile;
                setWindowTitle(tr("Add datafile to %1").arg(tablespace));
                Tablespace = NULL;
                Default = NULL;
                Drop = NULL;
                Datafile = new toStorageDatafile(dict != QString::fromLatin1("DICTIONARY") &&
                                                 temp != QString::fromLatin1("PERMANENT") &&
                                                 temp != QString::fromLatin1("UNDO"), false, DialogTab);
                DialogTab->addTab(Datafile, tr("Datafile"));
                connect(Datafile, &toStorageDatafile::validContent, this, &toStorageDialog::validContent);
            }
            TOCATCH
        }
        else
        {
            Mode = DropTablespace;
            Tablespace = NULL;
            Default = NULL;
            Datafile = NULL;
            Drop = new toDropTablespace(DialogTab);
            // its options: the tab was given Datafile, which is null here, so they never showed
            DialogTab->addTab(Drop, tr("Drop Tablespace"));
            setWindowTitle(tr("Drop tablespace %1").arg(tablespace));
            connect(Drop, &toDropTablespace::validContent, this, &toStorageDialog::validContent);
            emit validContent(true);
        }
    }
    else
    {
        Mode = NewTablespace;
        setWindowTitle(tr("Add tablespace"));
        Datafile = new toStorageDatafile(false, true, DialogTab);
        DialogTab->addTab(Datafile, tr("Datafile"));
        Tablespace = new toStorageTablespace(DialogTab);
        DialogTab->addTab(Tablespace, tr("Tablespace"));
        Default = new toStorageDefinition(DialogTab);
        DialogTab->addTab(Default, tr("Default Storage"));
        Default->setEnabled(false);
        connect(Tablespace, qOverload<bool>(&toStorageTablespace::allowStorage), this, &toStorageDialog::allowStorage);
        connect(Tablespace, &toStorageTablespace::tempFile, Datafile, &toStorageDatafile::setTempFile);
        connect(Datafile, &toStorageDatafile::validContent, this, &toStorageDialog::validContent);
        // Default to locally managed extents. A locally managed SYSTEM
        // tablespace rules out dictionary management (ORA-12913, #27).
        Tablespace->LocalAuto->setChecked(true);
    }

}

toStorageDialog::toStorageDialog(toConnection &conn, const QString &tablespace, QWidget *parent)
    : QDialog(parent)//, "Storage Dialog", true)
{
    setupUi(this);

    Setup();
    try
    {
        Mode = ModifyTablespace;
        setWindowTitle(tr("Modify tablespace %1").arg(tablespace));
        Datafile = NULL;
        Tablespace = new toStorageTablespace(DialogTab);
        DialogTab->addTab(Tablespace, tr("Tablespace"));
        Default = new toStorageDefinition(DialogTab);
        DialogTab->addTab(Default, tr("Default Storage"));
        connect(Tablespace, qOverload<bool>(&toStorageTablespace::allowStorage), this, &toStorageDialog::allowStorage);

        toQList result = toQuery::readQuery(conn, SQLTablespaceInfo, toQueryParams() << tablespace);
        if (result.size() != 10)
            throw tr("Invalid response from query");
        Tablespace->MinimumExtent->setValue(kilobytes(Utils::toShift(result)));

        TablespaceOrig = tablespace;
        Tablespace->Modify = true;
        Default->setEnabled(false);
        if ( (QString)Utils::toShift(result) == "DICTIONARY")
            Tablespace->Dictionary->setChecked(true);
        else
        {
            Tablespace->DefaultStorage->setEnabled(false);
            Tablespace->LocalAuto->setChecked(true);
        }
        Tablespace->ExtentGroup->setEnabled(false);

        Tablespace->Permanent->setChecked( (QString)Utils::toShift(result) == "PERMANENT");
        Tablespace->Logging->setChecked( (QString)Utils::toShift(result) == "LOGGING");
        Tablespace->Online->setChecked( (QString)Utils::toShift(result) == "ONLINE");
        Tablespace->OnlineOrig = Tablespace->Online->isChecked();
        Tablespace->PermanentOrig = Tablespace->Permanent->isChecked();
        Tablespace->LoggingOrig = Tablespace->Logging->isChecked();

        Default->InitialSize->setValue(kilobytes(Utils::toShift(result)));
        Default->NextSize->setValue(kilobytes(Utils::toShift(result)));
        Default->InitialExtent->setValue(Utils::toShift(result).toInt());
        int num = Utils::toShift(result).toInt();
        if (num == 0)
            Default->UnlimitedExtent->setChecked(true);
        else
            Default->MaximumExtent->setValue(num);
        Default->PCTIncrease->setValue(Utils::toShift(result).toInt());
    }
    catch (const QString &str)
    {
        Utils::toStatusMessage(str);
        reject();
    }
}

static toSQL SQLDatafileInfo("toStorage:DatafileInfo",
                             "SELECT bytes/1024,\n"
                             "       autoextensible,\n"
                             "       bytes/blocks*increment_by/1024,\n"
                             "       maxbytes/1024\n"
                             "  FROM (SELECT bytes,autoextensible,blocks,increment_by,maxbytes,file_name,tablespace_name\n"
                             "          FROM sys.dba_data_files\n"
                             "         WHERE tablespace_name = :nam<char[70]>\n"
                             "           AND file_name = :fil<char[1500]>\n"
                             "         UNION\n"
                             "        SELECT bytes,autoextensible,blocks,increment_by,maxbytes,file_name,tablespace_name\n"
                             "          FROM sys.dba_temp_files\n"
                             "         WHERE tablespace_name = :nam<char[70]>\n"
                             "           AND file_name = :fil<char[1500]>)",
                             "Get information about a datafile for the modify dialog, "
                             "must have same columns and bindings",
                             "0801");

toStorageDialog::toStorageDialog(toConnection &conn, const QString &tablespace,
                                 const QString &filename, QWidget *parent)
    : QDialog(parent)//, "Storage Dialog", true)
{
    setupUi(this);

    Setup();
    try
    {
        Mode = ModifyDatafile;

        toQList result;
        result = toQuery::readQuery(toConnection::currentConnection(this), SQLTablespaceInfo, toQueryParams() << tablespace);
        if (result.size() != 10)
            throw tr("Invalid response from query");

        Utils::toShift(result);
        QString dict = (QString)Utils::toShift(result);
        QString temp = (QString)Utils::toShift(result);

        Datafile = new toStorageDatafile(dict != QString::fromLatin1("DICTIONARY") &&
                                         temp != QString::fromLatin1("PERMANENT") &&
                                         temp != QString::fromLatin1("UNDO"), true, DialogTab);
        DialogTab->addTab(Datafile, tr("Datafile"));
        setWindowTitle(tr("Modify datafile of %1").arg(tablespace));
        Tablespace = NULL;
        Default = NULL;

        result = toQuery::readQuery(conn, SQLDatafileInfo, toQueryParams() << tablespace << filename);

        if (result.size() != 4)
            throw tr("Invalid response from query (Wanted 4, got %1 entries) for %2.%3").
            arg(result.size()).arg(tablespace).arg(filename);
        Datafile->Name->setText(tablespace);
        Datafile->Name->setEnabled(false);
        Datafile->Modify = true;
        Datafile->FilenameOrig = filename;
        Datafile->Filename->setText(filename);
        Datafile->InitialSize->setValue(kilobytes(Utils::toShift(result)));
        if (!(Utils::toShift(result).displayData() == QString::fromLatin1("NO")))
        {
            Datafile->AutoExtend->setChecked(true);
            Datafile->NextSize->setValue(kilobytes(Utils::toShift(result)));
        }
        else
            Utils::toShift(result);

        const qint64 num = kilobytes(Utils::toShift(result));
        if (num == 0)
        {
            Datafile->UnlimitedMax->setChecked(true);
            Datafile->MaximumSize->setEnabled(false);
        }
        else
        {
            Datafile->UnlimitedMax->setChecked(false);
            Datafile->MaximumSize->setValue(num);
        }
        Datafile->InitialSizeOrig = Datafile->InitialSize->value();
        Datafile->NextSizeOrig = Datafile->NextSize->value();
        Datafile->MaximumSizeOrig = Datafile->MaximumSize->value();
        Datafile->AutoExtendOrig = Datafile->AutoExtend->isChecked();
        Datafile->UnlimitedMaxOrig = Datafile->UnlimitedMax->isChecked();
    }
    catch (const QString &str)
    {
        Utils::toStatusMessage(str);
        reject();
    }
}

void toStorageDialog::validContent(bool val)
{
    OkButton->setEnabled(val);
}

void toStorageDialog::allowStorage(bool val)
{
    Default->setEnabled(val);
}

void toStorageDialog::displaySQL(void)
{
    std::list<QString> lines = sql();
    QString res;
    for (std::list<QString>::iterator i = lines.begin(); i != lines.end(); i++)
    {
        res += *i;
        res += QString::fromLatin1(";\n");
    }
    if (res.length() > 0)
    {
        toMemoEditor memo(this, res, -1, -1, true, true);
        memo.exec();
    }
    else
        Utils::toStatusMessage(tr("No changes made"));
}

std::list<QString> toStorageDialog::sql(void)
{
    try
    {
        std::list<QString> ret;
        switch (Mode)
        {
            case DropTablespace:
                {
                    QString start = QString::fromLatin1("DROP TABLESPACE \"");
                    start += TablespaceOrig;
                    start += QString::fromLatin1("\" ");
                    if (Drop)
                    {
                        std::list<QString> lst = Drop->sql();
                        for (std::list<QString>::iterator i = lst.begin(); i != lst.end(); i++)
                        {
                            start += QString::fromLatin1(" ");
                            start += *i;
                        }
                    }
                    Utils::toPush(ret, start);
                }
                break;
            case ModifyDatafile:
                {
                    QString start = QString::fromLatin1("ALTER DATABASE ");
                    std::list<QString> lst = Datafile->sql();
                    for (std::list<QString>::iterator i = lst.begin(); i != lst.end(); i++)
                    {
                        QString t = start;
                        t += *i;
                        Utils::toPush(ret, t);
                    }
                }
                break;
            case ModifyTablespace:
                {
                    QString start = QString::fromLatin1("ALTER TABLESPACE \"");
                    start += TablespaceOrig;
                    start += QString::fromLatin1("\" ");
                    std::list<QString> lst = Tablespace->sql();
                    for (std::list<QString>::iterator i = lst.begin(); i != lst.end(); i++)
                    {
                        QString t = start;
                        t += *i;
                        Utils::toPush(ret, t);
                    }
                    if (Tablespace->allowStorage())
                    {
                        start += QString::fromLatin1("DEFAULT ");
                        std::list<QString> lst = Default->sql();
                        for (std::list<QString>::iterator i = lst.begin(); i != lst.end(); i++)
                        {
                            QString t = start;
                            t += *i;
                            Utils::toPush(ret, t);
                        }
                    }
                }
                break;
            case NewDatafile:
                {
                    QString start = QString::fromLatin1("ALTER TABLESPACE \"");
                    start += TablespaceOrig;
                    start += QString::fromLatin1("\" ADD ");
                    std::list<QString> lst = Datafile->sql();
                    for (std::list<QString>::iterator i = lst.begin(); i != lst.end(); i++)
                    {
                        start += QString::fromLatin1(" ");
                        start += *i;
                    }
                    Utils::toPush(ret, start);
                }
                break;
            case NewTablespace:
                {
                    QString start = QString::fromLatin1("CREATE TABLESPACE \"");
                    start += Datafile->getName().toUpper();
                    start += QString::fromLatin1("\" ");
                    std::list<QString> lst = Datafile->sql();
                    {
                        for (std::list<QString>::iterator i = lst.begin(); i != lst.end(); i++)
                        {
                            start += QString::fromLatin1(" ");
                            start += *i;
                        }
                    }
                    lst = Tablespace->sql();
                    for (std::list<QString>::iterator i = lst.begin(); i != lst.end(); i++)
                    {
                        start += QString::fromLatin1(" ");
                        start += *i;
                    }
                    if (Tablespace->allowStorage())
                    {
                        start += QString::fromLatin1(" DEFAULT");
                        lst = Default->sql();
                        for (std::list<QString>::iterator i = lst.begin(); i != lst.end(); i++)
                        {
                            start += QString::fromLatin1(" ");
                            start += *i;
                        }
                    }
                    Utils::toPush(ret, start);
                }
                break;
        }
        return ret;
    }
    catch (const QString &str)
    {
        Utils::toStatusMessage(str);
        std::list<QString> ret;
        return ret;
    }
}

ToConfiguration::Storage toStorageTool::s_storageConf;

static toStorageTool StorageTool;

toStorage::toStorage(QWidget *main, toConnection &connection)
    : toToolWidget(StorageTool, "storage.html", main, connection, "toStorage")
{
    using namespace ToConfiguration;

    QToolBar *toolbar = Utils::toAllocBar(this, tr("Storage manager"));
    layout()->addWidget(toolbar);

    UpdateAct = new QAction(toIcons::icon("refresh"),
                            tr("Refresh"), this);
    connect(UpdateAct, &QAction::triggered, this, &toStorage::refresh);
    UpdateAct->setShortcut(QKeySequence::Refresh);
    toolbar->addAction(UpdateAct);

    toolbar->addSeparator();

    ExtentAct = new QAction(toIcons::icon("storageextents"),
                            tr("Show what takes the space"), this);
    ExtentAct->setCheckable(true);
    bool extents = toConfigurationNewSingle::Instance().option(ToConfiguration::Storage::DispExtentsBool).toBool();
    if (extents)
        ExtentAct->setChecked(true);
    toolbar->addAction(ExtentAct);
    connect(ExtentAct, &QAction::toggled, this, &toStorage::showExtent);
    ExtentAct->setObjectName("storageShowAllocation");
    ExtentAct->setToolTip(tr("Show what takes the space of the chosen tablespace."));

    TablespaceAct = new QAction(toIcons::icon("tostorage"),
                                tr("Show tablespaces or just datafiles."), this);
    TablespaceAct->setCheckable(true);
    bool tablespaces = toConfigurationNewSingle::Instance().option(ToConfiguration::Storage::DispTablespacesBool).toBool();
    if (tablespaces)
        TablespaceAct->setChecked(true);
    toolbar->addAction(TablespaceAct);
    connect(TablespaceAct, &QAction::toggled, this, &toStorage::showTablespaces);
    TablespaceAct->setToolTip(tr("Show tablespaces or just datafiles."));

    toolbar->addSeparator();

    OnlineAct = new QAction(toIcons::icon("online"),
                            tr("Take tablespace online"), this);
    connect(OnlineAct, &QAction::triggered, this, &toStorage::online);
    toolbar->addAction(OnlineAct);

    OfflineAct = new QAction(toIcons::icon("offline"),
                             tr("Take tablespace offline"), this);
    connect(OfflineAct, &QAction::triggered, this, &toStorage::offline);
    toolbar->addAction(OfflineAct);

    toolbar->addSeparator();

    LoggingAct = new QAction(toIcons::icon("logging"),
                             tr("Set tablespace default to logging"), this);
    connect(LoggingAct, &QAction::triggered, this, &toStorage::logging);
    toolbar->addAction(LoggingAct);

    EraseLogAct = new QAction(toIcons::icon("eraselog"),
                              tr("Set tablespace default to no logging"), this);
    connect(EraseLogAct, &QAction::triggered, this, &toStorage::noLogging);
    toolbar->addAction(EraseLogAct);

    toolbar->addSeparator();

    ReadWriteAct = new QAction(toIcons::icon("writetablespace"),
                               tr("Allow read write access to tablespace"), this);
    connect(ReadWriteAct, &QAction::triggered, this, &toStorage::readWrite);
    toolbar->addAction(ReadWriteAct);

    ReadOnlyAct = new QAction(toIcons::icon("readtablespace"),
                              tr("Set tablespace to read only"), this);
    connect(ReadOnlyAct, &QAction::triggered, this, &toStorage::readOnly);
    toolbar->addAction(ReadOnlyAct);

    toolbar->addSeparator();

    ModTablespaceAct = new QAction(toIcons::icon("modtablespace"),
                                   tr("Modify tablespace"), this);
    connect(ModTablespaceAct, &QAction::triggered, this, &toStorage::modifyTablespace);
    toolbar->addAction(ModTablespaceAct);

    DropTablespaceAct = new QAction(toIcons::icon("droptablespace"),
                                    tr("Drop tablespace"), this);
    connect(DropTablespaceAct, &QAction::triggered, this, &toStorage::dropTablespace);
    toolbar->addAction(DropTablespaceAct);

    ModFileAct = new QAction(toIcons::icon("modfile"),
                             tr("Modify file"), this);
    connect(ModFileAct, &QAction::triggered, this, &toStorage::modifyDatafile);
    toolbar->addAction(ModFileAct);

    toolbar->addSeparator();

    CreateTablespaceAct = new QAction(toIcons::icon("addtablespace"),
                                      tr("Create new tablespace"), this);
    connect(CreateTablespaceAct, &QAction::triggered, this, &toStorage::newTablespace);
    toolbar->addAction(CreateTablespaceAct);

    NewFileAct = new QAction(toIcons::icon("addfile"),
                             tr("Add datafile to tablespace"), this);
    connect(NewFileAct, &QAction::triggered, this, &toStorage::newDatafile);
    toolbar->addAction(NewFileAct);

    toolbar->addSeparator();

    CoalesceAct = new QAction(toIcons::icon("coalesce"),
                              tr("Coalesce tablespace"), this);
    connect(CoalesceAct, &QAction::triggered, this, &toStorage::coalesce);
    toolbar->addAction(CoalesceAct);

    MoveFileAct = new QAction(toIcons::icon("movefile"),
                              tr("Move datafile"), this);
    connect(MoveFileAct, &QAction::triggered, this, &toStorage::moveFile);
    toolbar->addAction(MoveFileAct);

    toolbar->addWidget(new Utils::toSpacer());

    new toChangeConnection(toolbar);

    QSplitter *splitter = new QSplitter(Qt::Vertical, this);
    splitter->setChildrenCollapsible(false);
    layout()->addWidget(splitter);

    Storage = new toResultStorage(toConfigurationNewSingle::Instance().option(ToConfiguration::Storage::DispAvailableGraphBool).toBool(),
                                  splitter);
    ExtentParent = new QSplitter(Qt::Horizontal, splitter);
    Objects = new QTableView(ExtentParent);
    ObjectsModel = new toStorageObjectModel(this);
    QSortFilterProxyModel * proxyModel = new QSortFilterProxyModel(this);
    proxyModel->setSourceModel(ObjectsModel);
    Objects->setModel(proxyModel);
    Objects->setSortingEnabled(true);
    Objects->setSelectionBehavior(QAbstractItemView::SelectRows);
    Objects->setSelectionMode(QAbstractItemView::SingleSelection);

    Extents = new toStorageExtent(ExtentParent);
    Storage->setSelectionMode(toTreeWidget::Single);

    connect(Objects->selectionModel(),
            &QItemSelectionModel::currentRowChanged,
            this,
            &toStorage::selectObject);

    // The map of every extent read the whole list of extents, which can take
    // minutes; the allocation view answers the same questions from sums
    ExtentParent->hide();

    Allocation = new toStorageAllocation(toLook::theme() == toLook::Theme::Flow ? toStorageAllocation::Flow
                                         : toStorageAllocation::Classic, splitter);
    Allocation->setObjectName("storageAllocation");
    Reader = new toStorageReader(this);
    connect(Reader, &toStorageReader::changed, this, &toStorage::showAllocation);
    connect(Reader, &toStorageReader::finished, this, &toStorage::showAllocation);
    connect(Allocation, &toStorageAllocation::fileChosen, this, &toStorage::showFile);
    connect(Allocation, &toStorageAllocation::lastSegmentWanted, this, [this](int file)
    {
        Allocation->freeView()->setLastSegment(QString());
        Allocation->freeView()->setAsking(true);
        Reader->askLast(file);
    });
    connect(Allocation, &toStorageAllocation::lastSegmentStopped, this, [this](int)
    {
        Reader->stopLast();
        Allocation->freeView()->setAsking(false);
    });
    connect(Reader, &toStorageReader::lastAnswered, this, [this](int file, const QString &text)
    {
        if (Allocation->freeView()->file() != file)
            return;
        Allocation->freeView()->setAsking(false);
        Allocation->freeView()->setLastSegment(text);
    });
    Allocation->setSaid(tr("Choose a tablespace or a file to see what takes its space."));
    // another connection: what was read belongs to the last one
    connect(this, qOverload<>(&toToolWidget::connectionChange), this, [this]()
    {
        // the list too: a name chosen there would be used for a statement on the new connection
        Storage->forget();
        refresh();
        selectionChanged();
    });
    // a file pressed in the view is the file chosen in the list: the buttons act on one file, the one shown
    connect(Allocation, &toStorageAllocation::filePressed, this, [this](int file)
    {
        const QString tablespace = Reader->tablespace();
        if (Storage->chosenFile() == file && Storage->chosenTablespace() == tablespace)
            return;
        if (Storage->chooseFile(tablespace, file))
            return;
        // the list was read before this file came to be: no file is left chosen there, so no button acts on another
        Storage->chooseTablespace(tablespace);
        Allocation->balance()->chooseFile(file);
        Utils::toStatusMessage(tr("The list above does not have this file yet. Refresh to act on it."), false, false);
    });
    // the list needs a few rows, the view its picture and the file under it
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(2, 2);
    splitter->setSizes({ 1000, 0, 2000 });
    if (!extents)
        Allocation->hide();

    if (!tablespaces)
        Storage->setOnlyFiles(true);

    connect(Storage, qOverload<>(&toResultStorage::selectionChanged), this, &toStorage::selectionChanged);

    ToolMenu = NULL;
    // connect(toMainWidget()->workspace(), SIGNAL(subWindowActivated(QMdiSubWindow *)),
    //         this, SLOT(windowActivated(QMdiSubWindow *)));

    refresh();
    selectionChanged();
    setFocusProxy(Storage);
}


void toStorage::slotWindowActivated(toToolWidget* widget)
{
    if (!widget)
        return;
    if (widget == this)
    {
        if (!ToolMenu)
        {
            ToolMenu = new QMenu(tr("&Storage"), this);

            ToolMenu->addAction(UpdateAct);

            ToolMenu->addSeparator();

            ToolMenu->addAction(OnlineAct);
            ToolMenu->addAction(OfflineAct);

            ToolMenu->addSeparator();

            ToolMenu->addAction(LoggingAct);
            ToolMenu->addAction(EraseLogAct);

            ToolMenu->addSeparator();

            ToolMenu->addAction(ReadWriteAct);
            ToolMenu->addAction(ReadOnlyAct);

            ToolMenu->addSeparator();

            ToolMenu->addAction(DropTablespaceAct);
            ToolMenu->addAction(ModTablespaceAct);
            ToolMenu->addAction(ModFileAct);
            ToolMenu->addAction(NewFileAct);

            ToolMenu->addSeparator();

            ToolMenu->addAction(CoalesceAct);
            ToolMenu->addAction(MoveFileAct);

            toGlobalEventSingle::Instance().addCustomMenu(ToolMenu);
        }
    }
    else
    {
        delete ToolMenu;
        ToolMenu = NULL;
    }
}

void toStorage::refresh(void)
{
    Storage->showCoalesced(toConfigurationNewSingle::Instance().option(ToConfiguration::Storage::DispCoalescedBool).toBool());
    Storage->query("", toQueryParams());
    // the list comes back with nothing chosen, and what the view showed may no longer hold
    forgetAllocation(QString());
}

void toStorage::coalesce(void)
{
    try
    {
        QString str;
        toConnectionSubLoan conn(connection());
        str = QString::fromLatin1("ALTER TABLESPACE \"");
        str.append(Storage->currentTablespace());
        str.append(QString::fromLatin1("\" COALESCE"));
        conn.execute(str);
        refresh();
    }
    TOCATCH
}

void toStorage::online(void)
{
    try
    {
        QString str;
        toConnectionSubLoan conn(connection());
        str = QString::fromLatin1("ALTER TABLESPACE \"");
        str.append(Storage->currentTablespace());
        str.append(QString::fromLatin1("\" ONLINE"));
        conn.execute(str);
        refresh();
    }
    TOCATCH
}

void toStorage::logging(void)
{
    try
    {
        QString str;
        toConnectionSubLoan conn(connection());
        str = QString::fromLatin1("ALTER TABLESPACE \"");
        str.append(Storage->currentTablespace());
        str.append(QString::fromLatin1("\" LOGGING"));
        conn.execute(str);
        refresh();
    }
    TOCATCH
}

void toStorage::noLogging(void)
{
    try
    {
        QString str;
        toConnectionSubLoan conn(connection());
        str = QString::fromLatin1("ALTER TABLESPACE \"");
        str.append(Storage->currentTablespace());
        str.append(QString::fromLatin1("\" NOLOGGING"));
        conn.execute(str);
        refresh();
    }
    TOCATCH
}

void toStorage::readOnly(void)
{
    try
    {
        QString str;
        toConnectionSubLoan conn(connection());
        str = QString::fromLatin1("ALTER TABLESPACE \"");
        str.append(Storage->currentTablespace());
        str.append(QString::fromLatin1("\" READ ONLY"));
        conn.execute(str);
        refresh();
    }
    TOCATCH
}

void toStorage::readWrite(void)
{
    try
    {
        QString str;
        toConnectionSubLoan conn(connection());
        str = QString::fromLatin1("ALTER TABLESPACE \"");
        str.append(Storage->currentTablespace());
        str.append(QString::fromLatin1("\" READ WRITE"));
        conn.execute(str);
        refresh();
    }
    TOCATCH
}

void toStorage::offline(void)
{
    try
    {
        QString reason;
        QString dsc = tr("Select mode to take tablespace %1 offline.").arg(Storage->currentTablespace());
        switch (Utils::toAskUser(this, QMessageBox::Information, tr("Tablespace offline"), dsc, QStringList() << tr("Normal") << tr("Temporary") << tr("Cancel")))
        {
            case 0:
                reason = QString::fromLatin1("NORMAL");
                break;
            case 1:
                reason = QString::fromLatin1("TEMPORARY");
                break;
            default:
                return ;
        }
        QString str;
        toConnectionSubLoan conn(connection());
        str = QString::fromLatin1("ALTER TABLESPACE \"");
        str.append(Storage->currentTablespace());
        str.append(QString::fromLatin1("\" OFFLINE "));
        str.append(reason);
        conn.execute(str);
        refresh();
    }
    TOCATCH
}

void toStorage::selectionChanged(void)
{
    OfflineAct->setEnabled(false);
    OnlineAct->setEnabled(false);
    CoalesceAct->setEnabled(false);
    LoggingAct->setEnabled(false);
    EraseLogAct->setEnabled(false);
    ModTablespaceAct->setEnabled(false);
    DropTablespaceAct->setEnabled(false);
    NewFileAct->setEnabled(false);
    MoveFileAct->setEnabled(false);
    ModFileAct->setEnabled(false);
    ReadOnlyAct->setEnabled(false);
    ReadWriteAct->setEnabled(false);

    toTreeWidgetItem *item = Storage->selectedItem();
    if (item)
    {
        const QString tablespace = Storage->chosenTablespace();
        WantedFile = Storage->chosenFile();
        if (item->parent() || Storage->onlyFiles())
        {
            item = item->parent();
            MoveFileAct->setEnabled(true);
            ModFileAct->setEnabled(true);
        }

        if (!Allocation->isHidden() && !tablespace.isEmpty())
        {
            if (tablespace != Reader->tablespace())
            {
                forgetAllocation(tr("Reading %1...").arg(tablespace));
                Reader->read(connection(), tablespace);
            }
            else if (WantedFile && Reader->file(WantedFile).id == WantedFile)
            {
                Allocation->balance()->chooseFile(WantedFile);
                WantedFile = 0;     // done: a later answer of the reader must not go back to it
            }
            if (!fileAgrees())
                fileDisagrees();
        }

        if (item)
        {
            toTreeWidgetItem *child = item->firstChild();
            if (!child)
            {
                OnlineAct->setEnabled(true);
                OfflineAct->setEnabled(true);
                ReadWriteAct->setEnabled(true);
                ReadOnlyAct->setEnabled(true);
            }
            else
            {
                if (child->text(1) == QString::fromLatin1("OFFLINE"))
                    OnlineAct->setEnabled(true);
                else if (child->text(1) == QString::fromLatin1("ONLINE"))
                {
                    OfflineAct->setEnabled(true);
                    if (child->text(2) == QString::fromLatin1("READ ONLY"))
                        ReadWriteAct->setEnabled(true);
                    else
                        ReadOnlyAct->setEnabled(true);
                }
            }
            if (item->text(4) == QString::fromLatin1("LOGGING"))
                EraseLogAct->setEnabled(true);
            else
                LoggingAct->setEnabled(true);

            if (item->text(10) != QString::fromLatin1("100%"))
                CoalesceAct->setEnabled(true);
        }
        NewFileAct->setEnabled(true);
        ModTablespaceAct->setEnabled(true);
        DropTablespaceAct->setEnabled(true);
    }
    if (ToolMenu)
    {
    }
}

// What the dialog says is taken after the user has filled it in and said
// OK: taken before, the statements were those of its defaults (and "Add
// datafile" asked for an empty list, so it never ran at all)
// file: the data file the dialog is about, when it is about one. The view's files may arrive while the
// dialog is open, so the row is judged again before anything is sent.
void toStorage::runDialog(toStorageDialog &dialog, const QString &file)
{
    if (!dialog.exec())
        return;
    if (!file.isEmpty() && !stillFile(file))
        return;
    const std::list<QString> lst = dialog.sql();
    if (lst.empty())
        return;
    toConnectionSubLoan conn(connection());
    for (const QString &statement : lst)
        conn.execute(statement);
    refresh();
}

void toStorage::newDatafile(void)
{
    try
    {
        toStorageDialog newFile(Storage->currentTablespace(), this);

        runDialog(newFile);
    }
    TOCATCH
}

void toStorage::newTablespace(void)
{
    try
    {
        toStorageDialog newSpace(QString(), this);

        runDialog(newSpace);
    }
    TOCATCH
}

void toStorage::dropTablespace(void)
{
    try
    {
        const QString tablespace = Storage->currentTablespace();
        toStorageDialog dropSpace(tablespace, this, true);
        if (!dropSpace.exec())
            return;
        const std::list<QString> lst = dropSpace.sql();
        if (lst.empty())
            return;
        // the statement itself, named, before it runs: it cannot be undone
        if (toQuestion::ask(this, QMessageBox::Warning, tr("Drop tablespace %1").arg(tablespace),
                            tr("Run this? It cannot be undone.\n\n%1").arg(lst.front()),
                            QMessageBox::Yes | QMessageBox::No, QMessageBox::No, toQuestion::Destroys) != QMessageBox::Yes)
            return;
        toConnectionSubLoan conn(connection());
        for (const QString &statement : lst)
            conn.execute(statement);
        refresh();
    }
    TOCATCH
}

void toStorage::modifyTablespace(void)
{
    try
    {
        toStorageDialog modifySpace(connection(), Storage->currentTablespace(), this);

        runDialog(modifySpace);
    }
    TOCATCH
}

void toStorage::modifyDatafile(void)
{
    if (!fileAgrees())
    {
        fileDisagrees();
        return;
    }
    try
    {
        const QString file = Storage->currentFilename();
        toStorageDialog modifySpace(connection(), Storage->currentTablespace(), file, this);

        runDialog(modifySpace, file);
    }
    TOCATCH
}

void toStorage::moveFile(void)
{
    if (!fileAgrees())
    {
        fileDisagrees();
        return;
    }
    try
    {
        QString orig = Storage->currentFilename();
        QString file = TOFileDialog::getSaveFileName(this, tr("Rename Data File"), orig, QString::fromLatin1("*.dbf"));
        if (!file.isEmpty() && file != orig && stillFile(orig))
        {
            QString str;
            toConnectionSubLoan conn(connection());
            str = QString::fromLatin1("ALTER TABLESPACE \"");
            str.append(Storage->currentTablespace());
            str.append(QString::fromLatin1("\" RENAME DATAFILE '"));
            orig.replace(QRegularExpression(QString::fromLatin1("'")), QString::fromLatin1("''"));
            file.replace(QRegularExpression(QString::fromLatin1("'")), QString::fromLatin1("''"));
            str.append(orig);
            str.append(QString::fromLatin1("' TO '"));
            str.append(file);
            str.append(QString::fromLatin1("'"));
            conn.execute(str);
            refresh();
        }
    }
    TOCATCH
}

void toStorage::selectObject(const QModelIndex & current, const QModelIndex &)
{
    QModelIndex ix = current;
    if (ix.isValid())
    {
//      toStorageExtent::extentTotal ce = ObjectsModel->values().at(ix.row());
        toStorageExtent::extentTotal ce = ObjectsModel->values().at(
                                              ix.model()->headerData(ix.row(), Qt::Vertical).toInt() - 1);
        Extents->highlight(ce.Owner, ce.Table, ce.Partition);
    }
}

void toStorage::showExtent(bool ena)
{
    if (ena)
    {
        Allocation->show();
        selectionChanged();
    }
    else
    {
        Allocation->hide();
        forgetAllocation(QString());
    }
}

// Nothing of the last tablespace stays: not its figures, not a question on its way, not an answer
void toStorage::forgetAllocation(const QString &said)
{
    Reader->clear();
    Allocation->freeView()->setFile(toStorageSpace::DataFile(), toStorageSpace::FileFree());
    Allocation->setSaid(said.isEmpty() ? tr("Choose a tablespace or a file to see what takes its space.") : said);
}

// What was read so far of the tablespace: the view fills section by section
// Whether the file row chosen in the list is the file the view has read under that number: the same
// stored path, letter for letter. True while the view has nothing to compare with.
bool toStorage::fileAgrees()
{
    const int file = Storage->chosenFile();
    const QString tablespace = Storage->chosenTablespace();
    if (!file || Allocation->isHidden() || tablespace != Reader->tablespace() || Reader->picture().files.isEmpty())
        return true;
    QString listed;
    try
    {
        listed = Storage->currentFilename();
    }
    catch (...)
    {
        return false;
    }
    const toStorageSpace::DataFile known = Reader->file(file);
    return known.id == file && known.name == listed;
}

// After a dialog: the row chosen is still the one the dialog was opened for, and still agrees.
bool toStorage::stillFile(const QString &file)
{
    QString now;
    try
    {
        now = Storage->currentFilename();
    }
    catch (...)
    {
    }
    if (now == file && fileAgrees())
        return true;
    fileDisagrees();
    return false;
}

void toStorage::fileDisagrees()
{
    WantedFile = 0;
    MoveFileAct->setEnabled(false);
    ModFileAct->setEnabled(false);
    Utils::toStatusMessage(tr("The list no longer agrees with the files of %1. Refresh it to act on this file.").arg(Reader->tablespace()),
                           false, false);
}

void toStorage::showAllocation()
{
    const toStorageSpace::Picture &picture = Reader->picture();
    if (picture.files.isEmpty())
    {
        // settled with no file to show: the reason, or that there is none
        if (!Reader->reading() && !picture.tablespace.isEmpty())
            Allocation->setSaid(!picture.kindsSaid.isEmpty() ? picture.kindsSaid
                                : tr("No data files are listed for %1.").arg(picture.tablespace));
        return;
    }
    Allocation->setPicture(picture);
    int file = Allocation->balance()->chosenFile();
    if (WantedFile && Reader->file(WantedFile).id == WantedFile)
        file = WantedFile;
    else if (WantedFile)
    {
        // the file chosen in the list is gone from the tablespace: its buttons must not stay lit for it
        WantedFile = 0;
        Storage->chooseTablespace(picture.tablespace);
        Utils::toStatusMessage(tr("The file chosen is no longer among the files of %1. Refresh the list.").arg(picture.tablespace), false, false);
    }
    // the files may come after the row was chosen: the row is judged again now
    if (!fileAgrees())
        fileDisagrees();
    if (Reader->file(file).id != file || !file)
        file = picture.files.first().id;
    WantedFile = 0;
    if (Allocation->balance()->chosenFile() != file)
        Allocation->balance()->chooseFile(file);     // tells showFile()
    else
        showFile(file);
}

void toStorage::showFile(int file)
{
    if (Reader->askedFile() && Reader->askedFile() != file)
        Reader->stopLast();
    QString said;
    const toStorageSpace::FileFree free = Reader->freeOf(file, &said);
    const bool same = Allocation->freeView()->file() == file;
    const QString last = Allocation->freeView()->lastSegment();
    const bool asking = same && Allocation->freeView()->asking();
    if (!free.known && said.isEmpty())
        said = tr("Reading the free space...");
    Allocation->freeView()->setFile(Reader->file(file), free, said);
    Allocation->freeView()->setAsking(asking);
    if (same)
        Allocation->freeView()->setLastSegment(last);
}

void toStorage::showTablespaces(bool tab)
{
    Storage->setOnlyFiles(!tab);
}


toStorageObjectModel::toStorageObjectModel(QObject * parent)
    : QAbstractTableModel(parent)
{
    m_values.clear();
    HeaderData << tr("Owner") << tr("Segment") << tr("Partition") << tr("Extents") << tr("Blocks");
}

toStorageObjectModel::~toStorageObjectModel()
{
}

void toStorageObjectModel::setValues(std::list<toStorageExtent::extentTotal> const& values)
{
    beginResetModel();
    m_values.clear();
    for (std::list<toStorageExtent::extentTotal>::const_iterator i = values.begin(); i != values.end(); ++i)
        m_values.append((*i));
    endResetModel();
}

int toStorageObjectModel::rowCount(const QModelIndex & parent) const
{
    return m_values.size();
}

int toStorageObjectModel::columnCount(const QModelIndex & parent)  const
{
    return 5;
}

QVariant toStorageObjectModel::data(const QModelIndex & index, int role) const
{
    if (!index.isValid())
        return QVariant();

    if (role == Qt::TextAlignmentRole)
    {
        if (index.column() == 3 || index.column() == 4)
            return Qt::AlignRight;
        else
            return Qt::AlignLeft;
    }

    if (role == Qt::DisplayRole)
    {
        toStorageExtent::extentTotal e = m_values.at(index.row());
        switch (index.column())
        {
            case 0:
                return e.Owner;
                break;
            case 1:
                return e.Table;
                break;
            case 2:
                return e.Partition;
                break;
            case 3:
                return e.Extents;
                break;
            case 4:
                return e.Size;
                break;
            default:
                return "Never should go here";
        };
    };
    // safe return
    return QVariant();
}

Qt::ItemFlags toStorageObjectModel::flags(const QModelIndex & index) const
{
    return Qt::ItemIsSelectable | Qt::ItemIsEnabled;
}

QVariant toStorageObjectModel::headerData(int section, Qt::Orientation orientation, int role)  const
{
    if (role != Qt::DisplayRole)
        return QVariant();
    if (orientation == Qt::Horizontal)
        return HeaderData.at(section);
    else
        return QString("%1").arg(section + 1);
}
