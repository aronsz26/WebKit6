function(websix_add_core)
    get_filename_component(websix_root "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/.." ABSOLUTE)
    add_library(WebSixCore STATIC
        "${websix_root}/core/core/websix_core.cpp"
        "${websix_root}/core/core/WebSixCoreThread.cpp"
        "${websix_root}/core/core/WebSixRaster.cpp"
        "${websix_root}/core/core/WebSixSurfacePool.cpp"
        "${websix_root}/core/core/websix_scene_animation.c"
        "${websix_root}/core/core/WebSixPageClient.cpp"
        "${websix_root}/core/core/WebSixGamepad.cpp"
        "${websix_root}/core/core/WebSixLoaderStrategy.cpp"
        "${websix_root}/core/core/WebSixHttpCache.cpp"
        "${websix_root}/core/core/WebSixCookies.cpp"
        "${websix_root}/core/core/WebSixStorage.cpp"
        "${websix_root}/core/core/WebSixMedia.cpp"
        "${websix_root}/core/core/WebSixMediaSource.cpp"
        "${websix_root}/core/core/WebSixWebSocketChannel.cpp"
        "${websix_root}/core/core/WebSixDownloads.cpp"
        "${websix_root}/core/core/WebSixIDB.cpp"
        "${websix_root}/core/core/WebSixCacheStorage.cpp"
        "${websix_root}/core/core/WebSixControls.cpp"
        "${websix_root}/core/core/WebSixGeolocation.cpp"
        "${websix_root}/core/core/WebSixNotifications.cpp"
        "${websix_root}/core/core/WebSixSites.cpp"
        "${websix_root}/core/core/WebSixAdblock.cpp"
        "${websix_root}/core/core/WebSixScriptLimits.cpp"
        "${websix_root}/core/core/WebSixTranslate.cpp"
        "${websix_root}/core/core/WebSixPageTools.cpp"
        "${websix_root}/core/core/WebSixUserscripts.cpp"
        "${websix_root}/core/websix_font_unpack.c"
        "${websix_root}/core/websix_types.c"
        "${websix_root}/core/websix_navigation.c"
       
        "${websix_root}/core/websix_address.c"
        "${websix_root}/core/websix_useragent.c"
        "${websix_root}/core/websix_userscript.c"
        "${websix_root}/core/websix_userscripts.c"
        "${websix_root}/core/websix_pagesave.c"
        "${websix_root}/core/websix_dns.c"
        "${websix_root}/core/websix_signin.c"
        "${websix_root}/core/websix_icon_environment.c"
        "${websix_root}/core/websix_accent.c"
        "${websix_root}/core/websix_playlist.c"
        "${websix_root}/core/websix_icons.c"
        "${websix_root}/core/websix_mp4.c"
        "${websix_root}/core/websix_ts.c"
        "${websix_root}/core/websix_hls.c"
        "${websix_root}/core/websix_log.c"
        "${websix_root}/core/websix_stream_proxy.c"
        "${websix_root}/core/websix_blocklist.c"
        "${websix_root}/core/websix_filter.c"
        "${websix_root}/core/websix_sitegrants.c"
        "${websix_root}/core/websix_budget.c"
        "${websix_root}/core/websix_httpcache.c"
        "${websix_root}/core/websix_keys.c"
        "${websix_root}/core/websix_motion.c"
        "${websix_root}/core/websix_zoom.c" "${websix_root}/core/websix_debug.c" "${websix_root}/core/websix_translate.c" "${websix_root}/core/websix_transfer.c" "${websix_root}/core/websix_color.c" "${websix_root}/core/websix_render_plan.c" "${websix_root}/core/websix_signin.c")
    set_source_files_properties("${websix_root}/core/websix_font_unpack.c" PROPERTIES INCLUDE_DIRECTORIES "${FREETYPE_INCLUDE_DIR_ft2build}")
    if (CMAKE_SYSTEM_NAME STREQUAL "iOS")
        target_include_directories(WebSixCore PRIVATE "${websix_root}/core/darwin")
        target_compile_definitions(WebSixCore PRIVATE $<$<COMPILE_LANGUAGE:C>:WEBSIX_DARWIN=1>)
    endif ()
    if (CMAKE_SYSTEM_NAME STREQUAL "iOS" AND CMAKE_OSX_ARCHITECTURES STREQUAL "arm64")
        target_sources(WebSixCore PRIVATE "${websix_root}/core/core/WebSixMetal.mm")
        target_include_directories(WebSixCore PRIVATE "${CMAKE_SOURCE_DIR}/Source/ThirdParty/skia")
        set_source_files_properties("${websix_root}/core/core/WebSixMetal.mm" PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
        target_link_libraries(WebSixCore PUBLIC "-weak_framework Metal" "-weak_framework IOSurface")
    endif ()
    # glibc 2.43 declares memchr and strchr with _Generic, which -pedantic reports in C99 mode on the host
    set_source_files_properties("${websix_root}/core/websix_types.c" "${websix_root}/core/websix_navigation.c"
        "${websix_root}/core/websix_address.c" "${websix_root}/core/websix_useragent.c" "${websix_root}/core/websix_userscript.c" "${websix_root}/core/websix_userscripts.c" "${websix_root}/core/websix_pagesave.c" "${websix_root}/core/websix_dns.c" "${websix_root}/core/websix_accent.c" "${websix_root}/core/websix_playlist.c" "${websix_root}/core/websix_icons.c" "${websix_root}/core/websix_mp4.c" "${websix_root}/core/websix_ts.c" "${websix_root}/core/websix_hls.c" "${websix_root}/core/websix_log.c" "${websix_root}/core/websix_stream_proxy.c" "${websix_root}/core/websix_blocklist.c" "${websix_root}/core/websix_filter.c" "${websix_root}/core/websix_sitegrants.c" "${websix_root}/core/websix_budget.c" "${websix_root}/core/websix_httpcache.c" "${websix_root}/core/websix_keys.c" "${websix_root}/core/websix_motion.c" "${websix_root}/core/websix_zoom.c" "${websix_root}/core/websix_debug.c" "${websix_root}/core/websix_translate.c" "${websix_root}/core/websix_transfer.c" "${websix_root}/core/websix_color.c" "${websix_root}/core/websix_render_plan.c" "${websix_root}/core/websix_signin.c" "${websix_root}/core/websix_icon_environment.c" PROPERTIES COMPILE_OPTIONS "-std=c99;-Wall;-Wextra;-Werror;-pedantic;-Wno-c11-extensions")
    if (NOT ENABLE_WEBASSEMBLY)
        # JavaScriptCore has no WebAssembly on armv7 (nor in the host trees), core/wasm answers for it and
        # core/core/websix_wasm_api.js is the page api. the arm64 slice built with WEBSIX_WASM=ON keeps the
        # one of JavaScriptCore
        target_sources(WebSixCore PRIVATE
            "${websix_root}/core/core/WebSixWasm.cpp"
            "${websix_root}/core/wasm/websix_wasm_module.c"
            "${websix_root}/core/wasm/websix_wasm_run.c")
        set_source_files_properties("${websix_root}/core/wasm/websix_wasm_module.c" "${websix_root}/core/wasm/websix_wasm_run.c"
            PROPERTIES COMPILE_OPTIONS "-std=c99;-Wall;-Wextra;-Werror;-pedantic;-Wno-c11-extensions")
        file(READ "${websix_root}/core/core/websix_wasm_api.js" websix_wasm_api_js)
        file(WRITE "${CMAKE_BINARY_DIR}/websix_wasm_api_script.inc" "R\"W6JS(${websix_wasm_api_js})W6JS\"")
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${websix_root}/core/core/websix_wasm_api.js")
        set(websix_wasm_engine ON)
    endif ()
    # the translation library is a javascript file, read at configure time into a raw string literal that WebSixTranslate.cpp includes
    file(READ "${websix_root}/core/core/websix_translate.js" websix_translate_js)
    file(WRITE "${CMAKE_BINARY_DIR}/websix_translate_script.inc" "R\"W6JS(${websix_translate_js})W6JS\"")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${websix_root}/core/core/websix_translate.js")
    # reader mode and saving a page: Readability (Apache 2.0, core/core/websix_readability.js) and the two scripts that use it, the same way.
    # and the small player for pages that bring a large one, core/core/websix_bitmovin.js
    foreach (websix_tool_script readability reader snapshot gamepad bitmovin)
        file(READ "${websix_root}/core/core/websix_${websix_tool_script}.js" websix_tool_js)
        file(WRITE "${CMAKE_BINARY_DIR}/websix_${websix_tool_script}_script.inc" "R\"W6JS(${websix_tool_js})W6JS\"")
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${websix_root}/core/core/websix_${websix_tool_script}.js")
    endforeach ()
    get_target_property(websix_includes WebCore INCLUDE_DIRECTORIES)
    target_include_directories(WebSixCore PRIVATE ${websix_includes}
        "${CMAKE_BINARY_DIR}" "${WEBSIX_WEBCORE_ROOT}"
        "${JavaScriptCore_FRAMEWORK_HEADERS_DIR}" "${JavaScriptCore_PRIVATE_FRAMEWORK_HEADERS_DIR}"
        "${WebCore_PRIVATE_FRAMEWORK_HEADERS_DIR}"
        "${Skia_FRAMEWORK_HEADERS_DIR}/top" "${Skia_FRAMEWORK_HEADERS_DIR}/mod")
    target_include_directories(WebSixCore PUBLIC "${websix_root}/core/core" "${websix_root}/core")
    if (websix_wasm_engine)
        target_include_directories(WebSixCore PRIVATE "${websix_root}/core/wasm")
        target_compile_definitions(WebSixCore PRIVATE WEBSIX_WASM_ENGINE=1)
    endif ()
    target_link_libraries(WebSixCore PUBLIC SQLite3::SQLite3)
    set(WebSixCore_FRAMEWORKS WebCore JavaScriptCore PAL WTF bmalloc)
    _WEBKIT_TARGET_LINK_FRAMEWORK(WebSixCore)
    target_link_libraries(WebSixCore PUBLIC ${WebSixCore_PRIVATE_LIBRARIES})
    if (NOT APPLE)
        # WebCore calls the DNS configuration in WebSixCore, which GNU ld otherwise passes before that reference
        target_link_libraries(WebSixCore INTERFACE "$<TARGET_FILE:WebSixCore>")
    endif ()
    if (APPLE AND ENABLE_WEB_AUDIO)
        # AudioOutputDarwin.cpp plays through an AudioQueue and AudioDecodeDarwin.cpp reads files with
        # ExtAudioFile, every executable that links the core needs them
        target_link_libraries(WebSixCore PUBLIC "-framework AudioToolbox")
    endif ()
    add_executable(websix-render "${websix_root}/tools/websix_render.cpp")
    target_link_libraries(websix-render PRIVATE WebSixCore Skia::Skia)
    target_include_directories(websix-render SYSTEM PRIVATE "${Skia_FRAMEWORK_HEADERS_DIR}/top" "${Skia_FRAMEWORK_HEADERS_DIR}/mod")
    if (NOT APPLE)
        add_executable(websix-lazy-scene-tests "${websix_root}/tests/test_lazy_scene.cpp")
        target_link_libraries(websix-lazy-scene-tests PRIVATE WebSixCore)
        add_executable(websix-scene-tests "${websix_root}/tests/test_scene_raster.cpp")
        target_link_libraries(websix-scene-tests PRIVATE WebSixCore Skia::Skia)
        target_include_directories(websix-scene-tests PRIVATE "${WEBSIX_WEBCORE_ROOT}"
            "${Skia_FRAMEWORK_HEADERS_DIR}/top" "${Skia_FRAMEWORK_HEADERS_DIR}/mod")
        target_compile_options(websix-scene-tests PRIVATE -UNDEBUG)
        add_executable(websix-scroll-tests "${websix_root}/tests/test_core_scroll.cpp")
        target_link_libraries(websix-scroll-tests PRIVATE WebSixCore)
        target_include_directories(websix-scroll-tests PRIVATE ${websix_includes}
            "${CMAKE_BINARY_DIR}" "${WEBSIX_WEBCORE_ROOT}")
        add_executable(websix-memory-tests "${websix_root}/tests/test_core_memory.cpp")
        target_link_libraries(websix-memory-tests PRIVATE WebSixCore)
        target_include_directories(websix-memory-tests PRIVATE ${websix_includes}
            "${CMAKE_BINARY_DIR}" "${WEBSIX_WEBCORE_ROOT}")
        target_compile_options(websix-memory-tests PRIVATE -UNDEBUG)
    endif ()
    if (APPLE)
        target_link_options(websix-render PRIVATE "LINKER:-dead_strip")
    else ()
        target_link_options(websix-render PRIVATE "LINKER:--gc-sections")
    endif ()
endfunction()
cmake_language(DEFER CALL websix_add_core)
