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

#include "trotl_export.h"
#include "trotl_common.h"
#include "trotl_parser.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>

namespace trotl
{

namespace
{

// The scanner is case sensitive: "NOT" and "PROMPT" are recognized in
// capitals only and "in", "out" and "inout" in lower case only. The grammar
// this replaces asked for a scan without regard to case, but its rules never
// received that setting. Statements are split exactly as they were.
//
// Each function tries to match at "p". On success it moves "p" behind the
// match and returns true; on failure it leaves "p" alone.
class Scanner
{
	public:
		explicit Scanner(const char *end) : _end(end) {}

		char at(const char *p) const
		{
			return *p;
		}
		bool more(const char *p) const
		{
			return p < _end;
		}
		bool ch(const char *&p, char c) const
		{
			if (!more(p) || at(p) != c)
				return false;
			++p;
			return true;
		}
		bool notCh(const char *&p, char c) const
		{
			if (!more(p) || at(p) == c)
				return false;
			++p;
			return true;
		}
		bool str(const char *&p, const char *literal) const
		{
			const char *q = p;
			for (; *literal; ++literal, ++q)
				if (!more(q) || at(q) != *literal)
					return false;
			p = q;
			return true;
		}
		bool alpha(const char *&p) const
		{
			if (!more(p) || !std::isalpha(static_cast<unsigned char>(at(p))))
				return false;
			++p;
			return true;
		}
		bool alnum(const char *&p) const
		{
			if (!more(p) || !std::isalnum(static_cast<unsigned char>(at(p))))
				return false;
			++p;
			return true;
		}
		bool digit(const char *&p) const
		{
			if (!more(p) || !std::isdigit(static_cast<unsigned char>(at(p))))
				return false;
			++p;
			return true;
		}
		bool blank(const char *&p) const
		{
			return ch(p, ' ') || ch(p, '\t');
		}
		bool eol(const char *&p) const
		{
			return str(p, "\r\n") || ch(p, '\r') || ch(p, '\n');
		}
		bool atEol(const char *p) const
		{
			return eol(p);
		}

