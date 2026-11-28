-- Operators that the grammar reads as several tokens stay in one piece
begin <<outer>> for i in 1..2 loop exit outer when a<=b or c<>d or e!=f or g>=h or i^=j; x:=y**2; s:=a||b; p(n=>1); goto done; end loop; <<done>> null; end;
/
-- A sign behind a comparison is not a part of the operator
delete from t where version<=-184549376 and obj#=-1 and a>=+2 and b<>-c and d!=-1;
begin x:=-1; y:=+2; if a<=-1 then null; end if; end;
/
