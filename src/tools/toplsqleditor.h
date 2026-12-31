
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

#pragma once

#include "core/totool.h"
#include "editor/todebugtext.h"

// Complete types for the signatures moc generates code for
Q_MOC_INCLUDE("widgets/totreewidget.h")
//#include "tosqlparse.h"
//#include "tools/toplsqleditor.h"

class QTreeWidget;
class QSplitter;
class QTreeWidgetItem;

class toTreeWidgetItem;
class toTreeWidget;
class toPLSQL;
class toPLSQLWidget;

/*! \brief An editor widget for PL/SQL Editor.
*/
class toPLSQLEditor: public toDebugText
{
    Q_OBJECT
    typedef toDebugText super;

public:
    toPLSQLEditor(QWidget *parent = 0);

    void setEditor(toPLSQL * pEditor)
    {
        Editor = pEditor;
    }

    enum CompilationType
    {
        Production,
        Warning,
        Debug  // with debug information, for the PL/SQL Debugger
    };

    void setData(const QString &schema, const QString &type, const QString &data);

    const QString &schema(void) const
    {
        return Schema;
    }
    const QString &object(void) const
    {
        return Object;
    }
    void setType(const QString &type)
    {
        setData(Schema, type, Object);
    }
    void setSchema(const QString &schema)
    {
        setData(schema, Type, Object);
    }
    const QString &type(void) const
    {
        return Type;
    }
    void clear(void) override;

    bool readData(toConnection &connection/*, toTreeWidget **/);
    /** Whether the last readData() found source of the object. */
    bool sourceRead() const { return SourceRead; }
    // "Discard" was answered for this text in the close that is under way:
    // a save of the other part does not write it
    bool discarded() const { return Discarded; }
    void setDiscarded(bool discarded) { Discarded = discarded; }
    bool readErrors(toConnection &connection);
    /** Compiles the text into the schema it names, else into the one of the
     *  object the sheet holds; a sheet that holds none goes where the schema
     *  box of the PL/SQL Editor says. */
    bool compile(CompilationType t);

    void setFilename(const QString &file);
    QString const& filename(void) const;

signals:
    void errorsChanged(const QString & type, const QMultiMap<int, QString> & values, const bool cleanup = false);
    void warningsChanged(const QMap<int, QString> values);
    void contentChanged();

protected:
    toPLSQLWidget * parent_widget;
    QString Schema;
    QString Object;
    QString Type;

    QString Filename;
    bool SourceRead = false;
    // The unit's source as the database held it when this tab last looked
    // (when it read the unit, or after its own Compile), and which unit
    // that was: a Compile over a source that is another one by then asks.
    QString StoredOwner, StoredType, StoredName, StoredSource;
    bool StoredKnown = false;
    // the tab compiled the unit and could not read what the database then held
    bool StoredUnread = false;
    /** The source the database holds for a unit now; empty for one that is
     *  not there. False when it could not be read. @param behind read
     *  behind this tab's own compile */
    bool storedNow(const QString &owner, const QString &type, const QString &name, QString &source, bool behind = false);
    bool Discarded = false;

    static int ID;

    // Re-implement this in order to handle saving of
    // package specification and body in one file
    bool editSave(bool askfile) override;
public:
    /** Write this sheet to fn by the rule of Save: as .pls a package or type
     *  goes there with its other part. askfile: the file was chosen now
     *  (Save As). why: the reason when nothing was saved. */
    bool saveTo(const QString &fn, bool askfile, QString &why);
protected:

    // Pointer to a parent PLSQLEditor tool.
    // This is later used when saving one part of package (spec or body) to
    // find another part and save it as well (if set like that in preferences).
    toPLSQL *Editor = nullptr;

    // Error raised when CALLING compilation (as opposed to errors found during compilation)
    // Example: ORA-02303: cannot drop or replace a type with type or table dependents
    QString compilation_error;
    // the line of the editor that Oracle's line 1 of the errors is, less one
    int ErrorLineOffset = 0;
};

/*! \brief A main widget for PL/SQL Editor.
It handles all Content and Messages cooperation with Editor.
*/
class toPLSQLWidget : public QWidget
{
    Q_OBJECT

public:
    toPLSQLWidget(QWidget * parent = 0);
    ~toPLSQLWidget();

    toPLSQLEditor* editor()
    {
        return m_editor;
    };

public slots:
    void applyResult(const QString &, const QMultiMap<int, QString>&, const bool = false);
    // expands or colapses results pane depending on number of errors, warnings etc.
    void resizeResults(void);

private:
    QTreeWidget * m_result;
    toPLSQLEditor * m_editor;

    QSplitter * m_splitter;

    QTreeWidgetItem * m_errItem;    // main branch of errors
    QTreeWidgetItem * m_warnItem;   // main branch of warnings
    QTreeWidgetItem * m_staticItem; // main branch of static check observations

    // Count of errors, warnings and static check observations. Values are set after
    // compilation in function readErrors and after static check execution.
    // Count is used to auto-hide/display pane displaying list of errors, warnings etc.
    // Placed here because values are used not only after compiling, but also after
    // static code check and vice versa.
    int errorCount, warningCount, staticCount;

    // TODO parse
    // void updateArguments(toSQLParse::statement &statements, toTreeWidgetItem *parent);
    // void updateContent(toSQLParse::statement &statements, toTreeWidgetItem *parent, const QString &id = QString());
    void updateContent(toPLSQLEditor* editor);
    // removes all errors, warnings and static check messages from result pane
    void cleanupResults(const QString & type = NULL);
    void setCount(const QString & type, const int count);

private slots:
    void goToError(QTreeWidgetItem *, QTreeWidgetItem *);
    void updateContent()
    {
        updateContent(m_editor);
    };
    void changeContent(toTreeWidgetItem *);
};
