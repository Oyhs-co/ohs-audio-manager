cmake_minimum_required(VERSION 3.28)

project(ohs-audio-manager
    VERSION 0.8.0
    DESCRIPTION "OHS AudioManager"
    LANGUAGES C CXX
)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
# VS-07.1: charset de fuente y ejecución UTF-8. Los literales de la UI son UTF-8;
# sin esto MSVC asume la codepage del sistema y las cadenas salen mojibake.
if(MSVC)
    add_compile_options(/utf-8)
endif()
# Todo estático salvo decisión explícita en contra (RtMidi activa shared en su
# CMakeLists y contaminaría el resto de dependencias).
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)

# VS-00.3: primera dependencia (registrada en legal/DEPENDENCY_LICENSES.md).
include(FetchContent)
set(wxBUILD_SHARED OFF CACHE BOOL "" FORCE)
set(wxBUILD_TARGETS core base)
FetchContent_Declare(wxWidgets
    GIT_REPOSITORY https://github.com/wxWidgets/wxWidgets.git
    GIT_TAG v3.3.4
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(wxWidgets)

# VS-00.5: GoogleTest (registrado en legal/DEPENDENCY_LICENSES.md).
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
FetchContent_Declare(googletest
    GIT_REPOSITORY https://github.com/google/googletest.git
    GIT_TAG v1.18.0
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(googletest)

# VS-01.1: miniaudio (registrado en legal/DEPENDENCY_LICENSES.md). Header-only.
# SOURCE_SUBDIR inexistente: evita que MakeAvailable configure los targets CMake
# de miniaudio (DLLs de nodos que no usamos y que no enlazan limpio en MSVC).
FetchContent_Declare(miniaudio
    GIT_REPOSITORY https://github.com/mackron/miniaudio.git
    GIT_TAG 0.11.26
    GIT_SHALLOW TRUE
    SOURCE_SUBDIR no-cmake
)
FetchContent_MakeAvailable(miniaudio)
add_library(miniaudio_headers INTERFACE)
target_include_directories(miniaudio_headers INTERFACE ${miniaudio_SOURCE_DIR})

enable_testing()

# VS-03.1: SQLite (registrado en legal/DEPENDENCY_LICENSES.md). Amalgamation oficial
# con hash publicado en sqlite.org/download.html.
include(FetchContent)
FetchContent_Declare(sqlite
    URL https://sqlite.org/2026/sqlite-amalgamation-3550000.zip
    URL_HASH SHA3_256=d1ae05ff834bde94ce8d795034d3727ea12fae09711b96703539ba580b824214
)
FetchContent_MakeAvailable(sqlite)
add_library(sqlite3 STATIC ${sqlite_SOURCE_DIR}/sqlite3.c)
target_include_directories(sqlite3 PUBLIC ${sqlite_SOURCE_DIR})

# VS-03.9: nlohmann/json (registrado en legal/DEPENDENCY_LICENSES.md). MIT, header-only.
FetchContent_Declare(nlohmann_json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG v3.12.0
    GIT_SHALLOW TRUE
)
set(JSON_BuildTests OFF CACHE INTERNAL "")
FetchContent_MakeAvailable(nlohmann_json)

# VS-03.7: RtMidi (registrado en legal/DEPENDENCY_LICENSES.md). MIT.
set(RTMIDI_BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(RTMIDI_BUILD_TESTING OFF CACHE BOOL "" FORCE)
FetchContent_Declare(rmidi
    GIT_REPOSITORY https://github.com/thestk/rtmidi.git
    GIT_TAG 6.1.0
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(rmidi)

add_subdirectory(apps/desktop)
add_subdirectory(core/application)
add_subdirectory(modules/audio_engine)
add_subdirectory(modules/dsp_engine)
add_subdirectory(modules/mixer_engine)
add_subdirectory(modules/deck_engine)
add_subdirectory(modules/library_manager)
add_subdirectory(modules/midi_engine)
add_subdirectory(modules/lighting_engine)
add_subdirectory(infrastructure/logging)
add_subdirectory(modules/event_manager)
add_subdirectory(tests/soak)
add_subdirectory(tests/unit)

# VS-05.6: instaladores reproducibles — ZIP autocontenido por plataforma.
install(TARGETS ohs-audio-manager RUNTIME DESTINATION .)
install(FILES $<TARGET_RUNTIME_DLLS:ohs-audio-manager> DESTINATION .)
set(CPACK_GENERATOR "ZIP")
set(CPACK_PACKAGE_NAME "ohs-audio-manager")
set(CPACK_PACKAGE_FILE_NAME "ohs-audio-manager-${CPACK_PACKAGE_VERSION}-${CMAKE_SYSTEM_NAME}")
include(CPack)
