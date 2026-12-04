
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

#include "tools/toresultcols.h"

#include "core/utils.h"
#include "widgets/toresultcolscomment.h"
#include "core/tosql.h"
#include "core/toquery.h"
#include "core/toconnection.h"
#include "core/toconnectiontraits.h"

#include <QtCore/QRegularExpression>
#include <QCheckBox>
#include <QLabel>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QScrollArea>
#include <QApplication>
#include "tools/toresulttableview.h"

//static toSQL SQLComment(
//    "toResultCols:Comments",
//    "SELECT Column_name,Comments FROM sys.All_Col_Comments\n"
//    " WHERE Owner = :f1<char[100]>\n"
//    "   AND Table_Name = :f2<char[100]>",
//    "Display column comments");

//static toSQL SQLCommentPG(
//    "toResultCols:Comments",
//    "SELECT a.attname,\n"
//    "       pg_catalog.col_description ( a.attrelid,\n"
//    "                                    a.attnum )\n"
//    "  FROM pg_catalog.pg_attribute a,\n"
//    "       pg_class c,\n"
//    "       pg_namespace n\n"
//    " WHERE n.nspname = :f1<char[100]>\n"
//    "   AND c.relname = :f2<char[100]>\n"
//    "   AND c.relkind = 'r'::\"char\"\n"
//    "   AND c.relnamespace = n.OID\n"
//    "   AND a.attrelid = c.OID\n"
//    "   AND a.attnum > 0\n"
//    "   AND NOT a.attisdropped",
//    "",
//    "0701",
//    "QPSQL");

//static toSQL SQLCommentTD(
//    "toResultCols:Comments",
//    "SELECT c.columnname,\n"
//    "       c.commentstring\n"
//    "  FROM dbc.COLUMNS c\n"
//    " WHERE trim ( databasename ) = trim ( :f1<char[100]> )\n"
//    "   AND trim ( tablename ) = trim ( :f2<char[100]> )",
//    "",
//    "",
//    "Teradata");

static toSQL SQLTableCommentMySQL(
    "toResultCols:TableComment",
    "SHOW TABLE STATUS FROM :f1<backquote> LIKE :f2<char[100]>",
    "Display Table comment",
    "0401",
    "QMYSQL");


static toSQL SQLTableCommentTD(
    "toResultCols:TableComment",
    "SELECT c.commentstring\n"
    "  FROM dbc.tables c\n"
    " WHERE trim ( databasename ) = trim ( :f1<char[100]> )\n"
    "   AND trim ( tablename ) = trim ( :f2<char[100]> )",
    "",
    "",
    "Teradata");

static toSQL SQLTableComment(
    "toResultCols:TableComment",
    "SELECT Comments FROM sys.All_Tab_Comments\n"
    " WHERE Owner = :f1<char[100]>\n"
    "   AND Table_Name = :f2<char[100]>",
    "");

// sql must return a row even if there's no comment for the table
static toSQL SQLTableCommentPG(
    "toResultCols:TableComment",
    "SELECT d.description\n"
    "  FROM pg_class c\n"
    "  LEFT OUTER JOIN pg_description d\n"
    "    ON d.objoid = c.OID,\n"
    "       pg_namespace n\n"
    " WHERE n.nspname = :f1<char[100]>\n"
    "   AND c.relname = :f2<char[100]>\n"
    "   AND c.relkind = 'r'::\"char\"\n"
    "   AND c.relnamespace = n.OID\n"
    "   AND d.objsubid = 0",
    "",
    "0701",
    "QPSQL");

