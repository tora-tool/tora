/* This file is part of KGraphViewer.
   Copyright (C) 2006-2007 Gael de Chalendar <kleag@free.fr>

   KGraphViewer is free software; you can redistribute it and/or
   modify it under the terms of the GNU General Public
   License as published by the Free Software Foundation, version 2.

   This program is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
   General Public License for more details.

   You should have received a copy of the GNU General Public License
   along with this program; if not, write to the Free Software
   Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA
   02110-1301, USA
*/

#include "dotgrammar.h"
#include "dotgraph.h"
#include "DotGraphParsingHelper.h"

#include <QByteArrayView>
#include <QDebug>

#include <cctype>
#include <cmath>
#include <limits>
#include <string_view>

DotGraphParsingHelper* phelper = 0;

namespace
{

bool isSpace(char c)
{
  return std::isspace(static_cast<unsigned char>(c)) != 0;
}

bool isDigit(char c)
{
  return c >= '0' && c <= '9';
}

// A character of a name that needs no quotes. Bytes above 127 belong to
// UTF-8 sequences.
bool isNameChar(char c)
{
  return std::isalnum(static_cast<unsigned char>(c)) || c == '_' || static_cast<unsigned char>(c) >= 128;
}


/*
 * The tokens of the DOT language, see
 * https://graphviz.org/doc/info/lang.html
 */
class DotScanner
{
public:
  enum Kind
  {
    End,
    Name,       // letters, digits and underscores
    Numeral,
    Quoted,     // "...", with \" for a double quote inside
    Html,       // <...>, with matching angle brackets inside
    EdgeOp,     // -> or --
    Character,  // one of { } [ ] = , ; :
    Unknown
  };

  struct Token
  {
    Kind kind = End;
    std::string_view text;

    bool isId() const
    {
      return kind == Name || kind == Numeral || kind == Quoted || kind == Html;
    }
    bool is(char c) const
    {
      return kind == Character && text[0] == c;
    }
    // Keywords are written in any case; a quoted word is never one
    bool isKeyword(std::string_view keyword) const
    {
      if (kind != Name || text.size() != keyword.size())
        return false;
      for (size_t i = 0; i < keyword.size(); ++i)
        if (std::tolower(static_cast<unsigned char>(text[i])) != keyword[i])
          return false;
      return true;
    }
  };

  explicit DotScanner(std::string_view text) : m_text(text)
  {
    next();
  }

  const Token& token() const
  {
    return m_token;
  }

  // Returns the name or value that the current token, an ID, denotes and
  // goes on to the token after it. A quoted string loses its quotes, and
  // \" in it becomes a double quote. That is the only escape of the
  // language; others, such as \n in a label, are for those who use the value.
  std::string takeId()
  {
    const Token id = take();
    if (id.kind != Quoted)
      return std::string(id.text);
    std::string value;
    const std::string_view inner = id.text.substr(1, id.text.size() - 2);
    for (size_t pos = 0; pos < inner.size(); ++pos)
    {
      if (inner[pos] == '\\' && pos + 1 < inner.size())
      {
        ++pos;
        if (inner[pos] != '"')
          value += '\\';
      }
      value += inner[pos];
    }
    return value;
  }

  // Returns the current token and goes on to the one after it
  Token take()
  {
    const Token current = m_token;
    next();
    return current;
  }

private:
  char at(size_t pos) const
  {
    return pos < m_text.size() ? m_text[pos] : '\0';
  }

  // White space, comments, and lines for the C preprocessor
  void skip()
  {
    for (;;)
    {
      if (isSpace(at(m_pos)) && m_pos < m_text.size())
        ++m_pos;
      else if (at(m_pos) == '/' && at(m_pos + 1) == '*')
      {
        const size_t end = m_text.find("*/", m_pos + 2);
        if (end == std::string_view::npos)
          return; // not closed: the slash is reported as unknown
        m_pos = end + 2;
      }
      else if ((at(m_pos) == '/' && at(m_pos + 1) == '/')
               || (at(m_pos) == '#' && (m_pos == 0 || m_text[m_pos - 1] == '\n')))
      {
        const size_t end = m_text.find('\n', m_pos);
        m_pos = end == std::string_view::npos ? m_text.size() : end;
      }
      else
        return;
    }
  }

