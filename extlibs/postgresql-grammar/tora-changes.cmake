# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Mark Williams
#
# As a special exception, you have permission to link this program with the
# Oracle Client libraries and distribute executables, as long as you follow
# the requirements of the GNU GPL in regard to all of the software in the
# executable aside from Oracle client libraries.

# TOra's changes to PostgreSQLParser.g4, applied at build time by
# prepare.cmake to its copy of the grammar; the vendored file stays
# unmodified. Each tora_change names a text that must occur exactly once and
# what replaces it. See README.md, "Changes".

# MERGE as PostgreSQL 17 has it (SQL Commands, MERGE): WITH before it, any
# number of WHEN clauses in any order, a condition on each, WHEN NOT MATCHED
# BY SOURCE and BY TARGET, DO NOTHING, OVERRIDING and DEFAULT VALUES, and
# RETURNING. The grammar has PostgreSQL 15's first form: at most one clause
# of each kind, in a fixed order. The names of the rules stay.
tora_change([==[mergestmt
    : MERGE INTO? qualified_name alias_clause? USING (select_with_parens | qualified_name) alias_clause? ON a_expr (
        merge_insert_clause merge_update_clause?
        | merge_update_clause merge_insert_clause?
    ) merge_delete_clause?
    ;

merge_insert_clause
    : WHEN NOT MATCHED (AND a_expr)? THEN? INSERT (OPEN_PAREN insert_column_list CLOSE_PAREN)? values_clause
    ;

merge_update_clause
    : WHEN MATCHED (AND a_expr)? THEN? UPDATE SET set_clause_list
    ;

merge_delete_clause
    : WHEN MATCHED THEN? DELETE_P
    ;]==] [==[mergestmt
    : with_clause_? MERGE INTO? qualified_name alias_clause? USING (select_with_parens | qualified_name) alias_clause? ON a_expr (
        merge_insert_clause
        | merge_update_clause
        | merge_delete_clause
    )+ returning_clause?
    ;

merge_insert_clause
    : WHEN NOT MATCHED (BY TARGET)? (AND a_expr)? THEN? (
        INSERT (OPEN_PAREN insert_column_list CLOSE_PAREN)? (OVERRIDING override_kind VALUE_P)? (values_clause | DEFAULT VALUES)
        | DO NOTHING
    )
    ;

merge_update_clause
    : WHEN (MATCHED | NOT MATCHED BY SOURCE) (AND a_expr)? THEN? UPDATE SET set_clause_list
    ;

merge_delete_clause
    : WHEN (MATCHED | NOT MATCHED BY SOURCE) (AND a_expr)? THEN? (DELETE_P | DO NOTHING)
    ;]==])