static toSQL SQLTableColumns(
    "toResultCols:ListCols",
    "SELECT column_name AS \"Column Name\",\n"
    // the type as Oracle writes it, with the length in characters where the
    // column counts in characters (it showed the bytes: CHAR(10 CHAR) as
    // CHAR (40) in AL32UTF8), and without the padding of a fixed-width display
    "       CASE\n"
    "         WHEN data_type IN ('CHAR', 'VARCHAR2')\n"
    "           THEN data_type || '(' || DECODE(char_used, 'C', char_length || ' CHAR', data_length) || ')'\n"
    "         WHEN data_type IN ('NCHAR', 'NVARCHAR2') THEN data_type || '(' || char_length || ')'\n"
    "         WHEN data_type IN ('RAW', 'UROWID') THEN data_type || '(' || data_length || ')'\n"
    "         WHEN data_type = 'NUMBER' AND data_precision IS NULL THEN DECODE(data_scale, 0, 'INTEGER', 'NUMBER')\n"
    "         WHEN data_type = 'NUMBER'\n"
    "           THEN 'NUMBER(' || data_precision || DECODE(NVL(data_scale, 0), 0, NULL, ',' || data_scale) || ')'\n"
    "         ELSE data_type\n"
    "       END AS \"Data Type\",\n"
    "       data_default AS \"Default\",\n"
    "       DECODE ( nullable,\n"
    "                'N',\n"
    "                'NOT NULL',\n"
    "                NULL ) AS \"NULL\",\n"
    "       decode(HISTOGRAM, 'NONE', null, HISTOGRAM) as \"Histogram\", \n"
    "       ( SELECT comments\n"
    "           FROM sys.All_Col_Comments c\n"
    "          WHERE c.owner = tc.owner\n"
    "            AND c.table_name = tc.table_name\n"
    "            AND c.column_name = tc.column_name ) AS \"Comment\"\n"
    "  FROM sys.all_tab_columns tc\n"
    " WHERE owner = :f1<char[100]>\n"
    "   AND table_name = :f2<char[100]>\n"
    " ORDER BY column_id\n",
    "List table columns and defaults.",
    "1000");

static toSQL SQLTableColumns8(
    "toResultCols:ListCols",
    "SELECT column_name AS \"Column Name\",\n"
    "       RPAD ( DECODE ( data_type,\n"
    "         'NUMBER',\n"
    "         DECODE ( data_precision,\n"
    "    NULL,\n"
    "    DECODE ( data_scale,\n"
    "      0,\n"
    "      'INTEGER',\n"
    "      'NUMBER   ' ),\n"
    "    'NUMBER   ' ),\n"
    "         'RAW',\n"
    "         'RAW      ',\n"
    "         'CHAR',\n"
    "         'CHAR     ',\n"
    "         'NCHAR',\n"
    "         'NCHAR    ',\n"
    "         'UROWID',\n"
    "         'UROWID   ',\n"
    "         'VARCHAR2',\n"
    "         'VARCHAR2 ',\n"
    "         data_type ) ||\n"
    "       DECODE ( data_type,\n"
    "         'DATE',\n"
    "         NULL,\n"
    "         'LONG',\n"
    "         NULL,\n"
    "         'NUMBER',\n"
    "         DECODE ( data_precision,\n"
    "    NULL,\n"
    "    NULL,\n"
    "    '(' ),\n"
    "         'RAW',\n"
    "         '(',\n"
    "         'CHAR',\n"
    "         '(',\n"
    "         'NCHAR',\n"
    "         '(',\n"
    "         'UROWID',\n"
    "         '(',\n"
    "         'VARCHAR2',\n"
    "         '(',\n"
    "         'NVARCHAR2',\n"
    "         '(',\n"
    "         NULL ) ||\n"
    "       DECODE ( data_type,\n"
    "         'RAW',\n"
    "         data_length,\n"
    "         'CHAR',\n"
    "         data_length,\n"
    "         'UROWID',\n"
    "         data_length,\n"
    "         'VARCHAR2',\n"
    "         data_length,\n"
    "         'NUMBER',\n"
    "         data_precision,\n"
    "         NULL ) ||\n"
    "       DECODE ( data_type,\n"
    "         'NUMBER',\n"
    "         DECODE ( TO_CHAR ( data_precision ),\n"
    "    NULL,\n"
    "    NULL,\n"
    "    DECODE ( TO_CHAR ( data_scale ),\n"
    "      NULL,\n"
    "      NULL,\n"
    "      0,\n"
    "      NULL,\n"
    "      ',' || data_scale ) ) ) ||\n"
    "       DECODE ( data_type,\n"
    "         'DATE',\n"
    "         NULL,\n"
    "         'LONG',\n"
    "         NULL,\n"
    "         'NUMBER',\n"
    "         DECODE ( data_precision,\n"
    "    NULL,\n"
    "    NULL,\n"
    "    ')' ),\n"
    "         'RAW',\n"
    "         ')',\n"
    "         'CHAR',\n"
    "         ')',\n"
    "         'NCHAR',\n"
    "         ')',\n"
    "         'UROWID',\n"
    "         ')',\n"
    "         'VARCHAR2',\n"
    "         ')',\n"
    "         'NVARCHAR2',\n"
    "         ')',\n"
    "         NULL ),\n"
    "       32 ) AS \"Data Type\",\n"
    "       data_default AS \"Default\",\n"
    "       DECODE ( nullable,\n"
    "  'N',\n"
    "  'NOT NULL',\n"
    "  NULL ) AS \"NULL\",\n"
    "       ( SELECT comments\n"
    "    FROM sys.All_Col_Comments c\n"
    "   WHERE c.owner = tc.owner\n"
    "     AND c.table_name = tc.table_name\n"
    "     AND c.column_name = tc.column_name ) AS \"Comment\"\n"
    "  FROM sys.all_tab_columns tc\n"
    " WHERE owner = :f1<char[100]>\n"
    "   AND table_name = :f2<char[100]>\n"
    " ORDER BY column_id",
    "",
    "0800");

