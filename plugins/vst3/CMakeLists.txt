# SPDX-License-Identifier: GPL-2.0-or-later
cmake_minimum_required(VERSION 3.25)
set(CONVOLVER_VST3_SDK "" CACHE PATH "VST3 SDK source directory with submodules (docs/develop/build.md)")
set(CONVOLVER_PLUGINVAL "" CACHE FILEPATH "Optional pluginval executable for host-compatibility tests (the acceptance test needs pluginval 2)")
set(CONVOLVER_PLUGINVAL_ARGS "" CACHE STRING "Extra options for pluginval validate (a CMake list)")
if(NOT EXISTS "${CONVOLVER_VST3_SDK}/public.sdk/source/vst/vstaudioeffect.h")
    message(FATAL_ERROR "Set CONVOLVER_VST3_SDK to the VST3 SDK with its base, cmake, pluginterfaces and "
        "public.sdk submodules; scripts/release/sources.py --latest --fetch ... unpacks the newest release "
        "(docs/develop/build.md#supporting-libraries)")
endif()
# The SDK's Windows host tools use LoadLibraryW, which does not search the
# plug-in's directory for dependent DLLs. Keep the plug-in independent of the
# host executable's DLL search path; retain the ordinary dynamic MSVC runtime.
if(WIN32 AND TARGET FFTW3::fftw3f)
    get_target_property(fftw_type FFTW3::fftw3f TYPE)
    if(fftw_type STREQUAL "SHARED_LIBRARY")
        message(FATAL_ERROR "Windows VST3 builds need static FFTW; use vcpkg's x64-windows-static-md triplet")
    endif()
endif()
set(SMTG_ENABLE_VSTGUI_SUPPORT OFF CACHE BOOL "" FORCE)
set(SMTG_ENABLE_VST3_PLUGIN_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SMTG_ENABLE_VST3_HOSTING_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SMTG_CREATE_PLUGIN_LINK OFF CACHE BOOL "" FORCE)
set(SMTG_RUN_VST_VALIDATOR OFF CACHE BOOL "" FORCE)
option(CONVOLVER_VST3_RUNTIME_VALIDATION "Run SDK tools that load plug-in bundles (disable when local policy rejects ad-hoc code)" ON)
# The SDK's tools are not instrumented, so they cannot load a bundle built
# with CONVOLVER_SANITIZERS (it links the instrumented core; its Linux build
# stopped at moduleinfotool). The cached option keeps its value for later
# builds without sanitizers; cmake/ConvolverPluginPackaging.cmake makes the
# same test for release.stage's validator.
if(CONVOLVER_SANITIZERS AND CONVOLVER_VST3_RUNTIME_VALIDATION)
    message(STATUS "CONVOLVER_SANITIZERS: the SDK tools cannot load an instrumented bundle, "
        "so they do not run in this build (CONVOLVER_VST3_RUNTIME_VALIDATION is ignored)")
    set(CONVOLVER_VST3_RUNTIME_VALIDATION OFF)
endif()
set(SMTG_CREATE_MODULE_INFO ${CONVOLVER_VST3_RUNTIME_VALIDATION} CACHE BOOL "" FORCE)
# SDK 3.8.1 assumes non-Xcode Unix generators are single-configuration.
# A generator expression prevents CMake appending a second config directory and
# keeps SDK resource/signing paths aligned with the actual bundle for Ninja Multi-Config.
if(CMAKE_GENERATOR STREQUAL "Ninja Multi-Config")
    set(CMAKE_BUILD_TYPE "$<CONFIG>")
endif()
add_subdirectory("${CONVOLVER_VST3_SDK}" sdk EXCLUDE_FROM_ALL SYSTEM)
# SDK Windows tools receive UTF-8 arguments but construct narrow filesystem paths.
# Give those tools a UTF-8 process code page so Unicode bundle paths round-trip.
# This changes only our test tools, not the plug-in or the user's host process.
# The options are Microsoft's linker's; a MinGW build goes without.
if(MSVC)
    foreach(sdk_tool IN ITEMS validator moduleinfotool)
        if(TARGET ${sdk_tool})
            target_link_options(${sdk_tool} PRIVATE
                "/MANIFEST:EMBED" "/MANIFESTINPUT:${PROJECT_SOURCE_DIR}/tests/vst3/windows-utf8.manifest")
        endif()
    endforeach()
endif()
set(SDK_ROOT "${CONVOLVER_VST3_SDK}")
set(public_sdk_SOURCE_DIR "${SDK_ROOT}/public.sdk")
set(pluginterfaces_SOURCE_DIR "${SDK_ROOT}/pluginterfaces")
smtg_detect_xcode_version()
# The exact SDK, for the Convolver log (CI-6).
include("${PROJECT_SOURCE_DIR}/cmake/ConvolverSdkDescription.cmake")
convolver_sdk_description("VST3 SDK" "${CONVOLVER_VST3_SDK}")
# SDK entry-point/package helpers are loaded by its project.
# CONVOLVER_DEBUG_SYMBOLS on Linux: the SDK's Release strip keeps the symbols
# (cmake/ConvolverDebugSymbols.cmake).
if(CONVOLVER_SDK_STRIP)
    set(convolver_strip "${CMAKE_STRIP}")
    set(CMAKE_STRIP "${CONVOLVER_SDK_STRIP}")
endif()
# VST3-11: the window. On macOS the Audio Unit's AppKit view
# (plugins/editor/mac/) behind the SDK's EditorView, in Objective-C++ with
# ARC; its classes carry the format and version in their names, so two
# Convolver builds or formats in one host keep their own windows. VST3-12:
# on Windows a Win32 view (editor_win.cpp) with its Common Controls 6
# manifest, which MSVC merges into the DLL's own (resource 2) and MinGW
# builds take from a resource script. VST3-13: on Linux a view that starts
# a window program (editor_linux.cpp, plugins/window/) where
# CONVOLVER_BUILD_LINUX_WINDOW is on, as in the Linux package, and no
# window otherwise.
# The bundle and convolver_vst3_test_adapter (below) compile these sources.
# The .mm files compile as CXX, as the SDK's own .mm files do: enabling
# OBJCXX here would turn the SDK's .mm files, in a directory added before,
# into a language that directory has no rules for.
if(APPLE)
    string(REPLACE "." "_" vst3_class_version "${Convolver_VERSION}")
    set(mac_editor "${PROJECT_SOURCE_DIR}/plugins/editor/mac")
    set(vst3_editor_sources "${CMAKE_CURRENT_SOURCE_DIR}/editor.mm"
        "${mac_editor}/diagnostic_view.mm" "${mac_editor}/setting_rows.mm"
        "${mac_editor}/response_workspace.mm" "${mac_editor}/outputs_workspace.mm"
        "${mac_editor}/reverb_workspace.mm"
        "${mac_editor}/comparison_row.mm")
    set(vst3_view_classes "CONVOLVER_DIAGNOSTIC_VIEW=ConvolverVST3View_${vst3_class_version};CONVOLVER_SETTING_ROWS=ConvolverVST3SettingRows_${vst3_class_version};CONVOLVER_SETTING=ConvolverVST3Setting_${vst3_class_version};CONVOLVER_RESPONSE_PLOT=ConvolverVST3ResponsePlot_${vst3_class_version};CONVOLVER_RESPONSE_WORKSPACE=ConvolverVST3ResponseWorkspace_${vst3_class_version};CONVOLVER_OUTPUT_ROW=ConvolverVST3OutputRow_${vst3_class_version};CONVOLVER_COMPARISON_ROW=ConvolverVST3ComparisonRow_${vst3_class_version};CONVOLVER_OUTPUTS_WORKSPACE=ConvolverVST3OutputsWorkspace_${vst3_class_version};CONVOLVER_REVERB_WORKSPACE=ConvolverVST3ReverbWorkspace_${vst3_class_version};CONVOLVER_FLIPPED_VIEW=ConvolverVST3FlippedView_${vst3_class_version};CONVOLVER_EDGE_CUE=ConvolverVST3EdgeCue_${vst3_class_version};CONVOLVER_NOTE_CELL=ConvolverVST3NoteCell_${vst3_class_version}")
    set_source_files_properties(${vst3_editor_sources} PROPERTIES
        COMPILE_OPTIONS "-fobjc-arc"
        COMPILE_DEFINITIONS "${vst3_view_classes}"
        INCLUDE_DIRECTORIES "${mac_editor}")
