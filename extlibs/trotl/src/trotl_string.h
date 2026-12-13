//
// forked from OCIPL Version 1.3
// by Ivan Brezina <ivan@cvut.cz>

/*

  All rights reserved.

  Redistribution and use in source and binary forms, with or without
  modification, are permitted provided that the following conditions are met:

  * Redistributions of source code must retain the above copyright
	notice, this list of conditions and the following disclaimer.
  * Redistributions in binary form must reproduce the above copyright
	notice, this list of conditions and the following disclaimer in
	the documentation and/or other materials provided with the
	distribution.

  THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
  AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
  IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
  ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT OWNER OR CONTRIBUTORS BE
  LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
  CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
  SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
  INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
  CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
  ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
  POSSIBILITY OF SUCH DAMAGE.

*/

//TODO - SQLT_VST when should I use this datatype?

#ifndef TROTL_STRING_H_
#define TROTL_STRING_H_

#include "trotl_common.h"
#include "trotl_export.h"
#include "trotl_handle.h"
#include "trotl_var.h"

namespace trotl
{

/* Another template specialization - wraps null terminated string and maps it to tstring
 **/
// VARCHAR2
// If the value_sz parameter is greater than zero, Oracle obtains the bind variable value
// by reading exactly that many bytes, starting at the buffer address in your program.
// Trailing blanks are stripped, and the resulting value is used in the SQL statement or
// PL/SQL block. If, in the case of an INSERT statement, the resulting value is longer
// than the defined length of the database column, the INSERT fails, and an error is
// returned.
struct TROTL_EXPORT BindParVarchar: public BindPar
{
	BindParVarchar(unsigned int pos, SqlStatement &stmt, DescribeColumn* ct);
	BindParVarchar(unsigned int pos, SqlStatement &stmt, BindVarDecl &decl);

	virtual ~BindParVarchar()
	{}

	virtual tstring get_string(unsigned int row) const
	{
		return is_null(row) ? "NULL" : tstring(((char*)valuep)+(row * value_sz));
	}

protected:
	BindParVarchar(const BindParVarchar &other);
};

/* A column fetched as text that Oracle converts: timestamps (by the
 * session's NLS formats, so with their fractions and time zone),
 * BINARY_FLOAT and BINARY_DOUBLE, and the types of Oracle 23 (BOOLEAN,
 * JSON, VECTOR). The width of the text depends on the type.
 **/
struct TROTL_EXPORT BindParText: public BindPar
{
	BindParText(unsigned int pos, SqlStatement &stmt, DescribeColumn* ct);

	virtual ~BindParText()
	{}

	virtual tstring get_string(unsigned int row) const
	{
		return is_null(row) ? "NULL" : tstring(((char*)valuep)+(row * value_sz));
	}

	/* the bytes the text of a value of this type takes at most */
	static ub4 width(ub2 dataType);

protected:
	BindParText(const BindParText &other);
};

/* wrapper for Oracle CHAR(X) datatype.
 **/
struct TROTL_EXPORT BindParChar: public BindPar
{
	BindParChar(unsigned int pos, SqlStatement &stmt, DescribeColumn* ct);
	BindParChar(unsigned int pos, SqlStatement &stmt, BindVarDecl &decl);

	virtual ~BindParChar()
	{}

	virtual tstring get_string(unsigned int row) const
	{
		if(!indp[row])
			return tstring(((char*)valuep)+(row * value_sz), (_bind_type != DEFINE_SELECT ? alenp[row] : value_sz) );
		return "";
	}

protected:
	BindParChar(const BindParChar &other);
};

/* wrapper for Oracle RAW(X) datatype.
 **/
struct TROTL_EXPORT BindParRaw: public BindPar
{
	BindParRaw(unsigned int pos, SqlStatement &stmt, DescribeColumn* ct);
	BindParRaw(unsigned int pos, SqlStatement &stmt, BindVarDecl &decl);

	virtual ~BindParRaw()
	{}

	virtual tstring get_string(unsigned int row) const
	{
		if(!indp[row])
		{
			tostream ret;
//			ret << "0x";
			// a fetched value has its own length: the bytes behind
			// it, up to the size of the column, are not part of it
			const unsigned length = _bind_type == DEFINE_SELECT ? ((ub2*)rlenp)[row] : value_sz;
			for(unsigned i=row*value_sz; i<row*value_sz+length; ++i)
			{
				char buffer[4];
				snprintf(buffer, sizeof(buffer), "%.2X", ((unsigned char*)valuep)[i]);
				ret << buffer;
			}
			return ret.str();
		}

		return "";
	}

protected:
	BindParRaw(const BindParRaw &other);
};

struct TROTL_EXPORT BindParLong: public BindPar
{
	BindParLong(unsigned int pos, SqlStatement &stmt, DescribeColumn* ct);
	BindParLong(unsigned int pos, SqlStatement &stmt, BindVarDecl &decl);

	virtual void fetch_hook(ub4 iter, ub4 idx, ub1 piece, ub4 alen, sb2 ind);

	//virtual void define_hook();
	//static sb4 cdf_fetch_buffer(dvoid *ctx, OCIDefine *defnp, ub4 iter, dvoid **bufpp, ub4 **alenpp, ub1 *piecep, dvoid **indpp, ub2 **rcpp);

	~BindParLong()
	{
		for(unsigned i=0; i<_cnt; ++i)
		{
			delete s.at(i);
		}
	}

	virtual tstring get_string(unsigned int row) const
	{
		//return is_null(row) ? "NULL" : tstring(((char*)valuep)+(row * value_sz));
		return s.at(row)->str();
	}

	/** The value of this row was longer than g_OCIPL_MAX_LONG and its end was left out */
	bool cut(unsigned int row) const
	{
		return row < _cut.size() && _cut[row];
	}

protected:
	BindParLong(const BindParLong &other);
	std::vector<tostream*> s;
	std::vector<bool> _cut;
	/** The most bytes kept of one value; 0: g_OCIPL_MAX_LONG as it is at the fetch */
	size_t _most = 0;
};



};

#endif
