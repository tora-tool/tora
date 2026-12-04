// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

// The parts of the formatter that do not depend on a grammar: the document,
// the printer, and the core of the builder that turns a parse tree into a
// document. Used by tosqlformat.cpp (PL/SQL) and tosqlformatmysql.cpp; how
// the whole works is described at the top of tosqlformat.cpp.
//
// Include it before any Qt header: ANTLR has members named "emit".

#include "antlr4-runtime.h"

#include "parsing/tosqlformat.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QSet>
#include <QtCore/QStringList>

#include <memory>
#include <vector>

namespace toSqlFormatCore
{

// Whether a token is made of the characters that operators of several
// characters are made of. The grammar reads some of those operators as
// several tokens: "<<" of a label, "<=", "=>", "||". A sign is not one of
// them: in "a<=-1" the "-" belongs to the number.
inline bool isOperatorPart(const QString &word)
{
    for (const QChar c : word)
        if (!QStringLiteral("<>=!^~|:*").contains(c))
            return false;
    return !word.isEmpty();
}

struct Doc;
typedef std::shared_ptr<const Doc> DocPtr;

struct Doc
{
    enum Kind
    {
        Text,       // text, written as it is
        Line,       // a space, or a line break if the group around it breaks
        SoftLine,   // nothing, or a line break if the group around it breaks
        HardLine,   // a line break
        BlankLine,  // an empty line; where it stands a HardLine follows or precedes it
        LineSuffix, // text for the end of the current line: a "--" comment
        Comment,    // a comment on a line of its own; the code goes on below it
        Concat,
        Group,
        Fill,       // parts are content, separator, content, separator, ...
        Nest,       // line breaks inside are followed by one more level of indentation
        Align,      // line breaks inside are followed by spaces up to where this started
        IfBreak     // text, written only if the group around it breaks
    };

    Kind kind = Text;
    QString text;
    std::vector<DocPtr> parts;
    // True if this cannot be written on one line
    bool breaks = false;
    // True if this starts with a comment on a line of its own. That alone
    // does not break it: the comment stands above it.
    bool commentFirst = false;
    // False for a Concat of comments only, as built while it is put together
    bool hasContent = false;
    // True if this ends with a LineSuffix: what follows it starts a line
    bool suffixLast = false;
    // Of a Fill: lines after the first are indented
    bool hanging = false;
};

inline DocPtr text(const QString &string)
{
    auto doc = std::make_shared<Doc>();
    doc->kind = Doc::Text;
    doc->text = string;
    doc->breaks = string.contains('\n');
    return doc;
}

inline DocPtr leaf(Doc::Kind kind)
{
    static const DocPtr line = [] { auto d = std::make_shared<Doc>(); d->kind = Doc::Line; return d; }();
    static const DocPtr softLine = [] { auto d = std::make_shared<Doc>(); d->kind = Doc::SoftLine; return d; }();
    static const DocPtr hardLine = [] { auto d = std::make_shared<Doc>(); d->kind = Doc::HardLine; d->breaks = true; return d; }();
    static const DocPtr blankLine = [] { auto d = std::make_shared<Doc>(); d->kind = Doc::BlankLine; d->breaks = true; return d; }();
    switch (kind)
    {
        case Doc::Line:      return line;
        case Doc::SoftLine:  return softLine;
        case Doc::BlankLine: return blankLine;
        default:             return hardLine;
    }
}

inline DocPtr comment(const QString &string)
{
    auto doc = std::make_shared<Doc>();
    doc->kind = Doc::Comment;
    doc->text = string;
    doc->commentFirst = true;
    return doc;
}

inline DocPtr lineSuffix(const QString &string)
{
    auto doc = std::make_shared<Doc>();
    doc->kind = Doc::LineSuffix;
    doc->text = string;
    doc->suffixLast = true;
    return doc;
}

inline DocPtr container(Doc::Kind kind, std::vector<DocPtr> parts)
{
    auto doc = std::make_shared<Doc>();
    doc->kind = kind;
    for (const DocPtr &part : parts)
        if (part)
        {
            // a comment line anywhere but at the start splits what it is in
            doc->breaks = doc->breaks || part->breaks || (part->commentFirst && !doc->parts.empty() && kind != Doc::Concat)
                          || (part->commentFirst && kind == Doc::Concat && doc->hasContent)
                          || doc->suffixLast; // something follows a comment that ends its line
            doc->suffixLast = part->suffixLast;
            if (doc->parts.empty())
                doc->commentFirst = part->commentFirst;
            doc->hasContent = doc->hasContent || part->kind != Doc::Comment;
            doc->parts.push_back(part);
        }
    return doc;
}

inline DocPtr concat(std::vector<DocPtr> parts) { return container(Doc::Concat, std::move(parts)); }
inline DocPtr group(DocPtr part)                { return container(Doc::Group, { std::move(part) }); }
inline DocPtr nest(DocPtr part)                 { return container(Doc::Nest, { std::move(part) }); }

inline DocPtr align(DocPtr part)                { return container(Doc::Align, { std::move(part) }); }

inline DocPtr ifBreak(const QString &string)
{
    auto doc = std::make_shared<Doc>();
    doc->kind = Doc::IfBreak;
    doc->text = string;
    return doc;
}

inline DocPtr fill(std::vector<DocPtr> parts, bool hanging)
{
    DocPtr doc = container(Doc::Fill, std::move(parts));
    std::const_pointer_cast<Doc>(doc)->hanging = hanging;
    return doc;
}

/** Writes a document out */
class Printer
{
    public:
        Printer(int lineWidth, int indentWidth) : m_lineWidth(lineWidth), m_indentWidth(indentWidth) {}

