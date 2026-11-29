// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

/* Prints the tokens a lexer produces for the text on standard input, one per
 * line as TYPE[text], with #n appended to the type when the token carries a
 * block context. Line ends inside a token are shown as \n and \r.
 * Used by the lexer regression tests, see tests/CMakeLists.txt.
 */
#include "binaryio.h"
#include LEXER_HEADER

#include <iostream>
#include <iterator>
#include <string>

int main()
{
    useBinaryStandardStreams();
    std::string text((std::istreambuf_iterator<char>(std::cin)), std::istreambuf_iterator<char>());
    antlr4::ANTLRInputStream input(text);
    LEXER_CLASS lexer(&input);
    lexer.removeErrorListeners();
    antlr4::CommonTokenStream tokens(&lexer);
    tokens.fill();

    for (antlr4::Token *token : tokens.getTokens())
    {
        if (token->getType() == antlr4::Token::EOF)
            break;
        std::cout << lexer.getVocabulary().getSymbolicName(token->getType());
        if (int context = lexer.blockContext(token->getTokenIndex()))
            std::cout << '#' << context;
        std::cout << '[';
        for (char c : token->getText())
        {
            if (c == '\n')
                std::cout << "\\n";
            else if (c == '\r')
                std::cout << "\\r";
            else
                std::cout << c;
        }
        std::cout << "]\n";
    }
    return 0;
}
