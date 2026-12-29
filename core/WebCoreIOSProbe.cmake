# cmake includes this after every project() call, mimalloc has one of its own
if (NOT PROJECT_NAME STREQUAL "WebKit")
    return()
endif ()
include("${CMAKE_CURRENT_LIST_DIR}/Probe.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/WebCoreProbe.cmake")

function(websix_add_ios_page)
    get_filename_component(websix_root "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/.." ABSOLUTE)
    target_link_libraries(Skia PUBLIC "-framework CoreFoundation")
    # upstream adds an objc++ prefix stub to every apple clang target and the ios 5 sdk cannot build wtf as
    # objc++ (no CFAutorelease, no String(NSString *) without USE(FOUNDATION)), these targets have no objc++
    # sources
    foreach (websix_target IN ITEMS WebCore WebCoreDOMAndRendering PAL)
        get_target_property(websix_sources ${websix_target} SOURCES)
        list(FILTER websix_sources EXCLUDE REGEX "_pch_obj\\.mm$")
        set_property(TARGET ${websix_target} PROPERTY SOURCES "${websix_sources}")
    endforeach ()
    # prefix-header subtargets must be inside the distributable static archive
    get_target_property(websix_links WebCore INTERFACE_LINK_LIBRARIES)
    foreach (websix_link IN LISTS websix_links)
        if (websix_link MATCHES "TARGET_OBJECTS:([^>]+)>")
            target_sources(WebCore PRIVATE "${websix_link}")
        endif ()
    endforeach ()
    list(FILTER websix_links EXCLUDE REGEX "TARGET_OBJECTS:")
    set_property(TARGET WebCore PROPERTY INTERFACE_LINK_LIBRARIES "${websix_links}")
    target_link_libraries(WebCore PUBLIC "-framework CFNetwork")
    if (CMAKE_OSX_ARCHITECTURES STREQUAL "arm64")
        # ios 8 libSystem exports the complex multiply helper only on armv7
        target_sources(WebCore PRIVATE "${WEBSIX_LLVM_SRC}/compiler-rt/lib/builtins/muldc3.c")
    endif ()
    set(websix_test_api "${CMAKE_SOURCE_DIR}/Tools/TestWebKitAPI/Tests/WebCore")
    configure_file("${WEBCORE_DIR}/testing/TestPage.h"
        "${CMAKE_BINARY_DIR}/websix-test-headers/WebCoreTestSupport/TestPage.h" COPYONLY)
    add_executable(websix-page
        "${websix_root}/tests/test_webcore_page.cpp"
        "${websix_root}/tests/test_webcore_services.cpp"
        "${websix_root}/tests/websix_test_page.cpp"
        "${websix_test_api}/TestPlatformStrategies.cpp"
        "${websix_root}/core/websix_log.c"
        "${websix_root}/core/websix_divdc3.c")
    get_target_property(websix_includes WebCore INCLUDE_DIRECTORIES)
    target_include_directories(websix-page PRIVATE ${websix_includes}
        "${CMAKE_BINARY_DIR}" "${JavaScriptCore_FRAMEWORK_HEADERS_DIR}"
        "${JavaScriptCore_PRIVATE_FRAMEWORK_HEADERS_DIR}" "${WebCore_PRIVATE_FRAMEWORK_HEADERS_DIR}"
        "${Skia_FRAMEWORK_HEADERS_DIR}/top" "${Skia_FRAMEWORK_HEADERS_DIR}/mod"
        "${WEBSIX_WEBCORE_ROOT}" "${websix_test_api}" "${CMAKE_BINARY_DIR}/websix-test-headers")
    set(websix-page_FRAMEWORKS WebCore JavaScriptCore PAL WTF bmalloc)
    _WEBKIT_TARGET_LINK_FRAMEWORK(websix-page)
    target_link_libraries(websix-page PRIVATE ${websix-page_PRIVATE_LIBRARIES})
    if (ENABLE_WEB_AUDIO)
        # AudioDecodeDarwin.cpp reads files with ExtAudioFile and AudioOutputDarwin.cpp plays through an AudioQueue, both in WebCore
        target_link_libraries(websix-page PRIVATE "-framework AudioToolbox")
    endif ()
    target_link_options(websix-page PRIVATE "LINKER:-dead_strip")
endfunction()

cmake_language(DEFER CALL websix_add_ios_page)

# code that pages seldom run is built for size, the engine keeps -O3 where a page spends its time. the unified bundles are named after their
# directory (UnifiedSource-inspector-3.cpp), so a directory is cold or hot as a whole and a bundle never mixes the two. the flag comes after -O3
# in the command line and wins. clang refuses a precompiled header made at another optimization level, so these bundles skip the prefix header
function(websix_size_optimize_cold_bundles)
    # the bundles of webcore sit in several targets, it is split by directory. javascriptcore keeps -O3: its patched jit headers lean on the prefix
    # header (InlineCacheCompiler.h names CCallHelpers without including it), which a bundle without it does not have
    set(websix_cold "Modules|inspector|accessibility|automation|plugins|history|bridge|crypto|contentextensions|fileapi|worklets|xml|mathml")
    set(websix_cold_total 0)
    foreach (websix_target IN ITEMS WebCore WebCoreDOMAndRendering WebCoreStyle WebCoreInspector WebCoreJSBindings)
        if (NOT TARGET ${websix_target})
            continue ()
        endif ()
        get_target_property(websix_sources ${websix_target} SOURCES)
        list(FILTER websix_sources INCLUDE REGEX "unified-sources/UnifiedSource-(${websix_cold})-[0-9]+\\.cpp$")
        list(LENGTH websix_sources websix_count)
        if (websix_count)
            set_source_files_properties(${websix_sources} TARGET_DIRECTORY ${websix_target} PROPERTIES COMPILE_OPTIONS "-Os" SKIP_PRECOMPILE_HEADERS ON)
            math(EXPR websix_cold_total "${websix_cold_total} + ${websix_count}")
        endif ()
    endforeach ()
    message(STATUS "webkit6: ${websix_cold_total} cold bundles are built for size")
endfunction()

cmake_language(DEFER CALL websix_size_optimize_cold_bundles)