        QString print(const DocPtr &doc)
        {
            m_stack.push_back({ 0, Break, doc.get(), 0 });
            while (!m_stack.empty())
            {
                const Command command = m_stack.back();
                m_stack.pop_back();
                const Doc &doc = *command.doc;
                switch (doc.kind)
                {
                    case Doc::Text:
                        // a comment that ends the line stays where it was: behind its token
                        if (!m_suffix.isEmpty())
                            newLine(command.indent);
                        if (m_pendingIndent < 0 || doc.text != QLatin1String(" "))
                            write(doc.text);
                        break;
                    case Doc::LineSuffix:
                        m_suffix += doc.text;
                        break;
                    case Doc::Comment:
                    {
                        // above the code, indented like the line it is put before
                        if (m_pendingIndent < 0 && !m_out.isEmpty())
                            newLine(command.indent);
                        const int indent = m_pendingIndent < 0 ? 0 : m_pendingIndent;
                        if (!doc.text.isEmpty())
                            write(doc.text);
                        newLine(indent);
                        break;
                    }
                    case Doc::Line:
                    case Doc::SoftLine:
                        // a comment waiting for the end of the line ends it here
                        if (command.mode == Break || !m_suffix.isEmpty())
                            newLine(command.indent);
                        else if (doc.kind == Doc::Line)
                            write(" ");
                        break;
                    case Doc::HardLine:
                        newLine(command.indent);
                        break;
                    case Doc::BlankLine:
                        newLine(command.indent);
                        break;
                    case Doc::Concat:
                        for (auto part = doc.parts.rbegin(); part != doc.parts.rend(); ++part)
                            m_stack.push_back({ command.indent, command.mode, part->get(), 0 });
                        break;
                    case Doc::Nest:
                        m_stack.push_back({ command.indent + m_indentWidth, command.mode, doc.parts[0].get(), 0 });
                        break;
                    case Doc::Align:
                        m_stack.push_back({ m_pendingIndent >= 0 ? m_pendingIndent : m_column, command.mode, doc.parts[0].get(), 0 });
                        break;
                    case Doc::IfBreak:
                        if (command.mode == Break)
                            write(doc.text);
                        break;
                    case Doc::Group:
                    {
                        const Command flat = { command.indent, Flat, doc.parts[0].get(), 0 };
                        if (!doc.breaks && (command.mode == Flat || fits(flat, false)))
                            m_stack.push_back(flat);
                        else
                            m_stack.push_back({ command.indent, Break, doc.parts[0].get(), 0 });
                        break;
                    }
                    case Doc::Fill:
                        fill(command);
                        break;
                }
            }
            flushSuffix();
            return m_out;
        }

    private:
        // Loose is for measuring only: like Break, and groups inside are taken
        // to break too, so that only what comes before the first line counts
        enum Mode { Flat, Break, Loose };
        struct Command
        {
            int indent;
            Mode mode;
            const Doc *doc;
            size_t offset; // of a Fill: the part to go on with
            bool hung = false; // of a hanging Fill: a line was broken already
        };

        void write(const QString &string)
        {
            if (m_pendingIndent >= 0)
            {
                m_out += QString(m_pendingIndent, ' ');
                m_column = m_pendingIndent;
                m_pendingIndent = -1;
            }
            m_out += string;
            const qsizetype lineEnd = string.lastIndexOf('\n');
            m_column = lineEnd < 0 ? m_column + int(string.size()) : int(string.size() - lineEnd - 1);
        }

