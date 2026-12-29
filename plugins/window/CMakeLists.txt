# SPDX-License-Identifier: GPL-2.0-or-later
# PLUG-112, VST3-13: the Linux plug-in window (steps 1 and 3 of
# docs/project/plans/2026-12-22-linux-plugin-window.md), built only with
# CONVOLVER_BUILD_LINUX_WINDOW. The plug-in's side (messages.cpp, program.cpp,
# summary.cpp, holder.cpp) links no desktop library; the face of the window
# program is a program of its own with its toolkit, built when that toolkit's development
# files are installed. Qt 6 is the first face and GTK 4 the second, started
# where Qt cannot run (the plan's Decisions).

# The messages, for both sides.
add_library(convolver_window_messages STATIC messages.cpp)
target_include_directories(convolver_window_messages PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_features(convolver_window_messages PUBLIC cxx_std_20)
set_target_properties(convolver_window_messages PROPERTIES POSITION_INDEPENDENT_CODE ON)
convolver_warnings(convolver_window_messages)

# The plug-in's side: starting, stopping and collecting the program, and
# what the window shows of the plug-in's report (the shared window model).
find_package(Threads REQUIRED)
# The holder (holder.cpp) is compiled against libxcb's headers for its types
# and is not linked with it: the plug-in loads the library itself when a
# host opens the window, so that it does not need it to scan, load or play.
find_path(convolver_xcb_headers xcb/xcb.h)
if(NOT convolver_xcb_headers)
    message(FATAL_ERROR "CONVOLVER_BUILD_LINUX_WINDOW needs libxcb's headers (xcb/xcb.h; "
        "libxcb1-dev on Debian and Ubuntu, which libx11-dev brings)")
endif()
add_library(convolver_window_program STATIC program.cpp summary.cpp holder.cpp)
target_link_libraries(convolver_window_program PUBLIC convolver_window_messages Convolver::host
    PRIVATE ${CMAKE_DL_LIBS} Threads::Threads)
target_include_directories(convolver_window_program PUBLIC "${PROJECT_SOURCE_DIR}/portable")
target_include_directories(convolver_window_program SYSTEM PRIVATE "${convolver_xcb_headers}")
set_target_properties(convolver_window_program PROPERTIES POSITION_INDEPENDENT_CODE ON)
convolver_warnings(convolver_window_program)
convolver_sanitize(convolver_window_messages convolver_window_program)

# What every face shares: the program's side of the conversation, and the
# status symbols. No Convolver code but the messages.
add_library(convolver_window_face STATIC face.cpp mark.cpp)
target_link_libraries(convolver_window_face PUBLIC convolver_window_messages)
convolver_warnings(convolver_window_face)
convolver_sanitize(convolver_window_face)

# The faces. One is built when its toolkit's development files are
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
    # Before plugins/vst3 copies the program into the bundle (REL-67).
    convolver_keep_symbols(convolver_window_${name})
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

find_package(Qt6 6.2 QUIET COMPONENTS Widgets DBus)
if(Qt6_FOUND AND X11_FOUND AND TARGET X11::xcb)
    add_executable(convolver_window_qt6 qt6/main.cpp)
    # libxcb for what Qt's own connection to the X server says of itself
    # (Qt's X11 platform is built on libxcb and loads it in any case), and
    # Qt's D-Bus library for what a screen reader is told to say (Qt's own
    # accessibility on Linux is built on it and loads it in any case).
    target_link_libraries(
        convolver_window_qt6 PRIVATE Qt6::Widgets Qt6::DBus convolver_window_embed_x11 X11::xcb
    )
    convolver_window_face_program(qt6)
    # Qt's GTK platform theme, with which Qt shows GTK's file dialog in
    # place of its own, as it does on a GNOME desktop: where it is
    # installed, a face test uses it. Qt's plug-ins are in `qt6/plugins`
    # beside its libraries as distributions package it, and in `plugins`
    # beside its `lib` folder as Qt installs itself.
    set(convolver_window_qt6_gtk3_dialog OFF)
    get_target_property(convolver_qt6_gui Qt6::Gui LOCATION)
    if(convolver_qt6_gui)
        get_filename_component(convolver_qt6_libraries "${convolver_qt6_gui}" DIRECTORY)
        foreach(plugins IN ITEMS "${convolver_qt6_libraries}/qt6/plugins" "${convolver_qt6_libraries}/../plugins")
            if(EXISTS "${plugins}/platformthemes/libqgtk3.so")
                set(convolver_window_qt6_gtk3_dialog ON)
            endif()
        endforeach()
    endif()
    if(NOT convolver_window_qt6_gtk3_dialog)
        message(STATUS "Linux window: no test with GTK's file dialog (needs Qt 6's GTK platform theme)")
    endif()
    set(convolver_window_qt6_gtk3_dialog "${convolver_window_qt6_gtk3_dialog}" PARENT_SCOPE)
else()
    message(STATUS "Linux window: no Qt 6 face (needs Qt 6.2 Widgets, Xlib and libxcb development files)")
endif()
# The GTK 4 face. GTK's X11 calls need its X11 backend (gtk4-x11), and the
# face reads what GDK's connection to the X server says of itself through
# libX11-xcb (Xlib does not say it).
find_package(PkgConfig QUIET)
if(PkgConfig_FOUND)
    pkg_check_modules(convolver_gtk4 QUIET IMPORTED_TARGET gtk4>=4.6 gtk4-x11>=4.6)
endif()
if(convolver_gtk4_FOUND AND X11_FOUND AND TARGET X11::xcb AND TARGET X11::X11_xcb)
    add_executable(convolver_window_gtk4 gtk4/main.cpp)
    target_link_libraries(convolver_window_gtk4 PRIVATE PkgConfig::convolver_gtk4
        convolver_window_embed_x11 X11::X11_xcb X11::xcb)
    convolver_window_face_program(gtk4)
else()
    message(STATUS "Linux window: no GTK 4 face (needs GTK 4.6 with its X11 backend, Xlib, libxcb and libX11-xcb development files)")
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
    target_link_libraries(convolver_window_scripted PRIVATE convolver_window_messages)
    add_executable(convolver_window_tests "${PROJECT_SOURCE_DIR}/tests/window/window_tests.cpp")
    target_link_libraries(convolver_window_tests PRIVATE convolver_window_program
        convolver_window_face)
    add_dependencies(convolver_window_tests convolver_window_scripted)
    set_target_properties(convolver_window_scripted convolver_window_tests PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${convolver_window_test_dir}")
    # And once more under a second name, for the tests of one window
    # program started in another's place.
    add_custom_command(TARGET convolver_window_scripted POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy "$<TARGET_FILE:convolver_window_scripted>"
            "${convolver_window_test_dir}/convolver-window-second")
    convolver_warnings(convolver_window_scripted)
    convolver_warnings(convolver_window_tests)
    convolver_sanitize(convolver_window_scripted convolver_window_tests)
    if(CONVOLVER_SANITIZERS)
        target_link_options(convolver_window_tests PRIVATE -fsanitize=address,undefined)
        target_link_options(convolver_window_scripted PRIVATE -fsanitize=address,undefined)
    endif()
    add_test(NAME window.program COMMAND convolver_window_tests)
    set_tests_properties(window.program PROPERTIES LABELS "window" TIMEOUT 120)
endif()
