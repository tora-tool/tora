# Adapt the target neutral grammars for the C++ target, as upstream's
# Cpp/transformGrammar.py does. Usage:
#   cmake -DIN=<dir with the .g4 files> -DOUT=<dir to write to> -P prepare.cmake
foreach(_kind Lexer Parser)
  string(TOLOWER ${_kind} _lower)
  file(READ ${IN}/PlSql${_kind}.g4 _grammar)
  string(REPLACE "// Insert here @header for C++ ${_lower}." "@header {#include \"PlSql${_kind}Base.h\"}" _grammar "${_grammar}")
  string(REPLACE "this." "this->" _grammar "${_grammar}")
  file(WRITE ${OUT}/PlSql${_kind}.g4 "${_grammar}")
endforeach()
