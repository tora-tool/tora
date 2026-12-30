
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

#include "connection/tooraclequery.h"
#include "core/toconnectionlife.h"
#include <memory>
#include <QtCore/QRegularExpression>

oracleQuery::oracleQuery(toQueryAbstr *query, toOracleConnectionSub *) : queryImpl(query)
{
    TLOG(6, toDecorator, __HERE__) << std::endl;
    Running = Cancel = false;
    SaveInPool = false;
    Query = NULL;
}

oracleQuery::~oracleQuery()
{
    if (!Query)
        return;

    Query->close();
    delete Query;
}

void oracleQuery::execute(void)
{
    toOracleConnectionSub *conn = dynamic_cast<toOracleConnectionSub*>(query()->connectionSubPtr());
    if (!conn)
        throw QString::fromLatin1("Internal error, not an Oracle sub connection");
    try
    {
        if (Query) delete Query;
        Query = NULL;

        if (Cancel)
            throw QString::fromLatin1("Query aborted before started");
        Running = true;

        QRegularExpression stripnl("\r");
        QString sql = this->query()->sql();
        sql.replace(stripnl, "");

        Query = new oracleQuery::trotlQuery(*conn->_conn, ::std::string(sql.toUtf8().constData()));
        Query->Session = conn->_physical;
        TLOG(0, toDecorator, __HERE__) << "SQL(conn=" << conn->_conn << ", this=" << Query << "): " << ::std::string(sql.toUtf8().constData()) << std::endl;
        conn->_hasTransaction = toOracleConnectionSub::DIRTY_FLAG;
        // TODO autocommit ??
        // Query->set_commit(0);
    }
    catch (const ::trotl::OciException &exc)
    {
        delete Query;
        Query = NULL;
        Running = false;
        if (exc.is_critical())
            conn->Broken = true;
        ReThrowInSession(exc);
    }
    try
    {
        for (toQueryParams::const_iterator i = query()->params().begin(); i != query()->params().end(); i++)
        {
            const ::trotl::BindPar& bp = (*Query).get_curr_in_bindpar();

            if ( (bp._bind_type & ( ::trotl::BindPar::BIND_IN | ::trotl::BindPar::BIND_INOUT | ::trotl::BindPar::BIND_OUT )) == 0)
                throw toConnection::exception(QString::fromLatin1("Fatal pruser error - invalid BindPar"));

            if ( bp._bind_typename == "int" /*&& (*i).isInt()*/ )
            {
                (*Query) << (*i).toInt();
                TLOG(0, toDecorator, __HERE__)
                        << "<<(conn=" << conn->_conn << ", this=" << Query << ")"
                        << "::operator<<(" << bp._type_name << " ftype=" << bp.dty
                        << ", placeholder=" << bp._bind_name
                        << ", value=" << (*i).toInt() << ");"
                        << "\t of:" << query()->params().size() << std::endl;
            }
            else if ( (bp._bind_typename == "char" || bp._bind_typename == "varchar")
                      && ((*i).isString() || (*i).isNumber() || (*i).isNull() ))
            {
                std::string param((const char*)(((QString)*i).toUtf8().constData()));
                (*Query) << param;
                TLOG(0, toDecorator, __HERE__)
                        << "<<(conn=" << conn->_conn << ", this=" << Query << ")"
                        << "::operator<<(" << bp._type_name << " ftype=" << bp.dty
                        << ", placeholder=" << bp._bind_name
                        << ", value=" << ::std::string((const char*)(((QString)*i).toUtf8().constData())) << ");"
                        << "\t of:" << query()->params().size() << std::endl;
            }
            else
            {
                TLOG(0, toDecorator, __HERE__)
                        << "Fatal pruser error - unsupported BindPar: " << bp._bind_typename << std::endl
                        << " For SQL: \n" << query()->sql() << std::endl
                        << "<<(conn=" << conn->_conn << ", this=" << Query << ")"
                        << "::operator<<(" << bp._type_name << " ftype=" << bp.dty
                        << ", placeholder=" << bp._bind_name
                        << ", value=" << ::std::string((const char*)(((QString)*i).toUtf8().constData())) << ");"
                        << "\t of:" << query()->params().size() << std::endl;
                throw toConnection::exception(
                    QString::fromLatin1("Fatal pruser error - unsupported BindPar:%1\nFor SQL:\n%2\n")
                    .arg(bp._bind_typename.c_str())
                    .arg(query()->sql()));
                exit(-1);
            }
        }

        //Running = false;
    }
    catch (const ::trotl::OciException &exc)
    {
        TLOG(0, toDecorator, __HERE__)
                << "What:" << exc.what() << std::endl
                << exc.get_sql() << std::endl
                << "--------------------------------------------------------------------------------"
                << std::endl;
        try
        {
            conn->_conn->reset();
        }
        catch (const ::trotl::OciException &e2)
        {
            TLOG(0, toDecorator, __HERE__)
                    << "Exception in exception What:\n" << e2.what() << std::endl
                    << e2.get_sql() << std::endl
                    << "--------------------------------------------------------------------------------"
                    << std::endl;
        }
        try
        {
            conn->_conn->reset();
        }
        catch (const ::trotl::OciException &e2)
        {
            TLOG(0, toDecorator, __HERE__)
                    << "Exception in exception What:\n" << e2.what() << std::endl
                    << e2.get_sql() << std::endl
                    << "--------------------------------------------------------------------------------"
                    << std::endl;
        }
        delete Query;
        Query = NULL;
        Running = false;
        if (exc.is_critical())
            conn->Broken = true;
        ReThrowInSession(exc);
    }
}