// PostgreSQL: the headings and values of the Oracle grid ("NOT NULL" or
// nothing under NULL); the default holds identity and generated columns
// as their DDL says them. Tables, partitioned tables, views, materialized
// views and foreign tables.
static toSQL SQLTableColumnsPG(
    "toResultCols:ListCols",
    "SELECT a.attname AS \"Column Name\",\n"
    "       pg_catalog.format_type ( a.atttypid,\n"
    "                                a.atttypmod ) AS \"Data Type\",\n"
    "       CASE WHEN a.attidentity = 'a' THEN 'GENERATED ALWAYS AS IDENTITY'\n"
    "            WHEN a.attidentity = 'd' THEN 'GENERATED BY DEFAULT AS IDENTITY'\n"
    "            WHEN a.attgenerated = 's' THEN 'GENERATED ALWAYS AS (' || pg_catalog.pg_get_expr ( d.adbin, d.adrelid ) || ') STORED'\n"
    "            ELSE pg_catalog.pg_get_expr ( d.adbin, d.adrelid ) END AS \"Default\",\n"
    "       CASE WHEN a.attnotnull THEN 'NOT NULL' END AS \"NULL\",\n"
    "       pg_catalog.col_description ( a.attrelid,\n"
    "                                    a.attnum ) AS \"Comment\"\n"
    "  FROM pg_catalog.pg_attribute a\n"
    "  JOIN pg_catalog.pg_class c ON c.oid = a.attrelid\n"
    "  JOIN pg_catalog.pg_namespace n ON n.oid = c.relnamespace\n"
    "  LEFT JOIN pg_catalog.pg_attrdef d ON d.adrelid = a.attrelid AND d.adnum = a.attnum\n"
    " WHERE n.nspname = :f1<char[100]>\n"
    "   AND c.relname = :f2<char[100]>\n"
    "   AND c.relkind IN ( 'r', 'p', 'v', 'm', 'f' )\n"
    "   AND a.attnum > 0\n"
    "   AND NOT a.attisdropped\n"
    " ORDER BY a.attnum",
    "",
    "1000",
    "QPSQL");

static toSQL SQLTableColumnsTD(
    "toResultCols:ListCols",
    "SELECT c.columnname AS \"Name\",\n"
    "       c.columntitle AS \"Title\",\n"
    "       c.columntype AS \"Type\",\n"
    "       c.defaultvalue AS \"Default Value\",\n"
    "       c.nullable AS \"Null\",\n"
    "       c.createtimestamp AS \"Created\",\n"
    "       c.lastaltertimestamp AS \"Last Modified\",\n"
    "       c.CommentString AS \"Comment\"\n"
    "  FROM dbc.COLUMNS c\n"
    " WHERE trim ( databasename ) = trim ( :f1<char[100]> )\n"
    "   AND trim ( tablename ) = trim ( :f2<char[100]> )\n"
    " ORDER BY 1",
    "",
    "",
    "Teradata");

