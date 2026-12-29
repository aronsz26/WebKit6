# the OpenGL ES of the system as ANGLE: the entry points WebKit calls for WebGL, and EGL for the few calls it makes outside of the entry points. included
# by the port, which names the ANGLE sources in WEBSIX_ANGLE_DIR (Source/ThirdParty/ANGLE of WebKit, used for its headers only)
set(WEBSIX_WEBGL_DIR "${CMAKE_CURRENT_LIST_DIR}")
set(websix_gles_include
    "${WEBSIX_ANGLE_DIR}/include"
    "${WEBSIX_ANGLE_DIR}/src/libGLESv2")
set(websix_gles_forward "${CMAKE_CURRENT_BINARY_DIR}/websix_gles_forward.inc")
add_custom_command(
    OUTPUT "${websix_gles_forward}"
    COMMAND "${Python_EXECUTABLE}" -B "${WEBSIX_WEBGL_DIR}/make_gles_forward.py"
        "${WEBSIX_ANGLE_DIR}/src/libGLESv2" "${WEBSIX_WEBGL_DIR}/websix_gles.cpp" "${websix_gles_forward}"
    DEPENDS "${WEBSIX_WEBGL_DIR}/make_gles_forward.py" "${WEBSIX_WEBGL_DIR}/websix_gles.cpp"
    VERBATIM)
set(websix_gles_sources "${WEBSIX_WEBGL_DIR}/websix_gles.cpp" "${WEBSIX_WEBGL_DIR}/websix_egl.cpp" "${WEBSIX_WEBGL_DIR}/websix_gl_gate.c")
# the gate is portable c99 with a host test (tests/test_gl_gate.c), built here as strictly as there
set_source_files_properties("${WEBSIX_WEBGL_DIR}/websix_gl_gate.c" PROPERTIES COMPILE_OPTIONS "-std=c99;-Wall;-Wextra;-Werror;-pedantic")
if (APPLE)
    list(APPEND websix_gles_sources "${WEBSIX_WEBGL_DIR}/websix_gl_eagl.m")
    # manual reference counting, like the rest of the app
    set_source_files_properties("${WEBSIX_WEBGL_DIR}/websix_gl_eagl.m" PROPERTIES COMPILE_OPTIONS "-fno-objc-arc")
else ()
    list(APPEND websix_gles_sources "${WEBSIX_WEBGL_DIR}/websix_gl_egl.c")
endif ()
add_library(WebSixGLES STATIC ${websix_gles_sources} "${websix_gles_forward}")
target_include_directories(WebSixGLES PRIVATE "${WEBSIX_WEBGL_DIR}" "${CMAKE_CURRENT_BINARY_DIR}" ${websix_gles_include})
target_include_directories(WebSixGLES PUBLIC "${WEBSIX_WEBGL_DIR}")
set_target_properties(WebSixGLES PROPERTIES POSITION_INDEPENDENT_CODE ON C_VISIBILITY_PRESET default CXX_VISIBILITY_PRESET default)
if (NOT APPLE)
    target_link_libraries(WebSixGLES PUBLIC EGL ${CMAKE_DL_LIBS})
else ()
    # CAEAGLLayer lives in QuartzCore and CGPointZero in CoreGraphics, the canvas layer of websix_gl_eagl.m needs both
    target_link_libraries(WebSixGLES PUBLIC "-weak_framework OpenGLES" "-framework QuartzCore" "-framework CoreGraphics")
endif ()

# <ANGLE/entry_points_*.h> as WebKit includes them: the headers of ANGLE under the folder name of the framework
set(websix_angle_forward "${CMAKE_CURRENT_BINARY_DIR}/include/ANGLE")
file(MAKE_DIRECTORY "${websix_angle_forward}")
foreach (websix_entry IN ITEMS egl_autogen egl_ext_autogen gles_2_0_autogen gles_3_0_autogen gles_ext_autogen)
    file(WRITE "${websix_angle_forward}/entry_points_${websix_entry}.h" "#include <entry_points_${websix_entry}.h>\n")
endforeach ()
target_include_directories(WebSixGLES INTERFACE "${CMAKE_CURRENT_BINARY_DIR}/include" ${websix_gles_include})
