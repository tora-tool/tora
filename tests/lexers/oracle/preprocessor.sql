begin
  $if $$plsql_debug $then null; $elsif dbms_db_version.version > 12 $then null; $else $error 'x' $end $end
end;