		// alpha (alnum | _ | # | $)*
		bool word(const char *&p) const
		{
			if (!alpha(p))
				return false;
			while (alnum(p) || ch(p, '_') || ch(p, '#') || ch(p, '$'))
				;
			return true;
		}
		// " alnum* (anything but ")* "
		bool quotedWord(const char *&p) const
		{
			const char *q = p;
			if (!ch(q, '"'))
				return false;
			while (alnum(q))
				;
			while (notCh(q, '"'))
				;
			if (!ch(q, '"'))
				return false;
			p = q;
			return true;
		}
		// alpha (alnum | _ | .)*
		bool bindName(const char *&p) const
		{
			if (!alpha(p))
				return false;
			while (alnum(p) || ch(p, '_') || ch(p, '.'))
				;
			return true;
		}
		// digit+
		bool unsignedNumber(const char *&p) const
		{
			if (!digit(p))
				return false;
			while (digit(p))
				;
			return true;
		}
		// -? digit+
		bool number(const char *&p) const
		{
			const char *q = p;
			ch(q, '-');
			if (!unsignedNumber(q))
				return false;
			p = q;
			return true;
		}
		// number (. digit+)?
		bool floatNumber(const char *&p) const
		{
			if (!number(p))
				return false;
			const char *q = p;
			if (ch(q, '.') && unsignedNumber(q))
				p = q;
			return true;
		}
		// $ (alnum | _ | # | $)*
		bool preprocessor(const char *&p) const
		{
			if (!ch(p, '$'))
				return false;
			while (alnum(p) || ch(p, '_') || ch(p, '#') || ch(p, '$'))
				;
			return true;
		}
		// The first that matches wins, so "<=", ">=" and "<>" are never
		// reached: "<" and ">" come before them.
		bool operatorToken(const char *&p) const
		{
			return str(p, "**") || str(p, "NOT")
			       || ch(p, '+') || ch(p, '-') || ch(p, '*') || ch(p, '/')
			       || str(p, "||")
			       || ch(p, '=') || ch(p, '<') || ch(p, '>')
			       || str(p, "<=") || str(p, ">=") || str(p, "<>")
			       || str(p, "!=") || str(p, "~=") || str(p, "^=") || str(p, ":=");
		}
		bool delimiter(const char *&p) const
		{
			return str(p, "..") || ch(p, ';') || ch(p, ',') || ch(p, '(') || ch(p, ')')
			       || ch(p, '.') || ch(p, '[') || ch(p, ']') || ch(p, '@')
			       || blank(p) || eol(p);
		}
		// ' (anything but ' | '')* '
		bool stringLiteral(const char *&p) const
		{
			const char *q = p;
			if (!ch(q, '\''))
				return false;
			while (notCh(q, '\'') || str(q, "''"))
				;
			if (!ch(q, '\''))
				return false;
			p = q;
			return true;
		}
		// q'[ ... ]'  Q'{ ... }'  nq'< ... >'  q'! ... !'
		// Oracle's other way to write a string: it ends at the closing
		// character followed by a quote, and quotes inside it are text. One
		// that is never closed runs to the end of the text. (Read as a word
		// and an ordinary string, a quote inside it ended the string, and a
		// ":name" behind that quote was bound.)
		bool quotedString(const char *&p) const
		{
			const char *q = p;
			if (more(q) && (at(q) == 'n' || at(q) == 'N'))
				++q;
			if (!more(q) || (at(q) != 'q' && at(q) != 'Q'))
				return false;
			++q;
			if (!ch(q, '\'') || !more(q))
				return false;
			const char open = at(q);
			if (open == ' ' || open == '\t' || open == '\r' || open == '\n')
				return false;
			++q;
			const char close = open == '[' ? ']' : open == '{' ? '}' : open == '(' ? ')' : open == '<' ? '>' : open;
			while (more(q) && !(at(q) == close && more(q + 1) && at(q + 1) == '\''))
				++q;
			if (more(q))
				q += 2;
			p = q;
			return true;
		}
		bool inOut(const char *&p) const
		{
			return str(p, "inout") || str(p, "out") || str(p, "in");
		}
		// << word >>
		bool label(const char *&p) const
		{
			const char *q = p;
			if (!str(q, "<<") || !word(q) || !str(q, ">>"))
				return false;
			p = q;
			return true;
		}
		// label | (word | preprocessor | quoted) (. (word | quoted))? (. (word | quoted))? (% (word | quoted))?
		bool wordToken(const char *&p) const
		{
			if (label(p))
				return true;
			if (!(word(p) || preprocessor(p) || quotedWord(p)))
				return false;
			for (char separator : { '.', '.', '%' })
			{
				const char *q = p;
				if (ch(q, separator) && (word(q) || quotedWord(q)))
					p = q;
			}
			return true;
		}
		// open, then everything up to close, then close
		bool comment(const char *&p) const
		{
			const char *q = p;
			if (str(q, "/*"))
			{
				while (more(q) && !startsWith(q, "*/"))
					++q;
				// one that is never closed runs to the end of the text: the
				// database says so (ORA-01742), and nothing in it is a bind
				str(q, "*/");
				p = q;
				return true;
			}
			for (const char *open : { "--", "PROMPT" })
			{
				q = p;
				if (!str(q, open))
					continue;
				while (more(q) && !atEol(q))
					++q;
				// A "--" comment ends with its line or with the text. (It
				// was not one at the very end without a line end: a ":name"
				// in it was then bound.) "PROMPT" at the very end without a
				// line end stays a word, as it was.
				if (eol(q) || (!more(q) && open[0] == '-'))
				{
					p = q;
					return true;
				}
			}
			return false;
		}

	private:
		bool startsWith(const char *p, const char *literal) const
		{
			return str(p, literal);
		}

