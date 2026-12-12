add_executable(soak_test
    soak_test.cpp
)
target_link_libraries(soak_test PRIVATE audio_engine playback_service library_manager)
target_include_directories(soak_test PRIVATE ${PROJECT_SOURCE_DIR}/tests/unit)
target_compile_features(soak_test PRIVATE cxx_std_23)

add_test(NAME soak COMMAND soak_test)
set_tests_properties(soak PROPERTIES TIMEOUT 600)