        void flushSuffix()
        {
            if (m_suffix.isEmpty())
                return;
            m_out += m_suffix;
            m_suffix.clear();
        }

        void newLine(int indent)
        {
            flushSuffix();
            while (m_out.endsWith(' '))
                m_out.chop(1);
            m_out += '\n';
            // written with the first text of the line, so that an empty line has no spaces
            m_pendingIndent = indent;
            m_column = indent;
        }

        // Content and separator by turns; a separator breaks only if the
        // content after it does not fit on the line any more. One step is
        // taken at a time, so that a separator is decided when the content
        // before it has been written and the place on the line is known.
        void fill(const Command &command)
        {
            const std::vector<DocPtr> &parts = command.doc->parts;
            const size_t at = command.offset;
            if (at >= parts.size())
                return;
            if (command.mode == Flat)
            {
                for (size_t i = parts.size(); i > at; --i)
                    m_stack.push_back({ command.indent, Flat, parts[i - 1].get(), 0 });
                return;
            }
            const int hang = command.doc->hanging ? m_indentWidth : 0;
            if (at % 2 == 0)
            {
                // content
                const int indent = command.indent + (command.hung ? hang : 0);
                const Command flat = { indent, Flat, parts[at].get(), 0 };
                m_stack.push_back({ command.indent, command.mode, command.doc, at + 1, command.hung });
                if (!parts[at]->breaks && fits(flat, true))
                    m_stack.push_back(flat);
                else
                    m_stack.push_back({ indent, Break, parts[at].get(), 0 });
                return;
            }
            // Separator: does the next content fit behind it? If that can
            // break itself, its start is enough: "x IN (" stays together and
            // the list breaks.
            bool fitsBehind = m_suffix.isEmpty() && !parts[at]->breaks && at + 1 < parts.size() && !parts[at + 1]->commentFirst;
            if (fitsBehind)
            {
                m_stack.push_back({ command.indent, Loose, command.doc, at + 2 });
                m_stack.push_back({ command.indent, Loose, parts[at + 1].get(), 0 });
                fitsBehind = fits({ command.indent, Flat, parts[at].get(), 0 }, false);
                m_stack.pop_back();
                m_stack.pop_back();
            }
            m_stack.push_back({ command.indent, command.mode, command.doc, at + 1, command.hung || !fitsBehind });
            m_stack.push_back({ command.indent + hang, fitsBehind ? Flat : Break, parts[at].get(), 0 });
        }

        // Whether the command fits on what is left of the line. Unless alone,
        // what follows it up to the next possible line break has to fit too.
        bool fits(const Command &first, bool alone) const
        {
            int remaining = m_lineWidth - (m_pendingIndent >= 0 ? m_pendingIndent : m_column);
            // a comment that ends the line was met: nothing may follow on this line
            bool lineEnded = false;
            std::vector<Command> todo { first };
            size_t rest = m_stack.size();
            while (remaining >= 0)
            {
                if (todo.empty())
                {
                    if (alone || rest == 0)
                        return true;
                    todo.push_back(m_stack[--rest]);
                }
                const Command command = todo.back();
                todo.pop_back();
                const Doc &doc = *command.doc;
                switch (doc.kind)
                {
                    case Doc::Text:
                        if (doc.breaks || lineEnded)
                            return command.mode != Flat;
                        remaining -= int(doc.text.size());
                        break;
                    case Doc::Comment:
                        break; // stands above the line
                    case Doc::LineSuffix:
                        lineEnded = true;
                        break;
                    case Doc::HardLine:
                    case Doc::BlankLine:
                        return command.mode != Flat;
                    case Doc::Line:
                    case Doc::SoftLine:
                        if (command.mode != Flat || lineEnded)
                            return true;
                        if (doc.kind == Doc::Line)
                            --remaining;
                        break;
                    case Doc::Group:
                        if (command.mode == Loose || doc.breaks)
                            todo.push_back({ command.indent, command.mode == Flat ? Flat : Loose, doc.parts[0].get(), 0 });
                        else
                            todo.push_back({ command.indent, Flat, doc.parts[0].get(), 0 });
                        break;
                    case Doc::Nest:
                    case Doc::Align:
                        todo.push_back({ command.indent, command.mode, doc.parts[0].get(), 0 });
                        break;
                    case Doc::IfBreak:
                        if (command.mode != Flat)
                            remaining -= int(doc.text.size());
                        break;
                    case Doc::Concat:
                        for (auto part = doc.parts.rbegin(); part != doc.parts.rend(); ++part)
                            todo.push_back({ command.indent, command.mode, part->get(), 0 });
                        break;
                    case Doc::Fill:
                        // The part still to be written; in break mode a fill can break at its first separator
                        for (size_t i = doc.parts.size(); i > command.offset; --i)
                        {
                            const bool separator = (i - 1) % 2 == 1;
                            const Mode mode = command.mode == Flat ? Flat : (separator || command.mode == Loose ? Loose : Flat);
                            todo.push_back({ command.indent, mode, doc.parts[i - 1].get(), 0 });
                        }
                        break;
                }
            }
            return false;
        }

