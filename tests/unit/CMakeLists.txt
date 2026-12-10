add_executable(unit_tests version_test.cpp)
target_link_libraries(unit_tests PRIVATE GTest::gtest_main)
target_include_directories(unit_tests PRIVATE ${PROJECT_SOURCE_DIR}/apps/desktop/include)

include(GoogleTest)
gtest_discover_tests(unit_tests)
