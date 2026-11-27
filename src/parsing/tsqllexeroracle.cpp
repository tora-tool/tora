#include "PLSQLGuiLexer.h"
#include "parsing/tsqllexer.h"

#include <QtCore/QVector>

#include <memory>

namespace SQLLexer
{

/** Lexer for Oracle SQL, PL/SQL and SQL*Plus scripts used by the editor.
 *  The tokens come from the ANTLR 4 grammar PLSQLGuiLexer.g4; this class adds
 *  the fuzzy search for statement boundaries on top of them.
 */
class OracleGuiLexer : public Lexer
{
public:
	OracleGuiLexer(const QString &statement, const QString &name);
	virtual ~OracleGuiLexer();
	virtual QString firstWord();
	virtual QString wordAt(const Position &);
	virtual token_const_iterator findStartToken(token_const_iterator const &);
	virtual token_const_iterator findEndToken(token_const_iterator const &);
	virtual void setStatement(const char *s, unsigned len = -1);
	virtual void setStatement(const QString &s);

	typedef SQLLexer::BlkCtx::BlockContextEnum BlockContextEnum;
	typedef SQLLexer::BlkCtx::BlockContextEnum B;

	/** Token type of the end of input, in the type Token keeps original types in */
	static constexpr unsigned EOF_TOKEN = static_cast<unsigned>(antlr4::Token::EOF);

protected:
	virtual int size() const;                // Number of tokens - including the last EOF token
	virtual const Token& LA(int pos) const;  // Get token at pos - starting from 1st

private:
	void init();

	token_const_iterator findEndTokenPL(token_const_iterator const &);
	token_const_iterator findEndTokenDML(token_const_iterator const &);
	token_const_iterator findEndTokenOther(token_const_iterator const &);

	QByteArray QBAinput;

	std::unique_ptr<antlr4::ANTLRInputStream> input;
	std::unique_ptr<PLSQLGuiLexer> lxr;
	std::unique_ptr<antlr4::CommonTokenStream> tstream;

	mutable Token retvalLA;