void oracleQuery::execute(QString const& sql)
{
    toOracleConnectionSub *conn = dynamic_cast<toOracleConnectionSub*>(query()->connectionSubPtr());
    if (!conn)
        throw QString::fromLatin1("Internal error, not an Oracle sub connection");
    try
    {
        if (Query) delete Query;
        Query = NULL;

        if (Cancel)
            throw QString::fromLatin1("Query aborted before started");
        Running = true;

        Query = new oracleQuery::trotlQuery(*conn->_conn, ::std::string(sql.toUtf8().constData()));
        Query->Session = conn->_physical;
        TLOG(0, toDecorator, __HERE__) << "SQL(conn=" << conn->_conn << ", this=" << Query << "): " << ::std::string(sql.toUtf8().constData()) << std::endl;
        // TODO autocommit ??
        // Query->set_commit(0);
        Query->execute_internal(::trotl::g_OCIPL_BULK_ROWS, OCI_DEFAULT);
        Running = false;
    }
    catch (const ::trotl::OciException &exc)
    {
        delete Query;
        Query = NULL;
        Running = false;
        if (exc.is_critical())
            conn->Broken = true;
        ReThrowInSession(exc);
    }
}

toQValue oracleQuery::readValue(void)
{
    toOracleConnectionSub *conn = dynamic_cast<toOracleConnectionSub*>(query()->connectionSubPtr());
    try
    {
        toQValue retval;
        Query->readValue(retval);
        return retval;
    }
    catch (const ::trotl::OciException &exc)
    {
        delete Query;
        Query = NULL;
        Running = false;
        if (exc.is_critical())
            conn->Broken = true;
        ReThrowInSession(exc);
    }
}

void oracleQuery::cancel(void)
{
    toOracleConnectionSub *conn = dynamic_cast<toOracleConnectionSub*>(query()->connectionSubPtr());
    if (!Running || Cancel)
    {
        TLOG(0, toDecorator, __HERE__) << ":oracleQuery::cancel(conn=" << conn->_conn << ", this=" << Query << ") on non-running query" << std::endl;
        return;
    }

    if (!conn)
        throw QString::fromLatin1("Internal error, not an Oracle sub connection");

    conn->_conn->cancel();
    conn->_conn->reset();
    Cancel = true;
    Running = false;
    TLOG(0, toDecorator, __HERE__) << ":oracleQuery::cancel(conn=" << conn->_conn << ", this=" << Query << ")" << std::endl;
}