        const int m_lineWidth;
        const int m_indentWidth;
        std::vector<Command> m_stack;
        QString m_out;
        QString m_suffix;
        int m_column = 0;
        int m_pendingIndent = -1;
};

typedef antlr4::tree::ParseTree Node;
typedef antlr4::tree::TerminalNode Terminal;
typedef antlr4::ParserRuleContext Rule;

inline QString text(const antlr4::Token *token)
{
    const std::string utf8 = token->getText();
    return QString::fromUtf8(utf8.data(), qsizetype(utf8.size()));
}

/** What is known of a token of the text besides the token itself */
struct TokenInfo
{
    // comments on lines of their own before the token
    QStringList leading;
    // comments behind the token on its line
    QStringList trailing;
    // an empty line stands before the token, or before its leading comments
    bool blankBefore = false;
    // a word of the language, not a name
    bool keyword = false;
    // a name that is not in double quotes, so that its case does not matter
    bool name = false;
    // the grammar rule the token is a direct part of
    size_t rule = size_t(-1);
};

/** Turns a parse tree into a document: what every grammar shares */
class BuilderBase
{
    public:
        BuilderBase(antlr4::CommonTokenStream &tokens, const toSqlFormatOptions &options)
            : m_tokens(tokens.getTokens())
            , m_options(options)
            , m_info(m_tokens.size())
        {
        }
        virtual ~BuilderBase() {}

        /** Whether the case of the token at this index of the stream may have been changed; valid after build */
        bool caseMayChange(size_t index) const
        {
            return m_info[index].keyword || m_info[index].name;
        }

    protected:
        // What the grammar says: whether a hidden token is a comment, and
        // whether it is one of /* */, which holds no line end
        virtual bool commentToken(const antlr4::Token *token) const = 0;
        virtual bool blockComment(const antlr4::Token *token) const = 0;
        /** Whether two tokens are written together, where the grammar has a rule of its own for it: 1 yes, 0 no, -1 the general rules decide */
        virtual int joinedHere(const antlr4::Token *left, const antlr4::Token *right) const
        {
            Q_UNUSED(left);
            Q_UNUSED(right);
            return -1;
        }
        /** The layout of a rule */
        virtual DocPtr rule(Rule *rule) = 0;

        /** A part of a rule: a token, a rule, or several of them laid out already */
        struct Item
        {
            DocPtr doc;
            const antlr4::Token *first = nullptr;
            const antlr4::Token *last = nullptr;
            Node *node = nullptr; // null for several

            bool is(const char *tokenText) const
            {
                return node && first == last && dynamic_cast<Terminal*>(node) && first->getText() == tokenText;
            }
            size_t rule() const
            {
                const Rule *rule = dynamic_cast<Rule*>(node);
                return rule ? rule->getRuleIndex() : size_t(-1);
            }
            bool isTerminal() const
            {
                return dynamic_cast<Terminal*>(node) != nullptr;
            }
        };
        typedef std::vector<Item> Items;

