# SPDX-License-Identifier: GPL-2.0-or-later
# PLUG-112: the prototype of the Linux plug-in window (step 1 of
# docs/project/plans/2026-12-22-linux-plugin-window.md), built only with
# CONVOLVER_BUILD_LINUX_WINDOW. The plug-in's side (messages.cpp, program.cpp)
# needs only the C library; each face of the window program is a program of
# its own with its toolkit, built when that toolkit's development files are
# installed.

# The messages, for both sides.
add_library(convolver_window_messages STATIC messages.cpp)
target_include_directories(convolver_window_messages PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_features(convolver_window_messages PUBLIC cxx_std_20)
set_target_properties(convolver_window_messages PROPERTIES POSITION_INDEPENDENT_CODE ON)
convolver_warnings(convolver_window_messages)

# The plug-in's side: starting, stopping and collecting the program.
find_package(Threads REQUIRED)
add_library(convolver_window_program STATIC program.cpp)
target_link_libraries(convolver_window_program PUBLIC convolver_window_messages
    PRIVATE ${CMAKE_DL_LIBS} Threads::Threads)
set_target_properties(convolver_window_program PROPERTIES POSITION_INDEPENDENT_CODE ON)
convolver_warnings(convolver_window_program)
convolver_sanitize(convolver_window_messages convolver_window_program)

# What every face shares: the conversation and what the window shows, from
# the shared window model (Convolver::host).
add_library(convolver_window_face STATIC face.cpp)
target_link_libraries(convolver_window_face PUBLIC convolver_window_messages PRIVATE Convolver::host)
target_include_directories(convolver_window_face PRIVATE "${PROJECT_SOURCE_DIR}/portable")
convolver_warnings(convolver_window_face)
convolver_sanitize(convolver_window_face)

# The faces. Each is built when its toolkit's development files are
# installed, and goes into one folder of the build with the tests that
# start it; plugins/vst3 copies the faces beside the plug-in's library,
# where the plug-in looks for them. A face is the desktop's toolkit in a
# program of its own, so it is not built with the sanitizers: the toolkits
# and their drivers are not clean under them.
set(convolver_window_faces "")
set(convolver_window_face_dir "${Convolver_BINARY_DIR}/window")
function(convolver_window_face_program name)
    set_target_properties(convolver_window_${name} PROPERTIES
        OUTPUT_NAME convolver-window-${name}
        RUNTIME_OUTPUT_DIRECTORY "${convolver_window_face_dir}")
    target_link_libraries(convolver_window_${name} PRIVATE convolver_window_face)
    convolver_warnings(convolver_window_${name})
    if(CONVOLVER_SANITIZERS)
        # The shared code is instrumented; the program links its runtime,
        # and reports no leaks of its toolkit's at exit (face_leaks.cpp).
        target_link_options(convolver_window_${name} PRIVATE -fsanitize=address,undefined)
        target_sources(convolver_window_${name} PRIVATE
            "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/face_leaks.cpp")
    endif()
    set(convolver_window_faces ${convolver_window_faces} convolver_window_${name} PARENT_SCOPE)
endfunction()

find_package(X11 QUIET)
if(X11_FOUND)
    add_library(convolver_window_embed_x11 STATIC embed_x11.cpp)
    target_link_libraries(convolver_window_embed_x11 PUBLIC X11::X11)
    target_compile_features(convolver_window_embed_x11 PUBLIC cxx_std_20)
    convolver_warnings(convolver_window_embed_x11)
endif()

find_package(Qt6 6.2 QUIET COMPONENTS Widgets)
if(Qt6_FOUND AND X11_FOUND)
    add_executable(convolver_window_qt6 qt6/main.cpp)
    target_link_libraries(convolver_window_qt6 PRIVATE Qt6::Widgets convolver_window_embed_x11)
    convolver_window_face_program(qt6)
else()
    message(STATUS "Linux window prototype: no Qt 6 face (needs Qt 6.2 Widgets and Xlib development files)")
endif()
find_package(PkgConfig QUIET)
if(PkgConfig_FOUND)
    pkg_check_modules(convolver_gtk4 QUIET IMPORTED_TARGET gtk4>=4.6 gtk4-x11)
endif()
if(convolver_gtk4_FOUND AND X11_FOUND)
    add_executable(convolver_window_gtk4 gtk4/main.cpp)
    target_link_libraries(convolver_window_gtk4 PRIVATE PkgConfig::convolver_gtk4
        convolver_window_embed_x11)
    convolver_window_face_program(gtk4)
else()
    message(STATUS "Linux window prototype: no GTK 4 face (needs GTK 4.6 with its X11 backend, and Xlib development files)")
endif()
set(convolver_window_faces "${convolver_window_faces}" PARENT_SCOPE)
set(convolver_window_face_dir "${convolver_window_face_dir}" PARENT_SCOPE)

if(CONVOLVER_BUILD_TESTS)
    # A window program without a window, which the tests of the plug-in's
    # side start: beside each test program, where the plug-in's side looks,
    # so those tests share the faces' folder (plugins/vst3 puts its view
    # test and its test host there).
    set(convolver_window_test_dir "${convolver_window_face_dir}")
    set(convolver_window_test_dir "${convolver_window_test_dir}" PARENT_SCOPE)
    add_executable(convolver_window_scripted "${PROJECT_SOURCE_DIR}/tests/window/scripted_program.cpp")
    set_target_properties(convolver_window_scripted PROPERTIES OUTPUT_NAME convolver-window-scripted)
    target_link_libraries(convolver_window_scripted PRIVATE convolver_window_messages Convolver::host)
    target_include_directories(convolver_window_scripted PRIVATE "${PROJECT_SOURCE_DIR}/portable")
    add_executable(convolver_window_tests "${PROJECT_SOURCE_DIR}/tests/window/window_tests.cpp")
    target_link_libraries(convolver_window_tests PRIVATE convolver_window_program
        convolver_window_face)
    add_dependencies(convolver_window_tests convolver_window_scripted)
    set_target_properties(convolver_window_scripted convolver_window_tests PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${convolver_window_test_dir}")
    convolver_warnings(convolver_window_scripted)
    convolver_warnings(convolver_window_tests)
    convolver_sanitize(convolver_window_scripted convolver_window_tests)
    if(CONVOLVER_SANITIZERS)
        target_link_options(convolver_window_tests PRIVATE -fsanitize=address,undefined)
    endif()
    add_test(NAME window.program COMMAND convolver_window_tests)
    set_tests_properties(window.program PROPERTIES LABELS "window" TIMEOUT 120)
endif()