elseif(WIN32)
    set(vst3_editor_sources "${CMAKE_CURRENT_SOURCE_DIR}/editor_win.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/editor_win_access.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/editor_win_outputs.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/editor_win_plot.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/editor_win_shell.cpp")
    if(MSVC)
        list(APPEND vst3_editor_sources "${CMAKE_CURRENT_SOURCE_DIR}/editor_win.manifest")
    else()
        list(APPEND vst3_editor_sources "${CMAKE_CURRENT_SOURCE_DIR}/editor_win.rc")
    endif()
    set(vst3_editor_libraries comctl32 oleacc oleaut32 shell32 ole32 uuid uiautomationcore shcore)
elseif(CONVOLVER_BUILD_LINUX_WINDOW)
    # VST3-13: the view starts a window program (plugins/window).
    set(vst3_editor_sources "${CMAKE_CURRENT_SOURCE_DIR}/editor_linux.cpp")
    set(vst3_editor_libraries convolver_window_program)
else()
    set(vst3_editor_sources "${CMAKE_CURRENT_SOURCE_DIR}/editor_none.cpp")
endif()
# VST3-14: the processor and the edit controller, each in its own file.
set(vst3_adapter_sources "${CMAKE_CURRENT_SOURCE_DIR}/processor.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/controller.cpp")
smtg_add_vst3plugin(convolver_vst3 PACKAGE_NAME Convolver SOURCES_LIST ${vst3_adapter_sources} factory.cpp
    ${vst3_editor_sources})
if(CONVOLVER_SDK_STRIP)
    set(CMAKE_STRIP "${convolver_strip}")
endif()
target_include_directories(convolver_vst3 PRIVATE "${PROJECT_SOURCE_DIR}/portable")
# VST3-3: a filter file chosen in the window is read as convolver-preset reads
# it (convolver_filter_file; PLUG-26: a .vstpreset too, convolver_chosen_file); on macOS its sound files with AudioToolbox, as
# the Audio Unit reads them, so the bundle needs nothing beyond macOS. VST3-12:
# on Windows and Linux with libsndfile (Convolver::io), as the command-line
# tool and the LV2 plug-in read them; the package builds link it statically.
set(vst3_file_libraries convolver_chosen_file)
if(APPLE)
    list(APPEND vst3_file_libraries convolver_audio_toolbox)
elseif(TARGET Convolver::io)
    list(APPEND vst3_file_libraries Convolver::io)
else()
    message(FATAL_ERROR "The VST3 plug-in reads filter files chosen in its window, so on this "
        "system it needs CONVOLVER_BUILD_IO (libsndfile)")
endif()
target_link_libraries(convolver_vst3 PRIVATE Convolver::host sdk ${vst3_file_libraries}
    ${vst3_editor_libraries})
add_dependencies(convolver_vst3 convolver_build_version)
# PLUG-112, VST3-13: the window programs beside the plug-in's library,
# where the view looks for them. The copy in the bundle is the rule's own
# output and follows its program, so the build makes it again when the
# program changes and when the copy has been deleted, and the plug-in
# depends on the copies, so building convolver_vst3 alone brings them. (A
# rule that ran when the plug-in was linked left an older program in the
# bundle; one that wrote a marker file beside the build never noticed a
# deleted copy, and was no part of a build of the plug-in alone.) The SDK
# puts the library in a folder it names when CMake runs, read here.
if(CONVOLVER_BUILD_LINUX_WINDOW AND convolver_window_faces)
    get_target_property(vst3_library_dir convolver_vst3 LIBRARY_OUTPUT_DIRECTORY)
    if(NOT vst3_library_dir OR vst3_library_dir MATCHES "\\$<")
        message(FATAL_ERROR "The VST3 SDK no longer says where the plug-in's library goes "
            "(LIBRARY_OUTPUT_DIRECTORY is '${vst3_library_dir}'), so the window programs "
            "cannot be put beside it; see plugins/vst3/CMakeLists.txt")
    endif()
    set(vst3_window_copies)
    foreach(face IN LISTS convolver_window_faces)
        get_target_property(face_file ${face} OUTPUT_NAME)
        set(copied "${vst3_library_dir}/${face_file}")
        add_custom_command(OUTPUT "${copied}"
            COMMAND "${CMAKE_COMMAND}" -E make_directory "${vst3_library_dir}"
            COMMAND "${CMAKE_COMMAND}" -E copy "$<TARGET_FILE:${face}>" "${copied}"
            DEPENDS ${face}
            COMMENT "Copying ${face} into the VST3 bundle"
            VERBATIM)
        list(APPEND vst3_window_copies "${copied}")
    endforeach()
    add_custom_target(convolver_vst3_window_programs ALL DEPENDS ${vst3_window_copies})
    add_dependencies(convolver_vst3 convolver_vst3_window_programs)