        // Comments are not in the parse tree. Each is given to a token: to
        // the one before it if it stands behind that on the same line, else
        // to the one after it.
        void attachComments()
        {
            qsizetype previous = -1; // the token of the text before the hidden ones
            bool newLine = true;
            int emptyLines = 0;
            QStringList pending;
            bool pendingBlank = false;
            for (size_t i = 0; i < m_tokens.size(); ++i)
            {
                const antlr4::Token *token = m_tokens[i];
                if (token->getChannel() == antlr4::Token::DEFAULT_CHANNEL)
                {
                    m_info[i].leading = pending;
                    m_info[i].blankBefore = previous >= 0 && (pendingBlank || emptyLines > 0);
                    pending.clear();
                    pendingBlank = false;
                    previous = qsizetype(i);
                    newLine = false;
                    emptyLines = 0;
                    continue;
                }
                QString string = text(token);
                if (!commentToken(token))
                {
                    const int lineEnds = int(string.count('\n'));
                    if (lineEnds > 0)
                    {
                        emptyLines += newLine ? lineEnds : lineEnds - 1;
                        newLine = true;
                    }
                    continue;
                }
                // a comment up to the end of the line may hold that line end
                // (Oracle's grammar) or leave it to the white space after it
                // (MySQL's)
                const bool toLineEnd = !blockComment(token) && (string.endsWith('\n') || string.endsWith('\r'));
                while (!string.isEmpty() && string.back().isSpace())
                    string.chop(1);
                if (!newLine && previous >= 0)
                    m_info[size_t(previous)].trailing << string;
                else
                {
                    if (pending.isEmpty())
                        pendingBlank = emptyLines > 0;
                    else if (emptyLines > 0)
                        pending << QString(); // an empty line between comments stays
                    pending << string;
                }
                emptyLines = 0;
                newLine = toLineEnd;
            }

            // "a -- c" before a comma or semicolon: the comment goes behind
            // that, where it will be when the text is laid out again
            for (size_t i = 0; i < m_tokens.size(); ++i)
            {
                if (m_info[i].trailing.isEmpty())
                    continue;
                size_t next = i + 1;
                while (next < m_tokens.size() && m_tokens[next]->getChannel() != antlr4::Token::DEFAULT_CHANNEL)
                    ++next;
                if (next >= m_tokens.size() || !m_info[next].leading.isEmpty())
                    continue;
                const std::string nextText = m_tokens[next]->getText();
                if (nextText == "," || nextText == ";")
                {
                    m_info[next].trailing = m_info[i].trailing + m_info[next].trailing;
                    m_info[i].trailing.clear();
                }
            }
        }

        const TokenInfo &info(const antlr4::Token *token) const
        {
            return m_info[token->getTokenIndex()];
        }

        bool isKeyword(const antlr4::Token *token, const char *word) const
        {
            return info(token).keyword && text(token).compare(QLatin1String(word), Qt::CaseInsensitive) == 0;
        }

        // The token before this one in the text, or null
        const antlr4::Token *before(const antlr4::Token *token) const
        {
            for (size_t i = token->getTokenIndex(); i > 0; --i)
                if (m_tokens[i - 1]->getChannel() == antlr4::Token::DEFAULT_CHANNEL)
                    return m_tokens[i - 1];
            return nullptr;
        }

        virtual bool isOperator(const QString &word) const
        {
            static const QSet<QString> operators = {
                "+", "-", "*", "/", "=", "<", ">", "!", "^", "~", "|", ",", "(", "[", ":=", "=>", "<=", ">=", "<>", "!=", "^=", "~=", "||", "**", ";"
            };
            return operators.contains(word);
        }

        // A sign, not a subtraction: what stands before it cannot be a value
        bool isSign(const antlr4::Token *token) const
        {
            const QString word = text(token);
            if (word != "-" && word != "+")
                return false;
            const antlr4::Token *previous = before(token);
            // keywords that are values: "CURRENT_DATE - INTERVAL '1 day'", "CASE ... END - 1"
            static const QSet<QString> values = {
                "CURRENT_DATE", "CURRENT_TIME", "CURRENT_TIMESTAMP", "LOCALTIME", "LOCALTIMESTAMP", "SYSDATE", "SYSTIMESTAMP",
                "CURRENT_USER", "SESSION_USER", "USER", "NULL", "TRUE", "FALSE", "END", "ROWNUM", "LEVEL"
            };
            if (previous && info(previous).keyword && values.contains(text(previous).toUpper()))
                return false;
            return !previous || isOperator(text(previous)) || info(previous).keyword;
        }

