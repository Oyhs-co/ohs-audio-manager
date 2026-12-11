add_library(mixer_engine STATIC
    src/mixer.cpp
)
target_include_directories(mixer_engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(mixer_engine PUBLIC audio_engine)
target_compile_features(mixer_engine PUBLIC cxx_std_23)

if(MSVC)
    target_compile_options(mixer_engine PRIVATE /W4 /permissive- /Zc:__cplusplus)
else()
    target_compile_options(mixer_engine PRIVATE -Wall -Wextra -Wpedantic)
endif()
