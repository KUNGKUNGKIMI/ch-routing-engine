# ch-tools — CLI utilities
add_executable(ch-osm-import osm_import.cpp)
target_link_libraries(ch-osm-import PRIVATE libch)
