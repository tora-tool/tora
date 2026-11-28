#pragma once

#if _MSC_VER
#pragma warning(push)
// some warnings still occur at this level
// if necessary, disable specific warnings not covered by previous pragma
#pragma warning(disable:4800)
#pragma warning(disable:4251)
#endif

#include "core/tofactory.h"
#include "core/tora_export.h"

#include <assert.h>
#include <memory>
#include <string>
#include <QtCore/QString>
#include <QtCore/QList>
#include <QtCore/QMap>
#include <QtCore/QSet>
#include <QtCore/QPointer>
#include <QtCore/QVariant>
#include <QtCore/QVector>

#include <boost/iterator/iterator_facade.hpp>

#include <iostream>
#include <ostream>

namespace SQLParser
{
    class Token;
    class Statement;
    class ParseException;

    /* each instance of T_SELECT can holds transtation map TABLE_ALIAS -> TABLE_REF */
    class TORA_EXPORT Translation : public QMap<QString, Token*>
    {
        public:
            virtual ~Translation() {};
    };

    /* each instance of T_SELECT also holds a map TABLE_NAME -> TABLE_REF, the same table can be referenced more than once */
    typedef QMultiMap<QString, Token*> TableReferences;

    class TORA_EXPORT ObjectCache
    {
        public:
            class TableInfo
            {
                public:
                    TableInfo(QString const& schema, QString const& table, QList<QString> columns)
                        : _mSchema(schema)
                        , _mTable(table)
                        , _mColumns(columns)
                    {};
                    TableInfo(TableInfo const& other)
                        : _mSchema(other._mSchema)
                        , _mTable(other._mTable)
                        , _mColumns(other._mColumns)
                    {};

                    inline QString const& schemaName() const
                    {
                        return _mSchema;
                    }
                    inline QString const& tableName() const
                    {
                        return _mTable;
                    };
                    inline QList<QString> const& columns() const
                    {
                        return _mColumns;
                    };
                protected:
                    QString _mSchema;
                    QString _mTable;
                    QList<QString> _mColumns;
            };

            inline bool tableExists(QString const& currentSchema, QString const& schema, QString const& table) const
            {
                return getTable(currentSchema, schema, table) != _mTableMap.end();
            };

            inline bool columnExists(QString const& schema, QString const& table, QString const& column) const
            {
                QMap<QPair<QString, QString>, TableInfo>::const_iterator t;
                if ( (t = getTable(schema, schema, table)) != _mTableMap.end())
                {
                    return t->columns().contains(column);
                }
                else
                {
                    return false;
                }
            };

            inline void addTable(TableInfo const& other)
            {
                _mTableMap.insert(qMakePair(other.schemaName(), other.tableName()), other);
            }
        protected:
            QMap<QPair<QString, QString>, TableInfo>::const_iterator getTable(QString const& currentSchema, QString const& schema, QString const& table) const;

            QMap<QPair<QString, QString>, TableInfo> _mTableMap;
            QMap<QPair<QString, QString>, QPair<QString, QString> > _mSynonymMap;
    };

    /*
     * Token's position in the source
     */
    class TORA_EXPORT Position
    {
        public:
            Position(unsigned line, unsigned linePos): _mLine(line), _mLinePos(linePos) {};
            Position(Position const&other): _mLine(other._mLine), _mLinePos(other._mLinePos) {};

            inline unsigned getLine() const
            {
                return _mLine;
            };
            inline unsigned getLinePos() const
            {
                return _mLinePos;
            };
            inline QString toString() const
            {
                return QString("[%1,%2]").arg(_mLine).arg(_mLinePos);
            };
            inline bool isValid() const
            {
                return _mLine != 0;
            }
            inline bool operator== (const Position &other) const
            {
                return _mLine == other._mLine && _mLinePos == other._mLinePos;
            }

            inline bool operator!= (const Position &other) const
            {
                return !(*this == other);
            };

            inline bool operator< (const Position &other) const
            {
                return (_mLine < other._mLine) || (_mLine == other._mLine && _mLinePos < other._mLinePos);
            };