  void next()
  {
    skip();
    const size_t begin = m_pos;
    m_token.kind = scan();
    m_token.text = m_text.substr(begin, m_pos - begin);
  }

  Kind scan()
  {
    if (m_pos >= m_text.size())
      return End;
    const char c = m_text[m_pos];
    if (c == '-' && (at(m_pos + 1) == '>' || at(m_pos + 1) == '-'))
    {
      m_pos += 2;
      return EdgeOp;
    }
    if (isDigit(c) || ((c == '-' || c == '.') && (isDigit(at(m_pos + 1)) || (c == '-' && at(m_pos + 1) == '.' && isDigit(at(m_pos + 2))))))
    {
      if (c == '-')
        ++m_pos;
      while (isDigit(at(m_pos)))
        ++m_pos;
      if (at(m_pos) == '.')
      {
        ++m_pos;
        while (isDigit(at(m_pos)))
          ++m_pos;
      }
      return Numeral;
    }
    if (isNameChar(c))
    {
      while (m_pos < m_text.size() && isNameChar(m_text[m_pos]))
        ++m_pos;
      return Name;
    }
    if (c == '"')
    {
      for (size_t pos = m_pos + 1; pos < m_text.size(); ++pos)
      {
        if (m_text[pos] == '\\')
          ++pos; // the character after a backslash never ends the string
        else if (m_text[pos] == '"')
        {
          m_pos = pos + 1;
          return Quoted;
        }
      }
      ++m_pos;
      return Unknown;
    }
    if (c == '<')
    {
      int depth = 0;
      for (size_t pos = m_pos; pos < m_text.size(); ++pos)
      {
        if (m_text[pos] == '<')
          ++depth;
        else if (m_text[pos] == '>' && --depth == 0)
        {
          m_pos = pos + 1;
          return Html;
        }
      }
      ++m_pos;
      return Unknown;
    }
    ++m_pos;
    return std::string_view("{}[]=,;:").find(c) != std::string_view::npos ? Character : Unknown;
  }

  std::string_view m_text;
  size_t m_pos = 0;
  Token m_token;
};

/*
 * The grammar of the DOT language, as far as Graphviz uses it for its
 * output. Not read: an edge that starts or ends at a subgraph, and strings
 * joined with "+". Graphviz writes neither.
 *
 * Each function reads one construct and tells the helper what it found.
 * It returns false when the text is not what it expects.
 */
class DotParser
{
public:
  DotParser(std::string_view text, DotGraphParsingHelper& helper) : m_scanner(text), m_helper(helper) {}

  // [strict] (graph | digraph) [ID] { statements }
  bool graph()
  {
    if (token().isKeyword("strict"))
    {
      m_scanner.take();
      m_helper.graph->strict(true);
    }
    if (token().isKeyword("graph"))
      m_helper.graph->directed(false);
    else if (token().isKeyword("digraph"))
      m_helper.graph->directed(true);
    else
      return false;
    m_scanner.take();
    if (token().isId())
      m_helper.graph->setId(QString::fromStdString(m_scanner.takeId()));
    if (!character('{') || !statements() || !character('}'))
      return false;
    m_helper.finalactions();
    return token().kind == DotScanner::End;
  }

private:
  const DotScanner::Token& token() const
  {
    return m_scanner.token();
  }

  bool character(char c)
  {
    if (!token().is(c))
      return false;
    m_scanner.take();
    return true;
  }

  bool atSubgraph() const
  {
    return token().is('{') || token().isKeyword("subgraph");
  }