static toSQL SQLTableColumnsMySql3(
    "toResultCols:ListCols",
    "SHOW FULL COLUMNS FROM :f1<noquote>",
    "",
    "0323",
    "QMYSQL");

// The columns of Oracle's grid, with the key and the extra of SHOW COLUMNS.
// The default as it would be written: MySQL keeps a literal unquoted, so a
// string of 'NULL' would look like no default at all; an expression default
// (DEFAULT_GENERATED) is shown as it is. Generated columns show their
// expression, as Oracle shows a virtual column's.
static toSQL SQLTableColumnsMySql(
    "toResultCols:ListCols",
    "SELECT c.column_name AS `Column Name`,\n"
    "       c.column_type AS `Data Type`,\n"
    "       CASE\n"
    "         WHEN c.generation_expression LIKE '(%' THEN concat('AS ', c.generation_expression)\n"
    "         WHEN c.generation_expression <> '' THEN concat('AS (', c.generation_expression, ')')\n"
    "         WHEN c.column_default IS NULL THEN NULL\n"
    "         WHEN c.extra LIKE '%DEFAULT_GENERATED%' THEN c.column_default\n"
    "         WHEN c.data_type IN ('char', 'varchar', 'tinytext', 'text', 'mediumtext', 'longtext',\n"
    "                              'enum', 'set', 'date', 'datetime', 'timestamp', 'time', 'year')\n"
    "           THEN quote(c.column_default)\n"
    "         ELSE c.column_default\n"
    "       END AS `Default`,\n"
    "       IF(c.is_nullable = 'NO', 'NOT NULL', NULL) AS `NULL`,\n"
    "       nullif(c.column_key, '') AS `Key`,\n"
    "       nullif(trim(replace(c.extra, 'DEFAULT_GENERATED', '')), '') AS `Extra`,\n"
    "       s.histogram->>'$.\"histogram-type\"' AS `Histogram`,\n"
    "       c.collation_name AS `Collation`,\n"
    "       nullif(c.column_comment, '') AS `Comment`\n"
    "  FROM information_schema.columns c\n"
    "  LEFT JOIN information_schema.column_statistics s\n"
    "    ON s.schema_name = c.table_schema\n"
    "   AND s.table_name = c.table_name\n"
    "   AND s.column_name = c.column_name\n"
    " WHERE c.table_schema = :f1<char[101]>\n"
    "   AND c.table_name = :f2<char[101]>\n"
    " ORDER BY c.ordinal_position",
    "",
    "0800",
    "QMYSQL");

// MariaDB writes the default quoted already, and no default as the word NULL;
// its histograms are in mysql.column_stats, which few logins may read
static toSQL SQLTableColumnsMariaDb(
    "toResultCols:ListCols",
    "SELECT c.column_name AS `Column Name`,\n"
    "       c.column_type AS `Data Type`,\n"
    "       CASE\n"
    "         WHEN c.generation_expression <> '' THEN concat('AS (', c.generation_expression, ')')\n"
    "         WHEN c.column_default IS NULL OR c.column_default = 'NULL' THEN NULL\n"
    "         ELSE c.column_default\n"
    "       END AS `Default`,\n"
    "       IF(c.is_nullable = 'NO', 'NOT NULL', NULL) AS `NULL`,\n"
    "       nullif(c.column_key, '') AS `Key`,\n"
    "       nullif(c.extra, '') AS `Extra`,\n"
    "       c.collation_name AS `Collation`,\n"
    "       nullif(c.column_comment, '') AS `Comment`\n"
    "  FROM information_schema.columns c\n"
    " WHERE c.table_schema = :f1<char[101]>\n"
    "   AND c.table_name = :f2<char[101]>\n"
    " ORDER BY c.ordinal_position",
    "",
    "0000",
    "QMARIADB");

toResultCols::toResultCols(QWidget *parent, const char *name, toWFlags f)
    : QWidget(parent, f)
    , SQL(SQLTableColumns)
{
    setup(name);
}

toResultCols::toResultCols(toSQL const& sql, QWidget *parent, const char *name, toWFlags f)
    : QWidget(parent, f)
    , SQL(sql) // SQL(SQLTableColumns)
{
    setup(name);
}

