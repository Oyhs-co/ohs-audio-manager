add_library(library_manager STATIC
    src/library_manager.cpp
)
target_include_directories(library_manager PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(library_manager PUBLIC audio_engine sqlite3)
target_compile_features(library_manager PUBLIC cxx_std_23)

if(MSVC)
    target_compile_options(library_manager PRIVATE /W4 /permissive- /Zc:__cplusplus)
else()
    target_compile_options(library_manager PRIVATE -Wall -Wextra -Wpedantic)
endif()
