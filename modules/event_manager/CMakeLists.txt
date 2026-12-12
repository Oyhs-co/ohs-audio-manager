add_library(event_manager STATIC
    src/event_manager.cpp
)
target_include_directories(event_manager PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(event_manager PUBLIC nlohmann_json::nlohmann_json)
target_compile_features(event_manager PUBLIC cxx_std_23)

if(MSVC)
    target_compile_options(event_manager PRIVATE /W4 /permissive- /Zc:__cplusplus)
else()
    target_compile_options(event_manager PRIVATE -Wall -Wextra -Wpedantic)
endif()