	// This template simply combines two values and return unique number to be used in switch/case
	// See fuzzy PL/SQL parser in findEndToken
	template<BlockContextEnum outer, BlockContextEnum inner> struct M
	{
		enum { value = outer * 10 + inner };
		static unsigned combine(BlockContextEnum out, BlockContextEnum in) { return out * 10 + in; }
	};
};

OracleGuiLexer::OracleGuiLexer(const QString &statement, const QString &name)
	: Lexer(statement, name)
	, QBAinput(statement.toUtf8())
{
	init();
}

OracleGuiLexer::~OracleGuiLexer()
{
}

void OracleGuiLexer::init()
{
	// Release in reverse order of dependency before creating the new chain
	tstream.reset();
	lxr.reset();

	input = std::make_unique<antlr4::ANTLRInputStream>(std::string_view(QBAinput.constData(), QBAinput.size()));
	lxr = std::make_unique<PLSQLGuiLexer>(input.get());
	// The grammar matches any input, there is nothing to report
	lxr->removeErrorListeners();
	tstream = std::make_unique<antlr4::CommonTokenStream>(lxr.get());
	tstream->fill();
}

void OracleGuiLexer::setStatement(const char *s, unsigned len)
{
	// The buffer may end in the middle of a multi-byte character
	setStatement(QString::fromUtf8(s, len == unsigned(-1) ? -1 : int(len)));
}

void OracleGuiLexer::setStatement(const QString &statement)
{
	QBAinput = statement.toUtf8();
	init();
}

int OracleGuiLexer::size() const
{
	// The token stream ends with its own EOF token
	return tstream ? static_cast<int>(tstream->size()) : 0;
}

const Token& OracleGuiLexer::LA(int pos) const
{
	if ( pos <= 0 || pos > size())
		throw Exception();

	if( pos == size())
	{
		// Requesting EOF_TOKEN
		if (pos == 1)
		{
			// The buffer is empty - Only EOF_TOKEN is "present"
			retvalLA = Token(Position(0, 0), 0, EOF_TOKEN, Token::X_EOF);
			retvalLA.setText("EOF");
			retvalLA.setBlockContext(NONE);
			return retvalLA;
		}

		antlr4::Token const* token = tstream->get(pos-2);
		int line = token->getLine() - 1;
		int column = token->getCharPositionInLine();
		unsigned length = token->getText().size();
		retvalLA = Token(Position(line, column+length+1), 0, EOF_TOKEN, Token::X_EOF);
		retvalLA.setText("EOF");
		retvalLA.setBlockContext(NONE);
		return retvalLA;
	}

	antlr4::Token const* token = tstream->get(pos-1);
	// ANTLR starts with the 1st line while QScintilla starts with the 0th
	int line = token->getLine() - 1;
	int column = token->getCharPositionInLine();
	std::string text = token->getText();
	// Length in bytes of UTF-8, which is what QScintilla counts in
	unsigned length = text.size();
	Token::TokenType type = Token::X_UNASSIGNED;

	switch(token->getType())
	{
	case PLSQLGuiLexer::BUILDIN_FUNCTIONS:
		type = Token::L_BUILDIN;
		break;
	case PLSQLGuiLexer::CHAR_STRING:
	case PLSQLGuiLexer::DELIMITED_ID:
	case PLSQLGuiLexer::NATIONAL_CHAR_STRING_LIT:
		type = Token::L_STRING;
		break;
	case PLSQLGuiLexer::COMMENT_ML:
		type = Token::X_COMMENT_ML;
		break;
	case PLSQLGuiLexer::COMMENT_SL:
		type = Token::X_COMMENT;
		break;
	case PLSQLGuiLexer::TOKEN_FAILURE:
		type = Token::X_FAILURE;
		break;
	case PLSQLGuiLexer::PLSQL_RESERVED:
	case PLSQLGuiLexer::R_IF:
	case PLSQLGuiLexer::R_THEN:
	case PLSQLGuiLexer::R_LOOP:
	case PLSQLGuiLexer::R_CASE:
	case PLSQLGuiLexer::R_END:
		type = Token::L_RESERVED;
		break;
	case PLSQLGuiLexer::SELECT_COMMAND_INTRODUCER:
		type = Token::L_SELECT_INTRODUCER;
		break;
	case PLSQLGuiLexer::DML_COMMAND_INTRODUCER:
		type = Token::L_DML_INTRODUCER;
		break;
	case PLSQLGuiLexer::DDL_COMMAND_INTRODUCER:
		type = Token::L_DDL_INTRODUCER;
		break;
	case PLSQLGuiLexer::PLSQL_COMMAND_INTRODUCER:
		type = Token::L_PL_INTRODUCER;
		break;
	case PLSQLGuiLexer::OTHER_COMMAND_INTRODUCER:
		type = Token::L_OTHER_INTRODUCER;
		break;
	case PLSQLGuiLexer::SQLPLUS_COMMAND_INTRODUCER:
	case PLSQLGuiLexer::SQLPLUS_COMMAND:
	case PLSQLGuiLexer::SQLPLUS_SOLIDUS:
		type = Token::X_ONE_LINE;
		break;
	case PLSQLGuiLexer::NEWLINE:
		type = Token::X_EOL;
		break;
	case PLSQLGuiLexer::SPACE:
		type = Token::X_WHITE;
		break;
	case PLSQLGuiLexer::LEFT_PAREN:
		type = Token::L_LPAREN;
		break;
	case PLSQLGuiLexer::RIGHT_PAREN:
		type = Token::L_RPAREN;
		break;
	case PLSQLGuiLexer::BINDVAR:
		type = Token::L_BIND_VAR;
		break;
	case PLSQLGuiLexer::BIND_VAR_WITH_PARAMS:
		type = Token::L_BIND_VAR_WITH_PARAMS;
		break;
	case PLSQLGuiLexer::REGULAR_ID:
		type = Token::L_IDENTIFIER;
		break;
	case PLSQLGuiLexer::NUMBER_LIT:
		type = Token::L_NUMBER;
		break;
	default:
		type = Token::X_UNASSIGNED;
		break;
	}

	retvalLA = Token(Position(line, column), length, static_cast<unsigned>(token->getType()), type);
	retvalLA.setText(QString::fromUtf8(text.data(), text.size()));
	retvalLA.setBlockContext(lxr->blockContext(token->getTokenIndex()));
#ifdef TORA_EXPERIMENTAL
	retvalLA._mOrigTypeText = QString::fromStdString(std::string(lxr->getVocabulary().getSymbolicName(token->getType())));
#endif
	return retvalLA;
}

QString OracleGuiLexer::firstWord()
{
	if (size() > 1)
	{
		std::string text = tstream->get(0)->getText();
		return QString::fromUtf8(text.data(), text.size());
	}
	return QString();
}

QString OracleGuiLexer::wordAt(const Position &pos)
{
	// ANTLR starts with the 1st line while QScintilla starts with the 0th
	size_t line = pos.getLine() + 1;
	size_t column = pos.getLinePos();

	// The last token, other than white space, starting at or before the position
	QString retval;
	for (antlr4::Token const* token : tstream->getTokens())
	{
		if (token->getType() == antlr4::Token::EOF)
			break;
		if (token->getLine() > line || (token->getLine() == line && token->getCharPositionInLine() > column))
			break;
		if (token->getType() == PLSQLGuiLexer::SPACE || token->getType() == PLSQLGuiLexer::NEWLINE)
			continue;
		std::string text = token->getText();
		retval = QString::fromUtf8(text.data(), text.size());
	}
	return retval;
}

Lexer::token_const_iterator OracleGuiLexer::findStartToken( Lexer::token_const_iterator const &start)
{
	// These Token types can start new statement
	static const QSet<SQLLexer::Token::TokenType> INTRODUCERS = QSet<SQLLexer::Token::TokenType>()
		<< SQLLexer::Token::L_SELECT_INTRODUCER
		<< SQLLexer::Token::L_DML_INTRODUCER
		<< SQLLexer::Token::L_DDL_INTRODUCER
		<< SQLLexer::Token::L_PL_INTRODUCER
		<< SQLLexer::Token::L_OTHER_INTRODUCER
		<< SQLLexer::Token::L_LPAREN
		<< SQLLexer::Token::X_ONE_LINE
		;
	token_const_iterator i(start);	
	while(i->getTokenType() != SQLLexer::Token::X_EOF)
	{
		if(!INTRODUCERS.contains(i->getTokenType()))
		{
			i = i.consumeUntil(INTRODUCERS);
			i++;
		}
		if(i->getTokenType() != SQLLexer::Token::L_LPAREN)
			return i;                      // Return this Token - it is not LPAREN '('  

		bool exitLoop = false;
		// LPAREN starts a new SQL query if and only if it's followed by SELECT
		// create a duplicit iterator and iterate it until something interesting is found
		{
			token_const_iterator j(i);
			while(j->getTokenType() != SQLLexer::Token::X_EOF && !exitLoop) 
			{
				j++;
				switch(j->getTokenType())
				{
				case SQLLexer::Token::X_WHITE:
				case SQLLexer::Token::X_COMMENT:
				case SQLLexer::Token::X_COMMENT_ML:
				case SQLLexer::Token::X_COMMENT_ML_END:
				case SQLLexer::Token::X_EOL:
				case SQLLexer::Token::L_LPAREN: // SQL QUERY can start with multiple LPARENs '((( SELECT ...'
					continue;         // nothing interesting was found, try the next Token
				case SQLLexer::Token::L_SELECT_INTRODUCER:
					if(j->getText().compare("SELECT", Qt::CaseInsensitive) == 0 )
						return i; // SELECT was found => return position of LPAREN
					return j;     // otherwise return position of the SELECT/WITH Token
				case SQLLexer::Token::L_DML_INTRODUCER:
					return j;         // otherwise return position of the DML Token
				default:
					exitLoop = true;  // SELECT was not found => exit the loop;
					//no break here
				}
			}
			i = j; // Advance position of the outer loop iterator - continue looping
		}
	}
	return i; // NOTE: this will only return EOF
}

Lexer::token_const_iterator OracleGuiLexer::findEndToken( Lexer::token_const_iterator const &start)
{
	token_const_iterator i(start);
	switch( start->getTokenType())
	{
	case Token::L_PL_INTRODUCER:
	{
		i = findEndTokenPL(start);
		break;
	}
	/**
	 * Pseudo parser for: INSERT, SELECT, WITH, UPDATE, DELETE, MERGE, COMMIT, ROLLBACK, EXPLAIN statement
	 * - some of those words(SELECT, UPDATE, DELETE, WITH, SET) can also be inside other statement
	 * - SELECT can only follow LEFT_PAREN, RIGHT_PAREN or UNION (ALL), MINUS, INTERSECT, otherwise it starts a new statement
	 * - in case of MERGE statement DELETE can follow anything, SELECT/UPDATE follow 'THEN'
	 * - MERGE can not be in the middle of any statement
	 * - UPDATE can be part of FOR UPDATE OF statement
	 * - SELECT statement can start with LPAREN ('(') i.e " (SELECT * FROM DUAL ) UNION ALL (SELECT * FROM DUAL) "
	 * - statement can end with: SOLIDUS('/'), SEMICOLON(';') or other introducer(SELECT, UPDATE, ...)
	 */
	case Token::L_SELECT_INTRODUCER:
	case Token::L_DML_INTRODUCER:
	case Token::L_LPAREN:
	{
		i = findEndTokenDML(start);
		break;
	}
	/**
	 * Pseudo parser for: ALTER, ANALYZE, TRUNCATE, FLASHBACK, ... statement
	 * - GRANT statement can contain SELECT, UPDATE, DELETE, INSERT
	 * - statement can end with: SOLIDUS('/'), SEMICOLON(';') or other introducer(SELECT, UPDATE, ...)
	 */
	case Token::L_OTHER_INTRODUCER:
	{
		i = findEndTokenOther(start);
		break;
	}
	// CREATE "something"
	case Token::L_DDL_INTRODUCER:
	{
		// ok CREATE something - but what?
		token_const_iterator j = i.consumeWS();
		QString currText = j->getText().toUpper();
		if (currText == "OR")
		{
			j = j.consumeWS();
			currText = j->getText().toUpper();
		}
		if (currText == "REPLACE")
		{
			j = j.consumeWS();
			currText = j->getText().toUpper();
		}
		if (currText == "EDITIONABLE")
		{
		    j = j.consumeWS();
		    currText = j->getText().toUpper();
		}
		// TODO handle CREATE [TRIGGER|TYPE|TYPE BODY] here
		if (currText == "PACKAGE" || currText == "PROCEDURE" || currText == "FUNCTION")
			i = findEndTokenPL(start);
		else
			i = findEndTokenOther(start);
	}
	break;
	// Handle OneLiners (SQLPLUS commands)
	case Token::X_ONE_LINE:
	{
		i = i.consumeUntil(PLSQLGuiLexer::NEWLINE); i++;
		break;
	}
	default:
		throw Exception();
	}

	if( i == start) // If the statement contains only one token advance forward. (Never return the same token)
		i++;
	return i;
}

Lexer::token_const_iterator OracleGuiLexer::findEndTokenPL( Lexer::token_const_iterator const &start)
{
	// Pseudo-parser for PL/SQL (does not case about semicolons not parenthesis. it does does only about KEYWORDS like BEGIN/END/LOOP/IF/CASE)
	// Every nested block pushes it's context onto stack
	// Stack's top value can be also adjusted, but the value can only be increased (CREATE => PACKAGE => DECLARE => BEGIN => END)
	token_const_iterator i(start);
	QVector<BlockContextEnum> stack;
	bool exitLoop = false;

	BlockContextEnum tokenContext = start->getBlockContext();

	if( tokenContext == BlkCtx::NONE)
		throw Exception(); // Assertion error. 1st Token must have block context
	stack << tokenContext;     // Push the 1st value onto stack

	QString prevText, currText = i->getText();
	while(!exitLoop)
	{
		i++;

		tokenContext = i->getBlockContext(); // context for next Token
		BlockContextEnum &stackContext = stack.back(); // non-const reference the current stack's top

		switch(i->getTokenType())
		{
		// These Tokens must not be present in PL/SQL CODE
		case Token::L_OTHER_INTRODUCER: // ALTER, EXPLAIN
		case Token::X_ONE_LINE:         // SPOOL, EXIT, DEFINE, ...
		case Token::X_EOF:
		case Token::X_FAILURE:          // Char not understood be the Lexer
			exitLoop = true;
			continue;
		case Token::L_SELECT_INTRODUCER:   // SELECT, WITH
		case Token::L_DML_INTRODUCER:   // INSERT, UPDATE, DELETE, ...
			// TODO TRIGGER abc BEFORE INSERT/UPDATE/DELETE is handled wrongly
			//
			if (currText.toUpper() == "TIMESTAMP" && i->getText().toUpper() == "WITH") // TIMESTAMP WITH TIMEZONE is not DML
			{
				prevText = currText;
				currText = i->getText();
				break;
			}
			// DML keyword can be only present within BEGIN or LOOP context
			if( stackContext == BlkCtx::PACKAGE || stackContext == BlkCtx::PROCEDURE)
			{
				exitLoop = true;
				continue;
			}
			prevText = currText;
			currText = i->getText();
			break;
		case Token::L_RESERVED:               // Reserved word
		case Token::L_IDENTIFIER:
		case Token::L_BUILDIN:                // Built-in function name
		case Token::L_STRING:                 // single/double quoted string
		case Token::L_LPAREN:                 // '('
		case Token::L_RPAREN:                 // ')'
		case Token::L_PL_INTRODUCER:          // DECLARE, BEGIN, CREATE, PACKAGE, PROCEDURE
		case Token::X_UNASSIGNED:
			// prevText contains previous Token's text (except for WHITE SPACE and comments)
			prevText = currText;
			currText = i->getText();
			break;
		case Token::X_EOL:
		case Token::X_WHITE:                  // "white" char space, tab, newline
		case Token::X_COMMENT:                // single line comment, preferably without newline part
		case Token::X_COMMENT_ML:             // Multi-line comment (the correct one)
		case Token::X_COMMENT_ML_END:         // Partially edited multi-line comment, usually ends with EOF
			break;
		}

		if( tokenContext == BlkCtx::NONE)
			continue;

		// "TYPE" is not reserved word - beside being an OBJECT(type) it can also be a column name or part of the "%TYPE" declaration
		// NOTE: TODO "CREATE" TYPE does not end with "END TYPE;" (but "CREATE TYPE BODY " does)
		if ( currText.toUpper() == "TYPE" && stackContext != CREATE)
			continue;                                                       // this is not type body declaration

		if ( currText.toUpper() == "IF" && prevText.toUpper() == "END")                   // "END IF;" IF does not start a new block
			continue;

		if ( currText.toUpper() == "LOOP" && prevText.toUpper() == "END")                  // "END LOOP;" LOOP does not start a new block
			continue;

		if ( currText.toUpper() == "CASE" && prevText.toUpper() == "END")                  // "END CASE;" CASE does not start a new block
			continue;

		if (currText.toUpper() == "WITH" && prevText.toUpper() == "TIMESTAMP")             // TIMESTAMP WITH LOCAL TIMEZONE (WITH does not start DML)
			continue;

		// Combine two enumerated values. The current Stack's top
		// and the current Token's context. The resulting value will be used in switch/case.
		// BlkCtx has 7 possible values, theoretically we should cover up to 49 possible combinations.
		//
		// - The value on the stack's top can only be increased, as token iterator moves forward
		//   CREATE -> PACKAGE -> DECLARE -> BEGIN -> END
		//   LOOP -> END
		// - In other cases we push new value onto stack ( like BLOCK inside BLOCK )
		// - All other combinations are considered illegal - they stop parsing (like LOOP inside DECLARE )
		unsigned var = M<NONE,NONE>::combine(stackContext, tokenContext);
		switch(var)
		{
		case M< CREATE,    CREATE >::value :
		if (prevText != "(")           // CREATE inside CREATE (CREATE TABLE can constain (CREATE INDEX ...) statement)
			exitLoop = true;           // The nested one always follows L_PAREN "("
		continue;

		case M< PACKAGE,   CREATE >::value :
		case M< PROCEDURE, CREATE >::value :
		case M< DECLARE,   CREATE >::value :
		case M< BEGIN,     CREATE >::value :
		case M< LOOP,      CREATE >::value :
		exitLoop = true;				// CREATE inside anything => failure, exit loop
		continue;

		case M< CREATE,    PACKAGE >::value :
		stackContext = PACKAGE;                         // PACKAGE inside CREATE (adjust value on the stack's top)
		continue;

		case M<CREATE,     PROCEDURE >::value :
		stackContext = PROCEDURE;                       // PROCEDURE inside CREATE (adjust value on the stack's top)
		continue;
		case M<PACKAGE,    PROCEDURE >::value :
		stack << PROCEDURE;                             // PROCEDURE inside PACKAGE (push PROCEDURE)
		continue;
		case M<PROCEDURE,  PROCEDURE >::value :
		continue;                                       // PROCEDURE inside PROCEDURE => (One Procedure forward decl follows another one. Do nothing)
		case M<DECLARE,    PROCEDURE >::value :
		stack << PROCEDURE;				// PROCEDURE inside DECLARE/IS/AS (push nested PROCEDURE)
		continue;

		case M<PACKAGE,    DECLARE >::value :
		case M<PROCEDURE,  DECLARE >::value :
		// DECLARE/IS/AS inside PACKAGE/PROCEDURE (adjust stack's top)
		if( i->getText().compare("IS", Qt::CaseInsensitive) == 0 ||
				i->getText().compare("AS", Qt::CaseInsensitive) == 0 )
			stackContext = DECLARE;
		else
			exitLoop = true;                        // "DECLARE" inside PACKAGE/PROCEDURE => failure, exit loop
		continue;
		case M<DECLARE,    DECLARE >::value :
		if( i->getText().compare("IS", Qt::CaseInsensitive) == 0 ||
				i->getText().compare("AS", Qt::CaseInsensitive) == 0)
			continue;                               // IS/AS   inside DECLARE => CURSOR X IS SELECT * FROM T AS OF TIMESTAMP Y;
		exitLoop = true;                                // DECLARE inside DECLARE => failure exit loop
		continue;
		case M<BEGIN,     DECLARE >::value :
		case M<LOOP,      DECLARE >::value :
		// IS is also part of "IS NULL", "IS A SET"     // DECLARE/IS/AS inside BEGIN/LOOP (push DECLARE)
		// AS is also part of pure SQL statements "AS OF TIMESTAMP ..." "IS MEMBER OF" "IS A SET"
		// DECLARE itself starts a new block
		if( i->getText().compare("DECLARE", Qt::CaseInsensitive) == 0 )
			stack << DECLARE;
		continue;

		case M<PACKAGE,   BEGIN >::value :
		case M<DECLARE,   BEGIN >::value :
		stackContext = BEGIN;                           // BEGIN inside PACKAGE (adjust stack's top) (PACKAGE init block)
		continue;                                       // BEGIN inside DECLARE (adjust stack's top)

		case M<BEGIN,     BEGIN >::value :
		case M<LOOP,      BEGIN >::value :
		stack << BEGIN;                                // BEGIN inside DECLARE/BEGIN/LOOP (push BEGIN)
		continue;

		case M<DECLARE,   LOOP >::value :
		case M<BEGIN,     LOOP >::value :
		case M<LOOP,      LOOP >::value :
		stack << LOOP;                                 // CASE inside DECLARE (push LOOP) (CASE can return variable's init value)
		continue;                                      // LOOP/CASE inside BEGIN/LOOP (push LOOP) (CASE can return variables init value)

		case M<BEGIN,     END >::value :
		{                                                      // END inside BEGIN (pop stack)
			BlockContextEnum ctx = stackContext; stack.pop_back();
			if( stack.isEmpty() )
				exitLoop = true;
			// TODO find SEMICOLON (or label_name/package_name SEMICOLON)
			// i = i.consumeUntil(PLSQLGuiLexer::SEMICOLON);
			continue;
		}
		case M<LOOP,      END >::value :
		{                                                      // END inside LOOP/CASE/IF (pop stack)
			BlockContextEnum ctx = stackContext; stack.pop_back();
			if( stack.isEmpty() )
				exitLoop = true;
			// TODO find LOOP/CASE/IF SEMICOLON
			// i = i.consumeUntil(PLSQLGuiLexer::SEMICOLON);
			continue;
		}

		default:
			exitLoop = true;                                // PACKAGE inside anything(but CREATE) => failure exit loop
			continue;

		}
	}

	return i.consumeUntil(Token::X_EOL);
}

Lexer::token_const_iterator OracleGuiLexer::findEndTokenDML( Lexer::token_const_iterator const &start)
{
	/**
	 * Pseudo parser for: INSERT, SELECT, WITH, UPDATE, DELETE, MERGE, COMMIT, ROLLBACK, EXPLAIN statement
	 * - some of those words(SELECT, UPDATE, DELETE, WITH, SET) can also be inside other statement
	 * - SELECT can only follow LEFT_PAREN, RIGHT_PAREN or UNION (ALL), MINUS, INTERSECT, otherwise it starts a new statement
	 * - in case of MERGE statement DELETE can follow anything, SELECT/UPDATE follow 'THEN'
	 * - MERGE can not be in the middle of any statement
	 * - UPDATE can be part of FOR UPDATE OF statement
	 * - SELECT statement can start with LPAREN ('(') i.e " (SELECT * FROM DUAL ) UNION ALL (SELECT * FROM DUAL) "
	 * - statement can end with: SOLIDUS('/'), SEMICOLON(';') or other introducer(SELECT, UPDATE, ...)
	 */
	token_const_iterator i(start);
	bool parenFound = start->getTokenType() == Token::L_LPAREN;
	bool mergeFound = start->getText().compare("MERGE", Qt::CaseInsensitive) == 0;
	bool explainFound = start->getText().compare("EXPLAIN", Qt::CaseInsensitive) == 0;
	bool forFound = false;
	bool errorsFound = false; // insert into a(x)values (b) LOG ERRORS REJECT LIMIT UNLIMITED with y as (select 1 from dual) select * from y;
	while(i->getOrigTokenType() != EOF_TOKEN)
	{
		i++;
		const QString TXT(i->getText().toUpper());
		switch( i->getOrigTokenType())
		{
		case PLSQLGuiLexer::LEFT_PAREN:
		case PLSQLGuiLexer::RIGHT_PAREN:
			parenFound = true;
			break;
		case PLSQLGuiLexer::SELECT_COMMAND_INTRODUCER:
		case PLSQLGuiLexer::DML_COMMAND_INTRODUCER:
			if( forFound && TXT == "UPDATE")                                          // FOR UPDATE continue parsing
				break;
			else if( !parenFound && !mergeFound && !errorsFound)                      // No PARENS no MERGE but 'SELECT' was found
				goto exitLoop;
			else if( TXT == "MERGE")                                                  // New MERGE statement begins
				goto exitLoop;
			break;
		case PLSQLGuiLexer::PLSQL_RESERVED:
			if( TXT == "FOR")
				forFound = true;
			if( TXT == "ERRORS")
				errorsFound = true;
			if( TXT == "UNION" || TXT == "INTERSECT" || TXT == "MINUS")
				parenFound = true;
			else if( parenFound && TXT == "ALL") // ((select * from dual) union all select * from dual
				parenFound = true;
			else
				parenFound = false;
			break;
		case PLSQLGuiLexer::NEWLINE: // white chars do not clear parenFound
		case PLSQLGuiLexer::SPACE:
		case PLSQLGuiLexer::COMMENT_ML:
		case PLSQLGuiLexer::COMMENT_SL:
			break;
		case PLSQLGuiLexer::SQLPLUS_COMMAND:
		case PLSQLGuiLexer::SQLPLUS_COMMAND_INTRODUCER:
		case PLSQLGuiLexer::SQLPLUS_SOLIDUS:
		case PLSQLGuiLexer::SEMICOLON:
			i--;
			goto exitLoop;
		case PLSQLGuiLexer::OTHER_COMMAND_INTRODUCER: // ALTER, GRANT, TRUNCATE, SET TRANCACTION, ...
			// EXPLAIN PLAN SET STATEMENT - do not end this stmt
			//if(explainFound && i->getText().compare("SET", Qt::CaseInsensitive) == 0)
			//	break;
		case PLSQLGuiLexer::PLSQL_COMMAND_INTRODUCER: // DECLARE, BEGIN, CREATE, SET, ...
			// SET starts SQLPLUS command(SET LINE), also starts OTHER sql command(SET ROLE)
			// but also can be present in UPDATE statement
			if( TXT == "SET")
				break;
			// "TYPE" can be "anything" column name, variable, reserver word, ...
			if( TXT == "TYPE")
				break;
			// no break here
		case EOF_TOKEN:
		case antlr4::Token::INVALID_TYPE:
			goto exitLoop;
		default:                     // any other word clear parenFound
			parenFound = false;
			// no break here
		}
	} // while()
	exitLoop:;
	return i;
}

Lexer::token_const_iterator OracleGuiLexer::findEndTokenOther( Lexer::token_const_iterator const &start)
{
	token_const_iterator i(start);
	return i.consumeUntil(QSet<unsigned>() << EOF_TOKEN << PLSQLGuiLexer::SEMICOLON << PLSQLGuiLexer::SQLPLUS_SOLIDUS);
}

};

toRegisterInFactory<SQLLexer::OracleGuiLexer, LexerFactTwoParmSing> regOracleSQLLexStatement2("OracleGuiLexer");
