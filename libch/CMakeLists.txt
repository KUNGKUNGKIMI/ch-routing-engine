add_library(libch STATIC
    src/placeholder.cpp
)

find_path(LIBOSMIUM_INCLUDE_DIR osmium/handler.hpp
    PATHS
        ${CMAKE_SOURCE_DIR}/.cache/fetchcontent/libosmium/include
        /home/hx/文档/work/valhalla/third_party/libosmium/include
        /usr/include
        /usr/local/include
)
find_path(PROTOZERO_INCLUDE_DIR protozero/version.hpp
    PATHS
        ${CMAKE_SOURCE_DIR}/.cache/fetchcontent/protozero/include
        /home/hx/文档/work/valhalla/third_party/protozero/include
        /usr/include
        /usr/local/include
)

target_include_directories(libch
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

if(LIBOSMIUM_INCLUDE_DIR AND NOT LIBOSMIUM_INCLUDE_DIR STREQUAL "LIBOSMIUM_INCLUDE_DIR-NOTFOUND")
    target_include_directories(libch PRIVATE ${LIBOSMIUM_INCLUDE_DIR})
endif()
if(PROTOZERO_INCLUDE_DIR AND NOT PROTOZERO_INCLUDE_DIR STREQUAL "PROTOZERO_INCLUDE_DIR-NOTFOUND")
    target_include_directories(libch PRIVATE ${PROTOZERO_INCLUDE_DIR})
endif()

find_package(ZLIB REQUIRED)
find_package(BZip2 REQUIRED)
find_package(EXPAT REQUIRED)
target_link_libraries(libch PRIVATE ZLIB::ZLIB BZip2::BZip2 EXPAT::EXPAT)

# Subdirectory sources (added as sources to libch)
file(GLOB_RECURSE CH_GRAPH_SOURCES   src/graph/*.cpp)
file(GLOB_RECURSE CH_CH_SOURCES      src/ch/*.cpp)
file(GLOB_RECURSE CH_CCH_SOURCES     src/cch/*.cpp)
file(GLOB_RECURSE CH_UTIL_SOURCES    src/util/*.cpp)
file(GLOB_RECURSE CH_CLUSTER_SOURCES src/cluster/*.cpp)

# Exclude placeholder from the globs so it doesn't get added twice
list(REMOVE_ITEM CH_GRAPH_SOURCES   ${CMAKE_CURRENT_SOURCE_DIR}/src/placeholder.cpp)
list(REMOVE_ITEM CH_CH_SOURCES      ${CMAKE_CURRENT_SOURCE_DIR}/src/placeholder.cpp)
list(REMOVE_ITEM CH_CCH_SOURCES     ${CMAKE_CURRENT_SOURCE_DIR}/src/placeholder.cpp)
list(REMOVE_ITEM CH_UTIL_SOURCES    ${CMAKE_CURRENT_SOURCE_DIR}/src/placeholder.cpp)

# OSM parser requires libosmium — skip if not available
if(NOT LIBOSMIUM_INCLUDE_DIR OR LIBOSMIUM_INCLUDE_DIR STREQUAL "LIBOSMIUM_INCLUDE_DIR-NOTFOUND")
    message(STATUS "libosmium not found — skipping osm_parser.cpp")
    list(REMOVE_ITEM CH_UTIL_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/src/util/osm_parser.cpp)
endif()

target_sources(libch
    PRIVATE
        ${CH_GRAPH_SOURCES}
        ${CH_CH_SOURCES}
        ${CH_CCH_SOURCES}
        ${CH_UTIL_SOURCES}
        ${CH_CLUSTER_SOURCES}
)


