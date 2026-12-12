add_library(playback_service STATIC
    src/playback_service.cpp
)
target_include_directories(playback_service PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(playback_service PUBLIC audio_engine deck_engine)
target_compile_features(playback_service PUBLIC cxx_std_23)

# VS-06.5: fachada de iluminación; target aparte para que los consumidores de
# playback_service no hereden lighting_engine (SQLite, ws2_32).
add_library(lighting_service STATIC
    src/lighting_service.cpp
)
target_include_directories(lighting_service PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(lighting_service PUBLIC lighting_engine)
target_compile_features(lighting_service PUBLIC cxx_std_23)

if(MSVC)
    target_compile_options(playback_service PRIVATE /W4 /permissive- /Zc:__cplusplus)
    target_compile_options(lighting_service PRIVATE /W4 /permissive- /Zc:__cplusplus)
else()
    target_compile_options(playback_service PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(lighting_service PRIVATE -Wall -Wextra -Wpedantic)
endif()
