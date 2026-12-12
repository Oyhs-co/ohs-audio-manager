add_library(lighting_engine STATIC
    src/fixture.cpp
    src/scene.cpp
    src/repository.cpp
    src/sacn.cpp
    src/udp_socket.cpp
    src/sequence.cpp
    src/beat_sync.cpp
    src/profile.cpp
)
target_include_directories(lighting_engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(lighting_engine PUBLIC sqlite3)
if(WIN32)
    target_link_libraries(lighting_engine PUBLIC ws2_32)
endif()
target_link_libraries(lighting_engine PUBLIC nlohmann_json::nlohmann_json)
target_compile_features(lighting_engine PUBLIC cxx_std_23)

if(MSVC)
    target_compile_options(lighting_engine PRIVATE /W4 /permissive- /Zc:__cplusplus)
else()
    target_compile_options(lighting_engine PRIVATE -Wall -Wextra -Wpedantic)
endif()
