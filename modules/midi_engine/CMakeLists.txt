add_library(midi_engine STATIC
    src/midi_engine.cpp
)
target_include_directories(midi_engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(midi_engine PUBLIC rtmidi nlohmann_json::nlohmann_json)
# El header de RtMidi vive en la raíz del fuente (RtMidi.h), no propaga include dir.
target_include_directories(midi_engine PUBLIC ${rmidi_SOURCE_DIR})
target_compile_features(midi_engine PUBLIC cxx_std_23)

if(MSVC)
    target_compile_options(midi_engine PRIVATE /W4 /permissive- /Zc:__cplusplus)
else()
    target_compile_options(midi_engine PRIVATE -Wall -Wextra -Wpedantic)
endif()
