-- Operators that the grammar reads as several tokens stay in one piece
begin <<outer>> for i in 1..2 loop exit outer when a<=b or c<>d or e!=f or g>=h or i^=j; x:=y**2; s:=a||b; p(n=>1); goto done; end loop; <<done>> null; end;
/
