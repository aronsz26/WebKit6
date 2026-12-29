function(websix_add_graphics_probe)
    get_filename_component(websix_root "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/.." ABSOLUTE)
    add_executable(websix-skia "${websix_root}/tools/websix_skia_probe.cpp")
    target_include_directories(websix-skia SYSTEM PRIVATE
        "${Skia_FRAMEWORK_HEADERS_DIR}/top" "${Skia_FRAMEWORK_HEADERS_DIR}/mod")
    target_link_libraries(websix-skia PRIVATE Skia::Skia)
    # link every raster object so unused platform imports cannot hide in the archive
    if (APPLE)
        target_link_options(websix-skia PRIVATE "LINKER:-force_load,$<TARGET_FILE:Skia>")
    else ()
        target_link_options(websix-skia PRIVATE "LINKER:--no-gc-sections,--whole-archive,$<TARGET_FILE:Skia>,--no-whole-archive")
    endif ()
    target_compile_options(websix-skia PRIVATE -Wall -Wextra -Werror)

    if (CMAKE_SYSTEM_NAME STREQUAL "Linux")
        add_executable(websix-memory
            "${websix_root}/tests/test_webcore_memory.cpp"
            "${WEBSIX_WEBCORE_ROOT}/SharedMemoryLinux.cpp"
            "${WEBCORE_DIR}/platform/SharedMemory.cpp"
            "${WEBCORE_DIR}/platform/SharedBuffer.cpp"
            "${WEBCORE_DIR}/platform/skia/SharedBufferSkia.cpp")
        target_include_directories(websix-memory PRIVATE
            "${CMAKE_BINARY_DIR}"
            "${WEBCORE_DIR}" "${WEBCORE_DIR}/platform"
            "${WEBCORE_DIR}/platform/graphics" "${WEBCORE_DIR}/platform/graphics/skia"
            "${WEBCORE_DIR}/platform/network" "${WEBCORE_DIR}/platform/network/curl"
            "${JavaScriptCore_FRAMEWORK_HEADERS_DIR}" "${JavaScriptCore_PRIVATE_FRAMEWORK_HEADERS_DIR}"
            "${WebCore_PRIVATE_FRAMEWORK_HEADERS_DIR}"
            "${Skia_FRAMEWORK_HEADERS_DIR}/top" "${Skia_FRAMEWORK_HEADERS_DIR}/mod")
        add_dependencies(websix-memory WebCore_CopyPrivateHeaders
            JavaScriptCore_CopyHeaders JavaScriptCore_CopyPrivateHeaders)
        # WebKit aliases omit object-library code, use the framework link helper
        set(websix-memory_FRAMEWORKS PAL WTF bmalloc)
        _WEBKIT_TARGET_LINK_FRAMEWORK(websix-memory)
        target_link_libraries(websix-memory PRIVATE ${websix-memory_PRIVATE_LIBRARIES} Skia::Skia)
        # shared-memory tests retain only the exercised shared-buffer paths
        target_link_options(websix-memory PRIVATE "LINKER:--gc-sections")
        target_compile_options(websix-memory PRIVATE -Wall -Wextra -Werror)

        add_executable(websix-raster
            "${websix_root}/tests/test_webcore_raster.cpp"
            "${WEBCORE_DIR}/platform/graphics/DestinationColorSpace.cpp"
            "${WEBCORE_DIR}/platform/graphics/skia/ColorSkia.cpp"
            "${WEBCORE_DIR}/platform/graphics/skia/ColorSpaceSkia.cpp"
            "${WEBCORE_DIR}/platform/graphics/skia/SkiaUtilities.cpp")
        get_target_property(websix_raster_includes websix-memory INCLUDE_DIRECTORIES)
        target_include_directories(websix-raster PRIVATE ${websix_raster_includes})
        add_dependencies(websix-raster WebCore_CopyPrivateHeaders
            JavaScriptCore_CopyHeaders JavaScriptCore_CopyPrivateHeaders)
        set(websix-raster_FRAMEWORKS PAL WTF bmalloc)
        _WEBKIT_TARGET_LINK_FRAMEWORK(websix-raster)
        target_link_libraries(websix-raster PRIVATE ${websix-raster_PRIVATE_LIBRARIES} Skia::Skia Threads::Threads)
        target_compile_options(websix-raster PRIVATE -Wall -Wextra -Werror)
        target_link_options(websix-raster PRIVATE "LINKER:--gc-sections")

        add_library(websix-raster-platform OBJECT
            "${WEBCORE_DIR}/platform/graphics/ImageBuffer.cpp"
            "${WEBCORE_DIR}/platform/graphics/skia/GraphicsContextSkia.cpp"
            "${WEBCORE_DIR}/platform/graphics/skia/ImageBufferSkiaSurfaceBackend.cpp"
            "${WEBCORE_DIR}/platform/graphics/skia/ImageBufferSkiaUnacceleratedBackend.cpp"
            "${WEBCORE_DIR}/platform/graphics/skia/ImageUtilitiesSkia.cpp"
            "${WEBCORE_DIR}/platform/graphics/skia/PatternSkia.cpp")
        add_library(websix-raster-images OBJECT
            "${WEBCORE_DIR}/platform/graphics/NativeImage.cpp"
            "${WEBCORE_DIR}/platform/graphics/skia/NativeImageSkia.cpp")
        get_target_property(websix_platform_includes WebCore INCLUDE_DIRECTORIES)
        get_target_property(websix_platform_defines WebCore COMPILE_DEFINITIONS)
        foreach (websix_target IN ITEMS websix-raster-platform websix-raster-images)
            target_include_directories(${websix_target} PRIVATE ${websix_raster_includes} ${websix_platform_includes})
            if (websix_platform_defines)
                target_compile_definitions(${websix_target} PRIVATE ${websix_platform_defines})
            endif ()
            add_dependencies(${websix_target} WebCore_CopyPrivateHeaders
                JavaScriptCore_CopyHeaders JavaScriptCore_CopyPrivateHeaders)
            target_link_libraries(${websix_target} PRIVATE WebKit::WTF WebKit::PAL Skia::Skia HarfBuzz::HarfBuzz)
        endforeach ()
        target_sources(websix-raster PRIVATE $<TARGET_OBJECTS:websix-raster-images>)

        add_executable(websix-fonts
            "${websix_root}/tests/test_webcore_fonts.cpp"
            "${WEBSIX_WEBCORE_ROOT}/FontManagerWebSix.cpp"
            "${WEBSIX_WEBCORE_ROOT}/FontCacheWebSix.cpp")
        target_include_directories(websix-fonts PRIVATE ${websix_raster_includes} "${WEBSIX_WEBCORE_ROOT}")
        add_dependencies(websix-fonts WebCore_CopyPrivateHeaders)
        set(websix-fonts_FRAMEWORKS PAL WTF bmalloc)
        _WEBKIT_TARGET_LINK_FRAMEWORK(websix-fonts)
        target_link_libraries(websix-fonts PRIVATE ${websix-fonts_PRIVATE_LIBRARIES} Skia::Skia Threads::Threads ICU::uc ICU::data)
        target_compile_options(websix-fonts PRIVATE -Wall -Wextra -Werror)
        add_library(websix-font-platform OBJECT "${WEBCORE_DIR}/platform/graphics/skia/FontCacheSkia.cpp")
        target_include_directories(websix-font-platform PRIVATE ${websix_raster_includes} ${websix_platform_includes} "${WEBSIX_WEBCORE_ROOT}")
        if (websix_platform_defines)
            target_compile_definitions(websix-font-platform PRIVATE ${websix_platform_defines})
        endif ()
        add_dependencies(websix-font-platform WebCore_CopyPrivateHeaders)
        target_link_libraries(websix-font-platform PRIVATE WebKit::WTF WebKit::PAL Skia::Skia HarfBuzz::HarfBuzz)

        set(websix_test_api "${CMAKE_SOURCE_DIR}/Tools/TestWebKitAPI/Tests/WebCore")
        configure_file("${WEBCORE_DIR}/testing/TestPage.h"
            "${CMAKE_BINARY_DIR}/websix-test-headers/WebCoreTestSupport/TestPage.h" COPYONLY)
        add_executable(websix-page
            "${websix_root}/tests/test_webcore_page.cpp"
            "${websix_root}/tests/test_webcore_services.cpp"
            "${websix_root}/tests/websix_test_page.cpp"
            "${websix_test_api}/TestPlatformStrategies.cpp"
            "${websix_root}/core/websix_log.c")
        target_include_directories(websix-page PRIVATE ${websix_raster_includes} ${websix_platform_includes}
            "${WEBSIX_WEBCORE_ROOT}" "${websix_test_api}" "${CMAKE_BINARY_DIR}/websix-test-headers")
        set(websix-page_FRAMEWORKS WebCore JavaScriptCore PAL WTF bmalloc)
        _WEBKIT_TARGET_LINK_FRAMEWORK(websix-page)
        target_link_libraries(websix-page PRIVATE ${websix-page_PRIVATE_LIBRARIES})
        get_filename_component(websix_host_deps "${WEBSIX_ICU_ROOT}/.." ABSOLUTE)
        # host HarfBuzz uses the isolated WebSix C++ namespace behind its C API
        set_property(TARGET HarfBuzz::HarfBuzz APPEND PROPERTY INTERFACE_LINK_LIBRARIES
            "${websix_host_deps}/runtime/lib/libc++.a" "${websix_host_deps}/runtime/lib/libc++abi.a")
        target_link_options(websix-page PRIVATE "LINKER:--gc-sections")

        add_executable(websix-page-adapter-sanitize EXCLUDE_FROM_ALL
            "${websix_root}/tests/test_webcore_page.cpp"
            "${websix_root}/tests/test_webcore_services.cpp"
            "${websix_root}/tests/websix_test_page.cpp"
            "${websix_test_api}/TestPlatformStrategies.cpp"
            "${WEBSIX_WEBCORE_ROOT}/MIMETypeRegistryWebSix.cpp"
            "${WEBSIX_WEBCORE_ROOT}/PlatformScreenWebSix.cpp"
            "${WEBSIX_WEBCORE_ROOT}/SystemFontDatabaseWebSix.cpp"
            "${WEBSIX_WEBCORE_ROOT}/GraphicsLayerWebSix.cpp"
            "${WEBSIX_WEBCORE_ROOT}/PasteboardWebSix.cpp"
            "${WEBSIX_WEBCORE_ROOT}/EditorWebSix.cpp"
            "${WEBSIX_WEBCORE_ROOT}/WebContentReaderWebSix.cpp"
            "${WEBSIX_WEBCORE_ROOT}/KillRingWebSix.cpp"
            "${WEBSIX_WEBCORE_ROOT}/SoundWebSix.cpp")
        get_target_property(websix_page_includes websix-page INCLUDE_DIRECTORIES)
        target_include_directories(websix-page-adapter-sanitize PRIVATE ${websix_page_includes})
        set(websix-page-adapter-sanitize_FRAMEWORKS WebCore JavaScriptCore PAL WTF bmalloc)
        _WEBKIT_TARGET_LINK_FRAMEWORK(websix-page-adapter-sanitize)
        target_link_libraries(websix-page-adapter-sanitize PRIVATE ${websix-page-adapter-sanitize_PRIVATE_LIBRARIES})
        target_compile_options(websix-page-adapter-sanitize PRIVATE
            -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined)
        target_link_options(websix-page-adapter-sanitize PRIVATE
            -fsanitize=address,undefined "LINKER:--gc-sections")

        add_executable(websix-platform "${websix_root}/tests/test_webcore_platform.cpp")
        target_include_directories(websix-platform PRIVATE ${websix_raster_includes} ${websix_platform_includes})
        add_dependencies(websix-platform WebCore)
        set(websix-platform_FRAMEWORKS PAL WTF bmalloc)
        _WEBKIT_TARGET_LINK_FRAMEWORK(websix-platform)
        # this portable probe retains locale code from the main archive, without a DOM page
        target_link_libraries(websix-platform PRIVATE "$<TARGET_FILE:WebCore>"
            ${websix-platform_PRIVATE_LIBRARIES} "$<TARGET_PROPERTY:WebCore,LINK_LIBRARIES>")
        target_link_options(websix-platform PRIVATE "LINKER:--gc-sections")
    endif ()
endfunction()

cmake_language(DEFER CALL websix_add_graphics_probe)

include("${CMAKE_CURRENT_LIST_DIR}/Core.cmake")
