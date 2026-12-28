# SPDX-License-Identifier: GPL-2.0-or-later
# VST3-53, temporary: what Narrator says after a menu closes.
cmake_minimum_required(VERSION 3.24)
project(narrator_try CXX)
set(CMAKE_CXX_STANDARD 20)
add_executable(narrator_try narrator_try.cpp ../../../plugins/vst3/editor_win_access.cpp)
target_include_directories(narrator_try PRIVATE ../../../plugins/vst3 ../../../plugins
                                                ../../../portable)
target_link_libraries(narrator_try PRIVATE user32 gdi32 comctl32 ole32 oleaut32 oleacc
                                           uiautomationcore uuid)
if(MSVC)
    target_compile_options(narrator_try PRIVATE /EHsc /Zc:__cplusplus /utf-8)
endif()
