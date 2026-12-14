add_executable(unit_tests
    version_test.cpp
    audio_engine_test.cpp
    device_selection_test.cpp
    wav_loader_test.cpp
    mixer_test.cpp
    dsp_test.cpp
    limiter_test.cpp
    playback_service_test.cpp
    deck_test.cpp
    library_manager_test.cpp
    playlist_test.cpp
    cue_loop_test.cpp
    waveform_test.cpp
    bpm_test.cpp
    midi_engine_test.cpp
    midi_parse_test.cpp
    mapping_json_test.cpp
    fixture_test.cpp
    scene_test.cpp
    sacn_test.cpp
    sequence_test.cpp
    beat_sync_test.cpp
    profile_test.cpp
    logger_test.cpp
    event_manager_test.cpp
    lighting_service_test.cpp
    themed_control_test.cpp
)
target_link_libraries(unit_tests PRIVATE GTest::gtest_main audio_engine playback_service lighting_service deck_engine mixer_engine dsp_engine library_manager midi_engine lighting_engine logging event_manager)
target_include_directories(unit_tests PRIVATE
    ${PROJECT_SOURCE_DIR}/apps/desktop/include
    ${PROJECT_SOURCE_DIR}/apps/desktop/src
)

include(GoogleTest)
gtest_discover_tests(unit_tests)
