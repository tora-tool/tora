# ermodel: graph view used by the ER diagram and plan visualisation.
add_library(ermodel STATIC
  canvasedge.cpp
  canvaselement.cpp
  canvasnode.cpp
  canvassubgraph.cpp
  dot2qtconsts.cpp
  dotgrammar.cpp
  dotgraph.cpp
  DotGraphParsingHelper.cpp
  dotgraphview.cpp
  FontsCache.cpp
  graphedge.cpp
  graphelement.cpp
  graphexporter.cpp
  graphnode.cpp
  graphsubgraph.cpp
  layoutagraphthread.cpp
  loadagraphthread.cpp
  pannerview.cpp)
target_include_directories(ermodel PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ermodel PUBLIC Qt6::Widgets Qt6::PrintSupport Boost::headers)
set_target_properties(ermodel PROPERTIES POSITION_INDEPENDENT_CODE ON)