void toResultCols::setup(const char *name)
{
    if (name)
        setObjectName(name);
    else
        setObjectName("toResultCols");

    toResult::setSQL(SQL);

    QVBoxLayout *vbox = new QVBoxLayout;
    QWidget     *box  = new QWidget(this);
    QHBoxLayout *hbox = new QHBoxLayout;

    Title = new QLabel(box);
    hbox->addWidget(Title);
    Title->setSizePolicy(QSizePolicy(QSizePolicy::Minimum,
                                     QSizePolicy::Maximum));

    Comment = new QLabel(box);
    Comment->setWordWrap(true);
    hbox->addWidget(Comment);
    Comment->setSizePolicy(QSizePolicy(QSizePolicy::Expanding,
                                       QSizePolicy::Maximum));

    EditComment = new toResultColsComment(box);
    hbox->addWidget(EditComment);
    EditComment->setSizePolicy(QSizePolicy(QSizePolicy::Expanding,
                                           QSizePolicy::Maximum));
    EditComment->hide();

    Edit = new QCheckBox("Edit comments", box);
    hbox->addWidget(Edit);
    Edit->setSizePolicy(QSizePolicy(QSizePolicy::Fixed,
                                    QSizePolicy::Maximum));
    connect(Edit, &QAbstractButton::toggled, this, &toResultCols::editComment);

    hbox->setContentsMargins(2, 2, 2, 2);
    hbox->setSpacing(5);
    box->setLayout(hbox);
    vbox->addWidget(box);

    Columns = new toResultTableView(true, true, this);
    Columns->setDisableTab(false);
    Columns->setReadAll(true);
    vbox->addWidget(Columns);
    Columns->setSQL(SQL);

    ColumnComments = NULL;

    vbox->setContentsMargins(0, 0, 0, 0);
    vbox->setSpacing(0);
    this->setLayout(vbox);

    Header = true;
    resize(640, 300);
}


void toResultCols::displayHeader(bool display)
{
    Header = display;

    Title->setVisible(display);
    Comment->setVisible(display && !Edit->isChecked());
    EditComment->setVisible(display && Edit->isChecked());
    Edit->setVisible(display);
}


