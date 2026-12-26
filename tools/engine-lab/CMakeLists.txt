cmake_minimum_required(VERSION 3.20)
project(forzero_engine_lab LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD_EXTENSIONS OFF)
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

# Production src/render/gltf_loader.cpp now natively uses third_party/cgltf/cgltf.h (cgltf v1.15).
# FZ_LAB_CGLTF is retained only as a compatibility option; production GLB code never falls back to legacy.
option(FZ_LAB_CGLTF "Compatibility option (production gltf_loader.cpp already uses locked cgltf v1.15)" OFF)
option(FZ_LAB_YYJSON "Enable yyjson candidate backend for ENGINE-03" OFF)
option(FZ_LAB_IMGUI "Enable Dear ImGui diagnostic panel for ENGINE-02" OFF)
set(FZ_LAB_VENDOR_DIR "" CACHE PATH "Offline cached upstream dependency directory")
set(FZ_LAB_LEGACY_GLTF_SRC "" CACHE FILEPATH "Optional path to external frozen legacy gltf_loader.cpp for offline reference baseline")

set(FORZERO_ROOT "${CMAKE_CURRENT_LIST_DIR}/../..")

function(fz_lab_resolve_dep var_name sub_glob required_rel)
    if(FZ_LAB_VENDOR_DIR STREQUAL "")
        message(FATAL_ERROR "FZ_LAB_VENDOR_DIR must be set when candidate backend for ${var_name} is ON")
    endif()
    file(GLOB _matches "${FZ_LAB_VENDOR_DIR}/${sub_glob}")
    set(_found "")
    foreach(_cand IN LISTS _matches)
        if(IS_DIRECTORY "${_cand}" AND EXISTS "${_cand}/${required_rel}")
            set(_found "${_cand}")
            break()
        endif()
    endforeach()
    if(_found STREQUAL "")
        message(FATAL_ERROR "Missing cached dependency under ${FZ_LAB_VENDOR_DIR}/${sub_glob} (expected ${required_rel})")
    endif()
    set(${var_name} "${_found}" PARENT_SCOPE)
endfunction()

# Shared runtime helpers used by lab verifiers (does NOT compile gltf_loader.cpp,
# preventing accidental relabeling of production cgltf as legacy).
add_library(fz_lab_runtime STATIC
    "${FORZERO_ROOT}/src/core/json.cpp"
    "${FORZERO_ROOT}/src/platform/memory_stats.cpp"
    src/camera_math_shim.cpp
    src/heap_tracker.cpp
)
target_include_directories(fz_lab_runtime PUBLIC "${FORZERO_ROOT}/src" "${CMAKE_CURRENT_SOURCE_DIR}/src")
if(WIN32)
    target_link_libraries(fz_lab_runtime PUBLIC psapi dxgi)
endif()
if(MSVC)
    target_compile_options(fz_lab_runtime PRIVATE /W4 /permissive-)
else()
    target_compile_options(fz_lab_runtime PRIVATE -Wall -Wextra -Wpedantic)
endif()

# Shared GLB sample generation, baseline I/O, SHA-256, and model comparator.
add_library(fz_lab_glb_common STATIC src/glb_backend.cpp)
target_link_libraries(fz_lab_glb_common PUBLIC fz_lab_runtime)
if(MSVC)
    target_compile_options(fz_lab_glb_common PRIVATE /W4 /permissive-)
else()
    target_compile_options(fz_lab_glb_common PRIVATE -Wall -Wextra -Wpedantic)
endif()

# Production GLB loader target (calls FORZERO's real src/render/gltf_loader.cpp).
add_library(fz_lab_prod_glb STATIC "${FORZERO_ROOT}/src/render/gltf_loader.cpp")
target_link_libraries(fz_lab_prod_glb PUBLIC fz_lab_runtime)
if(MSVC)
    target_compile_options(fz_lab_prod_glb PRIVATE /W4 /permissive-)
