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
    src/sim/bike_build.cpp
    src/race/time_trial.cpp
    src/race/player_profile.cpp
    src/race/practice_session.cpp
    src/world/map_world_query.cpp
    src/render/mesh_pack.cpp
    src/render/hud_overlay.cpp
    src/world/map_manager.cpp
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

find_package(SDL3 QUIET)
find_program(GLSLC_EXECUTABLE glslc)

if(SDL3_FOUND AND GLSLC_EXECUTABLE)
    set(SHADER_OUT_DIR "${CMAKE_BINARY_DIR}/shaders")
    file(MAKE_DIRECTORY "${SHADER_OUT_DIR}")

    set(SHADER_OUTPUTS "")
    foreach(SHADER_SPEC
        "sky.vert.glsl:vert:sky.vert.spv"
        "sky.frag.glsl:frag:sky.frag.spv"
        "world.vert.glsl:vert:world.vert.spv"
        "world.frag.glsl:frag:world.frag.spv"
        "shadow.vert.glsl:vert:shadow.vert.spv"
        "shadow.frag.glsl:frag:shadow.frag.spv"
        "rain.vert.glsl:vert:rain.vert.spv"
        "rain.frag.glsl:frag:rain.frag.spv"
        "glow.vert.glsl:vert:glow.vert.spv"
        "glow.frag.glsl:frag:glow.frag.spv"
        "ssao.frag.glsl:frag:ssao.frag.spv"
        "ssao_blur.frag.glsl:frag:ssao_blur.frag.spv"
        "post.vert.glsl:vert:post.vert.spv"
        "tone.frag.glsl:frag:tone.frag.spv"
        "fxaa.frag.glsl:frag:fxaa.frag.spv"
        "hud.vert.glsl:vert:hud.vert.spv"
        "hud.frag.glsl:frag:hud.frag.spv"
    )
        string(REPLACE ":" ";" PARTS "${SHADER_SPEC}")
        list(GET PARTS 0 SRC_NAME)
        list(GET PARTS 1 STAGE)
        list(GET PARTS 2 OUT_NAME)
        set(SRC_PATH "${CMAKE_CURRENT_SOURCE_DIR}/shaders/${SRC_NAME}")
        set(OUT_PATH "${SHADER_OUT_DIR}/${OUT_NAME}")
        add_custom_command(
            OUTPUT "${OUT_PATH}"
            COMMAND "${GLSLC_EXECUTABLE}" "-fshader-stage=${STAGE}" "${SRC_PATH}" -o "${OUT_PATH}"
            DEPENDS "${SRC_PATH}"
            COMMENT "Compiling shader ${SRC_NAME} -> ${OUT_NAME}"
            VERBATIM
        )
        list(APPEND SHADER_OUTPUTS "${OUT_PATH}")
    endforeach()

    add_custom_target(forzero_shaders DEPENDS ${SHADER_OUTPUTS})

    add_executable(forzero_app
        src/render/gltf_loader.cpp
        src/render/rider_limbs.cpp
        src/render/camera.cpp
        src/render/gpu_renderer.cpp
        src/platform/input_actions.cpp
        src/platform/memory_stats.cpp
        src/platform/audio_engine.cpp
        src/app/app_main.cpp
    )
    add_dependencies(forzero_app forzero_shaders)
    target_link_libraries(forzero_app PRIVATE forzero_sim SDL3::SDL3)
    if(WIN32)
        target_link_libraries(forzero_app PRIVATE psapi)
    endif()
    if(MSVC)
        target_compile_options(forzero_app PRIVATE /W4 /permissive-)
    else()
        target_compile_options(forzero_app PRIVATE -Wall -Wextra -Wpedantic)
    endif()
else()
    message(STATUS "SDL3 or glslc not found; building headless targets (forzero_sim, forzero_replay) only")
endif()
