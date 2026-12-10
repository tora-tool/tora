-- The tables the assisted-import fixtures are loaded into, for MySQL and MariaDB.
create table TORA_DEMO_CUSTOMERS (
  CUSTOMER_ID    int            primary key,
  NAME           varchar(60)    not null,
  COUNTRY        varchar(2),
  POSTAL_CODE    varchar(10),
  CUSTOMER_SINCE date,
  CREDIT_LIMIT   decimal(10,2),
  ACTIVE         char(1)        not null default 'Y',
  ACCOUNT_ID     varchar(18)    unique
);
create table TORA_DEMO_ORDERS (
  ORDER_REF      varchar(12)    primary key,
  CUSTOMER_ID    int            not null,
  ORDER_DATE     date           not null,
  QUANTITY       int,
  UNIT_PRICE     decimal(10,2),
  AMOUNT         decimal(12,2),
  TRACKING_ID    varchar(18),
  NOTES          varchar(400),
  foreign key (CUSTOMER_ID) references TORA_DEMO_CUSTOMERS (CUSTOMER_ID)
);
