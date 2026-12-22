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
add_library(convolver_window_program STATIC program.cpp)
target_link_libraries(convolver_window_program PUBLIC convolver_window_messages
    PRIVATE ${CMAKE_DL_LIBS})
set_target_properties(convolver_window_program PROPERTIES POSITION_INDEPENDENT_CODE ON)
convolver_warnings(convolver_window_program)
convolver_sanitize(convolver_window_messages convolver_window_program)

if(CONVOLVER_BUILD_TESTS)
    # A window program without a window, which the tests of the plug-in's
    # side start: beside each test program, where the plug-in's side looks,
    # so those tests share a folder (plugins/vst3 puts its view test there).
    set(convolver_window_test_dir "${Convolver_BINARY_DIR}/window-tests")
    set(convolver_window_test_dir "${convolver_window_test_dir}" PARENT_SCOPE)
    add_executable(convolver_window_scripted "${PROJECT_SOURCE_DIR}/tests/window/scripted_program.cpp")
    set_target_properties(convolver_window_scripted PROPERTIES OUTPUT_NAME convolver-window-scripted)
    target_link_libraries(convolver_window_scripted PRIVATE convolver_window_messages Convolver::host)
    target_include_directories(convolver_window_scripted PRIVATE "${PROJECT_SOURCE_DIR}/portable")
    add_executable(convolver_window_tests "${PROJECT_SOURCE_DIR}/tests/window/window_tests.cpp")
    target_link_libraries(convolver_window_tests PRIVATE convolver_window_program)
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