            inline bool operator> (const Position &other) const
            {
                return (_mLine > other._mLine) || (_mLine == other._mLine && _mLinePos > other._mLinePos);
            };

			inline bool operator<= (const Position &other) const
			{
				return !(*this > other);
			};

			inline bool operator>= (const Position &other) const
			{
				return !(*this < other);
			};

			inline Position& operator=(const Position& other)
			{
			    _mLine = other._mLine;
			    _mLinePos = other._mLinePos;
			    return *this;
			}

        private:
            unsigned _mLine, _mLinePos;
    };

    /*
     * Token - an element in AST tree hierarchy
     */
    class TORA_EXPORT Token : public QObject // inherit from QObject for QPointer
    {
        public:
            // TreeModel methods
            inline int columnCount()     const
            {
                return 1;
            };
            inline int childCount()      const
            {
                return _mChildren.size();
            };
            inline QVariant data(int)    const
            {
                return QVariant(toString());
            };
            inline Token* child(int row) const
            {
                return _mChildren.value(row);
            };
            inline Token* parent()       const
            {
                return _mParent;
            };
            inline int row() const
            {
                if (_mParent == NULL)
                    return 0;
                return _mParent->_mChildren.indexOf(const_cast<Token*>(this));
            };

            enum TokenType
            {
                // Special node types
                X_UNASSIGNED = 0,
                X_ROOT,
                X_FAILURE,
                X_COMMENT,
                X_EOF,
                // Leaf node
                L_RESERVED,
                L_TABLENAME,
                L_SCHEMANAME,
                L_FUNCTIONNAME,
                L_PROCEDURENAME,
                L_PACKAGENAME,
                L_BINDVARNAME,
                L_CURSORNAME,
                L_EXCEPTIONNAME,
                L_TABLEALIAS,
                L_IDENTIFIER,
                L_JOIN,
                L_ON,
                L_JOINING_CLAUSE,
                L_USING,
                // Leaf node (PLSQL only)
                L_VARIABLE,
                L_DATATYPE,
                L_PARAMETER,
                // Structural node types
                S_SUBQUERY_FACTORED,
                S_SUBQUERY_NESTED,
                L_SUBQUERY_ALIAS,
                S_UNION,
                S_MINUS,
                S_INTERSECT,
                S_WITH,
                S_COLUMN_LIST,
                S_FROM,
                S_WHERE,
                S_COND_AND,
                S_COND_OR,
                S_COND_IN,
                S_IDENTIFIER,
                S_TABLE_REF,
                S_OPERATOR_BINARY,
                S_GROUP
            };

            enum UsageType
            {
                Unknown,
                Declaration,
                Usage,
                UsageL // Used in LVALUE
            };

            Token(Token *parent, const Position &pos, const QString &str, const TokenType& tokentype = X_UNASSIGNED)
                : _mParent(parent)
                , _mPosition(pos)
                , _mStr(str)
                , _mTokenType(tokentype) // will be overwritten by descendant
                , _mUsageType(Unknown)
                , _mDepth(parent ? parent->_mDepth + 1 : 0)
            {};

            Token(const Token& other)
                : _mParent(other._mParent)
                , _mPosition(other._mPosition)
                , _mStr(other._mStr)
                , _mTokenType(other._mTokenType) // will be overwritten by descendant
                , _mUsageType(other._mUsageType)
                , _mTokenATypeName(other._mTokenATypeName)
                , _mChildren(other._mChildren)
                , _mSpacesPrev(other._mSpacesPrev)
                , _mSpacesPost(other._mSpacesPost)
                , _mMetadata(other._mMetadata)
                , _mDepth(other._mDepth)
            {
                //size_t me = this->size();
                //size_t oth = other.size();
                assert( this->size() >= other.size());
            };

            virtual ~Token()
            {};
            virtual size_t size() const
            {
                return sizeof(*this);
            };

            const Position& getPosition() const
            {
                return _mPosition;
            };
            operator const Position&() const
            {
                return getPosition();
            };

