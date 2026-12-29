function(websix_add_runtime_clock)
    get_filename_component(websix_root "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/.." ABSOLUTE)
    add_library(websix-runtime-wait OBJECT "${websix_root}/core/runtime/websix_wait.c")
    set_target_properties(websix-runtime-wait PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED YES)
    target_compile_options(websix-runtime-wait PRIVATE -Wall -Wextra -Werror)
    target_sources(cxx_static PRIVATE $<TARGET_OBJECTS:websix-runtime-wait>)
    target_include_directories(cxx_static PRIVATE "${websix_root}/core/runtime")
    target_compile_definitions(cxx_static PRIVATE WEBSIX_PTHREAD_WAIT=1)
    if (APPLE)
        add_library(websix-darwin OBJECT
            "${websix_root}/core/darwin/websix_clock.c"
            "${websix_root}/core/darwin/websix_system.c"
            "${websix_root}/core/darwin/websix_macho.c"
            "${websix_root}/core/darwin/websix_darwin.c")
        set_target_properties(websix-darwin PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED YES)
        target_compile_options(websix-darwin PRIVATE -Wall -Wextra -Werror)
        target_sources(cxx_static PRIVATE $<TARGET_OBJECTS:websix-darwin>)
        target_include_directories(cxx_static PRIVATE "${websix_root}/core/darwin")
    endif ()
endfunction()

cmake_language(DEFER CALL websix_add_runtime_clock)
