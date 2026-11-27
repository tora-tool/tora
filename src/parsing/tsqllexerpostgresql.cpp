#include "PostgreSQLGuiLexer.h"
#include "parsing/toantlrlexer.h"

namespace SQLLexer
{

/** Lexer for PostgreSQL used by the editor. */
class postgreSQLGuiLexer : public SemicolonStatementLexer<PostgreSQLGuiLexer>
{
public:
	using SemicolonStatementLexer<PostgreSQLGuiLexer>::SemicolonStatementLexer;

protected:
	Token::TokenType tokenType(size_t generatedType) const override
	{
		switch(generatedType)
		{
		case PostgreSQLGuiLexer::CHARACTER_LITERAL:
			return Token::L_STRING;
		case PostgreSQLGuiLexer::COMMENT_ML:
			return Token::X_COMMENT_ML;
		case PostgreSQLGuiLexer::COMMENT_SL:
			return Token::X_COMMENT;
		case PostgreSQLGuiLexer::TOKEN_FAILURE:
			return Token::X_FAILURE;
		case PostgreSQLGuiLexer::KEYWORD:
			return Token::L_RESERVED;
		case PostgreSQLGuiLexer::NEWLINE:
		case PostgreSQLGuiLexer::SPACE:
			return Token::X_WHITE;
		default:
			return Token::X_UNASSIGNED;
		}
	}

	unsigned semicolonType() const override
	{
		return PostgreSQLGuiLexer::SEMI;
	}
};

};

// The name is misspelled, and looked up with this spelling
toRegisterInFactory<SQLLexer::postgreSQLGuiLexer, LexerFactTwoParmSing> rePostgreSQLLexStatement("PostreSQLGuiLexer");