            //Some tokens do not have its position, in this case return position of the leftest leaf
            const Position& getValidPosition() const
            {
                Token const *root = this;
                while (!root->getPosition().isValid())
                {
                    auto children = root->getChildren();
                    if (children.empty())
                        break;
                    else
                        root = children.at(0);
                }
                return root->getPosition();
            }

            virtual const QString& toString() const
            {
                static const QString Empty;
                if (getPosition().getLine() == 0)
                   return Empty;
                if (getTokenType() == X_EOF)
                	return Empty;
                return _mStr;
            };

            operator const QString&() const
            {
                return toString();
            };
            QString toStringFull() const
            {
                QString retval;
                for (const auto spacesPrev = _mSpacesPrev; const QPointer<Token> &space : spacesPrev)
                {
                    retval += space->toString();
                }
                retval += this->toString();
                for (const auto spacesPost = _mSpacesPost; const QPointer<Token> &space : spacesPost)
                {
                    retval += space->toString();
                }
                return retval;
            };

            QString toStringRecursive(bool spaces = true) const
            {
                QString retval(spaces ? toStringFull() : toString());
                QString retval_pre, retval_post;
                //retval_pre += '[';
                //retval += getPosition().toString();
                for (const auto childrenCopy = _mChildren; const QPointer<Token> &child : childrenCopy)
                {
                    Position child_position = child->getValidPosition();

                    if(child_position < this->getPosition())
                        retval_pre += child->toStringRecursive(spaces);
                    else
                        retval_post += child->toStringRecursive(spaces);
                }
                //retval_post += ']';
                return retval_pre + retval + retval_post;
            };

            QString toLispStringRecursive() const
            {
                QString retval;
                retval += "(";
                retval += _mStr + "/" + getTokenATypeName() + "[" + getTokenTypeString() + "]";
                for (const auto childrenCopy = _mChildren; const QPointer<Token> &child : childrenCopy)
                {
                    retval += "(";
                    retval += child->toLispStringRecursive();
                    retval += ")";
                }
                retval += ")";
                return retval;
            };

            inline bool isLeaf() const
            {
                return _mChildren.isEmpty();
            };

            inline const TokenType& getTokenType() const
            {
                return _mTokenType;
            };
            inline const char* getTokenTypeString() const
            {
                return TokenType2Text[_mTokenType];
            };

            inline const QString& getTokenATypeName() const
            {
                return _mTokenATypeName;
            };
            inline void setTokenATypeName(QString const& name)
            {
                _mTokenATypeName = name;
            };

            inline const UsageType& getTokenUsageType() const
            {
                return _mUsageType;
            };
            inline void setTokenUsageType(UsageType usage)
            {
                _mUsageType = usage;
            };

            inline unsigned depth() const
            {
                return _mDepth;
            }

            inline void appendChild(QPointer<Token> child)
            {
                _mChildren.append(child);
            };
            /** Make a token that was created below another one a child of this one.
                For parsers that only learn where a token belongs after creating it.
            */
            inline void adoptChild(Token *child)
            {
                child->_mParent = this;
                child->setParent(this); // the QObject parent, which deletes it
                child->updateDepth();
                _mChildren.append(child);
            };
            inline void addSpacer(QPointer<Token> space)
            {
                if (space->getPosition() < getPosition())
                    _mSpacesPrev.append(space);
                else
                    _mSpacesPost.append(space);
            };

            inline void replaceChild(int index, Token* newOne)
            {
                _mChildren.replace(index, newOne);
                for (const auto children = newOne->_mChildren; const QPointer<Token> &child : children)
                {
                    child->_mParent = newOne;
                }
            };

            inline QList<QPointer<Token> > const& getChildren() const
            {
                return _mChildren;
            };

            inline QList<QPointer<Token> > const& prevTokens() const
            {
                return _mSpacesPrev;
            }

            inline QList<QPointer<Token> > const& postTokens() const
            {
                return _mSpacesPost;
            }

	    inline QMap<QString, QVariant>& metadata() const { return _mMetadata; }

            //inline Translation& aliasTranslation() { return _mAliasTranslation; };
            //inline Translation const& aliasTranslation() const { return _mAliasTranslation; };