bool oracleQuery::eof(void)
{
    if (!Query || Cancel)
    {
        TLOG(6, toDecorator, __HERE__) << "eof - on canceled query" << std::endl;
        return true;
    }
    try
    {
        bool e = Query->eof();
        if (e)
        {
            Running = false;
            TLOG(6, toDecorator, __HERE__) << "eof(" << Query->row_count() << ')' << std::endl;
        }
        return e; //Query->eof();
    }
    catch (const ::trotl::OciException &exc)
    {
        TLOG(6, toDecorator, __HERE__) << "eof(e) - " << exc.what() << std::endl;
        if (query())
        {
            toOracleConnectionSub *conn = dynamic_cast<toOracleConnectionSub *>(query()->connectionSubPtr());
            if (conn)
            {
                if (exc.is_critical())
                    conn->Broken = true;
                ReThrowInSession(exc);
            }
        }
        return true;
    }
    return true; // never reached
}


oracleQuery::trotlQuery::trotlQuery(::trotl::OciConnection &conn,
                                    const ::trotl::tstring &stmt,
                                    ub4 lang,
                                    int bulk_rows)
    : ::trotl::SqlStatement(conn, stmt, lang, bulk_rows)
{
    // Be compatible with otl, execute some statements immediately
    if ( get_stmt_type() == STMT_ALTER
            || get_stmt_type() == STMT_OTHER // ANALYZE
            // _in_cnt == 0
       )
        execute_internal(::trotl::g_OCIPL_BULK_ROWS, OCI_DEFAULT);
};

// A NUMBER as text, exactly as Oracle has it: format TM, a point for the
// decimals whatever the territory, and a 0 before a point that starts it
QString oracleQuery::trotlQuery::numberText(const OCINumber *vnu)
{
    text buffer[128];
    ub4 length = sizeof(buffer);
    static const char format[] = "TM";
    static const char nls[] = "NLS_NUMERIC_CHARACTERS='.,'";
    const sword res = OCINumberToText(_errh, vnu, (const oratext*)format, sizeof(format) - 1,
                                      (const oratext*)nls, sizeof(nls) - 1, &length, buffer);
    oci_check_error(__HERE__, _errh, res);
    QString number = QString::fromLatin1((const char*)buffer, int(length)).trimmed();
    if (number.startsWith('.'))
        number.prepend('0');
    else if (number.startsWith("-."))
        number.insert(1, '0');
    return number;
}

// What a cell says when the end of its value was left out. Part of the value:
// it shows in the grid, in a copy and in an export, so a cut is never silent.
static QString cutMark(qsizetype shown, qulonglong whole)
{
    const QLocale c(QLocale::English);
    return whole
           ? QString(" {cut: the first %1 of %2 characters}").arg(c.toString(shown), c.toString(whole))
           : QString(" {cut: the first %1 characters}").arg(c.toString(shown));
}

