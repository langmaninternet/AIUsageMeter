add_executable(aum_tests
    test_main.cpp
    test_json.cpp
    test_time.cpp
    test_claude.cpp
    test_codex.cpp
    test_config.cpp
    test_usage_service.cpp
    test_alerts.cpp
    test_slot.cpp
    test_jwt_gate.cpp
)
target_link_libraries(aum_tests PRIVATE aum_core)
target_compile_definitions(aum_tests PRIVATE AUM_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")

add_test(NAME aum_tests COMMAND aum_tests)
