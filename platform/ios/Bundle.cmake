# The host may be a Mac without Vulkan tools. Use the preconverted Metal kit.
enable_language(OBJC)
set_source_files_properties("${CMAKE_CURRENT_LIST_DIR}/Challenge.m" PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
target_sources(forzero_app PRIVATE "${CMAKE_CURRENT_LIST_DIR}/Challenge.m")
target_link_libraries(forzero_app PRIVATE "-framework UIKit" "-framework UniformTypeIdentifiers" "-framework AVFoundation")
if(NOT EXISTS "${FORZERO_IOS_CONTENT}/index.txt")
    message(FATAL_ERROR "Generate the bundle content on a host with scripts/ios_kit.py")
endif()
file(STRINGS "${FORZERO_IOS_CONTENT}/index.txt" files)
foreach(relative IN LISTS files)
    get_filename_component(parent "${relative}" DIRECTORY)
    set(resource "${FORZERO_IOS_CONTENT}/${relative}")
    set_source_files_properties("${resource}" PROPERTIES MACOSX_PACKAGE_LOCATION "Resources/content/${parent}" XCODE_EXPLICIT_FILE_TYPE "file")
    target_sources(forzero_app PRIVATE "${resource}")
endforeach()
set(icon_catalog "${CMAKE_CURRENT_LIST_DIR}/Icons.xcassets")
set_source_files_properties("${icon_catalog}" PROPERTIES MACOSX_PACKAGE_LOCATION "Resources"
    XCODE_EXPLICIT_FILE_TYPE "folder.assetcatalog")
target_sources(forzero_app PRIVATE "${icon_catalog}")
set(FORZERO_BUNDLE_ID "org.forzero.ride" CACHE STRING "Development bundle id")
set_target_properties(forzero_app PROPERTIES
    OUTPUT_NAME "FORZERO 2"
    MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_LIST_DIR}/Info.plist.in"
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "${FORZERO_BUNDLE_ID}"
    XCODE_ATTRIBUTE_ASSETCATALOG_COMPILER_APPICON_NAME "AppIcon"
    XCODE_ATTRIBUTE_TARGETED_DEVICE_FAMILY "1,2"
    XCODE_ATTRIBUTE_CODE_SIGN_STYLE "Automatic"
    XCODE_ATTRIBUTE_ENABLE_BITCODE "NO")