  // Statements up to the closing brace, each optionally followed by ";"
  bool statements()
  {
    for (;;)
    {
      while (character(';'))
        ;
      if (token().is('}'))
        return true;
      if (!statement())
        return false;
    }
  }

  bool statement()
  {
    if (atSubgraph())
      return subgraph() && token().kind != DotScanner::EdgeOp;

    for (const char *keyword : { "graph", "node", "edge" })
      if (token().isKeyword(keyword))
      {
        m_scanner.take();
        return defaults(keyword);
      }

    if (!token().isId())
      return false;
    const std::string id = m_scanner.takeId();
    if (character('='))
    {
      // ID = ID sets an attribute of the graph or subgraph
      if (!token().isId())
        return false;
      m_helper.attributes[id] = m_scanner.takeId();
      setGraphAttributes();
      return true;
    }
    if (!port())
      return false;
    return token().kind == DotScanner::EdgeOp ? edge(id) : node(id);
  }

  // (graph | node | edge) [ attributes ]
  bool defaults(const std::string& of)
  {
    if (!token().is('[') || !attributeLists())
      return false;
    if (of == "graph")
      setGraphAttributes();
    else
    {
      m_helper.attributed = of;
      m_helper.setattributedlist();
    }
    return true;
  }

  // The attributes read belong to the graph, or to the subgraph being read
  void setGraphAttributes()
  {
    m_helper.attributed = "graph";
    m_helper.setattributedlist();
    if (m_helper.z == 1)
      m_helper.setgraphattributes();
    else
      m_helper.setsubgraphattributes();
  }

  // ID [port] [ attributes ]
  bool node(const std::string& id)
  {
    m_helper.createnode(id);
    if (!attributeLists())
      return false;
    m_helper.attributed = "node";
    // The node gets the attributes written for it, not the defaults
    pushAttributes();
    m_helper.setattributedlist();
    m_helper.setnodeattributes();
    popAttributes();
    return true;
  }

  // ID [port] (edgeop ID [port])+ [ attributes ]
  bool edge(const std::string& from)
  {
    m_helper.edgebound(from);
    while (token().kind == DotScanner::EdgeOp)
    {
      m_scanner.take();
      if (!token().isId())
        return false;
      m_helper.edgebound(m_scanner.takeId());
      if (!port())
        return false;
    }
    if (!attributeLists())
      return false;
    m_helper.attributed = "edge";
    pushAttributes();
    m_helper.setattributedlist();
    m_helper.createedges();
    popAttributes();
    return true;
  }

  // [: ID [: ID]]
  // Where on a node an edge ends is in the edge's drawing operations already.
  bool port()
  {
    for (int i = 0; i < 2 && character(':'); ++i)
    {
      if (!token().isId())
        return false;
      m_scanner.take();
    }
    return true;
  }

  // ([ ID [= ID] ... ])*, the attributes separated by "," or ";" or nothing
  bool attributeLists()
  {
    while (character('['))
    {
      while (!character(']'))
      {
        if (!token().isId())
          return false;
        const std::string name = m_scanner.takeId();
        std::string value;
        if (character('='))
        {
          if (!token().isId())
            return false;
          value = m_scanner.takeId();
        }
        m_helper.attributes[name] = value;
        if (!character(','))
          character(';');
      }
    }
    return true;
  }

  // [subgraph [ID]] { statements }, or subgraph ID for one read before
  bool subgraph()
  {
    m_helper.subgraphid.clear();
    if (token().isKeyword("subgraph"))
    {
      m_scanner.take();
      if (token().isId())
        m_helper.subgraphid = m_scanner.takeId();
      if (!token().is('{'))
      {
        m_helper.subgraphid.clear();
        return true;
      }
    }
    if (!character('{'))
      return false;
    m_helper.createsubgraph();
    if (++m_helper.z > m_helper.maxZ)
      m_helper.maxZ = m_helper.z;
    pushAttributes();
    if (!statements() || !character('}'))
      return false;
    --m_helper.z;
    m_helper.gs = 0;
    popAttributes();
    return true;
  }