            //inline Token const* nodeAlias() const { return _mAlias; };
            //inline void setNodeAlias(Token const *t) { _mAlias = t; };

            //inline QSet<Token*>& nodeTables() { return _mTables; };
            //inline const QSet<Token*>& nodeTables() const { return _mTables; };
        protected:
            friend class Statement;

            void updateDepth()
            {
                _mDepth = _mParent ? _mParent->_mDepth + 1 : 0;
                for (const QPointer<Token> &child : std::as_const(_mChildren))
                    child->updateDepth();
            }

            const static char* TokenType2Text[];
            Token* _mParent;
            /*const*/ Position _mPosition;
            /*const*/ QString _mStr;
            const TokenType _mTokenType;
            UsageType _mUsageType;
            QString _mTokenATypeName; //ANTLR token type - for debugging purposes only
            // TODO use only one of them
            QList<QPointer<Token> > _mChildren;
            QList<QPointer<Token> > _mSpacesPrev, _mSpacesPost;
            mutable QMap<QString, QVariant> _mMetadata;
            unsigned _mDepth;
    };

    class TORA_EXPORT TokenIdentifier: public Token
    {
        public:
            TokenIdentifier(const Token& other)
                : Token(other)
                , _mResolved(false)
            {
                //size_t me = this->size();
                //size_t oth = other.size();
                assert( this->size() >= other.size());
            };

            virtual ~TokenIdentifier()
            {};

            virtual size_t size() const
            {
                return sizeof(*this);
            };
#if 0
            // Not used - yet
            virtual QString schemaName() const { return QString(); };
            virtual QString tableName() const { return QString() };
            virtual QString columnName() const { return QString(); };
#endif
            void resolve() const;
            bool resolved() const
            {
                return _mResolved;
            };


        protected:
            bool _mResolved;
    };

    class TORA_EXPORT TokenTable: public Token
    {
        public:
            TokenTable(const Token& other)
                : Token(other)
                , _mAlias(NULL)
            {
                //size_t me = this->size();
                //size_t oth = other.size();
                assert( this->size() >= other.size());
            };

            virtual ~TokenTable()
            {};

            virtual size_t size() const
            {
                return sizeof(*this);
            };

            virtual QString tableName () const;

            inline Token const* nodeAlias() const
            {
                return _mAlias;
            };
            inline void setNodeAlias(Token const *t)
            {
                _mAlias = t;
            };

            inline QString nodeID() const
            {
                return _mNodeID;
            };
            inline void setNodeID(QString const &id)
            {
                _mNodeID = id;
            };

        protected:
            /* Translate table ref SCHEMA.TABLE_A -> table alias "A"
               this pointer is present only if token is of type SUBQUERY, ROOT, TABLE_REF(schema.tablename)
            */
            Token const* _mAlias;
            QString _mNodeID;
    };

    class TORA_EXPORT TokenSubquery: public Token
    {
        public:
            TokenSubquery(Token *parent, const Position &pos, const QString &str, const TokenType& tokentype = X_UNASSIGNED)
                : Token(parent, pos, str, tokentype)
                , _mAlias(NULL)
            {};

            TokenSubquery(const Token& other)
                : Token(other)
                , _mAlias(NULL)
            {
                //size_t me = this->size();
                //size_t oth = other.size();
                assert( this->size() >= other.size());
            };

            virtual ~TokenSubquery() {};
            virtual size_t size() const
            {
                return sizeof(*this);
            };

            inline Token const* nodeAlias() const
            {
                return _mAlias;
            };
            inline void setNodeAlias(Token const *t)
            {
                _mAlias = t;
            };

            inline QString nodeID() const
            {
                return _mNodeID;
            };
            inline void setNodeID(QString const &id) const
            {
                _mNodeID = id;
            };

            inline Translation& aliasTranslation()
            {
                return _mAliasTranslation;
            };
            inline Translation const& aliasTranslation() const
            {
                return _mAliasTranslation;
            };

            inline TableReferences& nodeTables()
            {
                return _mTables;
            };
            inline TableReferences const& nodeTables() const
            {
                return _mTables;
            };

