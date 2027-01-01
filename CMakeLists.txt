cmake_minimum_required(VERSION 3.20)
option(FORZERO_ENGINE_ONLY "Build without game code, metadata, assets or platform dependencies" OFF)
if(FORZERO_ENGINE_ONLY)
    project(forzero_engine LANGUAGES CXX)
else()
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/version.json")
    file(READ "${CMAKE_CURRENT_SOURCE_DIR}/version.json" release_json)
    string(JSON FZ_VERSION GET "${release_json}" version)
    string(JSON FZ_BUILD GET "${release_json}" build)
    string(REGEX REPLACE "-.*$" "" release_number "${FZ_VERSION}")
    project(forzero2 VERSION ${release_number} LANGUAGES C CXX)
    string(REPLACE "." "," rc_version "${PROJECT_VERSION}")
    set(prerelease 0)
    if(FZ_VERSION MATCHES "-")
        set(prerelease 2)
    endif()
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD_EXTENSIONS OFF)

option(FORZERO_REQUIRE_GAME "Fail if the playable game cannot be built" OFF)
if(NOT CMAKE_CROSSCOMPILING)
    include(CTest)
else()
    set(BUILD_TESTING OFF)
endif()

# No dependency on game configuration, third-party imports or the renderer.
function(forzero_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive-)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endfunction()