  void pushAttributes()
  {
    m_helper.graphAttributesStack.push_back(m_helper.graphAttributes);
    m_helper.graphAttributes.clear();
    m_helper.nodesAttributesStack.push_back(m_helper.nodesAttributes);
    m_helper.nodesAttributes.clear();
    m_helper.edgesAttributesStack.push_back(m_helper.edgesAttributes);
    m_helper.edgesAttributes.clear();
  }

  void popAttributes()
  {
    m_helper.graphAttributes = m_helper.graphAttributesStack.back();
    m_helper.graphAttributesStack.pop_back();
    m_helper.nodesAttributes = m_helper.nodesAttributesStack.back();
    m_helper.nodesAttributesStack.pop_back();
    m_helper.edgesAttributes = m_helper.edgesAttributesStack.back();
    m_helper.edgesAttributesStack.pop_back();
  }

  DotScanner m_scanner;
  DotGraphParsingHelper& m_helper;
};

/*
 * Reads numbers and the drawing operations of xdot from a text. Each
 * function tries to read at the current position. On success it moves
 * behind what it read and returns true; on failure it stays where it was.
 */
class ValueScanner
{
public:
  explicit ValueScanner(std::string_view text) : m_text(text) {}

  bool atEnd() const
  {
    return m_pos >= m_text.size();
  }

  bool character(char c)
  {
    if (atEnd() || m_text[m_pos] != c)
      return false;
    ++m_pos;
    return true;
  }

  // The operation letter, if it is one of those given
  bool oneOf(std::string_view letters, char& letter)
  {
    if (atEnd() || letters.find(m_text[m_pos]) == std::string_view::npos)
      return false;
    letter = m_text[m_pos++];
    return true;
  }

  void skipSpaces()
  {
    while (!atEnd() && isSpace(m_text[m_pos]))
      ++m_pos;
  }

  // At least one white space character
  bool spaces()
  {
    const size_t begin = m_pos;
    skipSpaces();
    return m_pos > begin;
  }

  // White space, in which a line may be continued with a backslash
  bool spacesOrContinuations()
  {
    const size_t begin = m_pos;
    for (;;)
    {
      if (m_pos + 1 < m_text.size() && m_text[m_pos] == '\\' && (m_text[m_pos + 1] == '\r' || m_text[m_pos + 1] == '\n'))
      {
        m_pos += m_text.compare(m_pos + 1, 2, "\r\n") == 0 ? 3 : 2;
      }
      else if (!atEnd() && isSpace(m_text[m_pos]))
        ++m_pos;
      else
        break;
    }
    return m_pos > begin;
  }

  // [+-] digit+, within the range of int
  bool integer(int& value)
  {
    size_t pos = m_pos;
    const bool negative = pos < m_text.size() && m_text[pos] == '-';
    if (pos < m_text.size() && (m_text[pos] == '-' || m_text[pos] == '+'))
      ++pos;
    const size_t digits = pos;
    long long number = 0;
    for (; pos < m_text.size() && isDigit(m_text[pos]); ++pos)
    {
      number = number * 10 + (m_text[pos] - '0');
      if (number > 1LL + std::numeric_limits<int>::max())
        return false;
    }
    if (pos == digits || (!negative && number > std::numeric_limits<int>::max()))
      return false;
    value = static_cast<int>(negative ? -number : number);
    m_pos = pos;
    return true;
  }

  // A coordinate or size. Graphviz writes them with decimals; the drawing
  // code works with whole numbers, so the decimals are dropped.
  bool wholePart(int& value)
  {
    if (!integer(value))
      return false;
    const size_t before = m_pos;
    int decimals;
    if (!((character('.') || character(',')) && integer(decimals)))
      m_pos = before;
    return true;
  }

