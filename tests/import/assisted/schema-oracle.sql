-- The tables the assisted-import fixtures are loaded into, for Oracle.
create table TORA_DEMO_CUSTOMERS (
  CUSTOMER_ID    number(6)      primary key,
  NAME           varchar2(60 char) not null,
  COUNTRY        varchar2(2),
  POSTAL_CODE    varchar2(10),
  CUSTOMER_SINCE date,
  CREDIT_LIMIT   number(10,2),
  ACTIVE         char(1)        default 'Y' not null check (ACTIVE in ('Y', 'N')),
  ACCOUNT_ID     varchar2(18)   unique
);
create table TORA_DEMO_ORDERS (
  ORDER_REF      varchar2(12)   primary key,
  CUSTOMER_ID    number(6)      not null references TORA_DEMO_CUSTOMERS,
  ORDER_DATE     date           not null,
  QUANTITY       number(6),
  UNIT_PRICE     number(10,2),
  AMOUNT         number(12,2),
  TRACKING_ID    varchar2(18),
  NOTES          varchar2(400 char)
);