else()
    target_compile_options(fz_lab_prod_glb PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(FZ_LAB_CGLTF)
    message(STATUS "[engine-lab] FZ_LAB_CGLTF=ON (production src/render/gltf_loader.cpp natively uses third_party/cgltf/cgltf.h)")
else()
    message(STATUS "[engine-lab] Production GLB verifier directly links src/render/gltf_loader.cpp (no silent fallback)")
endif()

# Production GLB differential & benchmark verifier.
set(FZ_LEGACY_GLB_SHA256 "6cdcfafc41d1598adec74a802047cf57fcecd57daa7b6758d9b418936868ca61")
add_executable(forzero_lab_glb_diff src/glb_diff_main.cpp)
target_compile_definitions(forzero_lab_glb_diff PRIVATE FZ_LEGACY_GLB_SHA256="${FZ_LEGACY_GLB_SHA256}")
target_link_libraries(forzero_lab_glb_diff PRIVATE fz_lab_glb_common fz_lab_prod_glb)
if(MSVC)
    target_compile_options(forzero_lab_glb_diff PRIVATE /W4 /permissive-)
else()
    target_compile_options(forzero_lab_glb_diff PRIVATE -Wall -Wextra -Wpedantic)
endif()

# Optional offline legacy GLB baseline dumper (explicit external frozen source only).
if(NOT FZ_LAB_LEGACY_GLTF_SRC STREQUAL "")
    if(NOT EXISTS "${FZ_LAB_LEGACY_GLTF_SRC}")
        message(FATAL_ERROR "FZ_LAB_LEGACY_GLTF_SRC does not exist: ${FZ_LAB_LEGACY_GLTF_SRC}")
    endif()
    # Compile the exact bytes checked here, even if the external file changes later.
    set(legacy_snapshot "${CMAKE_CURRENT_BINARY_DIR}/frozen_glb_loader.cpp")
    configure_file("${FZ_LAB_LEGACY_GLTF_SRC}" "${legacy_snapshot}" COPYONLY)
    file(SHA256 "${legacy_snapshot}" legacy_hash)
    if(NOT legacy_hash STREQUAL FZ_LEGACY_GLB_SHA256)
        message(FATAL_ERROR "Unexpected frozen GLB loader SHA256: ${legacy_hash}")
    endif()
    message(STATUS "[engine-lab] Building offline legacy reference dumper from ${FZ_LAB_LEGACY_GLTF_SRC}")
    add_executable(forzero_lab_legacy_glb_ref
        src/glb_legacy_ref_main.cpp
        "${legacy_snapshot}"
    )
    target_compile_definitions(forzero_lab_legacy_glb_ref PRIVATE FZ_LEGACY_GLB_SHA256="${FZ_LEGACY_GLB_SHA256}")
    target_link_libraries(forzero_lab_legacy_glb_ref PRIVATE fz_lab_glb_common)
    if(MSVC)
        target_compile_options(forzero_lab_legacy_glb_ref PRIVATE /W4 /permissive-)
    else()
        target_compile_options(forzero_lab_legacy_glb_ref PRIVATE -Wall -Wextra -Wpedantic)
    endif()
else()
    message(STATUS "[engine-lab] FZ_LAB_LEGACY_GLTF_SRC not set (forzero_lab_legacy_glb_ref disabled)")
endif()

# Tier-1 pure C++ diagnostic log model (zero ImGui, zero SDL3 dependency).
add_library(fz_lab_diag_model STATIC src/physics_diag_model.cpp)
target_include_directories(fz_lab_diag_model PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
if(MSVC)
    target_compile_options(fz_lab_diag_model PRIVATE /W4 /permissive-)
else()
    target_compile_options(fz_lab_diag_model PRIVATE -Wall -Wextra -Wpedantic)
endif()

# ENGINE-03: JSON backend adapter + differential/benchmark verifier.
add_executable(forzero_lab_json_diff
    src/json_backend.cpp
    src/json_diff_main.cpp
)
target_link_libraries(forzero_lab_json_diff PRIVATE fz_lab_runtime)
if(MSVC)
    target_compile_options(forzero_lab_json_diff PRIVATE /W4 /permissive-)
else()
    target_compile_options(forzero_lab_json_diff PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(FZ_LAB_YYJSON)
    fz_lab_resolve_dep(YYJSON_DIR "yyjson/yyjson-*" "src/yyjson.c")
    message(STATUS "[engine-lab] FZ_LAB_YYJSON=ON -> ${YYJSON_DIR}")
    add_library(fz_lab_yyjson_vendor STATIC "${YYJSON_DIR}/src/yyjson.c")
    target_include_directories(fz_lab_yyjson_vendor SYSTEM PUBLIC "${YYJSON_DIR}/src")
    target_compile_definitions(fz_lab_yyjson_vendor PRIVATE YYJSON_DISABLE_WRITER=1)
    target_link_libraries(forzero_lab_json_diff PRIVATE fz_lab_yyjson_vendor)
    target_compile_definitions(forzero_lab_json_diff PRIVATE FZ_LAB_YYJSON=1)
else()
    message(STATUS "[engine-lab] FZ_LAB_YYJSON=OFF (legacy JSON backend only)")
endif()

# ENGINE-02: headless log model unit check (always built, no SDL3 or ImGui required).
add_executable(forzero_lab_diag_test src/diag_model_test.cpp)
target_link_libraries(forzero_lab_diag_test PRIVATE fz_lab_diag_model)
if(MSVC)
    target_compile_options(forzero_lab_diag_test PRIVATE /W4 /permissive-)
else()
    target_compile_options(forzero_lab_diag_test PRIVATE -Wall -Wextra -Wpedantic)
endif()

# ENGINE-02: interactive Windows SDL3 + SDL_GPU Dear ImGui panel (built only when FZ_LAB_IMGUI=ON).
if(FZ_LAB_IMGUI)
    fz_lab_resolve_dep(IMGUI_DIR "imgui/imgui-*" "backends/imgui_impl_sdlgpu3.cpp")
    find_package(SDL3 REQUIRED)
    message(STATUS "[engine-lab] FZ_LAB_IMGUI=ON -> ${IMGUI_DIR} (SDL3 ${SDL3_VERSION})")

    add_library(fz_lab_imgui_vendor STATIC
        "${IMGUI_DIR}/imgui.cpp"
        "${IMGUI_DIR}/imgui_draw.cpp"
        "${IMGUI_DIR}/imgui_tables.cpp"
        "${IMGUI_DIR}/imgui_widgets.cpp"
        "${IMGUI_DIR}/backends/imgui_impl_sdl3.cpp"
        "${IMGUI_DIR}/backends/imgui_impl_sdlgpu3.cpp"
    )
    target_include_directories(fz_lab_imgui_vendor SYSTEM PUBLIC "${IMGUI_DIR}" "${IMGUI_DIR}/backends")
    target_link_libraries(fz_lab_imgui_vendor PUBLIC SDL3::SDL3)

    add_executable(forzero_lab_diag_panel src/diag_panel_main.cpp)
    target_link_libraries(forzero_lab_diag_panel PRIVATE fz_lab_diag_model fz_lab_imgui_vendor SDL3::SDL3)
    target_include_directories(forzero_lab_diag_panel PRIVATE "${FORZERO_ROOT}/src")
    target_compile_definitions(forzero_lab_diag_panel PRIVATE FZ_LAB_IMGUI=1)
    if(MSVC)
        target_compile_options(forzero_lab_diag_panel PRIVATE /W4 /permissive-)
    else()
        target_compile_options(forzero_lab_diag_panel PRIVATE -Wall -Wextra -Wpedantic)
    endif()
else()
    message(STATUS "[engine-lab] FZ_LAB_IMGUI=OFF (diagnostic panel target disabled)")
endif()
