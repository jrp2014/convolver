# SPDX-License-Identifier: GPL-2.0-or-later
cmake_minimum_required(VERSION 3.20)
project(report_lifetime LANGUAGES CXX)
add_executable(report_lifetime probe.cpp)
target_compile_features(report_lifetime PRIVATE cxx_std_20)
