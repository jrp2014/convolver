# SPDX-License-Identifier: GPL-2.0-or-later
cmake_minimum_required(VERSION 3.20)
project(WinPaintTrial LANGUAGES CXX)
add_executable(win_paint_trial trial.cpp)
target_compile_features(win_paint_trial PRIVATE cxx_std_20)
target_include_directories(win_paint_trial PRIVATE "${CMAKE_SOURCE_DIR}/../../../build/paint-generated")
target_link_libraries(win_paint_trial PRIVATE user32 gdi32)