        /** Whether the two tokens, one after the other in the text, are written without a space between them */
        bool joined(const antlr4::Token *left, const antlr4::Token *right) const
        {
            static const QSet<QString> noSpaceBefore = { ",", ";", ")", ".", "]", "..", "@" };
            static const QSet<QString> noSpaceAfter = { "(", ".", "[", "..", "@" };
            // operators that the grammar reads as two tokens
            static const QSet<QString> pairs = { "=>", "||", "<=", ">=", "<>", "!=", "^=", "~=" };
            // keywords that a parenthesis follows after a space; after other words it is a call
            static const QSet<QString> spaced = {
                "ALL", "AND", "ANY", "AS", "BETWEEN", "BY", "CASE", "CHECK", "DEFAULT", "DELETE", "DISTINCT", "ELSE", "ELSIF",
                "ESCAPE", "EXCEPT", "EXISTS", "FOR", "FROM", "GROUP", "HAVING", "IF", "IMMEDIATE", "IN", "INSERT", "INTERSECT",
                "INTO", "IS", "JOIN", "KEEP", "KEY", "LIKE", "LOOP", "MATCHED", "MERGE", "MINUS", "NOT", "OF", "ON", "ONLY",
                "OR", "OVER", "PRIOR", "RECORD", "RETURN", "RETURNING", "SELECT", "SET", "SOME", "THEN", "TO", "UNION", "UNIQUE",
                "UPDATE", "USING", "VALUES", "WHEN", "WHERE", "WHILE", "WITH"
            };

            const int special = joinedHere(left, right);
            if (special >= 0)
                return special > 0;
            const QString l = text(left), r = text(right);
            if (noSpaceBefore.contains(r) || noSpaceAfter.contains(l))
                return true;
            if (isSign(left))
                return true;
            if (r == "(")
            {
                // A parameter list after the name of a procedure or function
                // being declared: Toad writes "PROCEDURE p (a NUMBER)", the
                // modern style as a call, "PROCEDURE p(a NUMBER)"
                if (m_declarationRules.contains(info(right).rule))
                    return m_options.style != toSqlFormatOptions::Toad;
                if (!m_callRules.contains(info(right).rule) || isOperator(l))
                    return false;
                return !(info(left).keyword && spaced.contains(l.toUpper()));
            }
            if (pairs.contains(l + r) && left->getStopIndex() + 1 == right->getStartIndex())
                return true;
            // Other operators and marks of several tokens, such as the "<<" of
            // a label: what was written without a space stays so
            if (left->getStopIndex() + 1 == right->getStartIndex() && isOperatorPart(l) && isOperatorPart(r))
                return true;
            return false;
        }

        // The comments on lines of their own above a token, or null
        DocPtr leadingComments(const antlr4::Token *token) const
        {
            std::vector<DocPtr> parts;
            for (const QString &comment : info(token).leading)
                parts.push_back(toSqlFormatCore::comment(comment));
            return parts.empty() ? nullptr : concat(std::move(parts));
        }

        DocPtr terminal(Terminal *node, bool withComments = true)
        {
            const antlr4::Token *token = node->getSymbol();
            const TokenInfo &about = info(token);
            std::vector<DocPtr> parts;
            if (withComments)
                parts.push_back(leadingComments(token));
            QString word = text(token);
            if (about.keyword && m_options.keywordCase == toSqlFormatOptions::Upper)
                word = word.toUpper();
            else if (about.keyword && m_options.keywordCase == toSqlFormatOptions::Lower)
                word = word.toLower();
            else if (about.name && m_options.identifierCase == toSqlFormatOptions::Upper)
                word = word.toUpper();
            else if (about.name && m_options.identifierCase == toSqlFormatOptions::Lower)
                word = word.toLower();
            parts.push_back(text(word));
            for (const QString &comment : about.trailing)
            {
                if (comment.startsWith("/*") && !comment.contains('\n'))
                    parts.push_back(text(" " + comment));
                else
                    parts.push_back(lineSuffix(" " + comment));
            }
            return concat(std::move(parts));
        }

        Item item(Node *node)
        {
            Item result;
            result.node = node;
            if (Terminal *leafNode = dynamic_cast<Terminal*>(node))
            {
                if (leafNode->getSymbol()->getType() == antlr4::Token::EOF)
                    return result;
                result.first = result.last = leafNode->getSymbol();
                result.doc = terminal(leafNode);
                return result;
            }
            Rule *rule = dynamic_cast<Rule*>(node);
            if (!rule || !rule->getStart() || !rule->getStop() || rule->children.empty()
                    || rule->getStop()->getTokenIndex() < rule->getStart()->getTokenIndex())
                return result; // a rule that matched nothing
            result.first = rule->getStart();
            result.last = rule->getStop();
            result.doc = this->rule(rule);
            return result;
        }

        Items items(Rule *rule, size_t from = 0)
        {
            Items result;
            for (size_t i = from; i < rule->children.size(); ++i)
            {
                Item child = item(rule->children[i]);
                if (child.doc)
                    result.push_back(std::move(child));
            }
            return result;
        }

        static Item merged(const Items &all, size_t from, size_t to, DocPtr doc)
        {
            Item result;
            result.doc = std::move(doc);
            result.first = all[from].first;
            result.last = all[to - 1].last;
            return result;
        }

