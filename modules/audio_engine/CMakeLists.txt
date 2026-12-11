add_library(audio_engine STATIC
    src/audio_engine.cpp
    src/device_selection.cpp
    src/playback_core.cpp
    src/wav_loader.cpp
    src/miniaudio_impl.cpp
)
target_include_directories(audio_engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
# Los símbolos de mixer/dsp los resuelve el ejecutable final (librerías estáticas).
target_include_directories(audio_engine PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../mixer_engine/include
                                                ${CMAKE_CURRENT_SOURCE_DIR}/../dsp_engine/include)
target_link_libraries(audio_engine PRIVATE miniaudio_headers mixer_engine)
target_compile_features(audio_engine PUBLIC cxx_std_23)

# miniaudio_impl.cpp contiene código de terceros: silenciar warnings de ese TU.
set_source_files_properties(src/miniaudio_impl.cpp PROPERTIES
    COMPILE_OPTIONS "$<IF:$<CXX_COMPILER_ID:MSVC>,/w,-w>"
)

if(MSVC)
    target_compile_options(audio_engine PRIVATE /W4 /permissive- /Zc:__cplusplus)
else()
    target_compile_options(audio_engine PRIVATE -Wall -Wextra -Wpedantic)
endif()
