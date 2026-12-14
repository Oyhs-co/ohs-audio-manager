add_executable(ohs-audio-manager
    src/main.cpp
    src/main_frame.cpp
    src/deck_panel.cpp
    src/mixer_panel.cpp
    src/library_panel.cpp
    src/playlist_panel.cpp
    src/waveform_panel.cpp
    src/lighting_panel.cpp
    src/theme.cpp
    src/themed_control.cpp
    src/themed_button.cpp
src/transport_button.cpp
    src/themed_slider.cpp
    src/crossfader.cpp
    src/level_meter.cpp
)
target_link_libraries(ohs-audio-manager PRIVATE wx::core wx::base audio_engine playback_service lighting_service deck_engine dsp_engine library_manager midi_engine logging)
target_include_directories(ohs-audio-manager PRIVATE ${PROJECT_SOURCE_DIR}/apps/desktop/include)
# wxIMPLEMENT_APP define WinMain en Windows; sin esto el linker busca main (subsystem console).
set_target_properties(ohs-audio-manager PROPERTIES WIN32_EXECUTABLE TRUE)

if(MSVC)
    target_compile_options(ohs-audio-manager PRIVATE /W4 /permissive- /Zc:__cplusplus)
else()
    target_compile_options(ohs-audio-manager PRIVATE -Wall -Wextra -Wpedantic)
endif()
