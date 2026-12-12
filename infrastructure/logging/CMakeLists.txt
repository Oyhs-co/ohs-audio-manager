add_library(logging STATIC
    src/logger.cpp
)
target_include_directories(logging PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_features(logging PUBLIC cxx_std_23)

if(MSVC)
    target_compile_options(logging PRIVATE /W4 /permissive- /Zc:__cplusplus)
else()
    target_compile_options(logging PRIVATE -Wall -Wextra -Wpedantic)
endif()
