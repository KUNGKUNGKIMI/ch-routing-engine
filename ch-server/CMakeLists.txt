# ── Drogon (already installed system-wide; mirrors FetchContent goal) ────────
find_package(Drogon REQUIRED)

# ── Server sources ────────────────────────────────────────────────────────────
set(CH_SERVER_SOURCES
    main.cpp
    server.cpp
    state.cpp
    handlers/route_handler.cpp
    handlers/weight_handler.cpp
    handlers/match_handler.cpp
    handlers/isochrone_handler.cpp
)

add_executable(ch-server ${CH_SERVER_SOURCES})

target_include_directories(ch-server
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(ch-server
    PRIVATE
        libch
        Drogon::Drogon
)
