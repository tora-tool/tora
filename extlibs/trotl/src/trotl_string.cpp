// Copyright (c) 2003, 2004, 2005, 2006, 2007, 2008 Martin Fuchs <martin-fuchs@gmx.net>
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

#include <algorithm>
#include "trotl_common.h"
#include "trotl_export.h"
#include "trotl_string.h"
#include "trotl_describe.h"
#include "trotl_parser.h"

namespace trotl
{

RegisterInFactory<BindParChar,    BindParFactTwoParmSing> regBindChar("char");
RegisterInFactory<BindParVarchar, BindParFactTwoParmSing> regBindVarchar("varchar");

RegisterInFactory<BindParVarchar, DefineParFactTwoParmSing> regDefineChar1(SQLT_CHR);
RegisterInFactory<BindParChar,    DefineParFactTwoParmSing> regDefineChar2(SQLT_AFC);
RegisterInFactory<BindParVarchar, DefineParFactTwoParmSing> regDefineVarchar(SQLT_STR);

RegisterInFactory<BindParRaw,     DefineParFactTwoParmSing> regDefineRaw(SQLT_BIN);

RegisterInFactory<BindParLong,    DefineParFactTwoParmSing> regDefineLong(SQLT_LNG);

RegisterInFactory<BindParVarchar, DefineParFactTwoParmSing> regDefineRid(SQLT_RDD);

// Fetched as text that Oracle converts (the numbers of the types are those of ocidfn.h)
RegisterInFactory<BindParText, DefineParFactTwoParmSing> regDefineTimestamp(SQLT_TIMESTAMP);
RegisterInFactory<BindParText, DefineParFactTwoParmSing> regDefineTimestampTz(SQLT_TIMESTAMP_TZ);
RegisterInFactory<BindParText, DefineParFactTwoParmSing> regDefineTimestampLtz(SQLT_TIMESTAMP_LTZ);
RegisterInFactory<BindParText, DefineParFactTwoParmSing> regDefineBinaryFloat(100);   // SQLT_IBFLOAT
RegisterInFactory<BindParText, DefineParFactTwoParmSing> regDefineBinaryDouble(101);  // SQLT_IBDOUBLE
RegisterInFactory<BindParText, DefineParFactTwoParmSing> regDefineJson(119);          // SQLT_JSON, Oracle 21
RegisterInFactory<BindParText, DefineParFactTwoParmSing> regDefineVector(127);        // SQLT_VEC, Oracle 23
RegisterInFactory<BindParText, DefineParFactTwoParmSing> regDefineBoolean(252);       // SQLT_BOL, Oracle 23

ub4 BindParText::width(ub2 dataType)
{
	switch (dataType)
	{
	case 119: // JSON and VECTOR: as much as a VARCHAR2 holds; more is cut
	case 127:
		return 32767;
	case 252: // TRUE or FALSE
		return 8;
	default:  // a timestamp with its zone; a binary number
		return 100;
	}
}

BindParText::BindParText(unsigned int pos, SqlStatement &stmt, DescribeColumn* ct) : BindPar(pos, stmt, ct)
{
	value_sz = width(ct->_data_type) + 1;
	valuep = (void**) calloc(_cnt, value_sz);
	alenp = (ub2*) calloc(_cnt, sizeof(ub4));

	dty = SQLT_STR;
	_type_name = typeid(tstring).name();
}

BindParVarchar::BindParVarchar(unsigned int pos, SqlStatement &stmt, DescribeColumn* ct) : BindPar(pos, stmt, ct)
{
	/* amount of bytes =  (string length +1 )*4 * (array length) */
	valuep = (void**) calloc(_cnt, (ct->_data_size + 1)*4);
	alenp = (ub2*) calloc(_cnt, sizeof(ub4));

	dty = SQLT_STR;
	//value_sz = ct->_width + 1;
	value_sz = (ct->_data_size + 1) * 4;
	_type_name = typeid(tstring).name();
}

BindParVarchar::BindParVarchar(unsigned int pos, SqlStatement &stmt, BindVarDecl &decl) : BindPar(pos, stmt, decl)
{
	// amount of bytes =  (string length +1 )*4 * (array length)
	valuep = (void**) calloc(decl.bracket[1], (decl.bracket[0] + 1) * 4);
	alenp = (ub2*) calloc(_cnt, sizeof(ub2));

	dty = SQLT_STR;
	value_sz = (decl.bracket[0] + 1) * 4;
	_type_name = typeid(tstring).name();
}

BindParChar::BindParChar(unsigned int pos, SqlStatement &stmt, DescribeColumn* ct) : BindPar(pos, stmt, ct)
{
	valuep = (void**) calloc(_cnt, ct->_data_size * 4); // TODO +1 ?? why?
	alenp = (ub2*) calloc(_cnt, sizeof(ub4));

	dty = SQLT_CHR;
	value_sz = ct->_data_size * 4;
	_type_name = typeid(tstring).name();
}

BindParChar::BindParChar(unsigned int pos, SqlStatement &stmt, BindVarDecl &decl): BindPar(pos, stmt, decl)
{
	valuep = (void**) calloc(decl.bracket[1], (decl.bracket[0] + 1) * 4);
	alenp = (ub2*) calloc(_cnt, sizeof(ub2));

	dty = SQLT_STR;	/* use STR_CHR even if placeholder defined as "char" */
	value_sz = (decl.bracket[0] + 1) * 4;
	_type_name = typeid(tstring).name();
}

BindParRaw::BindParRaw(unsigned int pos, SqlStatement &stmt, DescribeColumn* ct) : BindPar(pos, stmt, ct)
{
	// amount of bytes =  (string length) * (array length)
	valuep = (void**) calloc(_cnt, ct->_data_size);
	alenp = (ub2*) calloc(_cnt, sizeof(ub4));

	dty = SQLT_BIN;
	value_sz = ct->_data_size;
	_type_name = ct->typeName();
}

BindParRaw::BindParRaw(unsigned int pos, SqlStatement &stmt, BindVarDecl &decl): BindPar(pos, stmt, decl)
{
	valuep = (void**) calloc (decl.bracket[1], decl.bracket[0] + 1);
	alenp = (ub2*) calloc(_cnt, sizeof(ub2));

	dty = SQLT_BIN;
	value_sz = decl.bracket[0] + 1;
	_type_name = "RAW";
}

BindParLong::BindParLong(unsigned int pos, SqlStatement &stmt, DescribeColumn* ct) : BindPar(pos, stmt, ct)
{
	/* amount of bytes =  (string length +1 ) * (array length) */
	valuep = (void**) calloc(8192, 1);
	alenp = (ub2*) calloc(_cnt, sizeof(ub4));

	alenp[0] = 8192;       // Fetch buffer size 8KB

	dty = SQLT_LNG;
	// The most the value may be, not the size of a piece: given 8 KB here,
	// OCI cut longer values at 8 KB (rc 1406) instead of handing them over
	// in pieces. fetch_hook keeps up to g_OCIPL_MAX_LONG of them.
	value_sz = 0x7FFFFFFF; // 2 GB, the most a LONG holds
	_type_name = typeid(tstring).name();
	mode = OCI_DYNAMIC_FETCH;

	s.reserve(_cnt);
	for(unsigned i=0; i<_cnt; ++i)
	{
		s.push_back(new tostream());
	}
}

BindParLong::BindParLong(unsigned int pos, SqlStatement &stmt, BindVarDecl &decl) : BindPar(pos, stmt, decl)
{
	// amount of bytes =  (string length +1 ) * (array length)
	valuep = (void**) calloc(decl.bracket[0]+1, decl.bracket[1]);
	alenp = (ub2*) calloc(_cnt, sizeof(ub2));

	alenp[0] = 16;

	dty = SQLT_LNG;
	value_sz = decl.bracket[0]+1;
	_type_name = typeid(tstring).name();
}

void BindParLong::fetch_hook(ub4 iter, ub4 idx, ub1 piece, ub4 alen, sb2 ind)
{
	// std::cerr << "\t iter: " << iter
	//           << "\t idx: " << idx
	//           << "\t piece: " << (unsigned short)piece
	//           << "\t alen: " << alen
	//           << "\t ind: " << ind
	//           << std::endl;
	if(piece == OCI_FIRST_PIECE)
	{
		s.at(iter)->clear();
		s.at(iter)->str("");
	}
	*s.at(iter) << tstring((char*)valuep, std::min<size_t>(g_OCIPL_MAX_LONG - (unsigned)s.at(iter)->tellp(), alen));
}

// This is abandonned piece of code. for some unknown reason callback does not work well on LONG datatype
// maybe it will be usefull for some other datatypes
// #define PIECE_SIZE 1000
// #define DATA_SIZE 5000
// 	static text nextpiece[DATA_SIZE];
// void BindParLong::define_hook()
// {
// 	// std::cout << "valuep:" << valuep << std::endl;
// 	// sword res = OCICALL(OCIDefineDynamic(defnpp, _stmt._errh, (void*)this, (OCICallbackDefine)cdf_fetch_buffer));
// 	// oci_check_error(__TROTL_HERE__, _env, res);
// }

// sb4 BindParLong::cdf_fetch_buffer(dvoid *ctx, OCIDefine *defnp, ub4 iter, dvoid **bufpp, ub4 **alenpp, ub1 *piecep, dvoid **indpp, ub2 **rcpp)
// {
// 	BindParLong *me = (BindParLong*)ctx;
// 	std::cout << "cdf_fetch_buffer called" << std::endl
// 		  << "dvoid *ctx = "        << ctx   << std::endl
// 		  << "OCIDefine *defnp = " << defnp << std::endl
// 		  << "ub4 iter = " << iter << std::endl
// 		  << "dvoid **bufpp = " << bufpp << std::endl
// 		  << "ub4 **alenpp = " << alenpp << " " << *alenpp << " " << (*alenpp ? **alenpp:0) << std::endl
// 		  << "ub1 *piecep = " << piecep << " " << (unsigned)*piecep << std::endl
// 		  << "dvoid **indpp =" << indpp << std::endl
// 		  << "ub2 **rcpp = " << rcpp << std::endl
// 		  << "me->valuep = " << (char*)me->valuep << std::endl;
// 	printf("Getting OCI_%s_PIECE .... \n",
// 	       (piecep[0]==(ub1)OCI_ONE_PIECE) ? "ONE" :
// 	       (piecep[0]==(ub1)OCI_FIRST_PIECE) ? "FIRST" :
// 	       (piecep[0]==(ub1)OCI_NEXT_PIECE) ? "NEXT" :
// 	       (piecep[0]==(ub1)OCI_LAST_PIECE) ? "LAST" : "???");
// 	if(me->valuep)
// 		std::cout << (char*)me->valuep << std::endl;
// 	if(*bufpp)
// 		std::cout << (char*)*bufpp << std::endl;
// 	std::cout << "================================================================================" << std::endl;

// 	static ub4  len = DATA_SIZE;
// 	static sb2  ind = 0;
// 	static boolean glGetInd = 0;          /* global var to control return of ind */
// 	static ub2  rc = 0;
// 	static boolean glGetRc = 0;           /* global var to control return of rc */

// 	int i;

// 	//*bufpp = (dvoid *) me->valuep;
// 	*bufpp = (dvoid *) nextpiece;

// 	if(*bufpp)
// 	{
// 		me->s.at(iter)->clear();
// 		me->s.at(iter)->str("");

// 		*me->s.at(iter) << (char*)*bufpp;
// 	}

// 	/*verify the contents of fetched pieces*/
// 	// if(piecep[0]==(ub1)OCI_FIRST_PIECE)
// 	// 	;

// 	if ((*piecep) == (ub1)OCI_ONE_PIECE)
// 	 	*piecep = OCI_FIRST_PIECE;

// 	//if ((*piecep) == (ub1)OCI_FIRST_PIECE)
// 	*piecep = OCI_LAST_PIECE;

// 	//len = me->value_sz;
// 	//*alenpp = (ub4*)me->alenp;
// 	//*indpp  = me->indp;

// 	len = PIECE_SIZE;
// 	*alenpp = &len;

// 	ind = 0;
// 	if (glGetInd)
// 		*indpp  = (dvoid *) &ind;
// 	else
// 		*indpp = (dvoid *)0;

// 	rc = 0;
// 	if (glGetRc)
// 		*rcpp  = (ub2 *) &rc;
// 	else
// 		*rcpp = (ub2 *)0;
// 	return OCI_CONTINUE;
// }
};