        // Parts one after the other, with a line between them where they are
        // not joined. The lines break where the text line is full.
        DocPtr plain(const Items &all, size_t from, size_t to)
        {
            std::vector<DocPtr> parts;
            std::vector<DocPtr> piece;
            for (size_t i = from; i < to; ++i)
            {
                if (i > from && !joined(all[i - 1].last, all[i].first))
                {
                    parts.push_back(concat(std::move(piece)));
                    parts.push_back(leaf(Doc::Line));
                    piece.clear();
                }
                piece.push_back(all[i].doc);
            }
            if (piece.empty())
                return nullptr;
            if (parts.empty())
                return concat(std::move(piece));
            parts.push_back(concat(std::move(piece)));
            return fill(std::move(parts), true);
        }

        // The general layout of the parts of a rule:
        //  - what is in parentheses goes on lines of its own, indented, if
        //    it does not fit behind the opening one;
        //  - the elements of a list with commas go on a line each if they
        //    do not fit on one, or fill the lines if they are many and small.
        DocPtr sequence(const Items &all, size_t from, size_t to)
        {
            // parentheses first: each pair becomes one part
            Items parts;
            for (size_t i = from; i < to; ++i)
            {
                if (!all[i].is("("))
                {
                    parts.push_back(all[i]);
                    continue;
                }
                size_t close = i + 1;
                for (int depth = 1; close < to; ++close)
                {
                    if (all[close].is("("))
                        ++depth;
                    else if (all[close].is(")") && --depth == 0)
                        break;
                }
                if (close >= to)
                {
                    parts.push_back(all[i]); // not closed within this rule
                    continue;
                }
                DocPtr inner = close > i + 1 ? sequence(all, i + 1, close) : nullptr;
                // Modern: the content on lines of its own, indented. Toad: behind
                // the parenthesis, and further lines below where it starts.
                DocPtr doc;
                if (!inner)
                    doc = concat({ all[i].doc, all[close].doc });
                else if (toad() && !(m_blockRules.contains(info(all[i].first).rule) && inner->kind == Doc::Group))
                    doc = group(concat({ all[i].doc, align(inner), all[close].doc }));
                else
                    doc = group(concat({ all[i].doc, nest(concat({ leaf(Doc::SoftLine), inner })), leaf(Doc::SoftLine), all[close].doc }));
                parts.push_back(merged(all, i, close + 1, doc));
                i = close;
            }

            bool commas = false;
            for (const Item &part : parts)
                commas = commas || part.is(",");
            if (!commas)
                return plain(parts, 0, parts.size());

            // the elements between the commas
            std::vector<DocPtr> elements;
            bool allShort = true;
            size_t begin = 0;
            for (size_t i = 0; i <= parts.size(); ++i)
            {
                if (i < parts.size() && !parts[i].is(","))
                    continue;
                DocPtr element = plain(parts, begin, i);
                allShort = allShort && i - begin == 1 && parts[begin].first == parts[begin].last;
                if (i < parts.size())
                    element = concat({ element, parts[i].doc });
                elements.push_back(element);
                begin = i + 1;
            }
            std::vector<DocPtr> list;
            for (size_t i = 0; i < elements.size(); ++i)
            {
                if (i > 0)
                    list.push_back(leaf(Doc::Line));
                list.push_back(elements[i]);
            }
            if (allShort && elements.size() > 4)
                return fill(std::move(list), false);
            return group(concat(std::move(list)));
        }

        DocPtr sequence(const Items &all)
        {
            return sequence(all, 0, all.size());
        }

        /** A clause of a statement: its keywords and what they govern */
        struct Clause
        {
            DocPtr comments;   // comment lines above it
            DocPtr head;       // the keywords
            int headWidth = 0;
            DocPtr body;       // what they govern; may be missing
            DocPtr whole;      // instead of head and body: a part that is laid out already
            bool hard = false; // starts a line even if the statement would fit on one
        };
        typedef std::vector<Clause> Series;

        bool toad() const
        {
            return m_options.style == toSqlFormatOptions::Toad;
        }

        // The parts from..to as a clause: the keywords they start with are
        // its head, at most maxHead of them.
        Clause clauseOf(const Items &all, size_t from, size_t to, size_t maxHead = size_t(-1))
        {
            Clause result;
            size_t body = from;
            while (body < to && body - from < maxHead && all[body].isTerminal() && info(all[body].first).keyword)
                ++body;
            if (body == from)
            {
                result.whole = sequence(all, from, to);
                return result;
            }
            std::vector<DocPtr> head;
            for (size_t i = from; i < body; ++i)
            {
                if (i > from)
                {
                    head.push_back(text(" "));
                    ++result.headWidth;
                }
                // the comments above the first keyword go above the clause
                head.push_back(i == from ? terminal(dynamic_cast<Terminal*>(all[i].node), false) : all[i].doc);
                result.headWidth += int(text(all[i].first).size());
            }
            result.comments = leadingComments(all[from].first);
            result.head = concat(std::move(head));
            if (body < to)
                result.body = sequence(all, body, to);
            return result;
        }