void toResultCols::query(const QString &sql, toQueryParams const& param)
{
    QString Owner;
    QString Name;
    QString object;

    toConnection &conn = toConnection::currentConnection(this);

    if (ColumnComments)
    {
        Edit->setChecked(false);
        delete ColumnComments;
        ColumnComments = 0;
    }

    try
    {
        switch (param.size())
        {
            case 1:
                if (conn.providerIs("QMYSQL"))
                    Owner = conn.database();
                else
                    Owner = conn.user().toUpper();
                Name = (QString)param.at(0);
                object = (QString)param.at(0);
                break;
            case 2:
                Owner = (QString)param.at(0);
                Name = (QString)param.at(1);
                object = Owner + QString::fromLatin1(".") + Name;
                break;
            default:
                Q_ASSERT_X(false, qPrintable(__QHERE__), "Invalid size for params");
                break;
        }

        // TODO call this only if cache entry is not "described"
        Columns->refreshWithParams(toQueryParams() << Owner << Name);
    }
    TOCATCH;

    // try
    // {
    //     QString synonym;
    //     ///const toConnection::objectName &name = conn.realName(
    //     ///                                           object,
    //     ///                                           synonym,
    //     ///                                           false);
    //
    //     QString label = QString::fromLatin1("<B>");
    //     if (!synonym.isEmpty())
    //     {
    //         label += conn.getTraits().quote(synonym);
    //         label += tr("</B> synonym for <B>");
    //     }
    //     //label += conn.quote(name.Owner);
    //     QPair<QString, QString> syn = conn.getCache().translateName(QPair<QString, QString>(Owner, Name));
    //     ///label += conn.Cache->translateName(QPair(Owner, Name));
    //     label += syn.first + '.' + syn.second;
    //     if (label != QString::fromLatin1("<B>"))
    //         label += QString::fromLatin1(".");
    //     ///label += conn.quote(name.Name);
    //
    //     label += QString::fromLatin1("</B>");
    //     ///if (!name.Comment.isNull())
    //     ///{
    //     ///    Comment->setText(name.Comment);
    //     ///    EditComment->setComment(
    //     ///        true,
    //     ///        conn.quote(name.Owner) + "." + conn.quote(name.Name),
    //     ///        const_cast<QString &>(name.Comment));
    //     ///}
    //     ///else
    //     {
    //         Comment->setText(QString());
    //         ///EditComment->setComment(
    //         ///    true,
    //         ///    conn.quote(name.Owner) + "." + conn.quote(name.Name),
    //         ///    const_cast<QString &>(name.Comment));
    //     }
    //
    //     Title->setText(label);
    // }
    // catch (const QString &)
    // {
    //     // expected for databases that don't support synonyms
    //     ;
    // }

    Title->setToolTip(""); // Clear previous tooltip 1st
    toCache::CacheEntry const*e =  conn.getCache().findEntry(toCache::ObjectRef(Owner, Name, Owner));
    if (e)
    {
        // TODO this is sync db request evaluated in the main (UI) thread - no async approach yet
        conn.getCache().describeEntry(e);
        if ( e->description.contains("TOOLTIP"))
            Title->setToolTip(e->description.value("TOOLTIP").toString());
    }

    /* table label, including the comment */
    QString label = QString::fromLatin1("<B>");
    label += object;
    label += QString::fromLatin1("</B>");
    Title->setText(label);
    try
    {
        if (conn.getTraits().hasTableComments())
        {
            toConnectionSubLoan c(conn);
            toQuery query(c, SQLTableComment, toQueryParams() << Owner << Name);
            QString t;
            if (!query.eof())
            {
                t = (QString)query.readValue();
                EditComment->setComment(true, Object.toString()/*TableName*/, t);
            }
            Comment->setText(t);
            editComment(Edit->isChecked());
            Edit->setEnabled(true);
        }
        else
        {
            editComment(false);
            Edit->setEnabled(false);
        }
    }
    catch (const QString &str)
    {
        Utils::toStatusMessage(str);
    }
}

void toResultCols::clearData()
{
    if (ColumnComments)
    {
        Edit->setChecked(false);
        delete ColumnComments;
        ColumnComments = 0;
    }
    // We need to clear QTableView here
    Columns->clearData();
    // Also clear two label fields
    Title->clear();
    Comment->clear();
} // clearData

void toResultCols::editComment(bool val)
{
    toConnection &conn = toConnection::currentConnection(this);
    setUpdatesEnabled(false);

    // setup the comments
    if (val && !ColumnComments)
    {
        QScrollArea *scroll = new QScrollArea(this);
        ColumnComments = scroll;
        ColumnComments->setVisible(true);
        layout()->addWidget(ColumnComments);

        QWidget *container = new QWidget(scroll);
        scroll->setWidget(container);
        scroll->setWidgetResizable(true);

        toResultTableView::iterator it(Columns);

        QGridLayout *grid = new QGridLayout;
        grid->setContentsMargins(2, 2, 2, 2);
        grid->setSpacing(5);

        int row;
        for (row = 0; (*it).isValid(); row++, it++)
        {
            QString column  = Columns->model()->data(row, 1).toString();
            QString comment = Columns->model()->data(row, "Comment").toString();

            toResultColsComment *com = new toResultColsComment(container);
            com->setComment(false,
                            //TableName + "." + conn.getTraits().quote(column),
                            Object.toString() + "." + conn.getTraits().quote(column),
                            comment);
            grid->addWidget(new QLabel(column));
            grid->addWidget(com, row, 1);
        }

        // add widget at bottom of grid that can resize
        grid->addWidget(new QWidget(container), row, 0);
        grid->setRowStretch(row, 1);

        container->setLayout(grid);
    }

    // copy text from on to the other so i don't have to refresh to
    // see my comments... i would think they were lost.
    if (EditComment->isVisible())
        Comment->setText(EditComment->text());

    if (ColumnComments)
        ColumnComments->setVisible(val);
    EditComment->setVisible(val);
    Comment->setVisible(!val);
    setUpdatesEnabled(true);
}
