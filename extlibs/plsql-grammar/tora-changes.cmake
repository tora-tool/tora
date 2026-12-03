# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Mark Williams
#
# As a special exception, you have permission to link this program with the
# Oracle Client libraries and distribute executables, as long as you follow
# the requirements of the GNU GPL in regard to all of the software in the
# executable aside from Oracle client libraries.

# TOra's changes to PlSqlParser.g4, applied at build time by prepare.cmake
# to its copy of the grammar; the vendored file stays unmodified. Each
# tora_change names a text that must occur exactly once and what replaces
# it; tora_add appends rules. See README.md, "Change 2".

# ALTER SYSTEM: the grammar has no rule for it at all
tora_change([==[    | alter_session
    | alter_synonym
]==] [==[    | alter_session
    | alter_synonym
    | tora_alter_system
]==])
tora_add([==[
// ALTER SYSTEM, the forms in common use (SQL Language Reference, ALTER SYSTEM)
tora_alter_system
    : ALTER SYSTEM (
        FLUSH (SHARED_POOL | BUFFER_CACHE | FLASH_CACHE | GLOBAL CONTEXT | REDO TO quoted_string | regular_id)
        | CHECKPOINT (GLOBAL | LOCAL)?
        | SWITCH ALL? LOGFILE
        | ARCHIVE LOG (CURRENT | ALL | regular_id | numeric)*
        | KILL SESSION quoted_string (IMMEDIATE | NOREPLAY | FORCE | TIMEOUT numeric)*
        | DISCONNECT SESSION quoted_string (POST_TRANSACTION | IMMEDIATE | NOREPLAY)*
        | CANCEL SQL quoted_string
        | enable_or_disable (RESTRICTED SESSION | DISTRIBUTED RECOVERY)
        | QUIESCE RESTRICTED
        | UNQUIESCE
        | SUSPEND
        | RESUME
        | REGISTER
        | SET EVENTS '='? quoted_string
        | SET tora_alter_system_setting+
        | RESET parameter_name tora_alter_system_option*
    )
    ;

tora_alter_system_setting
    : parameter_name '=' parameter_value (',' parameter_value)* tora_alter_system_option*
    ;

tora_alter_system_option
    : COMMENT '=' quoted_string
    | DEFERRED
    | CONTAINER '=' (CURRENT | ALL)
    | SCOPE '=' (MEMORY | SPFILE | BOTH)
    | SID '=' quoted_string
    ;
]==])

# A parameter's value may be a number, with a size letter (1G), or ALL:
# ALTER SESSION SET ddl_lock_timeout = 30, statistics_level = ALL
tora_change([==[parameter_value
    : regular_id
    | CHAR_STRING
    ;]==] [==[parameter_value
    : regular_id
    | CHAR_STRING
    | MINUS_SIGN? size_clause
    | MINUS_SIGN? APPROXIMATE_NUM_LIT
    | ALL
    ;]==])

# ALTER SESSION SET EVENTS '...'
tora_change([==[alter_session_set_clause
    : (parameter_name '=' parameter_value)+]==] [==[alter_session_set_clause
    : EVENTS '='? quoted_string
    | (parameter_name '=' parameter_value)+]==])

# ALTER PACKAGE schema.name COMPILE: the other ALTER ... COMPILE take a schema
tora_change([==[ALTER PACKAGE package_name COMPILE]==]
            [==[ALTER PACKAGE (schema_object_name '.')? package_name COMPILE]==])

# A length given by a constant: VARCHAR2(ora_max_name_len), VARCHAR2(c_len CHAR),
# RAW(c_size * 2 + 3); PL/SQL takes a static expression there since 12.2
tora_change([==[    : '(' (numeric | ASTERISK) (',' (numeric | numeric_negative))? (CHAR | BYTE)? ')']==]
            [==[    : '(' (numeric | ASTERISK | expression) (',' (numeric | numeric_negative | expression))? (CHAR | BYTE)? ')']==])

# Parameters of object type methods: DEFAULT as well as :=, and any expression
tora_change([==[type_elements_parameter
    : parameter_name (IN OUT NOCOPY | IN OUT | OUT NOCOPY | OUT | IN)? type_spec (ASSIGN_OP constant)?]==]
            [==[type_elements_parameter
    : parameter_name (IN OUT NOCOPY | IN OUT | OUT NOCOPY | OUT | IN)? type_spec ((ASSIGN_OP | DEFAULT) expression)?]==])

# DETERMINISTIC and its kin on object type functions, in the type and its body
tora_change([==[        | SELF AS RESULT
    ) ((IS | AS) call_spec]==] [==[        | SELF AS RESULT
    ) (DETERMINISTIC | PARALLEL_ENABLE | PIPELINED | RESULT_CACHE)* ((IS | AS) call_spec]==])
tora_change([==[    : FUNCTION function_name ('(' type_elements_parameter (',' type_elements_parameter)* ')')? RETURN type_spec (
        IS
        | AS
    ) (call_spec | DECLARE? seq_of_declare_specs? body ';')]==]
            [==[    : FUNCTION function_name ('(' type_elements_parameter (',' type_elements_parameter)* ')')? RETURN type_spec (
        DETERMINISTIC | PARALLEL_ENABLE | PIPELINED | RESULT_CACHE
    )* (
        IS
        | AS
    ) (call_spec | DECLARE? seq_of_declare_specs? body ';')]==])

