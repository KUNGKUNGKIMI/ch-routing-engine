cmake_minimum_required(VERSION 3.20)
project(ch-routing-engine VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

option(CH_BUILD_TESTS "Build unit tests and benchmarks" ON)
option(CH_BUILD_SERVER "Build HTTP API server" OFF)
option(CH_BUILD_TOOLS "Build CLI tools" OFF)

add_subdirectory(libch)

if(CH_BUILD_SERVER)
    add_subdirectory(ch-server)
endif()

if(CH_BUILD_TOOLS)
    add_subdirectory(ch-tools)
endif()

if(CH_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