endif()
# VST3-12: on Linux the module exports only its entry points, as the LV2
# library does, so the libsndfile built into a package cannot clash with a
# host's or another plug-in's.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_link_options(convolver_vst3 PRIVATE
        "LINKER:--version-script=${CMAKE_CURRENT_SOURCE_DIR}/exports.map")
    set_property(TARGET convolver_vst3 APPEND PROPERTY LINK_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/exports.map")
endif()
target_include_directories(convolver_vst3 PRIVATE "${Convolver_BINARY_DIR}/generated")
smtg_target_configure_version_file(convolver_vst3)
if(APPLE)
    # EDGE-2 step 7: the Response plot's audio graph (AXChartDescriptor).
    target_link_libraries(convolver_vst3 PRIVATE "-framework Cocoa" "-framework Accessibility")
    set_target_properties(convolver_vst3 PROPERTIES
        MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/Info.plist.in")
endif()
# REL-31: the Windows installer's reader of a copied bundle's moduleinfo.json,
# the SDK's own parser behind a command line (moduleinfo_reader.cpp). Built
# with every VST3 build, so vst3.moduleinfo_reader tests it on each platform;
# only the Windows installers carry it (installers.py). A change to it builds
# the candidates (CANDIDATES in ci_scope.py).
# The SDK's parser is compiled on its own, without our warnings (below), as
# the SDK's other sources are; the sanitizers instrument it with the reader.
add_library(convolver_vst3_moduleinfo_parser OBJECT
    "${SDK_ROOT}/public.sdk/source/vst/moduleinfo/moduleinfoparser.cpp")
target_include_directories(convolver_vst3_moduleinfo_parser SYSTEM PRIVATE "${SDK_ROOT}")
add_executable(convolver_vst3_moduleinfo_reader "${CMAKE_CURRENT_SOURCE_DIR}/moduleinfo_reader.cpp"
    $<TARGET_OBJECTS:convolver_vst3_moduleinfo_parser>)
set_target_properties(convolver_vst3_moduleinfo_reader PROPERTIES OUTPUT_NAME convolver-moduleinfo-reader)
target_compile_features(convolver_vst3_moduleinfo_parser PRIVATE cxx_std_20)
# REL-55: the Windows installer's check that no program holds a file an
# upgrade is about to remove (install_probe.cpp). Built with every VST3
# build, as the reader is, so vst3.install_probe runs everywhere, though only
# Windows refuses to remove a file in use and only its installers carry it.
add_executable(convolver_vst3_install_probe "${CMAKE_CURRENT_SOURCE_DIR}/install_probe.cpp")
set_target_properties(convolver_vst3_install_probe PROPERTIES OUTPUT_NAME convolver-install-probe)
# Neither program links Convolver::host, which would bring C++20 and the
# sanitizer runtimes. MinGW also needs the wide entry point selected explicitly.
foreach(tool IN ITEMS convolver_vst3_moduleinfo_reader convolver_vst3_install_probe)
    target_compile_features(${tool} PRIVATE cxx_std_20)
    if(MINGW)
        target_link_options(${tool} PRIVATE -municode)
    endif()
    if(CONVOLVER_SANITIZERS)
        target_link_options(${tool} PRIVATE -fsanitize=address,undefined -fno-sanitize-recover=all)
    endif()
endforeach()
get_target_property(vst3_bundle convolver_vst3 SMTG_PLUGIN_PACKAGE_PATH)
if(APPLE)
    set(vst3_bundle "$<TARGET_BUNDLE_DIR:convolver_vst3>")
endif()

# CI-61: the adapter, its window and the SDK's memory stream, compiled once
# for every program that tests, probes or measures them, as the Audio Unit's
# convolver_au_adapter is, rather than once for each. It takes the warnings
# and, in sanitizer builds, the instrumentation the tests have (below); the
# bundle compiles its own sources and stays uninstrumented. The window's
# resources (the Windows manifest or resource script) go into each program,
# since a linker takes nothing from a library's resources.
if(CONVOLVER_BUILD_TESTS)
    set(vst3_window_code ${vst3_editor_sources})
    list(FILTER vst3_window_code EXCLUDE REGEX "\\.(manifest|rc)$")
    set(vst3_window_resources ${vst3_editor_sources})
    list(FILTER vst3_window_resources INCLUDE REGEX "\\.(manifest|rc)$")
    add_library(convolver_vst3_test_adapter STATIC ${vst3_adapter_sources}
        "${SDK_ROOT}/public.sdk/source/common/memorystream.cpp" ${vst3_window_code})
    # CI-107: the SDK's memory stream compiles as published, without our warnings.
    set_source_files_properties("${SDK_ROOT}/public.sdk/source/common/memorystream.cpp"
        PROPERTIES COMPILE_OPTIONS "$<IF:$<CXX_COMPILER_ID:MSVC>,/w,-w>")
    target_include_directories(convolver_vst3_test_adapter PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}"
        "${PROJECT_SOURCE_DIR}/portable" "${Convolver_BINARY_DIR}/generated")
    target_link_libraries(convolver_vst3_test_adapter PUBLIC Convolver::host sdk
        ${vst3_file_libraries} ${vst3_editor_libraries})
    if(APPLE)
        target_link_libraries(convolver_vst3_test_adapter PUBLIC "-framework AppKit"
            "-framework Cocoa" "-framework Accessibility")
    endif()
    if(WIN32)
        # HOST-28: exercise monitor changes in the test adapter only.
        target_compile_definitions(convolver_vst3_test_adapter PUBLIC CONVOLVER_TEST_DPI)
    endif()
    add_dependencies(convolver_vst3_test_adapter convolver_build_version)
    function(convolver_vst3_test_program target)
        add_executable(${target} ${ARGN} ${vst3_window_resources})
        target_link_libraries(${target} PRIVATE convolver_vst3_test_adapter)
    endfunction()
    convolver_vst3_test_program(convolver_vst3_tests "${PROJECT_SOURCE_DIR}/tests/vst3/adapter_tests.cpp")
    target_compile_definitions(convolver_vst3_tests PRIVATE
        "CONVOLVER_TRY_EXAMPLES_DIR=\"${CONVOLVER_TRY_EXAMPLES_DIR}\"")
    add_dependencies(convolver_vst3_tests convolver_try_examples)
    target_link_libraries(convolver_vst3_tests PRIVATE sdk_hosting)
    add_dependencies(convolver_vst3 validator)
    add_test(NAME vst3.adapter COMMAND convolver_vst3_tests)
    # VST3-25: generated sequences judged by one oracle: the two halves, the
    # host and the save agree with the latest successful action.
    convolver_vst3_test_program(convolver_vst3_sync "${PROJECT_SOURCE_DIR}/tests/vst3/sync_tests.cpp")
    target_link_libraries(convolver_vst3_sync PRIVATE convolver_presets sdk_hosting)
    add_test(NAME vst3.sync COMMAND convolver_vst3_sync)
    set_tests_properties(vst3.sync PROPERTIES LABELS "vst3;real-libraries" TIMEOUT 600)
    if(CONVOLVER_BUILD_BENCHMARKS)
        # PERF-22: a host's playback start timed step by step, a fresh pair
        # per trial as Audacity 4 makes; a measurement tool, not a test.
        convolver_vst3_test_program(convolver_vst3_restore_benchmark
            "${PROJECT_SOURCE_DIR}/tests/vst3/restore_benchmark.cpp")
        target_link_libraries(convolver_vst3_restore_benchmark PRIVATE sdk_hosting)
    endif()
    if(APPLE)
        add_test(NAME vst3.signature COMMAND codesign --verify --deep --strict "${vst3_bundle}")
        set_tests_properties(vst3.signature PROPERTIES LABELS "vst3;real-libraries")
        # VST3-11: the window, created, attached to an off-screen window and
        # removed as a host does, and kept as pictures (vst3-editor.png and
        # vst3-editor-refused.png in the build folder) for CI to keep.
        convolver_vst3_test_program(convolver_vst3_editor_tests
            "${PROJECT_SOURCE_DIR}/tests/vst3/editor_tests.mm")
        set_source_files_properties("${PROJECT_SOURCE_DIR}/tests/vst3/editor_tests.mm" PROPERTIES
            COMPILE_OPTIONS "-fobjc-arc"
            COMPILE_DEFINITIONS "${vst3_view_classes}"
            INCLUDE_DIRECTORIES "${mac_editor}")
        target_link_libraries(convolver_vst3_editor_tests PRIVATE sdk_hosting)
        set(editor_picture vst3-editor.png)
    elseif(WIN32)
        # VST3-12: the window, attached to a host's window on the desktop,
        # read and pressed through its controls and UI Automation, and kept
        # as a picture (vst3-editor.bmp in the build folder) for CI to keep.
        convolver_vst3_test_program(convolver_vst3_editor_tests
            "${PROJECT_SOURCE_DIR}/tests/vst3/editor_win_tests.cpp")
        target_link_libraries(convolver_vst3_editor_tests PRIVATE sdk_hosting gdi32 user32)
        if(MSVC)
            target_link_options(convolver_vst3_editor_tests PRIVATE
                "/MANIFEST:EMBED" "/MANIFESTINPUT:${PROJECT_SOURCE_DIR}/tests/vst3/windows-host.manifest")
        endif()
        set(editor_picture vst3-editor.bmp)
    endif()
    if(TARGET convolver_vst3_editor_tests)
        # PLUG-45: the Try an Example filters, to list and load.
        target_compile_definitions(convolver_vst3_editor_tests PRIVATE
            "CONVOLVER_TRY_EXAMPLES_DIR=\"${CONVOLVER_TRY_EXAMPLES_DIR}\"")
        add_dependencies(convolver_vst3_editor_tests convolver_try_examples)
        add_test(NAME vst3.editor COMMAND convolver_vst3_editor_tests
            "${CMAKE_CURRENT_BINARY_DIR}/${editor_picture}")
        # The Intel macOS candidate needed 132 s for most of it, beside the
        # lifecycle tests (27 December 2026). On macOS the test says after
        # 240 s what it is waiting for.
        set_tests_properties(vst3.editor PROPERTIES LABELS "vst3;real-libraries" TIMEOUT 300)
    elseif(CONVOLVER_BUILD_LINUX_WINDOW)
        # PLUG-112, VST3-13: the view with this test as the host and
        # the scripted window program, which is beside the test, where the
        # view looks for its program. The host's window is a real X11
        # window: the test starts an X server without a screen (Xvfb) for
        # itself, limited to 64 clients.
        find_package(X11 REQUIRED)
        convolver_vst3_test_program(convolver_vst3_editor_tests
            "${PROJECT_SOURCE_DIR}/tests/vst3/editor_linux_tests.cpp")
        target_link_libraries(convolver_vst3_editor_tests PRIVATE sdk_hosting X11::X11)
        target_include_directories(convolver_vst3_editor_tests PRIVATE
            "${PROJECT_SOURCE_DIR}/tests/window")
        # What the faces put their windows into the host's with
        # (plugins/window/embed_x11.cpp), where it is built: its answer to
        # "who has the keyboard" is tested here, on this test's X server.
        # libxcb only to ask the server's setup, which Xlib does not pass on.
        if(TARGET convolver_window_embed_x11 AND TARGET X11::xcb)
            target_link_libraries(convolver_vst3_editor_tests PRIVATE
                convolver_window_embed_x11 X11::xcb)
            target_compile_definitions(convolver_vst3_editor_tests PRIVATE
                CONVOLVER_TEST_KEYBOARD_HOLDER)
        endif()
        set_target_properties(convolver_vst3_editor_tests PROPERTIES
            RUNTIME_OUTPUT_DIRECTORY "${convolver_window_test_dir}")
        add_dependencies(convolver_vst3_editor_tests convolver_window_scripted)
        add_test(NAME vst3.editor COMMAND convolver_vst3_editor_tests)
        # The test ends itself after 170 seconds, saying where it had got
        # to (TEST-28): keep this limit above that.
        set_tests_properties(vst3.editor PROPERTIES LABELS "vst3;window;real-libraries" TIMEOUT 180)
        # The plug-in's library names no desktop library: it loads libxcb
        # itself, when a host opens the window. Where any program can load
        # the library (no sanitizers), the SDK's validator also scans and
        # plays with no display, and nothing of the desktop is loaded.
        find_package(Python3 3.8 REQUIRED COMPONENTS Interpreter)
        set(headless_validator "")
        if(CONVOLVER_VST3_RUNTIME_VALIDATION AND NOT CONVOLVER_SANITIZERS)
            set(headless_validator "$<TARGET_FILE:validator>" "${vst3_bundle}")
        endif()
        add_test(NAME window.headless COMMAND "${Python3_EXECUTABLE}"
            "${PROJECT_SOURCE_DIR}/tests/window/headless_module.py" "$<TARGET_FILE:convolver_vst3>"
            ${headless_validator})
        set_tests_properties(window.headless PROPERTIES LABELS "vst3;window;real-libraries"
            TIMEOUT 180 SKIP_RETURN_CODE 77)
        # A small host with a real X11 window, to try a face with the real
        # view (tests/window/faces_test.py, or by hand on a desktop).
        convolver_vst3_test_program(convolver_vst3_x11_host
            "${PROJECT_SOURCE_DIR}/tests/vst3/x11_host.cpp")
        target_link_libraries(convolver_vst3_x11_host PRIVATE sdk_hosting X11::X11)
        set_target_properties(convolver_vst3_x11_host PROPERTIES
            RUNTIME_OUTPUT_DIRECTORY "${convolver_window_test_dir}")
        if(convolver_window_faces)
            add_dependencies(convolver_vst3_x11_host ${convolver_window_faces})
        endif()
        # Each face in that host under a virtual display of its own, at
        # 100%, 150% and 200%, used through the accessibility interface,
        # the pointer and the keyboard (tests/window/faces_test.py says
        # what it needs). PyGObject comes with the system's Python, not
        # with one installed beside it, so that one is looked for first.
        set(faces_python "${Python3_EXECUTABLE}")
        foreach(candidate IN ITEMS /usr/bin/python3 /usr/bin/python3.14 /usr/bin/python3.13
                /usr/bin/python3.12 /usr/bin/python3.11 /usr/bin/python3.10)
            if(EXISTS "${candidate}")
                execute_process(COMMAND "${candidate}" -c
                    "import gi; gi.require_version('Atspi', '2.0'); from gi.repository import Atspi"
                    RESULT_VARIABLE faces_python_failed OUTPUT_QUIET ERROR_QUIET)
                if(NOT faces_python_failed)
                    set(faces_python "${candidate}")
                    break()
                endif()
            endif()
        endforeach()
        foreach(face IN LISTS convolver_window_faces)
            string(REPLACE "convolver_window_" "" face_name "${face}")
            foreach(percent IN ITEMS 100 150 200)
                math(EXPR whole "${percent} / 100")
                math(EXPR tenths "${percent} % 100 / 10")
                add_test(NAME window.face.${face_name}.${percent}
                    COMMAND "${faces_python}" "${PROJECT_SOURCE_DIR}/tests/window/faces_test.py"
                        --host "$<TARGET_FILE:convolver_vst3_x11_host>" --face "${face_name}"
                        --scale "${whole}.${tenths}"
                        --keep "${Convolver_BINARY_DIR}/window/faces")
                set_tests_properties(window.face.${face_name}.${percent} PROPERTIES
                    LABELS "vst3;window;real-libraries" TIMEOUT 240)
            endforeach()
        endforeach()
        # Each face once more under GNOME's window manager, where it is
        # installed and can still manage an X11 screen: Mutter composes
        # the screen and tells a toolkit when it has shown a picture,
        # and a toolkit that waits to be told draws nothing more in a
        # window that is not the window manager's (the GTK 4 face did;
        # every run of the journey makes Openbox's screen say the same,
        # so this is the real thing beside the stand-in). Mutter 50
        # manages Wayland alone: started as before it takes no window
        # (Ubuntu 26.04, CI's machine).
        find_program(convolver_mutter mutter)
        set(convolver_mutter_x11 OFF)
        if(convolver_mutter)
            execute_process(COMMAND "${convolver_mutter}" --version
                OUTPUT_VARIABLE convolver_mutter_version ERROR_QUIET)
            execute_process(COMMAND "${convolver_mutter}" --help
                OUTPUT_VARIABLE convolver_mutter_help ERROR_QUIET)
            if(convolver_mutter_version MATCHES "([0-9]+)\\."
                    AND CMAKE_MATCH_1 LESS 50 AND convolver_mutter_help MATCHES "--x11")
                set(convolver_mutter_x11 ON)
            endif()
        endif()
        if(convolver_mutter_x11)
            foreach(face IN LISTS convolver_window_faces)
                string(REPLACE "convolver_window_" "" face_name "${face}")
                add_test(NAME window.face.${face_name}.mutter
                    COMMAND "${faces_python}" "${PROJECT_SOURCE_DIR}/tests/window/faces_test.py"
                        --host "$<TARGET_FILE:convolver_vst3_x11_host>" --face "${face_name}"
                        --window-manager mutter
                        --keep "${Convolver_BINARY_DIR}/window/faces")
                set_tests_properties(window.face.${face_name}.mutter PROPERTIES
                    LABELS "vst3;window;real-libraries" TIMEOUT 240)
            endforeach()
        else()
            message(STATUS "Linux window: no test under GNOME's window manager (needs a mutter before 50, which manages X11)")
        endif()
        # And each face in GNOME's Wayland session, which is what most
        # desktops start: Mutter as the compositor, with the X server it
        # brings for X11 programs (XWayland) and no screen. The host's
        # window and the window program's are X11 windows there too.
        find_program(convolver_xwayland Xwayland)
        if(convolver_mutter AND convolver_xwayland
                AND convolver_mutter_help MATCHES "--headless" AND convolver_mutter_help MATCHES "--virtual-monitor")
            foreach(face IN LISTS convolver_window_faces)
                string(REPLACE "convolver_window_" "" face_name "${face}")
                add_test(NAME window.face.${face_name}.wayland
                    COMMAND "${faces_python}" "${PROJECT_SOURCE_DIR}/tests/window/faces_test.py"
                        --host "$<TARGET_FILE:convolver_vst3_x11_host>" --face "${face_name}"
                        --window-manager mutter-wayland
                        --keep "${Convolver_BINARY_DIR}/window/faces")
                set_tests_properties(window.face.${face_name}.wayland PROPERTIES
                    LABELS "vst3;window;real-libraries" TIMEOUT 240)
            endforeach()
        else()
            message(STATUS "Linux window: no test in GNOME's Wayland session (needs mutter and Xwayland)")
        endif()
        # The Qt 6 face once more with GTK's file dialog, which Qt shows
        # on a GNOME desktop: another library's dialog on a connection
        # of its own to the X server, in the same process.
        if(convolver_window_qt6_gtk3_dialog AND "convolver_window_qt6" IN_LIST convolver_window_faces)
            add_test(NAME window.face.qt6.gtk-dialog
                COMMAND "${faces_python}" "${PROJECT_SOURCE_DIR}/tests/window/faces_test.py"
                    --host "$<TARGET_FILE:convolver_vst3_x11_host>" --face qt6 --dialog gtk3
                    --keep "${Convolver_BINARY_DIR}/window/faces")
            set_tests_properties(window.face.qt6.gtk-dialog PROPERTIES
                LABELS "vst3;window;real-libraries" TIMEOUT 240)
        endif()
        # The GTK 4 face once more as the one started in the Qt 6
        # face's place: the plug-in tries the Qt 6 program first, which
        # cannot start (the journey says how), as on a desktop without Qt.
        if("convolver_window_qt6" IN_LIST convolver_window_faces
                AND "convolver_window_gtk4" IN_LIST convolver_window_faces)
            add_test(NAME window.face.gtk4.after-qt6
                COMMAND "${faces_python}" "${PROJECT_SOURCE_DIR}/tests/window/faces_test.py"
                    --host "$<TARGET_FILE:convolver_vst3_x11_host>" --face gtk4 --passed-over qt6
                    --keep "${Convolver_BINARY_DIR}/window/faces")
            set_tests_properties(window.face.gtk4.after-qt6 PROPERTIES
                LABELS "vst3;window;real-libraries" TIMEOUT 240)
        endif()
        # And each face with a screen reader at work, where Orca is
        # installed: a finished load's result has to be heard, and a
        # reader changes how a toolkit handles keys. One at a time,
        # as a second Orca for the same user ends at once.
        find_program(convolver_orca orca)
        if(convolver_orca)
            foreach(face IN LISTS convolver_window_faces)
                string(REPLACE "convolver_window_" "" face_name "${face}")
                add_test(NAME window.face.${face_name}.orca
                    COMMAND "${faces_python}" "${PROJECT_SOURCE_DIR}/tests/window/faces_test.py"
                        --host "$<TARGET_FILE:convolver_vst3_x11_host>" --face "${face_name}"
                        --screen-reader
                        --keep "${Convolver_BINARY_DIR}/window/faces")
                set_tests_properties(window.face.${face_name}.orca PROPERTIES
                    LABELS "vst3;window;real-libraries" TIMEOUT 480 RESOURCE_LOCK orca)
            endforeach()
        else()
            message(STATUS "Linux window: no test with a screen reader (needs orca)")
        endif()
    endif()
    find_package(Python3 3.8 REQUIRED COMPONENTS Interpreter)
    if(CONVOLVER_VST3_RUNTIME_VALIDATION)
        add_test(NAME vst3.validator COMMAND "${Python3_EXECUTABLE}"
            "${PROJECT_SOURCE_DIR}/tests/vst3/validate_bundle.py" "$<TARGET_FILE:validator>" "${vst3_bundle}")
        # Extensive mode adds every pairing of 15 speaker arrangements and more automation patterns.
        add_test(NAME vst3.validator.extensive COMMAND "${Python3_EXECUTABLE}"
            "${PROJECT_SOURCE_DIR}/tests/vst3/validate_bundle.py" "$<TARGET_FILE:validator>" -e "${vst3_bundle}")
        set_tests_properties(vst3.validator vst3.validator.extensive
            PROPERTIES LABELS "vst3;real-libraries" TIMEOUT 180)
        # COMPAT-1: presets kept from published releases, restored by the bundle
        # as a host loads it, must reproduce the audio those releases rendered.
        # Like the validator, the program loads the bundle from its file, so it
        # is not instrumented and needs runtime validation.
        set(vst3_render_sdk_sources "${SDK_ROOT}/public.sdk/source/common/memorystream.cpp")
        if(APPLE)
            list(APPEND vst3_render_sdk_sources "${SDK_ROOT}/public.sdk/source/vst/hosting/module_mac.mm")
        elseif(WIN32)
            list(APPEND vst3_render_sdk_sources "${SDK_ROOT}/public.sdk/source/vst/hosting/module_win32.cpp")
        else()
            list(APPEND vst3_render_sdk_sources "${SDK_ROOT}/public.sdk/source/vst/hosting/module_linux.cpp")
        endif()
        # CI-107: the SDK's sources compile as published, without our warnings.
        set_source_files_properties(${vst3_render_sdk_sources} PROPERTIES COMPILE_OPTIONS
            "$<IF:$<CXX_COMPILER_ID:MSVC>,/w,-w>")
        if(APPLE)
            set_property(SOURCE "${SDK_ROOT}/public.sdk/source/vst/hosting/module_mac.mm"
                APPEND PROPERTY COMPILE_OPTIONS "-fobjc-arc")
        endif()
        add_executable(convolver_vst3_render "${PROJECT_SOURCE_DIR}/tests/upgrade/vst3_render.cpp"
            ${vst3_render_sdk_sources})
        target_link_libraries(convolver_vst3_render PRIVATE sdk sdk_hosting ${CMAKE_DL_LIBS})
        if(APPLE)
            target_link_libraries(convolver_vst3_render PRIVATE "-framework Cocoa")
        elseif(MSVC)
            target_link_options(convolver_vst3_render PRIVATE
                "/MANIFEST:EMBED" "/MANIFESTINPUT:${PROJECT_SOURCE_DIR}/tests/vst3/windows-utf8.manifest")
        endif()
        add_test(NAME vst3.upgrade COMMAND "${CMAKE_COMMAND}" -E env "PYTHONDONTWRITEBYTECODE=1"
            "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tests/upgrade/run_upgrade.py"
            --vst3-render "$<TARGET_FILE:convolver_vst3_render>" --vst3-bundle "${vst3_bundle}")
        set_tests_properties(vst3.upgrade PROPERTIES LABELS "vst3;real-libraries;upgrade" TIMEOUT 300)
        # HOST-24: the bundle in Pedalboard, a JUCE host that changes the block
        # size and rate while the plug-in is active; skipped without the
        # pedalboard module (docs/develop/plugin-testing.md#pedalboard).
        if(TARGET convolver_preset_tool)
            add_test(NAME vst3.pedalboard COMMAND "${CMAKE_COMMAND}" -E env "PYTHONDONTWRITEBYTECODE=1"
                "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tests/vst3/pedalboard_tests.py"
                "${vst3_bundle}" "$<TARGET_FILE:convolver_preset_tool>")
            set_tests_properties(vst3.pedalboard PROPERTIES LABELS "vst3;real-libraries;pedalboard"
                TIMEOUT 300 SKIP_RETURN_CODE 77)
        endif()
        # ROBUST-20: unloading the bundle while a leaked instance's freeing
        # thread runs returns, and on Windows the library then unloads on
        # that thread as it ends, where Convolver once joined the thread from
        # itself; with 1.0.0's packaged presets (resolved from TEST-27's store).
        add_test(NAME vst3.unload COMMAND "${CMAKE_COMMAND}" -E env "PYTHONDONTWRITEBYTECODE=1"
            "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tests/upgrade/store.py"
            run --release 1.0.0 --
            "$<TARGET_FILE:convolver_vst3_render>" --unload-leaked "${vst3_bundle}"
            @package/examples/identity-48000-stereo/identity-48000-stereo.vstpreset
            @package/examples/echo-48000-stereo/echo-48000-stereo.vstpreset)
        set_tests_properties(vst3.unload PROPERTIES LABELS "vst3;real-libraries" TIMEOUT 120)
        add_dependencies(check convolver_vst3_render)
    else()
        message(STATUS "VST3 runtime validation and moduleinfo loading disabled: developer build only")
    endif()
    set_tests_properties(vst3.adapter PROPERTIES LABELS "vst3;real-libraries" TIMEOUT 180)
    # PLUG-1: the plug-in must not share an FFTW planner with its host process.
    add_test(NAME vst3.fft_symbols COMMAND "${Python3_EXECUTABLE}"
        "${PROJECT_SOURCE_DIR}/tests/vst3/fft_symbols.py" "${fft_backend}" "$<TARGET_FILE:convolver_vst3>")
    set_tests_properties(vst3.fft_symbols PROPERTIES LABELS "vst3;real-libraries" SKIP_RETURN_CODE 77)
    # PLUG-4: the bundle's class IDs, vendor and bundle identifier come from the registry.
    set(identity_options "")
    if(CONVOLVER_VST3_RUNTIME_VALIDATION)
        set(identity_options --require-moduleinfo)
    endif()
    add_test(NAME vst3.identities COMMAND "${Python3_EXECUTABLE}"
        "${PROJECT_SOURCE_DIR}/tests/vst3/identities.py" "${PROJECT_SOURCE_DIR}/plugins/identities.json"
        "${SDK_ROOT}" "${vst3_bundle}" ${identity_options})
    set_tests_properties(vst3.identities PROPERTIES LABELS "vst3;real-libraries")
    # REL-31: the installer's reader, on the bundle's own moduleinfo.json when
    # the SDK wrote one, and on copies laid out as hosts and people may leave them.
    set(reader_options "")
    if(CONVOLVER_VST3_RUNTIME_VALIDATION)
        set(reader_options --bundle "${vst3_bundle}" --version "${Convolver_VERSION}")
    endif()
    add_test(NAME vst3.moduleinfo_reader COMMAND "${Python3_EXECUTABLE}"
        "${PROJECT_SOURCE_DIR}/tests/vst3/moduleinfo_reader_tests.py"
        "$<TARGET_FILE:convolver_vst3_moduleinfo_reader>" ${reader_options})
    set_tests_properties(vst3.moduleinfo_reader PROPERTIES LABELS "vst3")
    # REL-55: the installer's check for files in use, on files held the ways
    # a host, a reader and a running program hold them (on Windows).
    add_test(NAME vst3.install_probe COMMAND "${Python3_EXECUTABLE}"
        "${PROJECT_SOURCE_DIR}/tests/vst3/install_probe_tests.py" "$<TARGET_FILE:convolver_vst3_install_probe>")
    set_tests_properties(vst3.install_probe PROPERTIES LABELS "vst3")
    add_dependencies(check convolver_vst3 convolver_vst3_tests convolver_vst3_sync validator
        convolver_vst3_moduleinfo_reader convolver_vst3_install_probe)
    foreach(target IN ITEMS convolver_vst3_editor_tests convolver_vst3_x11_host)
        if(TARGET ${target})
            add_dependencies(check ${target})
        endif()
    endforeach()
endif()

if(CONVOLVER_BUILD_IO)
    if(CONVOLVER_BUILD_TESTS)
        # The SDK-free writer against Steinberg's PresetFile, both directions.
        convolver_vst3_test_program(convolver_vst3_preset_format
            "${PROJECT_SOURCE_DIR}/tests/vst3/preset_format_tests.cpp")
        target_link_libraries(convolver_vst3_preset_format PRIVATE convolver_presets)
        add_test(NAME vst3.preset_format COMMAND convolver_vst3_preset_format)
        set_tests_properties(vst3.preset_format PROPERTIES LABELS "vst3;real-libraries")
        add_dependencies(check convolver_vst3_preset_format)
        # Presets from convolver-preset, opened by the real adapter after their
        # filter files are gone.
        if(TARGET convolver_preset_tool)
            add_test(NAME vst3.preset COMMAND "${Python3_EXECUTABLE}"
                "${PROJECT_SOURCE_DIR}/tests/vst3/preset_tests.py"
                "$<TARGET_FILE:convolver_preset_tool>" "$<TARGET_FILE:convolver_vst3_tests>")
            # The adapter test program runs only its preset cases here (CI-78);
            # sanitizer builds still allow more time.
            if(CONVOLVER_SANITIZERS)
                set(vst3_preset_timeout 300)
            else()
                set(vst3_preset_timeout 120)
            endif()
            set_tests_properties(vst3.preset PROPERTIES LABELS "vst3;real-libraries"
                TIMEOUT ${vst3_preset_timeout})
        endif()
        # PLUG-2: the shared harness, comparing with the oracle and the CLI renders
        # that examples.first_use leaves behind.
        if(TARGET convolver_cli AND CONVOLVER_BUILD_NATIVE)
            convolver_vst3_test_program(convolver_vst3_harness
                "${PROJECT_SOURCE_DIR}/tests/vst3/harness_tests.cpp")
            target_link_libraries(convolver_vst3_harness PRIVATE convolver_test_harness Convolver::io sdk_hosting)
            add_test(NAME vst3.harness COMMAND convolver_vst3_harness
                "${PROJECT_BINARY_DIR}/first-use/fixtures.txt")
            set_tests_properties(vst3.harness PROPERTIES LABELS "vst3;real-libraries;plug2"
                TIMEOUT 300 FIXTURES_REQUIRED first_use_renders)
            add_dependencies(check convolver_vst3_harness)
            # PLUG-7: lifecycle sequences against the reference model.
            convolver_vst3_test_program(convolver_vst3_lifecycle
                "${PROJECT_SOURCE_DIR}/tests/vst3/lifecycle_tests.cpp")
            target_link_libraries(convolver_vst3_lifecycle PRIVATE convolver_test_lifecycle convolver_test_load_timing
            sdk_hosting ${CMAKE_DL_LIBS})
            add_test(NAME vst3.lifecycle COMMAND convolver_vst3_lifecycle ${CONVOLVER_LIFECYCLE_LENGTH})
            # COST: about 100 s on Windows CI, so ctest --parallel starts it first (CI-9).
            # TIMEOUT as au.lifecycle and lv2.lifecycle have: the Intel macOS candidate
            # took 124 to 221 s in ten passing runs and exceeded 300 on a slow runner (CI-50).
            set_tests_properties(vst3.lifecycle PROPERTIES LABELS "vst3;real-libraries;plug7" TIMEOUT 600
                COST 100)
            # The loading-responsiveness timings (TODO.md).
            add_test(NAME vst3.load_timing COMMAND convolver_vst3_lifecycle --load-timing
                "${PROJECT_BINARY_DIR}/vst3-load-timing")
            # Alone, so that other tests do not take its machine (RUN_SERIAL);
            # skipped, not passed, when an entry did not qualify (PERF-10).
            set_tests_properties(vst3.load_timing PROPERTIES LABELS "vst3;real-libraries;timing"
                TIMEOUT 600 RUN_SERIAL TRUE SKIP_RETURN_CODE 77)
            add_dependencies(check convolver_vst3_lifecycle)
        endif()
        # Tracktion pluginval: an independent (JUCE) host, downloaded separately.
        if(CONVOLVER_PLUGINVAL)
            # TEST-32: a bundle with the Linux window is validated with each
            # window program in turn, pluginval's editor tests included; the
            # test also requires the program's window to have been shown.
            if(CONVOLVER_BUILD_LINUX_WINDOW AND convolver_window_faces)
                foreach(face IN LISTS convolver_window_faces)
                    string(REPLACE "convolver_window_" "" face_name "${face}")
                    add_test(NAME vst3.pluginval.${face_name} COMMAND "${Python3_EXECUTABLE}"
                        "${PROJECT_SOURCE_DIR}/tests/vst3/pluginval_tests.py" window
                        "${CONVOLVER_PLUGINVAL}" "${vst3_bundle}" ${face_name} ${CONVOLVER_PLUGINVAL_ARGS})
                    set_tests_properties(vst3.pluginval.${face_name} PROPERTIES
                        LABELS "vst3;window;real-libraries;pluginval" TIMEOUT 600)
                endforeach()
            else()
                add_test(NAME vst3.pluginval COMMAND "${Python3_EXECUTABLE}"
                    "${PROJECT_SOURCE_DIR}/tests/vst3/pluginval_tests.py" validate
                    "${CONVOLVER_PLUGINVAL}" "${vst3_bundle}" ${CONVOLVER_PLUGINVAL_ARGS})
                set_tests_properties(vst3.pluginval PROPERTIES LABELS "vst3;real-libraries;pluginval" TIMEOUT 600)
            endif()
            if(TARGET convolver_preset_tool)
                add_test(NAME vst3.pluginval.acceptance COMMAND "${Python3_EXECUTABLE}"
                    "${PROJECT_SOURCE_DIR}/tests/vst3/pluginval_tests.py" acceptance
                    "${CONVOLVER_PLUGINVAL}" "${vst3_bundle}" "$<TARGET_FILE:convolver_preset_tool>")
                # pluginval 1 has no `test` command, so the acceptance test skips itself.
                set_tests_properties(vst3.pluginval.acceptance PROPERTIES
                    LABELS "vst3;real-libraries;pluginval" TIMEOUT 600 SKIP_RETURN_CODE 77)
            endif()
            # TEST-34: a desktop has one keyboard focus. pluginval's window took
            # it from vst3.editor's, which then failed, so on Windows, where that
            # was seen, the two do not run at the same time.
            if(WIN32 AND TEST vst3.editor)
                set_property(TEST vst3.editor vst3.pluginval APPEND PROPERTY RESOURCE_LOCK keyboard_focus)
            endif()
        endif()
    endif()
endif()

# CI-9: everything the vst3.* tests and their examples.first_use fixture run,
# so a job that runs only `ctest -L vst3` can build this rather than every test
# (as convolver_lv2_tests does for LV2). A test whose program is missing here
# fails (CTest cannot find it, or its script reports it), so add a new test's target.
if(CONVOLVER_BUILD_TESTS)
    add_custom_target(convolver_vst3_suite)
    add_dependencies(convolver_vst3_suite convolver_vst3 validator convolver_vst3_tests
        convolver_vst3_moduleinfo_reader convolver_vst3_install_probe)
    foreach(target IN ITEMS convolver_vst3_preset_format convolver_vst3_harness
            convolver_vst3_sync convolver_vst3_lifecycle convolver_vst3_render convolver_vst3_editor_tests
            convolver_preset_tool convolver_cli)
        if(TARGET ${target})
            add_dependencies(convolver_vst3_suite ${target})
        endif()
    endforeach()
endif()

# PLUG-112, VST3-13: everything the tests labelled "window" run, for the
# CI job that builds the opt-in Linux window.
if(CONVOLVER_BUILD_TESTS AND CONVOLVER_BUILD_LINUX_WINDOW AND TARGET convolver_window_tests)
    add_custom_target(convolver_window_suite)
    add_dependencies(convolver_window_suite convolver_vst3 convolver_window_tests
        convolver_window_scripted ${convolver_window_faces})
    foreach(target IN ITEMS convolver_vst3_editor_tests convolver_vst3_x11_host
            convolver_vst3_window_programs)
        if(TARGET ${target})
            add_dependencies(convolver_window_suite ${target})
        endif()
    endforeach()
endif()

if(CONVOLVER_BUILD_TESTS AND CONVOLVER_PACKAGE_PLUGINS)
    convolver_vst3_test_program(convolver_vst3_package_probe
        "${PROJECT_SOURCE_DIR}/tests/vst3/package_probe.cpp")
    target_link_libraries(convolver_vst3_package_probe PRIVATE sdk_hosting)
    # VST3-13: on Linux the probe loads the packaged bundle as a host does,
    # with the SDK's own loader (as the SDK builds its validator), and checks
    # that playing a saved project needs nothing of a desktop.
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        target_sources(convolver_vst3_package_probe PRIVATE
            "${SDK_ROOT}/public.sdk/source/vst/hosting/module_linux.cpp")
        # CI-107: the SDK's sources compile as published, without our warnings.
        set_source_files_properties("${SDK_ROOT}/public.sdk/source/vst/hosting/module_linux.cpp"
            PROPERTIES COMPILE_OPTIONS "-w")
        target_compile_definitions(convolver_vst3_package_probe PRIVATE CONVOLVER_PROBE_LOADS_BUNDLE)
    endif()
endif()

# The plug-in's credits (PLUG-5): NOTICE.txt in the bundle's resources, with
# the VST trademark wording from its one source, packaging/trademarks/vst.json.
file(READ "${PROJECT_SOURCE_DIR}/packaging/trademarks/vst.json" vst_trademarks)
string(JSON CONVOLVER_VST_SUPPORT GET "${vst_trademarks}" support)
string(JSON CONVOLVER_VST_NOTICE GET "${vst_trademarks}" notice)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/packaging/trademarks/vst.json")
# Outside macOS the plug-in contains libsndfile, whose Apple ALAC code is
# Apache-2.0, so it is distributed as GPL-3.0-or-later (jrp, 5 December 2026;
# licenses/Convolver-libsndfile.txt in the packages).
if(APPLE)
    set(CONVOLVER_VST_LICENCE [=[Convolver is licensed under the GNU General Public License version 2 or (at
your option) any later version (GPL-2.0-or-later). This plug-in is built with
Steinberg's VST 3 SDK, which is licensed under the MIT licence. Packages hold
both licences in licenses/ (Convolver.txt and vst3sdk.txt). The corresponding
source is at the address above, including the exact VST 3 SDK release this
plug-in was built with (packaging/release-policy.json).]=])
else()
    set(CONVOLVER_VST_LICENCE [=[Convolver's own source code is licensed under the GNU General Public License
version 2 or (at your option) any later version (GPL-2.0-or-later). This
plug-in is built with Steinberg's VST 3 SDK, which is licensed under the MIT
licence, and with libsndfile (LGPL-2.1-or-later), which includes Apple's ALAC
code (Copyright (c) 2011 Apple Inc.) under the Apache License 2.0. That
licence is compatible with version 3 of the GPL but not version 2, so this
plug-in as a whole is distributed under the GNU General Public License
version 3 or (at your option) any later version (GPL-3.0-or-later). Packages
hold these licences in licenses/ (GPL-3.0.txt, Convolver.txt, vst3sdk.txt,
libsndfile.txt, Apache-2.0.txt and Convolver-libsndfile.txt). The
corresponding source is at the address above, including the exact VST 3 SDK
and libsndfile releases this plug-in was built with
(packaging/release-policy.json).]=])
    if(CONVOLVER_BUILD_LINUX_WINDOW)
        # VST3-13: the window programs are in the bundle and contain none
        # of the above; the toolkits they use are the computer's own.
        string(APPEND CONVOLVER_VST_LICENCE [=[


The window programs beside this plug-in's library (convolver-window-qt6 and
convolver-window-gtk4) are Convolver's own code, under GPL-2.0-or-later, and
contain none of the libraries above. Each uses the Qt 6 or GTK 4 installed on
the computer, under that library's own licence; neither is part of this
package.]=])
    endif()