# Qualified expressions (18c): a key that is not a name, tab('a' => true, 2 => false)
tora_change([==[argument
    : (identifier '=' '>')? expression
    ;]==] [==[argument
    : (identifier '=' '>')? expression
    | expression '=' '>' expression
    ;]==])

# IF [NOT] EXISTS (23ai) goes before the name. Some rules have it after the
# name, where Oracle does not take it; that place is left as it is.
tora_change([==[DROP TABLE tableview_name (IF EXISTS)?]==] [==[DROP TABLE (IF EXISTS)? tableview_name (IF EXISTS)?]==])
tora_change([==[DROP VIEW tableview_name (IF EXISTS)?]==] [==[DROP VIEW (IF EXISTS)? tableview_name (IF EXISTS)?]==])
tora_change([==[DROP INDEX index_name (IF EXISTS)?]==] [==[DROP INDEX (IF EXISTS)? index_name (IF EXISTS)?]==])
tora_change([==[DROP USER user_object_name (IF EXISTS)?]==] [==[DROP USER (IF EXISTS)? user_object_name (IF EXISTS)?]==])
tora_change([==[    : DROP SEQUENCE sequence_name
]==] [==[    : DROP SEQUENCE (IF EXISTS)? sequence_name
]==])
tora_change([==[DROP PUBLIC? SYNONYM (schema_name '.')?]==] [==[DROP PUBLIC? SYNONYM (IF EXISTS)? (schema_name '.')?]==])
tora_change([==[DROP TYPE BODY? type_name]==] [==[DROP TYPE BODY? (IF EXISTS)? type_name]==])
tora_change([==[DROP PACKAGE BODY? (schema_object_name '.')? package_name]==]
            [==[DROP PACKAGE BODY? (IF EXISTS)? (schema_object_name '.')? package_name]==])
tora_change([==[    : DROP PROCEDURE procedure_name
]==] [==[    : DROP PROCEDURE (IF EXISTS)? procedure_name
]==])
tora_change([==[    : DROP FUNCTION function_name
]==] [==[    : DROP FUNCTION (IF EXISTS)? function_name
]==])
tora_change([==[    : DROP TRIGGER trigger_name
]==] [==[    : DROP TRIGGER (IF EXISTS)? trigger_name
]==])
tora_change([==[DROP MATERIALIZED VIEW tableview_name (PRESERVE TABLE)?]==]
            [==[DROP MATERIALIZED VIEW (IF EXISTS)? tableview_name (PRESERVE TABLE)?]==])
tora_change([==[)? TABLE (schema_name '.')? table_name (IF NOT EXISTS)?]==]
            [==[)? TABLE (IF NOT EXISTS)? (schema_name '.')? table_name (IF NOT EXISTS)?]==])
tora_change([==[VIEW (schema_name '.')? v = id_expression (
        IF NOT EXISTS
    )?]==] [==[VIEW (IF NOT EXISTS)? (schema_name '.')? v = id_expression (
        IF NOT EXISTS
    )?]==])
tora_change([==[INDEX index_name (IF NOT EXISTS)? ON]==] [==[INDEX (IF NOT EXISTS)? index_name (IF NOT EXISTS)? ON]==])
tora_change([==[CREATE USER user_object_name (IF NOT EXISTS)?]==] [==[CREATE USER (IF NOT EXISTS)? user_object_name (IF NOT EXISTS)?]==])
tora_change([==[PUBLIC SYNONYM synonym_name FOR]==] [==[PUBLIC SYNONYM (IF NOT EXISTS)? synonym_name FOR]==])
tora_change([==[(OR REPLACE)? SYNONYM (schema_name PERIOD)? synonym_name FOR]==]
            [==[(OR REPLACE)? SYNONYM (IF NOT EXISTS)? (schema_name PERIOD)? synonym_name FOR]==])
tora_change([==[PACKAGE (schema_object_name '.')? package_name invoker_rights_clause?]==]
            [==[PACKAGE (IF NOT EXISTS)? (schema_object_name '.')? package_name invoker_rights_clause?]==])
tora_change([==[PACKAGE BODY (schema_object_name '.')? package_name (]==]
            [==[PACKAGE BODY (IF NOT EXISTS)? (schema_object_name '.')? package_name (]==])
tora_change([==[(EDITIONABLE | NONEDITIONABLE)? PROCEDURE procedure_name (]==]
            [==[(EDITIONABLE | NONEDITIONABLE)? PROCEDURE (IF NOT EXISTS)? procedure_name (]==])
tora_change([==[(EDITIONABLE | NONEDITIONABLE)? FUNCTION function_name (]==]
            [==[(EDITIONABLE | NONEDITIONABLE)? FUNCTION (IF NOT EXISTS)? function_name (]==])
tora_change([==[(EDITIONABLE | NONEDITIONABLE)? TRIGGER trigger_name (]==]
            [==[(EDITIONABLE | NONEDITIONABLE)? TRIGGER (IF NOT EXISTS)? trigger_name (]==])
tora_change([==[(EDITIONABLE | NONEDITIONABLE)? TYPE type_definition]==]
            [==[(EDITIONABLE | NONEDITIONABLE)? TYPE (IF NOT EXISTS)? type_definition]==])
tora_change([==[(EDITIONABLE | NONEDITIONABLE)? TYPE type_body]==]
            [==[(EDITIONABLE | NONEDITIONABLE)? TYPE (IF NOT EXISTS)? type_body]==])
