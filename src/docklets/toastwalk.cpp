#include "docklets/toastwalk.h"
#include "core/tologger.h"
#include "dotgraph.h"
#include "parsing/tsqlparse.h"

#define GLUE '_'

#include <QtCore/QMap>

using namespace SQLParser;
using namespace std;

unsigned emptyAliasCnt = 0;
QMap<QString, int> tableNameEnumerator;

static void toASTWalkFilter(Statement &source, DotGraph &target, const std::function<bool(Statement &source, DotGraph &target, Token & n)>& filter);

// where the walk under way notes what it finds, if anyone asked
static toQueryShape *Shape = nullptr;

static void noteTable(const QString &id, const QString &name, const QString &alias)
{
    if (!Shape)
        return;
    toQueryShape::Table table;
    table.id = id;
    table.name = name;
    table.alias = alias;
    Shape->tables << table;
}

std::function<bool(Statement &source, DotGraph &target, Token & n)> root = [](Statement &source, DotGraph &target, Token &node)
{
    if (node.getTokenType() != Token::X_ROOT)
        return false;

    SQLParser::TokenSubquery * snode = static_cast<SQLParser::TokenSubquery*>(&node);
    QList<SQLParser::Token*> tables = snode->nodeTables().values();
    for (SQLParser::Token *table : std::as_const(tables))
    {
        if ( table->getTokenType() != SQLParser::Token::S_TABLE_REF)
            continue;
        // In fact S_TABLE_REF can be alias for S_SUBQUERY_FACTORED
        if ( source.translateAlias(table->child(0)->toStringRecursive(false).toUpper(), &node))
            continue;
        SQLParser::TokenTable *tt = static_cast<SQLParser::TokenTable*>(table);
        QMap<QString, QString> ta; // table atributes
        QString tableName = tt->toStringRecursive(false); // DOT does not allow ant "dots" in identifier names
        tableName.replace('.', '_');
        tableName.replace(':', '_');

        if ( tableNameEnumerator.keys().contains(tableName))
        {
            unsigned cnt = tableNameEnumerator.value(tableName);
            cnt++;
            tableNameEnumerator.insert(tableName, cnt);
            tableName = tableName + '_' + QString::number(cnt);
        }
        else
        {
            tableNameEnumerator.insert(tableName, 1);
            tableName = tableName + '_' + '1';
        }

        QString label = tt->tableName();
        if (tt->nodeAlias())
            label += " " + tt->nodeAlias()->toString();

        ta["name"] = tt->toStringRecursive(false);
        ta["label"] = label;
        ta["fontsize"] = "12";
		ta["fontname"] = "arial";
        ta["comment"] = tt->getValidPosition().toString();
        ta["id"] = QString("ROOT") + GLUE + tableName;
        if (tt->nodeAlias() != nullptr)
            ta["tooltip"] = tt->nodeAlias()->toString();
        tt->setNodeID(ta["id"]);
        target.addNewNode(ta);
        noteTable(ta["id"], tt->tableName(), tt->nodeAlias() ? tt->nodeAlias()->toString() : QString());
        TLOG(8, toNoDecorator, __HERE__) << "new node:" << ta["id"] << " under X_ROOT" << std::endl;
    }
    return true;
};

std::function<bool(Statement &source, DotGraph &target, Token & n)> subquery = [](Statement &source, DotGraph &target, Token & node)
{
    if (node.getTokenType() != Token::S_SUBQUERY_FACTORED
            && node.getTokenType() != Token::S_SUBQUERY_NESTED)
        return false;

    SQLParser::TokenSubquery const* snode = static_cast<SQLParser::TokenSubquery const*>(&node);
    QList<SQLParser::Token*> tables = snode->nodeTables().values();
    QString clusterName;

    QMap<QString, QString> sg;
    if ( snode->nodeAlias() == nullptr)
    {
        emptyAliasCnt++;
        clusterName = QString("cluster_") + QString::number(emptyAliasCnt);
    }
    else
    {
        clusterName = QString("cluster_") + snode->nodeAlias()->toString();
        sg["label"] = snode->nodeAlias()->toString();
        sg["name"]  = snode->nodeAlias()->toString();
        sg["comment"] = snode->getValidPosition().toString();
        sg["tooltip"] = snode->nodeAlias()->toString();
    }
    clusterName.replace('.', GLUE);
    clusterName.replace(':', GLUE);
    if (Shape)
        Shape->nested = true;
    sg["id"] = clusterName;
    sg["fontsize"] = "12";
	sg["fontname"] = "arial";
    snode->setNodeID(sg["id"]);
    target.addNewSubgraph(sg);

    return true;
};