  // n -text: a text of n bytes
  bool counted(QString& text)
  {
    const size_t begin = m_pos;
    int count;
    if (integer(count) && spaces() && character('-') && count >= 0 && m_text.size() - m_pos >= static_cast<size_t>(count))
    {
      text = QString::fromUtf8(m_text.data() + m_pos, count);
      m_pos += count;
      return true;
    }
    m_pos = begin;
    return false;
  }

  // [+-] (digit+ [. digit*] | . digit+) [(e | E) [+-] digit+]
  bool real(double& value)
  {
    size_t pos = m_pos;
    const bool negative = pos < m_text.size() && m_text[pos] == '-';
    if (pos < m_text.size() && (m_text[pos] == '-' || m_text[pos] == '+'))
      ++pos;
    const size_t begin = pos;
    // The power of ten of the first digit that is not zero, to tell a
    // number that is too large from one that is too small
    int magnitude = 0;
    bool significant = false;
    while (pos < m_text.size() && isDigit(m_text[pos]))
    {
      significant = significant || m_text[pos] != '0';
      if (significant)
        ++magnitude;
      ++pos;
    }
    size_t digits = pos - begin;
    if (pos < m_text.size() && m_text[pos] == '.')
    {
      const size_t dot = pos++;
      while (pos < m_text.size() && isDigit(m_text[pos]))
      {
        significant = significant || m_text[pos] != '0';
        if (!significant)
          --magnitude;
        ++pos;
      }
      digits += pos - dot - 1;
    }
    if (digits == 0)
      return false;
    if (pos < m_text.size() && (m_text[pos] == 'e' || m_text[pos] == 'E'))
    {
      ++pos;
      const bool negativeExponent = pos < m_text.size() && m_text[pos] == '-';
      if (pos < m_text.size() && (m_text[pos] == '-' || m_text[pos] == '+'))
        ++pos;
      const size_t exponentBegin = pos;
      int exponent = 0;
      for (; pos < m_text.size() && isDigit(m_text[pos]); ++pos)
        if (exponent < 100000)
          exponent = exponent * 10 + (m_text[pos] - '0');
      if (pos == exponentBegin)
        return false;
      magnitude += negativeExponent ? -exponent : exponent;
    }
    // Unlike strtod, this does not depend on the locale. It refuses a
    // number that a double cannot hold.
    bool ok = false;
    double number = QByteArrayView(m_text.data() + begin, pos - begin).toDouble(&ok);
    if (!ok)
      number = significant && magnitude > 0 ? std::numeric_limits<double>::infinity() : 0;
    value = negative ? -number : number;
    m_pos = pos;
    return true;
  }

  // Two hexadecimal digits
  bool hexByte(int& value)
  {
    if (m_pos + 2 > m_text.size())
      return false;
    int number = 0;
    for (size_t pos = m_pos; pos < m_pos + 2; ++pos)
    {
      const char c = m_text[pos];
      if (!std::isxdigit(static_cast<unsigned char>(c)))
        return false;
      number = number * 16 + (isDigit(c) ? c - '0' : std::tolower(static_cast<unsigned char>(c)) - 'a' + 10);
    }
    value = number;
    m_pos += 2;
    return true;
  }

