# aum_core: shared logic, standard C++, never includes OS headers.
add_library(aum_core STATIC
    model/types.cpp
    model/snapshot_json.cpp
    util/json.cpp
    util/time.cpp
    util/file.cpp
    util/slot.cpp
    util/jwt.cpp
    platform/paths.cpp
    providers/claude/claude_parse.cpp
    providers/claude/claude_provider.cpp
    providers/codex/codex_parse.cpp
    providers/codex/codex_provider.cpp
    usage/usage_service.cpp
    usage/alerts.cpp
    config/config.cpp
)

target_include_directories(aum_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
