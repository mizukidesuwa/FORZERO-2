cmake_minimum_required(VERSION 3.20)
project(forzero2 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(forzero_sim STATIC
    src/core/json.cpp
    src/sim/params.cpp
    src/sim/input.cpp
    src/sim/world_query.cpp
    src/sim/control_state.cpp
    src/sim/terrain_contact.cpp
    src/sim/wheel_contact.cpp
    src/sim/dynamics.cpp
    src/sim/rider.cpp
    src/world/map_world_query.cpp
)

target_include_directories(forzero_sim PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)

if(MSVC)
    target_compile_options(forzero_sim PRIVATE /W4 /permissive-)
else()
    target_compile_options(forzero_sim PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_executable(forzero_replay src/tools/replay_main.cpp)
target_link_libraries(forzero_replay PRIVATE forzero_sim)
if(MSVC)
    target_compile_options(forzero_replay PRIVATE /W4 /permissive-)
else()
    target_compile_options(forzero_replay PRIVATE -Wall -Wextra -Wpedantic)
endif()
