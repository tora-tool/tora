#include "MySQLGuiLexer.h"
#include "MySQLLexer.h"
#include "parsing/toantlrlexer.h"

namespace SQLLexer
{

/** Lexer for MySQL used by the editor: keywords and builtin functions are classified. */
class mySQLGuiLexer : public SemicolonStatementLexer<MySQLGuiLexer>
{
public:
	using SemicolonStatementLexer<MySQLGuiLexer>::SemicolonStatementLexer;

protected:
	Token::TokenType tokenType(size_t generatedType) const override
	{
		switch(generatedType)
		{
		case MySQLGuiLexer::BUILDIN_FUNCTIONS:
			return Token::L_BUILDIN;
		case MySQLGuiLexer::STRING_LITERAL:
		case MySQLGuiLexer::USER_VAR:
			return Token::L_STRING;
		case MySQLGuiLexer::COMMENT_ML:
			return Token::X_COMMENT_ML;
		case MySQLGuiLexer::COMMENT_SL:
			return Token::X_COMMENT;
		case MySQLGuiLexer::TOKEN_FAILURE:
			return Token::X_FAILURE;
		case MySQLGuiLexer::MYSQL_RESERVED:
			return Token::L_RESERVED;
		case MySQLGuiLexer::NEWLINE:
		case MySQLGuiLexer::SPACE:
			return Token::X_WHITE;
		case MySQLGuiLexer::BIND_VAR:
		case MySQLGuiLexer::BIND_VAR_WITH_NAME:
			return Token::L_BIND_VAR;
		case MySQLGuiLexer::BIND_VAR_WITH_PARAMS:
			return Token::L_BIND_VAR_WITH_PARAMS;
		default:
			return Token::X_UNASSIGNED;
		}
	}

	unsigned semicolonType() const override
	{
		return MySQLGuiLexer::SEMI;
	}
};

/** Lexer for MySQL used by the connection provider to find bind variables.
 *  The provider rebuilds the statement from the tokens, so no input may be lost.
 */
class mySQLLexer : public SemicolonStatementLexer<MySQLLexer>
{
public:
	using SemicolonStatementLexer<MySQLLexer>::SemicolonStatementLexer;

protected:
	Token::TokenType tokenType(size_t generatedType) const override
	{
		switch(generatedType)
		{
		case MySQLLexer::STRING_LITERAL:
		case MySQLLexer::USER_VAR:
			return Token::L_STRING;
		case MySQLLexer::COMMENT_ML:
			return Token::X_COMMENT_ML;
		case MySQLLexer::COMMENT_SL:
			return Token::X_COMMENT;
		case MySQLLexer::TOKEN_FAILURE:
			return Token::X_FAILURE;
		case MySQLLexer::WHITE:
			return Token::X_WHITE;
		case MySQLLexer::BIND_VAR:
		case MySQLLexer::BIND_VAR_WITH_NAME:
			return Token::L_BIND_VAR;
		case MySQLLexer::BIND_VAR_WITH_PARAMS:
			return Token::L_BIND_VAR_WITH_PARAMS;
		default:
			return Token::X_UNASSIGNED;
		}
	}

	unsigned semicolonType() const override
	{
		return MySQLLexer::SEMI;
	}
};

};

toRegisterInFactory<SQLLexer::mySQLGuiLexer, LexerFactTwoParmSing> reMySQLLexStatement("MySQLGuiLexer");
toRegisterInFactory<SQLLexer::mySQLLexer, LexerFactTwoParmSing> reMySQLLexer("MySQLLexer");