        protected:
            /* Translate table ref SCHEMA.TABLE_A -> table alias "A"
               this pointer is present only if token is of type SUBQUERY, ROOT, TABLE_REF(schema.tablename)
            */
            Token const* _mAlias;

            /* translate table alias "A" -> table ref "SCHEMA.TABLE_A"
               this map is present only if token is of type SUBQUERY or ROOT
            */
            Translation _mAliasTranslation;

            /* Set of tables used in a (sub)query. This list is present only if token is of type SUBQUERY or ROOT
            */
            TableReferences _mTables;

            mutable QString _mNodeID;
    };

    class TORA_EXPORT ParseException: public ::std::exception
    {
        public:
            ParseException() = default;
            /** @param message where the text stopped being valid and why, for example "line 3:14 ..." */
            explicit ParseException(std::string message) : m_message(std::move(message)) {}

            const char* what() const noexcept override
            {
                return m_message.c_str();
            };
        private:
            std::string m_message;
    };

    class TORA_EXPORT Statement //: public QObject
    {
            friend class ParseException;
        public:
            enum StatementType
            {
                S_NONE,
                S_SELECT,
                S_UPDATE,
                S_DELETE,
                S_INSERT,
                S_CREATE,
                S_DROP,
                S_ALTER,
                S_BEGIN,
                S_DECLARE,
                S_OTHER,
                S_MERGE
            };

            enum ParserState
            {
                P_ERROR = -1,
                P_INIT = 0,
                P_LEXER, // lexed
                P_PARSER // parsed
            };

            Statement(const QString &statement, const QString &name)
                : _mStatement(statement)
                , _mname(name)
                , _mStatementType(S_NONE)
                , _mQueryOrDML(false)
                , _mState(P_INIT)
                , _mAST(NULL)
                , _mEnd(NULL)
            {};


            /* Call this method after the instance is created.
                It will use ObjectCache to disambiguate column names.
            */
            virtual void scanTree() = 0;

            /** Kind of the first statement of the text */
            /** Where and why the text first stopped being valid, for example
             * "line 3:14 missing ';' at 'end'". Empty for valid text. Only a parser
             * that goes on after an error leaves a statement to ask. */
            QString syntaxError() const
            {
                return QString::fromStdString(_mSyntaxError);
            }

            inline StatementType statementType() const
            {
                return _mStatementType;
            }
            /** Every statement of the text is a query or DML: SELECT, INSERT, UPDATE, DELETE, MERGE.
                False for DDL, PL/SQL and SQL*Plus commands.
            */
            inline bool isQueryOrDML() const
            {
                return _mQueryOrDML;
            }

            virtual ~Statement() {};

            void dumpTree ();

            // TreeModel methods
            inline const Token* root() const
            {
                return _mAST;
            };

            //inline const QSet<QString>& tables() const
            //{
            //  return _mTablesSet;
            //};

            const QVector<const Token*>& tableTokens() const;

            inline const QList<Token*> allLeaves() const
            {
                return _mLeaves;
            }

            //inline const QSet<QString>& aliases() const
            //{
            //  return _mAliasesSet;
            //};

            inline const QList<QString> allDeclarations() const
            {
                return _mDeclarations.keys();
            };

            inline const QList<const Token*> declarations(QString const& alias) const
            {
                return _mDeclarations.values(alias);
            };

            inline const QMultiMap<QString, const Token*> declarations() const
            {
                return _mDeclarations;
            };

            Token const* translateAlias(QString const& alias, Token const *context);
            Token const* getTableRef(QString const& tableName, Token const *context);