// add tables, but only into subquery clusters
std::function<bool(Statement &source, DotGraph &target, Token &n)> table_ref = [](Statement &source, DotGraph &target, Token &node)
{
    if ( node.getTokenType() != SQLParser::Token::S_TABLE_REF)
        return false;

    Token const* context(nullptr);
    for(SQLParser::Statement::token_const_iterator_to_root k(&node); static_cast<SQLParser::Token const*>(k); ++k)
    {
        if (k->getTokenType() == SQLParser::Token::S_SUBQUERY_FACTORED
                || k->getTokenType() == SQLParser::Token::S_SUBQUERY_NESTED
                || k->getTokenType() == SQLParser::Token::X_ROOT)
        {
            context = &(*k);
            break;
        }
    }
    if (context == nullptr)
        return false;
    if (context->getTokenType() == SQLParser::Token::X_ROOT) // Do not add tables under X_ROOT, it is done in root lambda
        return false;

    // In fact S_TABLE_REF can be alias for S_SUBQUERY_FACTORED
    if ( source.translateAlias(node.child(0)->toStringRecursive(false).toUpper(), context))
        return false;

    SQLParser::TokenTable *tt = static_cast<SQLParser::TokenTable*>(&node);
    QString tableName = tt->toStringRecursive(false); // DOT does not allow ant "dots" in identifier names
    tableName.replace('.', GLUE);
    tableName.replace(':', GLUE);

    if ( tableNameEnumerator.keys().contains(tableName))
    {
        int cnt = tableNameEnumerator.value(tableName);
        cnt++;
        tableNameEnumerator.insert(tableName, cnt);
        tableName = tableName + '_' + QString::number(cnt);
    }
    else
    {
        tableNameEnumerator.insert(tableName, 1);
        tableName = tableName + QString("_1");
    }

    auto tokenSubQuery = dynamic_cast<SQLParser::TokenSubquery const*>(context);
    if (!tokenSubQuery)
    {
        TLOG(8, toNoDecorator, __HERE__) << "failure: failed to resolve subquery for: " << tt->toStringRecursive(false) << '/' + tt->getValidPosition().toString() << std::endl;
        return false;
    }

    QString clusterName = tokenSubQuery->nodeID();
    QString label = tt->tableName();
    if (tt->nodeAlias())
        label += " " + tt->nodeAlias()->toString();

    QMap<QString, QString> ta; // table attributes
    ta["name"]     = tt->toStringRecursive(false);
    ta["label"]    = label;
    ta["fontsize"] = "12";
    ta["fontname"] = "arial";
    ta["comment"]  = tt->getValidPosition().toString();
    ta["id"]       = clusterName + GLUE + tableName;
    if (tt->nodeAlias() != nullptr)
        ta["tooltip"] = tt->nodeAlias()->toString();
    tt->setNodeID(ta["id"]);
    target.addNewNodeToSubgraph(ta, clusterName);
    noteTable(ta["id"], tt->tableName(), tt->nodeAlias() ? tt->nodeAlias()->toString() : QString());
    TLOG(8, toNoDecorator, __HERE__) << "new node:" << ta["id"] << " in subgraph: " << clusterName << std::endl;

    return true;
};

/** The first identifier, such as alias.column, in the subtree below a token; NULL if it has none */
static SQLParser::Token const* firstIdentifier(Statement &source, Token const *subtree)
{
    SQLParser::Statement::token_const_iterator i(subtree);
    const SQLParser::Statement::token_const_iterator end(source.subtree_end(subtree));
    while (true)
    {
        if (i->getTokenType() == SQLParser::Token::S_IDENTIFIER)
            return &(*i);
        if (i == end)
            return nullptr;
        i++;
    }
}