  /*
   * One drawing operation with the white space that ends it. The format is
   * described at https://graphviz.org/docs/outputs/canon/#xdot
   *
   *   E e  x y w h              ellipse, filled or not
   *   P p L B b  n x1 y1 ...    polygon, polyline, B-spline of n points
   *   T  x y j w n -text        text
   *   C c S  n -text            fill color, pen color, style
   *   F  s n -text              font size and name
   *   t  f                      font characteristics
   *
   * Not read: I, an image.
   */
  bool operation(DotRenderOp& op)
  {
    const size_t begin = m_pos;
    op = DotRenderOp();
    char letter;
    bool read = false;
    if (oneOf("Ee", letter))
      read = spaces() && numbers(op, 4);
    else if (oneOf("PpLBb", letter))
    {
      int count;
      read = spaces() && integer(count) && spaces() && count >= 0;
      if (read)
        op.integers.push_back(count);
      for (int i = 0; read && i < 2 * count; ++i)
      {
        int number = 0;
        read = wholePart(number) && spacesOrContinuations();
        op.integers.push_back(number);
      }
    }
    else if (oneOf("T", letter))
      read = spaces() && numbers(op, 4) && counted(op.str) && spaces();
    else if (oneOf("CcS", letter))
      read = spaces() && counted(op.str) && spaces();
    else if (oneOf("F", letter))
      read = spaces() && numbers(op, 1) && counted(op.str) && spaces();
    else if (oneOf("t", letter))
      read = spaces() && numbers(op, 1);
    if (!read)
    {
      m_pos = begin;
      return false;
    }
    op.renderop = QChar(letter);
    return true;
  }

private:
  // count numbers, each followed by white space
  bool numbers(DotRenderOp& op, int count)
  {
    for (int i = 0; i < count; ++i)
    {
      int number;
      if (!wholePart(number) || !spaces())
        return false;
      op.integers.push_back(number);
    }
    return true;
  }

  std::string_view m_text;
  size_t m_pos = 0;
};

}

bool parse(const std::string& str)
{
  if (!phelper)
    return false;
  return DotParser(str, *phelper).graph();
}

bool dotSourceIsUndirected(const std::string& str)
{
  DotScanner scanner(str);
  if (scanner.token().isKeyword("strict"))
    scanner.take();
  return scanner.token().isKeyword("graph");
}

bool parse_reals(char const* str, std::vector<double>& v)
{
  ValueScanner scanner(str);
  double value;
  scanner.skipSpaces();
  if (!scanner.real(value))
    return false;
  v.push_back(value);
  for (;;)
  {
    ValueScanner ahead = scanner;
    ahead.skipSpaces();
    if (!ahead.character(','))
      break;
    ahead.skipSpaces();
    if (!ahead.real(value))
      break;
    v.push_back(value);
    scanner = ahead;
  }
  return scanner.atEnd();
}

bool parse_renderop(const std::string& str, DotRenderOpVec& arenderopvec)
{
  if (str.empty())
    return false;
  ValueScanner scanner(str);
  DotRenderOp op;
  bool any = false;
  while (scanner.operation(op))
  {
    arenderopvec.push_back(op);
    any = true;
  }
  if (!any || !scanner.atEnd())
  {
    qCritical() << "Drawing operations not understood:" << QString::fromStdString(str);
    return false;
  }
  return true;
}

bool parse_numeric_color(char const* str, QColor& c)
{
  if (str == 0)
    return false;
  {
    ValueScanner scanner(str);
    int r, g, b, a = 255;
    // white space may stand before each part, not after the last
    const auto part = [&scanner](int& value)
    {
      ValueScanner ahead = scanner;
      ahead.skipSpaces();
      if (!ahead.hexByte(value))
        return false;
      scanner = ahead;
      return true;
    };
    scanner.skipSpaces();
    if (scanner.character('#') && part(r) && part(g) && part(b) && (part(a) || true) && scanner.atEnd())
    {
      c.setRgb(r, g, b, a);
      return true;
    }
  }
  ValueScanner scanner(str);
  double hsv[3];
  for (int i = 0; i < 3; ++i)
  {
    scanner.skipSpaces();
    if (i > 0 && scanner.character(','))
      scanner.skipSpaces();
    if (!scanner.real(hsv[i]))
      return false;
  }
  if (!scanner.atEnd())
    return false;
  // each between 0 and 1
  for (double part : hsv)
    if (!(part >= 0 && part <= 1))
      return false;
  c.setHsvF(hsv[0], hsv[1], hsv[2]);
  return true;
}
