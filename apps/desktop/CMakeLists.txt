add_executable(ohs-audio-manager src/main.cpp)

if(MSVC)
    target_compile_options(ohs-audio-manager PRIVATE /W4 /permissive-)
else()
    target_compile_options(ohs-audio-manager PRIVATE -Wall -Wextra -Wpedantic)
endif()
