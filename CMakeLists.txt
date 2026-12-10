cmake_minimum_required(VERSION 3.28)

project(ohs-audio-manager
    VERSION 0.1.0
    DESCRIPTION "OHS AudioManager"
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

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

enable_testing()

add_subdirectory(apps/desktop)
add_subdirectory(tests/unit)
