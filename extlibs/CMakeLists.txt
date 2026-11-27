# Bundled third-party code. Each entry here is scheduled for removal or replacement
# by a system package; nothing new should be added.

# Loki: being replaced by the C++ standard library.
file(GLOB _loki_src CONFIGURE_DEPENDS loki/src/*.cpp)
add_library(tora_loki STATIC ${_loki_src})
target_include_directories(tora_loki SYSTEM PUBLIC loki/include)
target_compile_definitions(tora_loki PUBLIC LOKI_STATIC)
set_target_properties(tora_loki PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF POSITION_INDEPENDENT_CODE ON)

add_subdirectory(libermodel)

if(TORA_ENABLE_ORACLE)
  add_subdirectory(trotl)
endif()
