CREATE FUNCTION f() RETURNS int AS $body$
BEGIN
  RETURN 1; -- inside
END;
$body$ LANGUAGE plpgsql;
SELECT f();
