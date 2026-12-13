// Copyright (c) 2026 Mark Williams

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

#include "trotl_xmltext.h"
#include "trotl_stat.h"
#include "trotl_describe.h"

#include <cstring>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#include <tlhelp32.h>
#else
#include <dlfcn.h>
#endif

namespace trotl
{

#ifndef ORACLE_HAS_XML
// (a build with the XDK reads XMLTYPE through trotl_xml.cpp, as before)
RegisterInFactory<BindParXmlText, CustDefineParFactTwoParmSing> regCustDefineXmlText("SYS.XMLTYPE");
#endif

namespace
{
// As ocixmldb.h declares them (the header is not in every client's SDK)
typedef sword (*StreamFromXml)(OCIError *errhp, void **stream, void *doc, ub4 mode);
typedef sword (*StreamRead)(OCIError *errhp, void *stream, void *bufp, sb8 *len, ub4 mode);
typedef sword (*StreamClose)(OCIError *errhp, void *stream);

struct Functions
{
	StreamFromXml from;
	StreamRead read;
	StreamClose close;

	Functions() : from(NULL), read(NULL), close(NULL)
	{
		// in the library that holds the rest of OCI, wherever it was loaded from
#ifdef _WIN32
		// On Windows oci.dll is a thin front: the functions are in one of the
		// libraries it loaded (orageneric19.dll in a full 19c client,
		// oraociei.dll in an Instant Client), and the address of an OCI
		// function seen from here may be a jump inside this library. So:
		// the library the address is in first, then every library of the
		// process that Oracle's client brought, by what it exports.
		HMODULE client = NULL;
		if(GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
		                      (LPCSTR)&OCIStmtFetch2, &client) && client)
			take(client);
		if(all())
			return;
		HANDLE modules = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, GetCurrentProcessId());
		if(modules == INVALID_HANDLE_VALUE)
			return;
		MODULEENTRY32W entry;
		entry.dwSize = sizeof(entry);
		for(BOOL more = Module32FirstW(modules, &entry); more && !all(); more = Module32NextW(modules, &entry))
			take(entry.hModule);
		CloseHandle(modules);
#else
		Dl_info where;
		if(!dladdr((void*)&OCIStmtFetch2, &where) || !where.dli_fname)
			return;
		void *client = dlopen(where.dli_fname, RTLD_LAZY | RTLD_NOLOAD);
		if(!client)
			return;
		from = (StreamFromXml) dlsym(client, "OCIXmlDbStreamFromXMLType");
		read = (StreamRead) dlsym(client, "OCIXmlDbStreamRead");
		close = (StreamClose) dlsym(client, "OCIXmlDbStreamClose");
#endif
	}

	bool all() const
	{
		return from && read && close;
	}

#ifdef _WIN32
	// all three from one library, or none of them
	void take(HMODULE library)
	{
		StreamFromXml f = (StreamFromXml) GetProcAddress(library, "OCIXmlDbStreamFromXMLType");
		StreamRead r = (StreamRead) GetProcAddress(library, "OCIXmlDbStreamRead");
		StreamClose c = (StreamClose) GetProcAddress(library, "OCIXmlDbStreamClose");
		if(f && r && c)
		{
			from = f;
			read = r;
			close = c;
		}
	}
#endif
};

const Functions &functions()
{
	static const Functions found;
	return found;
}
}

bool BindParXmlText::available()
{
	return functions().all();
}

BindParXmlText::BindParXmlText(unsigned int pos, SqlStatement &stmt, DescribeColumn* ct) : BindPar(pos, stmt, ct)
	, _tdo(NULL)
	, _xml(NULL)
	, _xmlind(NULL)
{
	free(valuep);
	valuep = NULL;
	dty = SQLT_NTY;
	value_sz = 0;
	_type_name = ct->typeName();

	_xml = (void**) calloc(_cnt, sizeof(void*));
	_xmlind = (void**) calloc(_cnt, sizeof(void*));

	sword res = OCICALL(OCITypeByName(_stmt._env, _stmt._errh, _stmt._conn._svc_ctx,
	                                  (const oratext*)"SYS", (ub4)strlen("SYS"),
	                                  (const oratext*)"XMLTYPE", (ub4)strlen("XMLTYPE"),
	                                  0, 0,
	                                  OCI_DURATION_SESSION, OCI_TYPEGET_HEADER,
	                                  &_tdo));
	oci_check_error(__TROTL_HERE__, _stmt._errh, res);
	if(_tdo == NULL)
		throw_oci_exception(OciException(__TROTL_HERE__, "Unknown datatype in the database: SYS.XMLTYPE"));
}

BindParXmlText::~BindParXmlText()
{
	// documents fetched and never read
	for(unsigned i = 0; _xml && i < _cnt; ++i)
		if(_xml[i])
			OCIObjectFree(_stmt._env, _stmt._errh, _xml[i], OCI_OBJECTFREE_FORCE);
	free(_xml);
	free(_xmlind);
}

void BindParXmlText::define_hook()
{
	sword res = OCICALL(OCIDefineObject(defnpp, _stmt._errh, _tdo, _xml, 0, _xmlind, 0));
	oci_check_error(__TROTL_HERE__, _stmt._errh, res);
}

bool BindParXmlText::null(unsigned int row) const
{
	if(row >= _cnt || _xml[row] == NULL)
		return true;
	return _xmlind[row] && *(sb2*)_xmlind[row] == OCI_IND_NULL;
}

tstring BindParXmlText::text(unsigned int row, size_t most, bool &cut) const
{
	tstring retval;
	cut = false;
	if(null(row) || !available())
		return retval;

	const Functions &f = functions();
	void *stream = NULL;
	sword res = f.from(_stmt._errh, &stream, _xml[row], 0);
	oci_check_error(__TROTL_HERE__, _stmt._errh, res);

	std::vector<char> buffer(0x40000);
	for(;;)
	{
		if(retval.size() >= most)
		{
			cut = true;
			break;
		}
		sb8 len = (sb8)buffer.size();
		res = f.read(_stmt._errh, stream, buffer.data(), &len, 0);
		if(res != OCI_SUCCESS && res != OCI_NEED_DATA && res != OCI_NO_DATA)
		{
			f.close(_stmt._errh, stream);
			oci_check_error(__TROTL_HERE__, _stmt._errh, res);
			break;
		}
		if(len <= 0)
			break;
		retval.append(buffer.data(), (size_t)len);
		if(res == OCI_NO_DATA)
			break;
	}
	f.close(_stmt._errh, stream);

	// The object was made by the client for this row and is the caller's
	// to give back: left alone, every row of a long result stays in the
	// client's memory until the session ends.
	OCIObjectFree(_stmt._env, _stmt._errh, _xml[row], OCI_OBJECTFREE_FORCE);
	_xml[row] = NULL;
	return retval;
}

tstring BindParXmlText::get_string(unsigned int row) const
{
	bool cut = false;
	return text(row, MostText, cut);
}

}
