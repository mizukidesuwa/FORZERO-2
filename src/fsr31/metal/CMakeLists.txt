cmake_minimum_required(VERSION 3.20)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(forzero_fsr31_metal LANGUAGES CXX OBJCXX)
    include(CTest)
endif()

set(sdk "${FORZERO_FSR31_DIR}/sdk")
set(upscaler "${sdk}/src/components/fsr3upscaler")
set(flow "${sdk}/src/components/opticalflow")
set(interpolation "${sdk}/src/components/frameinterpolation")
set(shared "${sdk}/src/shared")
add_library(forzero_fsr31_metal STATIC
    ffx31_metal.mm
    "${upscaler}/ffx_fsr3upscaler.cpp"
    "${flow}/ffx_opticalflow.cpp"
    "${interpolation}/ffx_frameinterpolation.cpp"
    "${shared}/ffx_assert.cpp"
    "${shared}/ffx_object_management.cpp"
    "${shared}/ffx_breadcrumbs_list.cpp"
    "${shared}/ffx_message.cpp")
target_compile_features(forzero_fsr31_metal PRIVATE cxx_std_20)
set_target_properties(forzero_fsr31_metal PROPERTIES OBJCXX_STANDARD 20 OBJCXX_STANDARD_REQUIRED YES)
target_include_directories(forzero_fsr31_metal PRIVATE "${FORZERO_FSR31_DIR}/metal"
    "${sdk}/include" "${shared}" "${upscaler}" "${flow}" "${interpolation}" "${sdk}/src/backends/shared")
target_compile_options(forzero_fsr31_metal PRIVATE
    "SHELL:-include \"${FORZERO_FSR31_DIR}/compat.h\""
    "$<$<COMPILE_LANGUAGE:OBJCXX>:-fobjc-arc>")
target_link_libraries(forzero_fsr31_metal PUBLIC "-framework Metal" "-framework Foundation")

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR AND BUILD_TESTING)
    # The game builds this library as a subdirectory without the sampling hook.
    target_compile_definitions(forzero_fsr31_metal PRIVATE FORZERO_METAL_READBACK)
    add_executable(metal_readback example.mm)
    set_target_properties(metal_readback PROPERTIES OBJCXX_STANDARD 20 OBJCXX_STANDARD_REQUIRED YES)
    target_compile_options(metal_readback PRIVATE -fobjc-arc)
    target_link_libraries(metal_readback PRIVATE forzero_fsr31_metal)
    add_test(NAME metal_readback COMMAND metal_readback)
endif()
