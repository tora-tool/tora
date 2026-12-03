// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.


// Reads SQL from standard input and prints the tree the MySQL grammar
// makes of it, one node a line, indented: the rule, or the token in quotes.
// "--version=80013" sets the server; "--tokens" prints the tokens first;
// "--ansi" parses as with the SQL mode ANSI_QUOTES.
#include "parsing/tomysqlparse.h"
#include "binaryio.h"

#include <QtCore/QFile>
#include <QtCore/QString>

#include <iostream>

using toMySqlParse::MySQLLexer;
using toMySqlParse::MySQLParser;

namespace
{
class Errors : public antlr4::BaseErrorListener
{
    public:
        void syntaxError(antlr4::Recognizer *, antlr4::Token *, size_t line, size_t column, const std::string &message, std::exception_ptr) override
        {
            std::cout << "ERROR " << line << ":" << column + 1 << " " << message.substr(0, message.find(" expecting ")) << "\n";
        }
};

bool wants(int argc, char **argv, const char *flag)
{
    for (int i = 1; i < argc; ++i)
        if (QString(argv[i]) == flag)
            return true;
    return false;
}

void print(antlr4::tree::ParseTree *node, const std::vector<std::string> &rules, int depth)
{
    const std::string indent(size_t(depth) * 2, ' ');
    if (auto *terminal = dynamic_cast<antlr4::tree::TerminalNode*>(node))
    {
        if (terminal->getSymbol()->getType() != antlr4::Token::EOF)
            std::cout << indent << "\"" << terminal->getText() << "\"\n";
        return;
    }
    auto *rule = dynamic_cast<antlr4::ParserRuleContext*>(node);
    std::cout << indent << rules[rule->getRuleIndex()] << "\n";
    for (antlr4::tree::ParseTree *child : rule->children)
        print(child, rules, depth + 1);
}
}

int main(int argc, char **argv)
{
    useBinaryStandardStreams();
    int version = 0;
    for (int i = 1; i < argc; ++i)
        if (QString(argv[i]).startsWith("--version="))
            version = QString(argv[i]).mid(10).toInt();
    QFile in;
    if (!in.open(stdin, QIODevice::ReadOnly))
        return 1;
    const QByteArray text = in.readAll();
    antlr4::ANTLRInputStream input(std::string_view(text.constData(), size_t(text.size())));
    MySQLLexer lexer(&input);
    Errors errors;
    lexer.removeErrorListeners();
    lexer.addErrorListener(&errors);
    antlr4::CommonTokenStream tokens(&lexer);
    MySQLParser parser(&tokens);
    toMySqlParse::setUp(lexer, &parser, version, wants(argc, argv, "--ansi"));
    tokens.fill();
    toMySqlParse::prepare(tokens, wants(argc, argv, "--ansi"));
    if (wants(argc, argv, "--tokens"))
        for (antlr4::Token *token : tokens.getTokens())
            std::cout << "TOKEN " << lexer.getVocabulary().getSymbolicName(token->getType()) << " " << token->getText()
                      << (token->getChannel() ? " (hidden)" : "") << "\n";
    parser.removeErrorListeners();
    parser.addErrorListener(&errors);
    if (wants(argc, argv, "--sll"))
        parser.getInterpreter<antlr4::atn::ParserATNSimulator>()->setPredictionMode(antlr4::atn::PredictionMode::SLL);
    if (wants(argc, argv, "--exact"))
        parser.getInterpreter<antlr4::atn::ParserATNSimulator>()->setPredictionMode(antlr4::atn::PredictionMode::LL_EXACT_AMBIG_DETECTION);
    print(parser.queries(), parser.getRuleNames(), 0);
    return 0;
}
