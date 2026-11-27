/**
 * MySQL (plain tokens, no keyword classes) lexer for TOra's editor.
 *
 * Ported from ANTLR 3 to ANTLR 4. This lexer never fails: whatever no other
 * rule matches is a TOKEN_FAILURE. When two rules match the same text the
 * first one listed wins, so the order of the rules matters.
 */
lexer grammar MySQLLexer;

options {
    superClass = toGuiLexerBase;
    caseInsensitive = true;
}

@header {
#include "parsing/toguilexerbase.h"
}

// -----------------------------------------------------------------------------        
// numbers
fragment UNSIGNED_INTEGER: ('0'..'9')+ ;
fragment REAL_NUMBER:
	(  UNSIGNED_INTEGER DOT UNSIGNED_INTEGER | UNSIGNED_INTEGER DOT | DOT UNSIGNED_INTEGER )
	(  'E' ( PLUS | MINUS )? UNSIGNED_INTEGER  )? 
;

fragment HEX_DIGIT_FRAGMENT: ( 'A'..'F' | '0'..'9' ) ;
fragment HEX_DIGIT:
	(  '0x'     (HEX_DIGIT_FRAGMENT)+  )
	|
	(  'X' '\'' (HEX_DIGIT_FRAGMENT)+ '\''  ) 
;

fragment BIT_NUM:
	(  '0b'    ('0'|'1')+  )
	|
	( 'B\'' ('0'|'1')+ '\''  ) 
;

NUMBER_LIT: UNSIGNED_INTEGER | REAL_NUMBER | HEX_DIGIT | BIT_NUM;

// -----------------------------------------------------------------------------
// basic token definition 

DIVIDE                          : ('DIV') | '/' ;
MOD_SYM                         : ('MOD') | '%' ;
OR_SYM                          : ('OR')  | '||';
AND_SYM                         : ('AND') | '&&';

ARROW                           : '=>' ;
EQ_SYM                          : '=' | '<=>' ;
NOT_EQ                          : '<>' | '!=' | '~='| '^=';
LET                             : '<=' ;
GET                             : '>=' ;
SET_VAR                         : ':=' ;
SHIFT_LEFT                      : '<<' ;
SHIFT_RIGHT                     : '>>' ;
ALL_FIELDS                      : '.*' ;

SEMI                            : ';' ;
//COLON                           : ':' ;
DOT                             : '.' ;
COMMA                           : ',' ;
ASTERISK                        : '*' ;
RPAREN                          : ')' ;
LPAREN                          : '(' ;
RBRACK                          : ']' ;
LBRACK                          : '[' ;
PLUS                            : '+' ;
MINUS                           : '-' ;
NEGATION                        : '~' ;
VERTBAR                         : '|' ;
BITAND                          : '&' ;
POWER_OP                        : '^' ;
GTH                             : '>' ;
LTH                             : '<' ;

// -----------------------------------------------------------------------------
// WHITE SPACE
fragment
SPACE_LIT
    :    ' '
    |    '\t'
    ;

fragment
NEWLINE
    :    '\r' ('\n')?
    |    '\n'
    ;

WHITE
	:	( SPACE_LIT | NEWLINE)+
	;

// -----------------------------------------------------------------------------
// http://dev.mysql.com/doc/refman/5.6/en/comments.html
COMMENT_SL
	: ('--'|'#') ( ~('\n'|'\r') )* (NEWLINE|EOF)
	;		
COMMENT_ML
	: '/*' .*? '*/'
	;

// -----------------------------------------------------------------------------
// basic const data definition ---------------------------------------------------------------
fragment ID
	:	( 'A'..'Z' | '_' | '$') ( 'A'..'Z' | '_' | '$' | '0'..'9' )*
	;

fragment BACKTICKED_ID
	:	(  '`' ( ('`' '`') | ~('`') )* '`'  )
	;

REGULAR_ID
	:	ID | BACKTICKED_ID
	;

fragment TEXT_STRING:
	( 'N' | ('_UTF8') )?
	(
		// a backslash escapes the character after it, a doubled quote is a quote
		(  '\'' ( '\\' . | '\'' '\'' | ~['\\] )* '\''  )
		|
		(  '"' ( '\\' . | '"' '"' | ~["\\] )* '"'  )
	)
;

// http://dev.mysql.com/doc/refman/5.6/en/user-variables.html
// @name is a user variable, @@name a system variable
USER_VAR:
	'@' '@'? (BACKTICKED_ID | USER_VAR_SUBFIX2 | USER_VAR_SUBFIX3 | USER_VAR_SUBFIX4)
;
//fragment USER_VAR_SUBFIX1:	(  '`' (~'`' )+ '`'  ) ;
fragment USER_VAR_SUBFIX2:	( '\'' (~'\'')+ '\'' ) ;
fragment USER_VAR_SUBFIX3:	( '"' (~'"')+ '"' ) ;
fragment USER_VAR_SUBFIX4:	( 'A'..'Z' | '_' | '$' | '0'..'9' | DOT )+ ;

STRING_LITERAL: TEXT_STRING /*| USER_VAR_SUBFIX2 | USER_VAR_SUBFIX3*/ | USER_VAR_SUBFIX4;

// -----------------------------------------------------------------------------
// Bind variables
BIND_VAR:
        '?'
;

// OTL-like extension still used in TOra
BIND_VAR_WITH_PARAMS:
        ( '?' | ':' ID ) LTH ID (LBRACK UNSIGNED_INTEGER RBRACK)? GTH
;

BIND_VAR_WITH_NAME:
        ':' ID
;

// A string, quoted identifier or comment that is still being typed. The rest
// of the input is one failure token, so that its contents are not taken for SQL.
UNTERMINATED_TEXT_STRING
    :   ( 'N' | '_UTF8' )?
        (   '\'' ( '\\' . | '\'' '\'' | ~['\\] )*
        |   '"'  ( '\\' . | '"' '"'   | ~["\\] )*
        )
        '\\'? EOF -> type(TOKEN_FAILURE)
    ;

UNTERMINATED_BACKTICKED_ID
    :   '`' ( '`' '`' | ~'`' )* EOF -> type(TOKEN_FAILURE)
    ;

UNTERMINATED_COMMENT_ML
    :   '/*' ( ~'*' | '*'+ ~[*/] )* '*'* EOF -> type(TOKEN_FAILURE)
    ;

// Last resort rule matches any character. This lexer never fails and never
// drops input: the MySQL provider rebuilds the statement from the tokens.
TOKEN_FAILURE : . ;