add_library(forzero_core STATIC src/core/json.cpp src/core/read_only_file.cpp)
target_include_directories(forzero_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_compile_features(forzero_core PUBLIC cxx_std_20)
forzero_warnings(forzero_core)

if(FORZERO_ENGINE_ONLY)
    option(FORZERO_BUILD_TERRAIN "Include the two-axle terrain contact extension" ON)
endif()
if(NOT FORZERO_ENGINE_ONLY OR FORZERO_BUILD_TERRAIN)
    add_library(forzero_terrain STATIC src/sim/terrain_contact.cpp)
    target_link_libraries(forzero_terrain PUBLIC forzero_core)
    forzero_warnings(forzero_terrain)
    if(FORZERO_ENGINE_ONLY)
        option(FORZERO_BUILD_MOTION "Build the rider motion extension" ON)
    endif()
    if(NOT FORZERO_ENGINE_ONLY OR FORZERO_BUILD_MOTION)
        add_library(forzero_motion STATIC
            src/sim/params.cpp
            src/sim/control_state.cpp
            src/sim/wheel_contact.cpp
            src/sim/dynamics.cpp
            src/sim/rider.cpp)
        target_link_libraries(forzero_motion PUBLIC forzero_terrain)
        forzero_warnings(forzero_motion)
        if(BUILD_TESTING)
            add_executable(forzero_motion_check src/tools/motion_check.cpp)
            target_link_libraries(forzero_motion_check PRIVATE forzero_motion)
            add_test(NAME motion_standalone COMMAND forzero_motion_check)
        endif()
    endif()
    if(BUILD_TESTING)
        add_executable(forzero_engine_check src/tools/engine_check.cpp)
        target_link_libraries(forzero_engine_check PRIVATE forzero_terrain)
        add_test(NAME engine_standalone COMMAND forzero_engine_check)
    endif()
endif()

if(BUILD_TESTING)
    add_executable(forzero_atomic_file_check src/tools/atomic_file_check.cpp)
    target_link_libraries(forzero_atomic_file_check PRIVATE forzero_core)
    add_test(NAME atomic_file COMMAND forzero_atomic_file_check)
    add_executable(forzero_binary_reader_check src/tools/binary_reader_check.cpp)
    target_link_libraries(forzero_binary_reader_check PRIVATE forzero_core)
    add_test(NAME binary_reader COMMAND forzero_binary_reader_check)
    add_executable(forzero_staged_load_check src/tools/staged_load_check.cpp)
    target_link_libraries(forzero_staged_load_check PRIVATE forzero_core)
    add_test(NAME staged_load COMMAND forzero_staged_load_check)
    add_executable(forzero_segments_check src/tools/segments_check.cpp)
    target_link_libraries(forzero_segments_check PRIVATE forzero_core)
    add_test(NAME segments COMMAND forzero_segments_check)
    add_executable(forzero_world_events_check src/tools/world_events_check.cpp)
    target_link_libraries(forzero_world_events_check PRIVATE forzero_core)
    add_test(NAME world_events COMMAND forzero_world_events_check)
    add_executable(forzero_view_history_check src/tools/view_history_check.cpp)
    target_link_libraries(forzero_view_history_check PRIVATE forzero_core)
    add_test(NAME view_history_check COMMAND forzero_view_history_check)
    add_executable(forzero_lighting_check src/tools/lighting_check.cpp)
    target_link_libraries(forzero_lighting_check PRIVATE forzero_core)
    add_test(NAME lighting_check COMMAND forzero_lighting_check)
    add_executable(forzero_transfer_check src/tools/transfer_check.cpp)
    target_link_libraries(forzero_transfer_check PRIVATE forzero_core)
    add_test(NAME transfer_check COMMAND forzero_transfer_check)
    add_executable(forzero_planar_contact_check src/tools/planar_contact_check.cpp)
    target_link_libraries(forzero_planar_contact_check PRIVATE forzero_core)
    add_test(NAME planar_contact COMMAND forzero_planar_contact_check)
    add_executable(forzero_traffic_clearance_check src/tools/traffic_clearance_check.cpp)
    target_include_directories(forzero_traffic_clearance_check PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    add_test(NAME traffic_clearance COMMAND forzero_traffic_clearance_check)
    add_executable(forzero_light_body_check src/tools/light_body_check.cpp)
    target_link_libraries(forzero_light_body_check PRIVATE forzero_core)
    add_test(NAME light_body COMMAND forzero_light_body_check)
    add_executable(forzero_breakable_check src/tools/breakable_check.cpp)
    target_link_libraries(forzero_breakable_check PRIVATE forzero_core)
    add_test(NAME breakable COMMAND forzero_breakable_check)
endif()
if(FORZERO_ENGINE_ONLY)
    return()
endif()

# Materialize allowlisted content before selecting data-backed tests on a
# clean desktop checkout. Mobile packages stage their content separately.
if(NOT CMAKE_CROSSCOMPILING AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/content/index.json")
    find_package(Python3 3.10 REQUIRED COMPONENTS Interpreter)
    execute_process(COMMAND "${Python3_EXECUTABLE}" -X utf8
        "${CMAKE_CURRENT_SOURCE_DIR}/scripts/prepare_content.py"
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" COMMAND_ERROR_IS_FATAL ANY)
endif()

if(BUILD_TESTING)
add_test(NAME ui_copy COMMAND "${CMAKE_COMMAND}" -P "${CMAKE_CURRENT_SOURCE_DIR}/scripts/check-ui-copy.cmake")

endif()

add_library(forzero_zip STATIC third_party/miniz/miniz.c third_party/miniz/miniz_tdef.c
    third_party/miniz/miniz_tinfl.c third_party/miniz/miniz_zip.c)
target_include_directories(forzero_zip PUBLIC third_party/miniz)
target_compile_definitions(forzero_zip PUBLIC MINIZ_NO_ZLIB_COMPATIBLE_NAMES)

# Only the fixed, embedded authoring modules run during map import.
add_library(forzero_import_engine STATIC third_party/quickjs/quickjs.c
    third_party/quickjs/dtoa.c third_party/quickjs/libregexp.c third_party/quickjs/libunicode.c)
target_include_directories(forzero_import_engine SYSTEM PUBLIC third_party/quickjs)
target_compile_definitions(forzero_import_engine PRIVATE _GNU_SOURCE)
if(WIN32)
    target_compile_definitions(forzero_import_engine PRIVATE WIN32_LEAN_AND_MEAN _WIN32_WINNT=0x0601)
endif()
set_target_properties(forzero_import_engine PROPERTIES C_STANDARD 11 POSITION_INDEPENDENT_CODE ON)

add_library(forzero_sim STATIC
    src/world/map_library.cpp
    src/world/map_traffic.cpp
    src/world/map_import.cpp
    src/sim/bike_build.cpp
    src/sim/bike_bench.cpp
    src/race/ride_step.cpp
    src/race/exploration.cpp
    src/race/time_trial.cpp
    src/race/route_exchange.cpp
    src/race/route_store.cpp
    src/online/friends.cpp
    src/race/playback.cpp
    src/race/skin.cpp
    src/race/skin_spec.cpp
    src/render/skin_mesh.cpp
    src/render/rider_pose_builder.cpp
    src/race/official_courses.cpp
    src/race/rivals.cpp
    src/race/activities.cpp
    src/race/career.cpp
    src/race/package_reader.cpp
    src/race/story_workshop.cpp
    src/race/story_economy.cpp
    src/race/phone.cpp
    src/race/school_story.cpp
    src/race/venues.cpp
    src/world/city_map.cpp
    src/world/bus_ride.cpp
    src/render/camera.cpp
    src/render/traffic.cpp
    src/world/traffic.cpp
    src/world/traffic_flow.cpp
    src/world/traffic_contact.cpp
    src/world/traffic_objects.cpp
    src/world/work_barrier.cpp
    src/world/roadside.cpp
    src/race/workshop_network.cpp
    src/race/player_profile.cpp
    src/race/profile_archive.cpp
    src/race/ride_journal.cpp
    src/race/practice_session.cpp
    src/race/section_comparison.cpp
    src/render/gltf_loader.cpp
    src/world/scenery.cpp
    src/world/scenery_models.cpp
    src/world/map_world_query.cpp
    src/render/mesh_pack.cpp
    src/render/baked_scene.cpp
    src/render/garage_parts.cpp
    src/render/map_extras.cpp
    src/render/radiance_grid.cpp
    src/render/transfer_queue.cpp
    src/render/tire_effects.cpp
    src/render/hud_canvas.cpp
    src/render/hud_garage.cpp
    src/render/hud_instruments.cpp
    src/render/hud_journey.cpp
    src/render/hud_skyline.cpp
    src/render/hud_menus.cpp
    src/render/hud_overlay.cpp
    src/render/hud_workshop.cpp
    src/render/hud_exploration.cpp
    src/render/hud_honors.cpp
    src/render/hud_creation.cpp
    src/render/hud_settings.cpp
    src/render/hud_guide.cpp
    src/render/hud_travel.cpp
    src/render/gate_mesh.cpp
    src/render/ride_font.cpp
    src/world/map_manager.cpp
)

if(WIN32)
    target_link_libraries(forzero_sim PUBLIC ws2_32 iphlpapi)
endif()
target_include_directories(forzero_sim PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src/gpu/include")
target_link_libraries(forzero_sim PUBLIC forzero_motion PRIVATE forzero_zip forzero_import_engine)

# Use the same lists for source dependencies, bake outputs and shipping.
function(forzero_content_list key variable)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS scripts/runtime_content.py)
    execute_process(COMMAND "${Python3_EXECUTABLE}" -X utf8 -c
        "from runtime_content import ${key}; print(';'.join(${key}))"
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/scripts"
        OUTPUT_VARIABLE items OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
    set(${variable} "${items}" PARENT_SCOPE)
endfunction()

if(NOT CMAKE_CROSSCOMPILING)
    add_executable(forzero_bake src/tools/bake_scene.cpp)
    target_link_libraries(forzero_bake PRIVATE forzero_sim)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/assets/maps/tai-tam-tuk/scene.fzmesh")
        find_package(Python3 3.10 REQUIRED COMPONENTS Interpreter)
        forzero_content_list(MAPS scene_ids)
        foreach(scene IN LISTS scene_ids)
            set(folder "${CMAKE_CURRENT_SOURCE_DIR}/assets/maps/${scene}")
            list(APPEND scene_sources "${folder}/scene.fzmesh" "${folder}/world.fzwq"
                                      "${folder}/signs.fzsg" "${folder}/props.fzpr")
            list(APPEND scenes "${folder}/scene.fzmb")
            list(APPEND transfers "${folder}/scene.fztr")
        endforeach()
        # One host process keeps the peak bounded even in a parallel build.
        add_custom_command(OUTPUT ${scenes}
            COMMAND forzero_bake --map=all
            WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
            DEPENDS forzero_bake ${scene_sources}
            VERBATIM)
        add_custom_target(forzero_scenes ALL DEPENDS ${scenes})
        add_executable(forzero_transfer src/tools/bake_transfer.cpp)
        target_link_libraries(forzero_transfer PRIVATE forzero_sim)
        add_custom_command(OUTPUT ${transfers}
            COMMAND forzero_transfer ${scenes}
            WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
            DEPENDS forzero_transfer ${scenes}
            VERBATIM)
        add_custom_target(forzero_transfers ALL DEPENDS ${transfers})
    endif()
endif()

if(NOT CMAKE_CROSSCOMPILING AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/assets/garage/classic.fzms")
    find_package(Python3 3.10 REQUIRED COMPONENTS Interpreter)
    set(garage "${CMAKE_CURRENT_SOURCE_DIR}/assets/garage")
    forzero_content_list(PAINTS paint_ids)
    forzero_content_list(PALETTES palettes)
    foreach(paint IN LISTS paint_ids)
        list(APPEND paint_sources "${garage}/${paint}.fzms" "${garage}/${paint}.json")
        if(paint IN_LIST palettes)
            list(APPEND paint_tables "${garage}/${paint}.fzpt")
        endif()
    endforeach()
    add_custom_command(OUTPUT ${paint_tables}
        COMMAND "${Python3_EXECUTABLE}" -X utf8 scripts/bake_garage.py
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        DEPENDS scripts/bake_garage.py scripts/runtime_content.py ${paint_sources}
        VERBATIM)
    add_custom_target(forzero_paints ALL DEPENDS ${paint_tables})
endif()

forzero_warnings(forzero_sim)

if(WIN32 AND NOT CMAKE_CROSSCOMPILING)
    add_executable(forzero_whut_route_inputs EXCLUDE_FROM_ALL src/tools/whut_route_inputs.cpp)
    target_link_libraries(forzero_whut_route_inputs PRIVATE forzero_sim)
endif()

if(BUILD_TESTING)
add_executable(forzero_free_traffic_check src/tools/free_traffic_check.cpp)
target_link_libraries(forzero_free_traffic_check PRIVATE forzero_sim)
add_test(NAME free_traffic COMMAND forzero_free_traffic_check)
set_tests_properties(free_traffic PROPERTIES WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")

add_executable(forzero_support_motion_check src/tools/support_motion_check.cpp)
target_include_directories(forzero_support_motion_check PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
add_test(NAME support_motion COMMAND forzero_support_motion_check)

function(add_content_check name asset)
    add_executable(forzero_${name}_check src/tools/${name}_check.cpp)
    target_link_libraries(forzero_${name}_check PRIVATE forzero_sim)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${asset}")
        add_test(NAME ${name} COMMAND forzero_${name}_check ${ARGN})
        set_tests_properties(${name} PROPERTIES WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
    endif()
endfunction()
set(LONDON_ASSETS "${CMAKE_CURRENT_SOURCE_DIR}/assets/maps/bloomsbury")
if(EXISTS "${LONDON_ASSETS}/world.fzwq" AND EXISTS "${LONDON_ASSETS}/workshop.json")
    add_content_check(friends assets/maps/bloomsbury/official.json)
endif()
add_content_check(bike_mechanics assets/physics/ride.json)
add_content_check(bike_bench assets/physics/ride.json)
add_content_check(assembly_ride assets/physics/ride.json)
add_content_check(trail_assembly assets/vehicles/trail.fzmesh)
add_content_check(environment assets/physics/ride.json)
add_content_check(archive tools/story/example.json)
target_link_libraries(forzero_archive_check PRIVATE forzero_zip forzero_import_engine)
add_content_check(scenery assets/maps/tai-tam-tuk/world.fzwq)
add_content_check(map_package assets/maps/tai-tam-tuk/world.fzwq)
if(TARGET forzero_scenes)
    add_dependencies(forzero_map_package_check forzero_scenes)
    add_test(NAME baked_scenes COMMAND forzero_bake --check)
    add_test(NAME baked_transfers COMMAND forzero_transfer --check ${scenes})
    set_tests_properties(baked_transfers PROPERTIES WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
    set_tests_properties(baked_scenes PROPERTIES WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
endif()
if(TARGET forzero_paints)
    add_test(NAME baked_paints COMMAND "${Python3_EXECUTABLE}" -X utf8 scripts/bake_garage.py --check)
    set_tests_properties(baked_paints PROPERTIES WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
endif()
add_content_check(official_bike assets/maps/bloomsbury/rivals.fzrv)
add_content_check(playback assets/maps/bloomsbury/world.fzwq)
add_content_check(skin tools/skin/example.json)
if(EXISTS "${LONDON_ASSETS}/official.json")
    add_content_check(style assets/garage/classic.json)
endif()
add_content_check(career src/race/course_layouts.inc)
add_content_check(phone assets/maps/whut/world.fzwq)
add_content_check(font assets/fonts/NotoSansSC-Regular.otf)
add_executable(forzero_asset_probe src/tools/asset_probe.cpp src/platform/memory_stats.cpp)
if(TARGET forzero_paints)
    add_dependencies(forzero_asset_probe forzero_paints)
    if(TARGET forzero_style_check)
        add_dependencies(forzero_style_check forzero_paints)
    endif()
endif()
target_link_libraries(forzero_asset_probe PRIVATE forzero_sim)
if(WIN32)
    target_link_libraries(forzero_asset_probe PRIVATE psapi dxgi)
endif()
add_content_check(story tools/story/example.json)
add_content_check(story_economy tools/story/economy.json)
add_executable(forzero_career_runtime_check src/tools/career_runtime_check.cpp)
target_include_directories(forzero_career_runtime_check PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
add_test(NAME career_runtime COMMAND forzero_career_runtime_check)
add_test(NAME story_standalone COMMAND forzero_story_check --standalone)
add_content_check(package tools/story/example.json)
add_content_check(venues src/race/venues_data.inc)
add_content_check(rivals assets/maps/bloomsbury/rivals.fzrv)
add_content_check(drive build/drive-physics.json)
add_content_check(grades build/drive-grades.json)
add_content_check(activities assets/maps/bloomsbury/rejoin.fzsp)
add_content_check(city_map build/city-map/whut.json)
add_content_check(traffic build/traffic-reference assets/traffic build/traffic-reference)
add_content_check(traffic_objects assets/traffic/whut.json)
add_content_check(frame_prepare assets/maps/tai-tam-tuk/world.fzwq)
add_content_check(barrier assets/traffic/whut.json)
add_content_check(official assets/maps/bloomsbury/official.json)
add_content_check(exploration assets/maps/bloomsbury/workshop.json)
add_content_check(official_ride build/official-courses/ride.json)
add_content_check(roadside assets/maps/bloomsbury/signs.fzsg assets/maps)
add_executable(forzero_replay src/tools/replay_main.cpp)
add_test(NAME world_queries COMMAND forzero_replay --verify-queries --self-test)
set_tests_properties(world_queries PROPERTIES WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
add_executable(forzero_garage_check src/tools/garage_check.cpp)
target_link_libraries(forzero_garage_check PRIVATE forzero_sim)
add_test(NAME garage COMMAND forzero_garage_check)
add_executable(forzero_workshop_check src/tools/workshop_check.cpp)
add_executable(forzero_workshop_ride_check src/tools/workshop_ride_check.cpp)
target_link_libraries(forzero_workshop_ride_check PRIVATE forzero_sim)
target_link_libraries(forzero_workshop_check PRIVATE forzero_sim)
set(LONDON_NETWORK "${CMAKE_CURRENT_SOURCE_DIR}/build/route-workshop/bloomsbury.json")
if(EXISTS "${LONDON_NETWORK}")
    add_test(NAME workshop_routes COMMAND forzero_workshop_check "${LONDON_NETWORK}")
    add_test(NAME workshop_ride COMMAND forzero_workshop_ride_check)
    set_tests_properties(workshop_ride PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
    set_tests_properties(workshop_routes PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/build/route-workshop/yuehai.json")
        add_test(NAME workshop_six_maps COMMAND forzero_workshop_check --all)
        set_tests_properties(workshop_six_maps PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
    endif()
endif()
target_link_libraries(forzero_replay PRIVATE forzero_sim)
if(MSVC)
    target_compile_options(forzero_replay PRIVATE /W4 /permissive-)
else()
    target_compile_options(forzero_replay PRIVATE -Wall -Wextra -Wpedantic)
endif()

endif()

if(ANDROID AND FORZERO_SDL_AAR)
    set(prefab "${FORZERO_SDL_AAR}/prefab/modules")
    if(FORZERO_FSR31_DIR)
        if(NOT EXISTS "${FORZERO_ANDROID_SDL_LIBRARY}")
            message(FATAL_ERROR "Android FSR 3.1 requires an ABI-matched SDL3 Vulkan bridge")
        endif()
        set(android_sdl "${FORZERO_ANDROID_SDL_LIBRARY}")
    else()
        set(android_sdl "${prefab}/SDL3-shared/libs/android.${ANDROID_ABI}/libSDL3.so")
    endif()
    add_library(SDL3::SDL3 SHARED IMPORTED)
    set_target_properties(SDL3::SDL3 PROPERTIES
        IMPORTED_LOCATION "${android_sdl}"
        INTERFACE_INCLUDE_DIRECTORIES "${prefab}/SDL3-Headers/include")
    set(SDL3_FOUND TRUE)
elseif(APPLE AND FORZERO_SDL_SOURCE)
    if(FORZERO_FSR31_DIR)
        enable_language(OBJCXX)
    endif()
    enable_language(C OBJC)
    set(SDL_SHARED OFF CACHE BOOL "" FORCE)
    set(SDL_STATIC ON CACHE BOOL "" FORCE)
    set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
    add_subdirectory("${FORZERO_SDL_SOURCE}" sdl EXCLUDE_FROM_ALL)
    set(SDL3_FOUND TRUE)
else()
    find_package(SDL3 QUIET)
endif()
find_program(GLSLC_EXECUTABLE glslc)

if(SDL3_FOUND)
    if(TARGET forzero_city_map_check)
        target_link_libraries(forzero_city_map_check PRIVATE SDL3::SDL3)
    endif()
    add_library(forzero_audio STATIC src/platform/audio_engine.cpp src/platform/ride_synth.cpp
                src/platform/music_stream.cpp src/platform/sound_pack.cpp)
    target_include_directories(forzero_audio SYSTEM PRIVATE third_party/dr_mp3)
    # Embed mono 16/24/48 kHz riding and planar stereo 24 kHz ambience (S16LE).
    set(ride_bank "")
    foreach(layer road stones chain pawls airflow scrub splash contact idle cruise pull bell shift pads
                  leaves nightfield streetair waterside rainbed)
        set(pcm "${CMAKE_CURRENT_SOURCE_DIR}/assets/ride-audio/${layer}.pcm")
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${pcm}")
        file(READ "${pcm}" raw HEX)
        string(REGEX REPLACE "(..)(..)" "0x\\2\\1," words "${raw}")
        string(APPEND ride_bank "constexpr std::uint16_t ${layer}_pcm[] = {${words}};\n")
    endforeach()
    file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/ride_bank.inc" CONTENT "${ride_bank}")
    target_include_directories(forzero_audio PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
    target_link_libraries(forzero_audio PUBLIC forzero_sim SDL3::SDL3 PRIVATE forzero_zip)
    if(MSVC)
        target_compile_options(forzero_audio PRIVATE /W4 /permissive-)
    else()
        target_compile_options(forzero_audio PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endif()

if(SDL3_FOUND AND BUILD_TESTING)
    add_executable(forzero_profile_check src/tools/profile_check.cpp)
    target_link_libraries(forzero_profile_check PRIVATE forzero_sim SDL3::SDL3)
    add_test(NAME profile COMMAND forzero_profile_check)
    add_executable(forzero_audio_check src/tools/audio_check.cpp)
    target_link_libraries(forzero_audio_check PRIVATE forzero_audio)
    add_test(NAME ride_audio COMMAND forzero_audio_check "${CMAKE_BINARY_DIR}/audio-check"
        "${CMAKE_CURRENT_SOURCE_DIR}/tools/audio-reference/targets.jsonl")
    add_executable(forzero_music_check src/tools/music_check.cpp src/app/music_player.cpp)
    target_link_libraries(forzero_music_check PRIVATE forzero_audio)
    add_test(NAME music_stream COMMAND forzero_music_check "${CMAKE_CURRENT_SOURCE_DIR}/assets/music" "${CMAKE_BINARY_DIR}/music-check")
    add_executable(forzero_touch_check src/tools/touch_check.cpp src/platform/input_actions.cpp)
    target_link_libraries(forzero_touch_check PRIVATE forzero_sim SDL3::SDL3)
    add_test(NAME touch_v8 COMMAND forzero_touch_check
        "${CMAKE_CURRENT_SOURCE_DIR}/assets/physics/ride.json"
        "${CMAKE_CURRENT_SOURCE_DIR}/baselines/touch-v8/contacts.jsonl")
endif()

if(SDL3_FOUND AND (GLSLC_EXECUTABLE OR (APPLE AND FORZERO_IOS_CONTENT)))
    if(NOT (APPLE AND FORZERO_IOS_CONTENT))
    set(SHADER_OUT_DIR "${CMAKE_BINARY_DIR}/shaders")
    file(MAKE_DIRECTORY "${SHADER_OUT_DIR}")

    set(SHADER_OUTPUTS "")
    # The four dominant map materials share one source with the general
    # opaque path. Keep their base and enhanced sampler layouts identical.
    set(MAP_SHADERS "")
    if(FORZERO_FSR31_DIR OR FORZERO_IOS_FSR31_SHADERS)
        list(APPEND MAP_SHADERS
            "rain_response.frag.glsl:frag:rain_response.frag.spv:-O"
            "shadow_velocity.frag.glsl:frag:shadow_velocity.frag.spv:-O"
            "../src/gpu/velocity.frag.glsl:frag:velocity.frag.spv:-O"
            "../src/gpu/object_velocity.frag.glsl:frag:object_velocity.frag.spv:-O"
            "../src/gpu/object_velocity.vert.glsl:vert:object_velocity.vert.spv:-DFORZERO_OBJECT_DEFORMATION=1")
    endif()
    foreach(material IN ITEMS 0 1 2 3)
        list(APPEND MAP_SHADERS
            "world.frag.glsl:frag:surface${material}.frag.spv:-DOPAQUE_PASS"
            "world.frag.glsl:frag:lit_surface${material}.frag.spv:-DEXTRA_OPAQUE")
    endforeach()
    foreach(SHADER_SPEC
        ${MAP_SHADERS}
        "arcade.vert.glsl:vert:arcade.vert.spv:"
        "arcade.frag.glsl:frag:arcade.frag.spv:"
        "sky.vert.glsl:vert:sky.vert.spv:"
        "sky.frag.glsl:frag:sky.frag.spv:"
        "sky.frag.glsl:frag:lit_sky.frag.spv:-DEXTRA_LIGHTING"
        "cloud_bake.frag.glsl:frag:cloud_bake.frag.spv:"
        "world.vert.glsl:vert:world.vert.spv:"
        "world.vert.glsl:vert:map.vert.spv:-DMAP_TABLE"
        "world.vert.glsl:vert:prop.vert.spv:-DPROP_INSTANCES"
        "world.vert.glsl:vert:label.vert.spv:-DLABEL_PASS"
        "world.frag.glsl:frag:world.frag.spv:"
        "world.frag.glsl:frag:lit_world.frag.spv:-DEXTRA_LIGHTING"
        "world.frag.glsl:frag:mirror.frag.spv:-DMIRROR_PASS"
        "world.frag.glsl:frag:lit_mirror.frag.spv:-DEXTRA_MIRROR"
        "world.frag.glsl:frag:lit_opaque.frag.spv:-DEXTRA_OPAQUE"
        "world.frag.glsl:frag:lit_label.frag.spv:-DEXTRA_LABEL"
        "prop_depth.frag.glsl:frag:prop_depth.frag.spv:"
        "world.frag.glsl:frag:prop.frag.spv:-DPROP_INSTANCES"
        "world.frag.glsl:frag:base_prop.frag.spv:-DBASE_PROP"
        "world.frag.glsl:frag:opaque.frag.spv:-DOPAQUE_PASS"
        "world.frag.glsl:frag:label.frag.spv:-DLABEL_PASS"
        "shadow.vert.glsl:vert:shadow.vert.spv:"
        "shadow.vert.glsl:vert:prop_shadow.vert.spv:-DPROP_INSTANCES"
        "shadow.frag.glsl:frag:shadow.frag.spv:"
        "field_depth.vert.glsl:vert:field_depth.vert.spv:"
        "field_depth.vert.glsl:vert:map_field.vert.spv:-DMAP_TABLE"
        "field_depth.vert.glsl:vert:prop_field_depth.vert.spv:-DPROP_INSTANCES"
        "field_depth.frag.glsl:frag:field_depth.frag.spv:"
        "field_gather.frag.glsl:frag:field_gather.frag.spv:"
        "rad_inject.frag.glsl:frag:rad_inject.frag.spv:"
        "rad_inject.frag.glsl:frag:rad_cached.frag.spv:-DTRANSFER_LIGHTING"
        "rad_transfer.frag.glsl:frag:rad_transfer.frag.spv:"
        "rain.vert.glsl:vert:rain.vert.spv:"
        "rain.frag.glsl:frag:rain.frag.spv:"
        "mote.vert.glsl:vert:mote.vert.spv:"
        "mote.frag.glsl:frag:mote.frag.spv:"
        "puddle.vert.glsl:vert:puddle.vert.spv:"
        "puddle.frag.glsl:frag:puddle.frag.spv:"
        "tire_track.vert.glsl:vert:tire_track.vert.spv:"
        "tire_track.frag.glsl:frag:tire_track.frag.spv:"
        "tire_particle.vert.glsl:vert:tire_particle.vert.spv:"
        "tire_particle.frag.glsl:frag:tire_particle.frag.spv:"
        "wake.vert.glsl:vert:wake.vert.spv:"
        "wake.frag.glsl:frag:wake.frag.spv:"
        "glow.vert.glsl:vert:glow.vert.spv:"
        "glow.frag.glsl:frag:glow.frag.spv:"
        "ssao.frag.glsl:frag:ssao.frag.spv:"
        "ssao_blur.frag.glsl:frag:ssao_blur.frag.spv:"
        "bloom_prefilter.frag.glsl:frag:bloom_prefilter.frag.spv:"
        "bloom_down.frag.glsl:frag:bloom_down.frag.spv:"
        "bloom_up.frag.glsl:frag:bloom_up.frag.spv:"
        "post.vert.glsl:vert:post.vert.spv:"
        "tone.frag.glsl:frag:tone.frag.spv:"
        "temporal.frag.glsl:frag:temporal.frag.spv:"
        "../src/gpu/fsr1/easu.frag.glsl:frag:easu.frag.spv:-O"
        "../src/gpu/fsr1/rcas.frag.glsl:frag:rcas.frag.spv:-O"
        "fxaa.frag.glsl:frag:fxaa.frag.spv:"
        "fxaa.frag.glsl:frag:motion.frag.spv:-DMOTION_FILTER"
        "garage.vert.glsl:vert:garage.vert.spv:"
        "garage.frag.glsl:frag:garage.frag.spv:"
        "hud.vert.glsl:vert:hud.vert.spv:"
        "hud.frag.glsl:frag:hud.frag.spv:"
    )
        string(REPLACE ":" ";" PARTS "${SHADER_SPEC}")
        list(GET PARTS 0 SRC_NAME)
        list(GET PARTS 1 STAGE)
        list(GET PARTS 2 OUT_NAME)
        list(GET PARTS 3 DEFINES)
        set(SRC_PATH "${CMAKE_CURRENT_SOURCE_DIR}/shaders/${SRC_NAME}")
        set(OUT_PATH "${SHADER_OUT_DIR}/${OUT_NAME}")
        set(SHADER_DEPS "${SRC_PATH}")
        if(OUT_NAME STREQUAL "object_velocity.vert.spv")
            list(APPEND DEFINES "-I${CMAKE_CURRENT_SOURCE_DIR}/src/render" -O)
            list(APPEND SHADER_DEPS "${CMAKE_CURRENT_SOURCE_DIR}/src/render/tyre_contact.h"
                                    "${CMAKE_CURRENT_SOURCE_DIR}/src/render/object_velocity.inl")
        endif()
        if(SRC_NAME MATCHES "/fsr1/")
            list(APPEND SHADER_DEPS "${CMAKE_CURRENT_SOURCE_DIR}/src/gpu/fsr1/ffx_a.h"
                                    "${CMAKE_CURRENT_SOURCE_DIR}/src/gpu/fsr1/ffx_fsr1.h")
        endif()
        if(SRC_NAME STREQUAL "world.vert.glsl" OR SRC_NAME STREQUAL "shadow.vert.glsl")
            list(APPEND SHADER_DEPS "${CMAKE_CURRENT_SOURCE_DIR}/src/render/tyre_contact.h" "${CMAKE_CURRENT_SOURCE_DIR}/src/render/crown_bend.h")
        endif()
        if(SRC_NAME MATCHES "^(world|field_depth)\\.vert\\.glsl$")
            list(APPEND SHADER_DEPS "${CMAKE_CURRENT_SOURCE_DIR}/src/render/map_vertex.h")
        endif()
        if(SRC_NAME STREQUAL "world.frag.glsl" OR SRC_NAME STREQUAL "sky.frag.glsl")
            list(APPEND SHADER_DEPS "${CMAKE_CURRENT_SOURCE_DIR}/src/render/cloud_deck.h")
        endif()
        if(SRC_NAME MATCHES "^(ssao|ssao_blur|tone|bloom_down|temporal)\\.frag\\.glsl$")
            list(APPEND SHADER_DEPS "${CMAKE_CURRENT_SOURCE_DIR}/src/render/scene_depth.h")
        endif()
        if(SRC_NAME STREQUAL "ssao.frag.glsl")
            list(APPEND SHADER_DEPS "${CMAKE_CURRENT_SOURCE_DIR}/src/render/ssao_kernel.h")
        endif()
        if(SRC_NAME STREQUAL "world.frag.glsl" OR SRC_NAME STREQUAL "prop_depth.frag.glsl")
            list(APPEND SHADER_DEPS "${CMAKE_CURRENT_SOURCE_DIR}/shaders/prop_coverage.h")
        endif()
        if(OUT_NAME MATCHES "^(lit_)?surface([0-3])\\.frag\\.spv$")
            list(APPEND DEFINES "-DSURFACE_ID=${CMAKE_MATCH_2}" -O)
        elseif(OUT_NAME STREQUAL "prop.frag.spv" OR OUT_NAME STREQUAL "base_prop.frag.spv" OR OUT_NAME STREQUAL "prop_depth.frag.spv"
                OR OUT_NAME MATCHES "^(lit_)?(label|mirror)\\.frag\\.spv$"
                OR SRC_NAME MATCHES "^ssao(_blur)?\\.frag\\.glsl$")
            list(APPEND DEFINES -O)
        endif()
        if(DEFINES STREQUAL "")
            add_custom_command(
                OUTPUT "${OUT_PATH}"
                COMMAND "${GLSLC_EXECUTABLE}" "-fshader-stage=${STAGE}" "${SRC_PATH}" -o "${OUT_PATH}"
                DEPENDS ${SHADER_DEPS}
                COMMENT "Compiling shader ${SRC_NAME} -> ${OUT_NAME}"
                VERBATIM
            )
        else()
            add_custom_command(
                OUTPUT "${OUT_PATH}"
                COMMAND "${GLSLC_EXECUTABLE}" "-fshader-stage=${STAGE}" ${DEFINES} "${SRC_PATH}" -o "${OUT_PATH}"
                DEPENDS ${SHADER_DEPS}
                COMMENT "Compiling shader ${SRC_NAME} (${DEFINES}) -> ${OUT_NAME}"
                VERBATIM
            )
        endif()
        list(APPEND SHADER_NAMES "${OUT_NAME}")
        list(APPEND SHADER_OUTPUTS "${OUT_PATH}")
    endforeach()

    list(JOIN SHADER_NAMES "\n" SHADER_MANIFEST)
    file(WRITE "${CMAKE_BINARY_DIR}/forzero-shaders.txt" "${SHADER_MANIFEST}\n")
    add_custom_target(forzero_shaders DEPENDS ${SHADER_OUTPUTS})
    else()
        add_custom_target(forzero_shaders)
    endif()

    add_subdirectory(src/gpu)
    if(APPLE AND NOT IOS AND FORZERO_IOS_CONTENT AND FORZERO_FSR31_DIR)
        add_executable(forzero_metal_upload EXCLUDE_FROM_ALL src/gpu/example/dynamic.cpp)
        target_link_libraries(forzero_metal_upload PRIVATE forzero::gpu)
    endif()
    set(FORZERO_CLIENT_SOURCES
        src/render/gpu_renderer.cpp
        src/render/water_reflection.cpp
        src/platform/input_actions.cpp
        src/platform/memory_stats.cpp
        src/platform/document_transfer.cpp
        src/app/ride_setup.cpp
        src/app/ride_frame.cpp
        src/app/ride_models.cpp
        src/app/client_launch.cpp
        src/app/client_checks.cpp
        src/app/client_map_checks.cpp
        src/app/client_ride_checks.cpp
        src/app/scene_studio.cpp
        src/app/work_collection.cpp
        src/app/journey.cpp
        src/app/music_player.cpp
        src/platform/external_audio.cpp
        src/app/app_main.cpp
    )
    if(ANDROID)
        add_library(forzero_app SHARED ${FORZERO_CLIENT_SOURCES} src/platform/mobile_main.cpp)
        set_target_properties(forzero_app PROPERTIES OUTPUT_NAME "main")
        target_link_libraries(forzero_app PRIVATE android log)
    elseif(IOS)
        add_executable(forzero_app MACOSX_BUNDLE ${FORZERO_CLIENT_SOURCES} src/platform/mobile_main.cpp)
        include(platform/ios/Bundle.cmake)
    else()
        add_executable(forzero_app ${FORZERO_CLIENT_SOURCES})
        set_target_properties(forzero_app PROPERTIES OUTPUT_NAME "FORZERO 2")
    endif()
    target_compile_definitions(forzero_app PRIVATE FZ_VERSION="${FZ_VERSION}" FZ_BUILD=${FZ_BUILD})
    if(BUILD_TESTING AND Python3_Interpreter_FOUND)
        add_test(NAME client_launch COMMAND "${Python3_EXECUTABLE}" -X utf8
            "${CMAKE_CURRENT_SOURCE_DIR}/scripts/check_client_launch.py" "$<TARGET_FILE:forzero_app>")
        set_tests_properties(client_launch PROPERTIES WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
    endif()
    add_dependencies(forzero_app forzero_shaders)
    if(TARGET forzero_scenes)
        add_dependencies(forzero_app forzero_scenes forzero_transfers)
    endif()
    if(TARGET forzero_paints)
        add_dependencies(forzero_app forzero_paints)
    endif()
    target_link_libraries(forzero_app PRIVATE forzero_sim forzero::gpu forzero_audio)
    if(FORZERO_FSR31_DIR)
        target_link_libraries(forzero_app PRIVATE forzero::fsr31)
    endif()
    if(WIN32)
        option(FORZERO_WINDOWS_GUI "Build the portable client without a console window" OFF)
        # Console and GUI builds share the same Windows file identity.
        if(FORZERO_WINDOWS_GUI OR CMAKE_RC_COMPILER)
            enable_language(RC)
            configure_file(platform/windows/ride.rc "${CMAKE_CURRENT_BINARY_DIR}/ride.rc" @ONLY)
            target_sources(forzero_app PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/ride.rc")
            set_source_files_properties("${CMAKE_CURRENT_BINARY_DIR}/ride.rc" PROPERTIES
                INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR}/platform/windows"
                OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/platform/windows/ride.ico")
        endif()
        if(FORZERO_WINDOWS_GUI)
            set_target_properties(forzero_app PROPERTIES WIN32_EXECUTABLE TRUE)
            if(MSVC)
                target_link_options(forzero_app PRIVATE /ENTRY:mainCRTStartup)
            endif()
        endif()
        target_link_libraries(forzero_app PRIVATE psapi dxgi ole32)
    endif()
    if(MSVC)
        target_compile_options(forzero_app PRIVATE /W4 /permissive-)
    else()
        target_compile_options(forzero_app PRIVATE -Wall -Wextra -Wpedantic)
    endif()
else()
    if(FORZERO_REQUIRE_GAME OR ANDROID OR IOS)
        message(FATAL_ERROR "Client build requires SDL3 and the host glslc compiler")
    endif()
    message(STATUS "SDL3 or glslc not found; building headless targets (forzero_sim, forzero_replay) only")
endif()