            class token_const_iterator : public boost::iterator_facade
                <
                token_const_iterator ,
                Token const,
                boost::bidirectional_traversal_tag
                >
            {
                public:
                    token_const_iterator() : m_token(0), m_stack(), m_lastIndex(0)
                    {};

                    explicit token_const_iterator(Token const* t) : m_token(t), m_stack(), m_lastIndex(0)
                    {
                        Token const*p = t->parent();
                        m_stack.push_front(t);
                        while (p)
                        {
                            m_stack.push_front(p);
                            p = p->parent();
                        }
                    };

                    token_const_iterator(token_const_iterator const& other)
                        : m_token(other.m_token)
                        , m_stack(other.m_stack)
                        , m_lastIndex(other.m_lastIndex)
                    {};

                    ~token_const_iterator() {};

                    unsigned depth() const
                    {
                        return m_stack.size();
                    };

                private:
                    friend class boost::iterator_core_access;

                    void TORA_EXPORT increment();
                    void TORA_EXPORT decrement();

                    bool TORA_EXPORT equal(token_const_iterator const& other) const;

                    inline Token const& dereference() const
                    {
                        return *m_token;
                    }

                    Token const* m_token;
                    QList<Token const*> m_stack;
                    int m_lastIndex;
            }; // class token_const_iterator

            token_const_iterator begin() const;

            token_const_iterator end() const;

            token_const_iterator subtree_end(Token const*) const;

            class token_const_iterator_to_root : public boost::iterator_facade
                <
                token_const_iterator_to_root ,
                Token const,
                boost::forward_traversal_tag
                >
            {
                public:
                    token_const_iterator_to_root() : m_token(0) {};

                    explicit token_const_iterator_to_root(Token const* p) : m_token(p) {};

                    token_const_iterator_to_root(token_const_iterator_to_root const& other) : m_token(other.m_token) {};

                    ~token_const_iterator_to_root() {};

                    inline operator Token const* ()
                    {
                        return m_token;
                    };
                private:
                    friend class boost::iterator_core_access;

                    void increment();

                    bool equal(token_const_iterator_to_root const& other) const;

                    inline Token const& dereference() const
                    {
                        return *m_token;
                    }

                    Token const* m_token;
            }; // class token_const_iterator_to_root

            class token_iterator_to_root : public boost::iterator_facade
                <
                token_iterator_to_root ,
                Token,
                boost::forward_traversal_tag
                >
            {
                public:
                    token_iterator_to_root() : m_token(0) {};

                    explicit token_iterator_to_root(Token* p) : m_token(p) {};

                    token_iterator_to_root(token_iterator_to_root const& other) : m_token(other.m_token) {};

                    ~token_iterator_to_root() {};

                    inline operator Token* ()
                    {
                        return m_token;
                    };
                private:
                    friend class boost::iterator_core_access;

                    TORA_EXPORT void increment();

                    bool equal(token_iterator_to_root const& other) const;

                    inline Token& dereference() const
                    {
                        return *m_token;
                    }

                    Token* m_token;
            }; // class token_const_iterator_to_root

            QString dot;
        protected:
            QString _mStatement, _mname;
            QMap<Position, Position*> _mPosition2pToken;
            StatementType _mStatementType;
            bool _mQueryOrDML;
            ParserState _mState;
            // See syntaxError()
            std::string _mSyntaxError;
            virtual void parse() = 0;
            QPointer<Token> _mAST;
            mutable Token *_mEnd;
            //QSet<QString> _mTablesSet, _mAliasesSet;
            QVector<Token const*> _mTablesList;
            QMultiMap<QString, const Token*> _mDeclarations;
            QList<Token*> _mLeaves;
    };

    inline const QVector<const Token*>& Statement //: public QObject
    ::tableTokens() const
    {
        return _mTablesList;
    }

}; // namespace SQLParser

typedef toGenericFactory<SQLParser::Statement, std::string, const QString &, const QString&> StatementFactTwoParm;
class TORA_EXPORT StatementFactTwoParmSing: public toSingleton<StatementFactTwoParm> {};

namespace SQLParser
{
    /** Parse a statement with the parser registered as parserName, for example "OracleDML".
     *  @throws ParseException when the text does not parse, and also when no
     *  parser of that name is built in, which is the case for most dialects.
     */
    TORA_EXPORT std::unique_ptr<Statement> parseStatement(const std::string &parserName, const QString &statement, const QString &name = QString());
}

#if _MSC_VER
// restore warning level
#pragma warning(pop)
#endif