endif()
configure_file(NOTICE.txt.in "${CMAKE_CURRENT_BINARY_DIR}/NOTICE.txt" @ONLY)
# PLUG-45: the Try an Example filters, where the window has the menu that
# lists them (macOS and Windows), before the bundle is signed.
set(vst3_try_examples)
if(APPLE OR WIN32)
    convolver_try_examples_copy(convolver_vst3 vst3_try_examples "${vst3_bundle}/Contents")
endif()
add_custom_command(TARGET convolver_vst3 POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy "${CMAKE_CURRENT_BINARY_DIR}/NOTICE.txt"
        "${vst3_bundle}/Contents/Resources/NOTICE.txt"
    ${vst3_try_examples}
    VERBATIM)
# Preview candidates keep the plug-in's debugging symbols outside the bundle
# (CONVOLVER_DEBUG_SYMBOLS), before the bundle is signed below.
convolver_keep_symbols(convolver_vst3 SDK_STRIPPED)
if(APPLE)
    # SDK 3.8.1 seals the bundle before moduleinfotool adds moduleinfo.json.
    # Seal the complete resources last, and verify without loading the bundle.
    add_custom_command(TARGET convolver_vst3 POST_BUILD
        COMMAND codesign --force --sign - --timestamp=none "$<TARGET_BUNDLE_DIR:convolver_vst3>"
        COMMAND codesign --verify --deep --strict "$<TARGET_BUNDLE_DIR:convolver_vst3>"
        VERBATIM)
