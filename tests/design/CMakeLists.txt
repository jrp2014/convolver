# SPDX-License-Identifier: GPL-2.0-or-later
# PLUG-101, step 0 of the filter banks plan: Option E laid out with each
# system's own controls, measured and drawn (option_e_probe.mm on macOS,
# option_e_probe_win.cpp on Windows; docs/develop/plugin-testing.md#option-e-sizing-probe).
# A design tool the regression workflow runs, not a CTest test.
if(APPLE)
    # Compiled as CXX, as the plug-in windows' .mm files are.
    add_executable(convolver_option_e_probe option_e_probe.mm)
    set_source_files_properties(option_e_probe.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
    target_link_libraries(convolver_option_e_probe PRIVATE "-framework AppKit")
elseif(WIN32)
    add_executable(convolver_option_e_probe option_e_probe_win.cpp)
    target_compile_definitions(convolver_option_e_probe PRIVATE UNICODE _UNICODE)
    # The mock-ups' words are UTF-8 (−, ·, ✓).
    if(MSVC)
        target_compile_options(convolver_option_e_probe PRIVATE /utf-8)
    endif()
    target_link_libraries(convolver_option_e_probe PRIVATE comctl32 gdi32 user32 oleacc ole32 oleaut32)
endif()
if(TARGET convolver_option_e_probe)
    set_target_properties(convolver_option_e_probe PROPERTIES CXX_STANDARD 20 CXX_EXTENSIONS OFF)
endif()
