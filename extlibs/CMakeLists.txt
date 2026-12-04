# Bundled third-party code. Each entry here is scheduled for removal or replacement
# by a system package; nothing new should be added.

add_subdirectory(libermodel)
add_subdirectory(plsql-grammar)
add_subdirectory(mysql-grammar)
add_subdirectory(postgresql-grammar)

if(TORA_ENABLE_ORACLE)
  add_subdirectory(trotl)
endif()