void oracleQuery::trotlQuery::readValue(toQValue &value)
{
    pre_read_value();
    trotl::BindPar const &BP(get_stmt_type() == STMT_SELECT ?
                             get_next_column() :
                             get_next_out_bindpar());

    if (BP.is_null(_last_buff_row) && BP.dty != SQLT_NTY)
    {
        value = toQValue();
        //TLOG(4, toDecorator, __HERE__) << "Just read: NULL" << std::endl;
    }
    else
    {
        switch (BP.dty)
        {
            case SQLT_NUM:
            case SQLT_VNU:
                {
                    OCINumber* vnu = (OCINumber*) & ((char*)BP.valuep)[_last_buff_row * BP.value_sz ];
                    sword res;
                    boolean isint;
                    res = OCINumberIsInt(_errh, vnu, &isint);
                    oci_check_error(__HERE__, _errh, res);
                    try
                    {
                        if (isint)
                        {
                            long long i;
                            res = OCINumberToInt(_errh,
                                                 vnu,
                                                 sizeof(long long),
                                                 OCI_NUMBER_SIGNED,
                                                 &i);
                            oci_check_error(__HERE__, _errh, res);
                            value = toQValue(i);
                            //TLOG(4, toDecorator, __HERE__) << "Just read: '" << i << '\'' << std::endl;
                        }
                        else
                            // a fraction as Oracle writes it: a double keeps
                            // some 16 digits and shows 1/3 as 0.33333333333333326
                            value = toQValue(numberText(vnu));
                    }
                    catch (const ::trotl::OciException &e)
                    {
                        // an integer too large for 64 bits
                        value = toQValue(numberText(vnu));
                    }
                }
                break;
            case SQLT_NTY:
                if (const trotl::BindParXmlText *document = dynamic_cast<const trotl::BindParXmlText*>(&BP))
                {
                    // XMLTYPE: the document as text
                    if (document->null(_last_buff_row))
                        value = toQValue();
                    else
                    {
                        bool cut = false;
                        const std::string read = document->text(_last_buff_row, trotl::BindParXmlText::MostText, cut);
                        QString shown = QString::fromUtf8(read.c_str(), (qsizetype)read.size());
                        if (cut)
                            shown += cutMark(shown.size(), 0);
                        value = toQValue(shown);
                    }
                }
                else
                {
#ifdef ORACLE_HAS_XML
                    if ( ::trotl::BindParXML const *bpx = dynamic_cast<const trotl::BindParXML *>(&BP))
                    {
                        if ((xmlnode*)bpx->_xmlvaluep[_last_buff_row] == NULL)
                        {
                            value = toQValue();
                            //TLOG(4, toDecorator, __HERE__) << "Just read: NULL XML" << std::endl;
                        }
                        else
                        {
                            std::string s(BP.get_string(_last_buff_row));
                            value = toQValue(QString::fromUtf8(s.c_str()));
                            //TLOG(4, toDecorator, __HERE__) << "Just read: \"" << s << "\"" << std::endl;
                        }
                    }
#endif
                    if (dynamic_cast<const trotl::BindParObjectHeld*>(&BP))
                    {
                        // an object fetched only so that the query has a column: the name of its type
                        std::string s(BP.get_string(_last_buff_row));
                        value = toQValue(QString::fromUtf8(s.c_str()));
                    }
                    else if ( ::trotl::BindParANYDATA const *bpa = dynamic_cast<const trotl::BindParANYDATA *>(&BP))
                    {
                        if ( bpa->_oan_buffer[_last_buff_row] == NULL)
                        {
                            value = toQValue();
                        }
                        else
                        {
                            std::string s(BP.get_string(_last_buff_row));
                            value = toQValue(QString::fromUtf8(s.c_str()));
                        }
                    }
                    else if ( ::trotl::BindParCollectionTabNum const *bpc = dynamic_cast<const trotl::BindParCollectionTabNum *>(&BP))
                    {
                        if ( *(sb2*)(bpc->_collection_indp[_last_buff_row]) == OCI_IND_NULL)
                        {
                            value = toQValue();
                            //TLOG(4, toDecorator, __HERE__) << "Just read: NULL collection" << std::endl;
                        }
                        else
                        {
                            // held here until the cell has it: a conversion that throws frees it, and its hold on the session
                            auto i = std::make_unique<toOracleCollection>(_conn, Session);
                            toTestBarrier::failAt("oracle.convert");
                            trotl::ConvertorForRead c(_last_buff_row);
                            trotl::DispatcherForRead::Go(BP, i->data, c);
                            QVariant v;
                            v.setValue((toQValue::complexType*)i.get());
                            value = toQValue::fromVariant(v);
                            i.release();
                            //TLOG(4, toDecorator, __HERE__) << "Just read: collection:" << (::trotl::tstring)i->data << std::endl;
                        }
                    }
                    else if ( ::trotl::BindParCollectionTabVarchar const *bpc = dynamic_cast<const trotl::BindParCollectionTabVarchar *>(&BP))
                    {
                        if ( *(sb2*)(bpc->_collection_indp[_last_buff_row]) == OCI_IND_NULL)
                        {
                            value = toQValue();
                            //TLOG(4, toDecorator, __HERE__) << "Just read: NULL collection" << std::endl;
                        }
                        else
                        {
                            // held here until the cell has it: a conversion that throws frees it, and its hold on the session
                            auto i = std::make_unique<toOracleCollection>(_conn, Session);
                            toTestBarrier::failAt("oracle.convert");
                            trotl::ConvertorForRead c(_last_buff_row);
                            trotl::DispatcherForRead::Go(BP, i->data, c);
                            QVariant v;
                            v.setValue((toQValue::complexType*)i.get());
                            value = toQValue::fromVariant(v);
                            i.release();
                            //TLOG(4, toDecorator, __HERE__) << "Just read: collection:" << (::trotl::tstring)i->data << std::endl;
                        }
                    }

                }
                break;
            case SQLT_CLOB:
            case SQLT_CFILE:
                if (const trotl::BindParClobText *asText = dynamic_cast<const trotl::BindParClobText*>(&BP))
                {
                    // JSON, VECTOR: the text itself is the cell's value, read
                    // here out of the CLOB the database made of it
                    oraub8 whole = 0;
                    bool cut = false;
                    const std::string read = asText->text(_last_buff_row, trotl::BindParXmlText::MostText, whole, cut);
                    QString shown = QString::fromUtf8(read.c_str(), (qsizetype)read.size());
                    if (cut)
                        shown += cutMark(shown.size(), whole);
                    value = toQValue(shown);
                }
                else
                {
                    // held here until the cell has it: a conversion that throws frees it, and its hold on the session
                    auto i = std::make_unique<toOracleClob>(_conn, Session);
                    toTestBarrier::failAt("oracle.convert");
                    trotl::ConvertorForRead c(_last_buff_row);
                    trotl::DispatcherForRead::Go(BP, i->data, c);
                    // read here, by the thread that reads the rows: a cell that is painted asks nothing of the database
                    toTestBarrier::at("oracle.lobshown");
                    i->shown();
                    QVariant v;
                    v.setValue((toQValue::complexType*)i.get());
                    value = toQValue::fromVariant(v);
                    i.release();
                    //int id = qMetaTypeId<toQValue::complexType*>();
                    //TLOG(4, toDecorator, __HERE__) << "Just read: \"CLOB\"" << std::endl;
                }
                break;
            case SQLT_BLOB:
            case SQLT_BFILE:
                if (const trotl::BindParBlobText *asText = dynamic_cast<const trotl::BindParBlobText*>(&BP))
                {
                    // JSON through a client older than 21: the database sends
                    // the document as text in a BLOB. Binary JSON, which a
                    // BLOB column with a constraint of its own may hold,
                    // stays a BLOB.
                    oraub8 whole = 0;
                    bool cut = false;
                    const std::string read = asText->bytes(_last_buff_row, trotl::BindParXmlText::MostText, whole, cut);
                    if (!trotl::BindParBlobText::binaryJson(read))
                    {
                        QString shown = QString::fromUtf8(read.c_str(), (qsizetype)read.size());
                        if (cut)
                            shown += cutMark(shown.size(), 0);
                        value = toQValue(shown);
                        break;
                    }
                }
                {
                    // held here until the cell has it: a conversion that throws frees it, and its hold on the session
                    auto i = std::make_unique<toOracleBlob>(_conn, Session);
                    toTestBarrier::failAt("oracle.convert");
                    trotl::ConvertorForRead c(_last_buff_row);
                    trotl::DispatcherForRead::Go(BP, i->data, c);
                    // (as for a CLOB)
                    i->shown();
                    QVariant v;
                    v.setValue((toQValue::complexType*)i.get());
                    value = toQValue::fromVariant(v);
                    i.release();
                    //TLOG(4, toDecorator, __HERE__) << "Just read: \"BLOB\"" << std::endl;
                }
                break;
            case SQLT_RSET:
                {
                    toOracleCursor *i = new toOracleCursor(Session);
                    trotl::ConvertorForRead c(_last_buff_row);
                    trotl::DispatcherForRead::Go(BP, i->data, c);
                    QVariant v;
                    v.setValue((toQValue::complexType*)i);
                    value = toQValue::fromVariant(v);
                    //TLOG(4, toDecorator, __HERE__) << "Just read: \"CURSOR\"" << std::endl;
                }
                break;
            default:
                std::string s(BP.get_string(_last_buff_row));
                QString shown = QString::fromUtf8(s.c_str());
                // a LONG or an XMLTYPE longer than the limit: said in the cell
                if (const trotl::BindParLong *longer = dynamic_cast<const trotl::BindParLong*>(&BP); longer && longer->cut(_last_buff_row))
                    shown += cutMark(shown.size(), 0);
                value = toQValue(shown);
                //TLOG(4, toDecorator, __HERE__) << "Just read: \"" << s << "\"" << std::endl;
                break;
        }
    }

    post_read_value(BP);
}