        Clause clauseOf(const Items &all)
        {
            return clauseOf(all, 0, all.size());
        }

        static Clause wholeClause(DocPtr doc, bool hard = false)
        {
            Clause result;
            result.whole = std::move(doc);
            result.hard = hard;
            return result;
        }

        // Clauses become a statement.
        //
        // Modern: each clause on one line if it fits, else what it governs
        // below its keywords, indented.
        //   WHERE a = 1          WHERE
        //                            a = 1
        //                            AND b = 2
        //
        // Toad: the keywords end in one column, the "river", and what they
        // govern starts behind it and stays there on further lines.
        //     SELECT a,
        //            b
        //       FROM t
        //   ORDER BY a
        // The river is as wide as the longest keywords, or as the first
        // ones for a statement that is not a query (firstSetsRiver).
        DocPtr finalize(const Series &series, bool firstSetsRiver = false)
        {
            // keywords longer than this stand out to the left instead of widening the river
            const int widest = 10;
            int river = 0;
            if (toad() && firstSetsRiver && !series.empty() && series[0].head)
                river = series[0].headWidth;
            else if (toad())
                for (const Clause &part : series)
                    if (part.head && part.headWidth <= widest)
                        river = qMax(river, part.headWidth);

            std::vector<DocPtr> parts;
            for (size_t i = 0; i < series.size(); ++i)
            {
                const Clause &part = series[i];
                if (i > 0)
                    parts.push_back(leaf(part.hard ? Doc::HardLine : Doc::Line));
                parts.push_back(part.comments);
                if (part.whole)
                    parts.push_back(part.whole);
                else if (toad())
                {
                    if (river > part.headWidth)
                        parts.push_back(ifBreak(QString(river - part.headWidth, ' ')));
                    parts.push_back(part.head);
                    if (part.body)
                    {
                        parts.push_back(text(" "));
                        parts.push_back(align(part.body));
                    }
                }
                else if (part.body)
                    parts.push_back(group(concat({ part.head, nest(concat({ leaf(Doc::Line), part.body })) })));
                else
                    parts.push_back(part.head);
            }
            DocPtr all = concat(std::move(parts));
            return group(toad() ? align(all) : all);
        }

        // A clause that stands for itself
        DocPtr clause(const Items &all, size_t from, size_t to)
        {
            return finalize({ clauseOf(all, from, to) });
        }

        // Parts one below the other if they do not fit on one line
        DocPtr lines(const Items &all, const QSet<size_t> &hardBefore = {})
        {
            std::vector<DocPtr> parts;
            for (size_t i = 0; i < all.size(); ++i)
            {
                if (i > 0 && !joined(all[i - 1].last, all[i].first))
                    parts.push_back(leaf(hardBefore.contains(all[i].rule()) ? Doc::HardLine : Doc::Line));
                parts.push_back(all[i].doc);
            }
            return group(concat(std::move(parts)));
        }

        static Rule *onlyChild(Rule *rule)
        {
            Rule *found = nullptr;
            for (Node *child : rule->children)
            {
                Rule *childRule = dynamic_cast<Rule*>(child);
                if (!childRule || found)
                    return nullptr;
                found = childRule;
            }
            return found;
        }

        const std::vector<antlr4::Token*> m_tokens;
        const toSqlFormatOptions m_options;
        QSet<size_t> m_callRules;
        QSet<size_t> m_declarationRules;
        QSet<size_t> m_blockRules;
        std::vector<TokenInfo> m_info;
};

/** Notes the first syntax error */
class ErrorListener : public antlr4::BaseErrorListener
{
    public:
        void syntaxError(antlr4::Recognizer *, antlr4::Token *, size_t line, size_t column, const std::string &message, std::exception_ptr) override
        {
            if (!first.isEmpty())
                return;
            // without the list of what could have stood there: it has hundreds of words
            QString what = QString::fromStdString(message);
            const qsizetype expecting = what.indexOf(" expecting ");
            if (expecting >= 0)
                what.truncate(expecting);
            first = QCoreApplication::translate("toSqlFormat", "line %1, column %2: %3").arg(line).arg(column + 1).arg(what);
        }
        QString first;
};

}
