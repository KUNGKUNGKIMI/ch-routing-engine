# Google Test (FetchContent)
include(FetchContent)

set(FETCHCONTENT_SOURCE_DIR_GOOGLETEST
    "${CMAKE_SOURCE_DIR}/.cache/fetchcontent/googletest"
    CACHE PATH "Pre-cloned googletest source")
set(FETCHCONTENT_SOURCE_DIR_GOOGLEBENCHMARK
    "${CMAKE_SOURCE_DIR}/.cache/fetchcontent/googlebenchmark"
    CACHE PATH "Pre-cloned googlebenchmark source")

FetchContent_Declare(
    googletest
    GIT_REPOSITORY  https://github.com/google/googletest.git
    GIT_TAG         v1.15.2
)

set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

# Google Benchmark (FetchContent)
FetchContent_Declare(
    googlebenchmark
    GIT_REPOSITORY  https://github.com/google/benchmark.git
    GIT_TAG         v1.9.1
)

set(BENCHMARK_ENABLE_TESTING OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googlebenchmark)

# Test executables
function(add_ch_test TEST_NAME TEST_SOURCE)
    add_executable(${TEST_NAME} ${TEST_SOURCE})
    target_link_libraries(${TEST_NAME}
        PRIVATE
            libch
            GTest::gtest_main
            GTest::gmock_main
    )
    target_include_directories(${TEST_NAME} PRIVATE ${gtest_SOURCE_DIR}/include)
    add_test(NAME ${TEST_NAME} COMMAND ${TEST_NAME})
endfunction()

add_ch_test(graph_test         graph_test.cpp)
add_ch_test(ch_test            ch_test.cpp)
add_ch_test(cch_test           cch_test.cpp)
add_ch_test(ch_verification_test  ch_verification.cpp)
add_ch_test(map_match_test     map_match_test.cpp)
add_ch_test(isochrone_test     isochrone_test.cpp)
add_ch_test(osm_import_test    osm_import_test.cpp)

# Benchmark executables
function(add_ch_benchmark BENCH_NAME BENCH_SOURCE)
    add_executable(${BENCH_NAME} ${BENCH_SOURCE})
    target_link_libraries(${BENCH_NAME}
        PRIVATE
            libch
            benchmark::benchmark
            benchmark::benchmark_main
    )
endfunction()

add_ch_benchmark(ch_benchmark  ch_benchmark.cpp)
