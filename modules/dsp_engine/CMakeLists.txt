add_library(dsp_engine STATIC
    src/three_band_eq.cpp
    src/limiter.cpp
)
target_include_directories(dsp_engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(dsp_engine PUBLIC audio_engine)
target_compile_features(dsp_engine PUBLIC cxx_std_23)

if(MSVC)
    target_compile_options(dsp_engine PRIVATE /W4 /permissive- /Zc:__cplusplus)
else()
    target_compile_options(dsp_engine PRIVATE -Wall -Wextra -Wpedantic)
endif()
