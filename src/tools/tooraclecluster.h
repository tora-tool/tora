// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include <QtCore/QString>

#include <QtCore/QObject>

class toConnection;

/** Oracle Real Application Clusters: one database, several instances.
 *
 * The V$ views describe the instance a session is connected to. A session
 * id, and the address of a cursor, mean something only inside one instance,
 * so on a cluster the tools that list sessions read the GV$ views and carry
 * the instance (INST_ID) with every lookup. On a database of one instance
 * nothing changes: the V$ statements run as they are written.
 *
 * A statement is written once, for one instance, and marked where the
 * cluster form differs:
 *
 *   v$session / *g* /    (without the spaces) the view read as GV$ on a cluster
 *                        (the mark stays behind the GV$ name: by it a failed
 *                        statement is known as one of TOra's cluster statements)
 *   --rac ...            a line that takes part only on a cluster, usually
 *                        "and x.inst_id = :inst<char[10],in>" as the LAST bind
 *
 * Both marks are comments, so the text is valid as written. sql() gives the
 * text to run. Views without the mark stay V$ on a cluster (V$PARAMETER for
 * the block size, say: GV$ would give a row for each instance).
 *
 * Written for RAC and run against the GV$ views of single-instance
 * databases (19c, 26ai), where they hold one instance. Not run against a
 * cluster: there was none to test with. For that reason, and because a
 * login may read V$ and not GV$, the V$ statements are the way back: a
 * connection whose GV$ views cannot be read when it is made, or one of
 * whose cluster statements fails later, reads the V$ views of its own
 * instance from then on. Nothing is shown; the log says what happened.
 */
/** Tells the tools that a connection went back to the V$ views. */
class toOracleClusterWatch : public QObject
{
        Q_OBJECT
    public:
        static toOracleClusterWatch &instance();
    signals:
        void fellBack(const toConnection *connection);
    private:
        toOracleClusterWatch() = default;
};

namespace toOracleCluster
{
    /** Whether the database of this connection has more than one open
     * instance, and its GV$ views are read. Asked in the background when
     * the connection is made (core/tooraclefacts.h) and false until that
     * is answered; false when the login may not read the GV$ views, after
     * giveUp(), and for other databases than Oracle. */
    bool is(toConnection &connection);

    /** A cluster statement failed: this connection reads the V$ views from
     * now on. Logged; toOracleClusterWatch tells the tools. */
    void giveUp(toConnection &connection, const QString &reason);

    /** Whether giveUp() was called for the connection. */
    bool gaveUp(toConnection &connection);

    /** The number of the instance this connection is on ("1"); empty when unknown. */
    QString own(toConnection &connection);

    /** The text to run: as written for one instance, or its cluster form. */
    QString sql(const QString &written, bool cluster);

    /** For a statement that carries no marks (one kept by another part of
     * TOra): the named V$ view read as GV$, and one more condition at the end
     * of the text, which has to end in its WHERE conditions. Empty when the
     * view is not in the text (a statement the user has rewritten): the
     * caller then shows nothing, never the instance connected to instead. */
    QString withInstance(const QString &written, const QString &view, const QString &condition);

    /** DBMS_XPLAN.DISPLAY_CURSOR reads the instance connected to. For a
     * cursor of another instance the same text comes from DBMS_XPLAN.DISPLAY
     * over GV$SQL_PLAN_STATISTICS_ALL with a filter. This is that filter,
     * made of checked values only (it is given to the database as text);
     * empty when one of them is not what it should be. */
    QString planFilter(const QString &instance, const QString &sqlId, const QString &child);
}
