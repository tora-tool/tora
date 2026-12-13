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

/*
 * XMLTYPE columns read as their text, with what every Oracle client has:
 * the value is fetched as an object and the client library itself writes
 * it out (OCIXmlDbStreamFromXMLType). No XML library of the client's is
 * linked (trotl_xml.cpp needs the XDK, which Instant Client does not ship).
 */
#ifndef TROTL_XMLTEXT_H_
#define TROTL_XMLTEXT_H_

#include "trotl_export.h"
#include "trotl_var.h"

namespace trotl
{

struct TROTL_EXPORT BindParXmlText: public BindPar
{
	BindParXmlText(unsigned int pos, SqlStatement &stmt, DescribeColumn* ct);
	virtual ~BindParXmlText();

	virtual void define_hook();

	/** No document in this row */
	bool null(unsigned int row) const;

	/** The document of a row as text, in the character set of the client.
	 *  The value is given back to the client library with it: a row is read once.
	 *  @param most the most bytes to return
	 *  @param cut set when the end was left out
	 */
	tstring text(unsigned int row, size_t most, bool &cut) const;

	virtual tstring get_string(unsigned int row) const;

	/** The client loaded has the functions this needs (found once, by name:
	 *  trotl works with whatever client is there) */
	static bool available();

	/** The most bytes of one document (or JSON or VECTOR value) held as the text of a cell */
	static const size_t MostText = 64 * 1024 * 1024;

protected:
	BindParXmlText(const BindParXmlText &other);

	OCIType *_tdo;
	mutable void **_xml;    // OCIXMLType* of each row of the fetch
	void **_xmlind;         // their indicators
};

}

#endif