		const char *_end;
};

}

bool SimplePlsqlParser::parse (const tstring &statement)
{
	const char *p = statement.c_str();
	const char *const end = p + statement.size();
	const Scanner s(end);

	// [ digit+ ]
	// The number is taken as soon as it is read, also when "]" does not follow.
	auto bracket = [&](const char *&at) -> bool
	{
		const char *q = at;
		if (!s.ch(q, '['))
			return false;
		const char *number = q;
		if (!s.unsignedNumber(q))
			return false;
		_bindvar.setname("bracket", number, q);
		if (!s.ch(q, ']'))
			return false;
		at = q;
		return true;
	};

	// : (name | digit+) ( < name [n]? (, (inout | out | in) [n]?)? > )?
	// What is read of the part in angle brackets is kept even when the part
	// turns out not to be one, for example for want of the ">".
	auto bindVariable = [&](const char *&at) -> bool
	{
		const char *q = at;
		if (!s.ch(q, ':'))
			return false;
		const char *name = q;
		if (!(s.bindName(q) || s.unsignedNumber(q)))
			return false;
		_bindvar.setname("bindname", name, q);

		const char *r = q;
		if (s.ch(r, '<'))
		{
			const char *type = r;
			if (s.bindName(r))
			{
				_bindvar.setname("bindtype", type, r);
				bracket(r);
				const char *t = r;
				if (s.ch(t, ','))
				{
					const char *direction = t;
					if (s.inOut(t))
					{
						_bindvar.setname("inout", direction, t);
						bracket(t);
						r = t;
					}
				}
				if (s.ch(r, '>'))
					q = r;
			}
		}
		bindvar_callback("bindvar", at, q);
		at = q;
		return true;
	};

	while (p < end)
	{
		const char *begin = p;
		if (s.comment(p))
			token_callback("comment", begin, p);
		else if (s.quotedString(p))
			token_callback("string", begin, p);
		else if (s.wordToken(p))
			token_callback("word", begin, p);
		else if (s.quotedWord(p))
			token_callback("qword", begin, p);
		else if (bindVariable(p))
			;
		else if (s.operatorToken(p))
			token_callback("character", begin, p);
		else if (s.stringLiteral(p))
			token_callback("string", begin, p);
		else if (s.floatNumber(p) || s.unsignedNumber(p) || s.number(p))
			token_callback("number", begin, p);
		else if (s.delimiter(p))
			token_callback("character", begin, p);
		else if (*p == '\'' || *p == '"')
		{
			// A string or a quoted name that is never closed: the rest of
			// the text, with no bind in it. The database reports it
			// (ORA-01756, ORA-01740) in its own words.
			p = end;
			token_callback(*begin == '\'' ? "string" : "qword", begin, p);
		}
		else
		{
			// Anything else is text for the database to judge, passed on as
			// it is: a letter outside ASCII (each byte of it), "&", "{",
			// "?", a ":" that starts no bind. The scanner's work is to find
			// the binds, not to refuse statements; this used to end in
			// "Parsing failed" before the database saw the statement.
			++p;
			token_callback("character", begin, p);
		}
	}
	const bool matched = p == end;

for(unsigned itr2=0; itr2 < _bindvars.size(); ++itr2)
		_bindvars.at(itr2).print();
//	  std::cout << "Bindvar count: " << _bindvars.size() << std::endl;

	return matched;
};


void SimplePlsqlParser::bindvar_callback(const tstring name, const char *begin, const char * end)
{
	const tstring str(begin, end);
	tstring bindname(begin, end);

	if(str.empty())
		return;

	/* replace OTL specific extension with spaces */
	tstring::iterator l = find(bindname.begin(), bindname.end(), '<');
	tstring::iterator r = find(bindname.begin(), bindname.end(), '>');
	if(l != bindname.end() && r != bindname.end())
		std::fill(l, ++r, ' ');

	_colored << colorword(str, SimplePlsqlParser::RED);

	// Try to find duplicate bindvar names - even if we use OciBindbyPos
	if( find(_bindvars.begin(), _bindvars.end(), _bindvar.bindname) == _bindvars.end())
		_bindvars.push_back(_bindvar);

	_bindvar.reset();
	_non_colored << bindname;
}


tstring SimplePlsqlParser::colorword(const tstring &i, int color)
{
#ifdef __GNUC__
	char command[256], normal[256];
	//int attr = BRIGHT;
	//int bg = BLACK;
	tostream retval;
	// see: http://www.vias.org/linux-knowhow/lnag_05_05_04.html
	//	  sprintf(command, "%c[%d;%d;%dm", 0x1B, attr, color + 30, bg + 40);
	if( color == SimplePlsqlParser::RED)
		sprintf(command, "%c[%d;%dm", 0x1B, color + 30, 1);
	else
		sprintf(command, "%c[%d;%dm", 0x1B, color + 30, 22);
	//	  sprintf(normal, "%c[%d;%d;%dm", 0x1B, RESET, WHITE+30, BLACK+40);
	sprintf(normal, "%c[0m", 0x1B);

	retval << command << i << normal;

	return retval.str();
#else
	return i;
#endif
};

};

