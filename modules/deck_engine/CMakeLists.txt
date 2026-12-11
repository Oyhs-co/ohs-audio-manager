add_library(deck_engine STATIC
    src/deck.cpp
)
target_include_directories(deck_engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(deck_engine PUBLIC audio_engine dsp_engine)
target_compile_features(deck_engine PUBLIC cxx_std_23)

if(MSVC)
    target_compile_options(deck_engine PRIVATE /W4 /permissive- /Zc:__cplusplus)
else()
    target_compile_options(deck_engine PRIVATE -Wall -Wextra -Wpedantic)
endif()