endif()

# DIAG-1: each test's Convolver log, and the recent filters beside it, in a
# folder of its own in the build folder (CI-76). vst3.adapter and vst3.preset
# read what their log gained and that no other process wrote to it meanwhile
# (CI-28); vst3.adapter and vst3.editor count the recent filters. Deferred
# to the end of this folder, after its last test.
cmake_language(DEFER CALL convolver_test_logs)

# CI-46: the warnings the core, the Audio Unit and the LV2 plug-in build
# with, for the adapter, the bundle and every program that compiles them. The
# SDK's directory is SYSTEM and its headers are included as system headers
# (SDK_ROOT below), so its warnings stay its own
# (docs/develop/build.md#compilers-and-ci-machines).
foreach(target IN ITEMS convolver_vst3 convolver_vst3_test_adapter convolver_vst3_tests
        convolver_vst3_sync convolver_vst3_preset_format convolver_vst3_harness
        convolver_vst3_lifecycle convolver_vst3_render convolver_vst3_package_probe
        convolver_vst3_editor_tests convolver_vst3_x11_host convolver_vst3_restore_benchmark
        convolver_vst3_moduleinfo_reader convolver_vst3_install_probe)
    if(TARGET ${target})
        target_include_directories(${target} SYSTEM PRIVATE "${SDK_ROOT}")
        convolver_warnings(${target})
    endif()
endforeach()

# The adapter as the tests' library compiles it, and the tests. The bundle's own
# sources and the SDK's libraries are not compiled with the sanitizers: the
# SDK's tools (validator, moduleinfotool) link those libraries without the
# runtimes. The bundle still links the instrumented core.
convolver_sanitize(convolver_vst3_test_adapter convolver_vst3_tests convolver_vst3_sync
    convolver_vst3_preset_format convolver_vst3_harness convolver_vst3_lifecycle
    convolver_vst3_package_probe convolver_vst3_editor_tests convolver_vst3_x11_host
    convolver_vst3_moduleinfo_reader convolver_vst3_moduleinfo_parser convolver_vst3_install_probe)