std::function<bool(Statement &source, DotGraph &target, Token &n)> binary_operator = [](Statement &source, DotGraph &target, Token &node)
{
    if (node.getTokenType() != Token::S_OPERATOR_BINARY
            && node.getTokenType() != Token::S_COND_IN)
        return false;

    if (node.childCount() != 2)
        // assuming condition "T1.C1" "=" "T2.C2";
        // ((= [OPERATOR_BINARY]
        // ((ANY_ELEMENT[IDENTIFIER]((task[UNASSIGNED]))((id[UNASSIGNED]))))
        //  ((ANY_ELEMENT[IDENTIFIER]((filter[UNASSIGNED]))((task_id[UNASSIGNED])))))))))))
        return false;

    // The first identifier on each side of the operator says which tables it relates
    SQLParser::Token const* firstTable = firstIdentifier(source, node.child(0));
    SQLParser::Token const* secondTable = firstIdentifier(source, node.child(1));
    if (firstTable == nullptr || secondTable == nullptr)
        return false;
    // each side as the statement writes it
    const auto written = [](SQLParser::Token const *identifier)
    {
        QStringList parts;
        for (int i = 0; i < identifier->childCount(); ++i)
            parts << identifier->child(i)->toStringRecursive(false);
        return parts.isEmpty() ? identifier->toStringRecursive(false) : parts.join('.');
    };
    const QString leftText = written(firstTable), rightText = written(secondTable);

    SQLParser::Token const *t1 = source.translateAlias(firstTable->child(0)->toStringRecursive(false).toUpper(), &node);
    if ( t1)
        firstTable = t1;
    else
        firstTable = source.getTableRef(firstTable->child(0)->toStringRecursive(false).toUpper(), &node);

    SQLParser::Token const *t2 = source.translateAlias(secondTable->child(0)->toStringRecursive(false).toUpper(), &node);
    if ( t2)
        secondTable = t2;
    else if (secondTable->getTokenType() == SQLParser::Token::S_IDENTIFIER)
        secondTable = source.getTableRef(secondTable->child(0)->toStringRecursive(false).toUpper(), &node);

    QString e1, e2;

    if (firstTable && (
            firstTable->getTokenType() == SQLParser::Token::S_SUBQUERY_NESTED ||
            firstTable->getTokenType() == SQLParser::Token::S_SUBQUERY_FACTORED))
    {
        if (!static_cast<SQLParser::TokenSubquery const*>(firstTable)->nodeID().isEmpty())
            e1 = static_cast<SQLParser::TokenSubquery const*>(firstTable)->nodeID();
    }
    if (firstTable && firstTable->getTokenType() == SQLParser::Token::S_TABLE_REF)
    {
        e1 = static_cast<SQLParser::TokenTable const*>(firstTable)->nodeID();
    }

    if (secondTable && (
            secondTable->getTokenType() == SQLParser::Token::S_SUBQUERY_NESTED ||
            secondTable->getTokenType() == SQLParser::Token::S_SUBQUERY_FACTORED))
    {
        if (!static_cast<SQLParser::TokenSubquery const*>(secondTable)->nodeID().isEmpty())
            e2 = static_cast<SQLParser::TokenSubquery const*>(secondTable)->nodeID();
    }
    if (secondTable && secondTable->getTokenType() == SQLParser::Token::S_TABLE_REF)
    {
        e2 = static_cast<SQLParser::TokenTable const*>(secondTable)->nodeID();
    }

    QMap<QString, QString> ea; // edge attributes
    // A condition on columns of one table, such as a.x = a.y, joins nothing
    if (!e1.isEmpty() && !e2.isEmpty() && e1 != e2)
    {
        target.addNewEdge(
                e1,
                e2,
                ea);
        if (Shape)
        {
            toQueryShape::Join join;
            join.from = e1;
            join.to = e2;
            join.left = leftText;
            join.right = rightText;
            Shape->joins << join;
            for (toQueryShape::Table &table : Shape->tables)
            {
                const QString written = table.id == e1 ? leftText : table.id == e2 ? rightText : QString();
                const QString column = written.section('.', -1);
                if (!written.isEmpty() && !column.isEmpty() && !table.keys.contains(column, Qt::CaseInsensitive))
                    table.keys << column;
            }
        }
        TLOG(8, toNoDecorator, __HERE__) << "!!" << e1.toStdString() << "->" << e2.toStdString() << std::endl;
    }

    return true;
};

void toASTWalk(SQLParser::Statement *source, DotGraph *target, toQueryShape *shape)
{
    Shape = shape;
    struct Done { ~Done() { Shape = nullptr; } } done;
    emptyAliasCnt = 0;
    tableNameEnumerator.clear();

    source->scanTree();

    // If true, allow edges between clusters. (See lhead and ltail)
    target->attributes().insert("compound", "true");

    toASTWalkFilter(*source, *target, root);
    toASTWalkFilter(*source, *target, subquery);
    toASTWalkFilter(*source, *target, table_ref);
    toASTWalkFilter(*source, *target, binary_operator);

    target->update();
}

static void toASTWalkFilter(Statement &source, DotGraph &target, const std::function<bool(Statement &source, DotGraph &target, Token & n)>& filter)
{
        SQLParser::Statement::token_const_iterator node;
        for (node = source.begin(); node != source.end(); ++node)
        {
                if(filter(source, target, const_cast<SQLParser::Token&>(*node)))
                {
                        cout << "Filtered: " << qPrintable(node->toStringRecursive(true)) << endl;
                }
        }
}
