# SPDX-License-Identifier: GPL-2.0-or-later
cmake_minimum_required(VERSION 3.20)
# PLUG-15: every Mac build targets the macOS the packages are built for, unless
# the command line or MACOSX_DEPLOYMENT_TARGET says otherwise. CMake reads it
# before the first project() (its CMAKE_OSX_DEPLOYMENT_TARGET documentation).
# scripts/release/contract.py reads the version from the set() line (CI-114).
if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Darwin" AND NOT DEFINED CMAKE_OSX_DEPLOYMENT_TARGET AND
   NOT DEFINED ENV{MACOSX_DEPLOYMENT_TARGET})
    set(CMAKE_OSX_DEPLOYMENT_TARGET "15.0" CACHE STRING "Oldest macOS the binaries run on")
endif()
include(cmake/ConvolverVersion.cmake)
project(Convolver VERSION ${CONVOLVER_VERSION} LANGUAGES CXX)

# Apple's linker can resolve an archive regardless of its position. Let
# CMake list it just once, including in the plug-ins and SDK helpers that
# set their own policy versions with cmake_minimum_required() (CI-148).
if(APPLE AND POLICY CMP0156)
    cmake_policy(SET CMP0156 NEW)
    set(CMAKE_POLICY_DEFAULT_CMP0156 NEW)
endif()

set(CONVOLVER_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
set(CONVOLVER_BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}")
include(cmake/ConvolverBuildVersion.cmake)
include(cmake/ConvolverIdentities.cmake)
include(cmake/ConvolverDebugSymbols.cmake)
add_custom_target(convolver_build_version
    COMMAND "${CMAKE_COMMAND}" "-DCONVOLVER_SOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}"
        "-DCONVOLVER_BINARY_DIR=${CMAKE_CURRENT_BINARY_DIR}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/ConvolverBuildVersion.cmake"
    BYPRODUCTS "${CMAKE_CURRENT_BINARY_DIR}/generated/convolver_version.hpp"
    VERBATIM)

include(CMakeDependentOption)
include(GNUInstallDirs)
set(convolver_top_level OFF)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    set(convolver_top_level ON)
    include(CTest)
endif()
set(convolver_testing_allowed ON)
if(DEFINED BUILD_TESTING AND NOT BUILD_TESTING)
    set(convolver_testing_allowed OFF)
endif()
cmake_dependent_option(CONVOLVER_BUILD_TESTS "Build Convolver tests" ${convolver_top_level} "convolver_testing_allowed" OFF)
if(CONVOLVER_BUILD_TESTS)
    enable_testing()
endif()
option(CONVOLVER_PACKAGE_PLUGINS "Stage VST3/tools/examples for distribution" OFF)
option(CONVOLVER_BUILD_VST3 "Build the optional VST3 adapter (requires SDK)" OFF)
option(CONVOLVER_BUILD_LINUX_WINDOW "Build the Linux plug-in window: the window programs the VST3 plug-in starts (VST3-13)" OFF)
option(CONVOLVER_BUILD_LV2 "Build the optional LV2 adapter (requires the lv2 headers; tests need lilv)" OFF)
option(CONVOLVER_BUILD_AU "Build the optional Audio Unit adapter (macOS; requires AudioUnitSDK)" OFF)
option(CONVOLVER_BUILD_NATIVE "Build the portable FFT/libsndfile core and CLI" ON)
option(CONVOLVER_SANITIZERS "Instrument native targets with ASan and UBSan" OFF)
# CI sets CONVOLVER_WARNINGS_AS_ERRORS=ON in the environment of every workflow
# that compiles (CI-107), so a new warning fails the run; a user's own build,
# perhaps with a newer compiler, only warns.
set(convolver_warnings_as_errors_default OFF)
if("$ENV{CONVOLVER_WARNINGS_AS_ERRORS}")
    set(convolver_warnings_as_errors_default ON)
endif()
option(CONVOLVER_WARNINGS_AS_ERRORS "Treat compiler warnings in Convolver's own sources as errors"
    ${convolver_warnings_as_errors_default})
# CI-107: the warnings Convolver's own targets build with, and which are
# fixed rather than silenced (docs/develop/build.md#compilers-and-ci-machines).
# Third-party code keeps its own: the SDK headers are included as system
# headers and PFFFT and Ooura compile with -w.
function(convolver_warnings target)
    if(MSVC)
        # /permissive- is a C++ option; the language test works with Ninja
        # and Makefiles, while Visual Studio projects give a mixed target's
        # C files (PFFFT) the C++ options anyway, which is harmless. Beyond
        # /W4, the off-by-default warnings for narrowing (C4242, C4254),
        # a function that hides a virtual one or a class with virtual
        # functions and a non-virtual destructor (C4263, C4265), an unsigned
        # negative constant comparison (C4287), sign extension (C4826)
        # and casts of string literals (C4905, C4906).
        target_compile_options(${target} PRIVATE /W4 $<$<COMPILE_LANGUAGE:CXX>:/permissive-> /utf-8
            /w14242 /w14254 /w14263 /w14265 /w14287 /w14826 /w14905 /w14906)
        if(CONVOLVER_WARNINGS_AS_ERRORS)
            target_compile_options(${target} PRIVATE /WX)
        endif()
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion
            -Wsign-conversion -Wcast-qual -Wformat=2 -Wimplicit-fallthrough -Wundef
            $<$<COMPILE_LANGUAGE:CXX>:-Woverloaded-virtual -Wold-style-cast -Wextra-semi
                -Wzero-as-null-pointer-constant>)
        if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
            # GCC's -Wnon-virtual-dtor also blames the VST3 SDK's interfaces,
            # which are released through their reference count and never
            # deleted through a base pointer; Clang's checks our own classes.
            target_compile_options(${target} PRIVATE -Wcomma -Wunreachable-code
                $<$<COMPILE_LANGUAGE:CXX>:-Wnon-virtual-dtor>)
        else()
            target_compile_options(${target} PRIVATE -Wduplicated-cond -Wduplicated-branches -Wlogical-op)
        endif()
        if(CONVOLVER_WARNINGS_AS_ERRORS)
            target_compile_options(${target} PRIVATE -Werror)
        endif()
    endif()
endfunction()
# CONVOLVER_SANITIZERS for the targets each plug-in folder adds: the adapter,
# its SDK and its tests are compiled with the same instrumentation as the core
# (jrp's review of 0.5.5: the Audio Unit adapter was only linked with it).
# The link options come with Convolver::host.
function(convolver_sanitize)
    if(CONVOLVER_SANITIZERS)
        foreach(target IN LISTS ARGN)
            if(TARGET ${target})
                target_compile_options(${target} PRIVATE -fsanitize=address,undefined
                    -fno-sanitize-recover=all -fno-omit-frame-pointer $<$<CONFIG:Debug>:-O1>)
            endif()
        endforeach()
    endif()
endfunction()
# DIAG-1, CI-76: each test that loads a plug-in writes the Convolver log in
# the build folder, never the user's, each in a folder of its own
# (test-logs/<test>/convolver-tests.log, which CI's evidence collects). With
# CONVOLVER_LOG set, the plug-ins keep the recent filters beside the log
# (recent-filters.txt; PLUG-29 puts them elsewhere only without it), so
# tests that shared a folder shared that list too: vst3.editor, which counts
# it, failed when another test (vst3.adapter and vst3.preset load lists)
# added a filter meanwhile. With
# no arguments, every test of the calling folder: a plug-in folder defers the
# call (cmake_language(DEFER CALL convolver_test_logs)), so it runs after the
# folder's last add_test and set_tests_properties. A test that sets
# CONVOLVER_LOG through ENVIRONMENT or ENVIRONMENT_MODIFICATION stops the
# configuration.
# CI-82: vst3.lifecycle and au.lifecycle open tens of thousands of instances,
# and on macOS writing each log line took most of their time. They read none
# of it, so their log file is off (an empty CONVOLVER_LOG); the lines are still
# composed. Windows cannot hold an empty variable, so there they write the file.
function(convolver_test_logs)
    if(ARGN)
        set(tests ${ARGN})
    else()
        get_property(tests DIRECTORY PROPERTY TESTS)
    endif()
    foreach(test IN LISTS tests)
        foreach(property IN ITEMS ENVIRONMENT ENVIRONMENT_MODIFICATION)
            get_test_property(${test} ${property} environment)
            if(environment MATCHES "CONVOLVER_LOG")
                message(FATAL_ERROR "${test} sets CONVOLVER_LOG itself (${property}); "
                    "convolver_test_logs() gives each test its own log and recent-filters.txt (CI-76)")
            endif()
        endforeach()
        set(log "${CMAKE_CURRENT_BINARY_DIR}/test-logs/${test}/convolver-tests.log")
        if(test MATCHES "^(vst3|au)\\.lifecycle$" AND NOT WIN32)
            set(log "")
        endif()
        set_property(TEST ${test} APPEND PROPERTY ENVIRONMENT "CONVOLVER_LOG=${log}")
    endforeach()
endfunction()
# PLUG-7: lifecycle sequences are enumerated up to this many operations after
# each start; LV2, with its worker operations, has about twice as many to
# choose from. Sanitizers make each sequence ten to twenty times slower, so
# their builds enumerate one fewer (docs/develop/plugin-testing.md#lifecycle-sequences-plug-7).
if(CONVOLVER_SANITIZERS)
    set(CONVOLVER_LIFECYCLE_LENGTH 3)
    set(CONVOLVER_LV2_LIFECYCLE_LENGTH 2)
else()
    set(CONVOLVER_LIFECYCLE_LENGTH 4)
    set(CONVOLVER_LV2_LIFECYCLE_LENGTH 3)
endif()
option(CONVOLVER_BUILD_IO "Build the libsndfile/configuration adapter" ON)
option(CONVOLVER_BUILD_CLI "Build the command-line renderer" ${CONVOLVER_BUILD_IO})
option(CONVOLVER_PACKAGE_TESTS "Test installed and source-tree consumers" ON)
option(CONVOLVER_DOCUMENTATION_TESTS "Check historical documentation integrity" ${CONVOLVER_BUILD_IO})
option(CONVOLVER_BUILD_BENCHMARKS "Build the native processing benchmark" OFF)
option(CONVOLVER_BUILD_FUZZERS "Build Clang libFuzzer targets (needs CONVOLVER_BUILD_IO)" OFF)
set(legacy_default OFF)
if(CONVOLVER_BUILD_IO AND CMAKE_SYSTEM_NAME MATCHES "^(Darwin|Linux)$" AND
   CMAKE_CXX_COMPILER_ID MATCHES "^(AppleClang|Clang)$" AND NOT CMAKE_CROSSCOMPILING)
    set(legacy_default ON)
endif()
option(CONVOLVER_LEGACY_TESTS "Run Clang extraction regression harnesses" ${legacy_default})
# HOST-4: run the Equalizer APO export through Equalizer APO itself (Windows).
# Its Benchmark.exe reads config.txt from the folder in the registry value
# HKLM\SOFTWARE\EqualizerAPO\ConfigPath; set both to a folder made for the test.
set(CONVOLVER_EQUALIZER_APO_BENCHMARK "" CACHE FILEPATH "Optional Equalizer APO Benchmark.exe for export.equalizer_apo.runtime")
set(CONVOLVER_EQUALIZER_APO_CONFIG "" CACHE PATH "Empty folder that Equalizer APO's ConfigPath registry value names")

if(CONVOLVER_BUILD_NATIVE)
    if(CONVOLVER_BUILD_CLI AND NOT CONVOLVER_BUILD_IO)
        message(FATAL_ERROR "CONVOLVER_BUILD_CLI requires CONVOLVER_BUILD_IO; disable CLI for a core-only build.")
    endif()
    list(PREPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
    # AUTO picks Apple's Accelerate on Apple platforms (FFT-3). Elsewhere it
    # picks FFTW, except in plug-in builds: a host process may load other
    # plug-ins that use the same FFTW, and FFTW's planner is not thread-safe, so
    # those use PFFFT, built in (FFT-2). Set FFTW, ACCELERATE, PFFFT or OOURA
    # explicitly to override (FFTW on Apple for wisdom and measured plans).
    # One backend serves every target in a build.
    set(CONVOLVER_FFT_BACKEND "AUTO" CACHE STRING
        "FFT backend: AUTO (ACCELERATE on Apple; elsewhere FFTW, or PFFFT for plug-in builds), FFTW, ACCELERATE, PFFFT or OOURA")
    set_property(CACHE CONVOLVER_FFT_BACKEND PROPERTY STRINGS AUTO FFTW ACCELERATE PFFFT OOURA)
    string(TOUPPER "${CONVOLVER_FFT_BACKEND}" fft_backend)
    set(convolver_plugin_build OFF)
    if(CONVOLVER_BUILD_VST3 OR CONVOLVER_BUILD_LV2 OR CONVOLVER_BUILD_AU)
        set(convolver_plugin_build ON)
    endif()
    if(fft_backend STREQUAL "AUTO")
        if(APPLE)
            set(fft_backend "ACCELERATE")
        elseif(convolver_plugin_build)
            set(fft_backend "PFFFT")
        else()
            set(fft_backend "FFTW")
        endif()
    elseif(fft_backend STREQUAL "FFTW" AND convolver_plugin_build)
        message(WARNING "CONVOLVER_FFT_BACKEND=FFTW in a plug-in build: FFTW's planner is not "
            "thread-safe, and another plug-in or the host may use the same FFTW at the same "
            "time. Use AUTO (PFFFT, or Accelerate on Apple) for plug-ins you distribute.")
    endif()
    # Ooura's transform: the OOURA backend, and PFFFT's for transforms under 32 points.
    set(ooura_source portable/third_party/ooura/fftsg.cpp)
    if(fft_backend STREQUAL "FFTW")
        find_package(ConvolverFFTW REQUIRED)
        set(fft_source portable/fft_fftw.cpp)
        set(fft_library FFTW3::fftw3f)
    elseif(fft_backend STREQUAL "ACCELERATE")
        if(NOT APPLE)
            message(FATAL_ERROR "The Accelerate FFT backend requires an Apple platform.")
        endif()
        set(fft_source portable/fft_accelerate.cpp)
        # Resolve the framework against the consumer's selected SDK at link time.
        set(fft_library "-framework Accelerate")
    elseif(fft_backend STREQUAL "PFFFT")
        # Compile the upstream single-precision C as its own build does by
        # default: SSE without FMA on x86, NEON (which fuses) on 64-bit ARM, static.
        # The C compiler that matches the C++ one, unless one was chosen
        # (CMAKE_C_COMPILER or CC): CMake's own default is cc, often GCC
        # beside a chosen clang++, whose sanitizer runtimes differ.
        if(NOT CMAKE_C_COMPILER AND NOT DEFINED ENV{CC})
            get_filename_component(cxx_dir "${CMAKE_CXX_COMPILER}" DIRECTORY)
            get_filename_component(cxx_name "${CMAKE_CXX_COMPILER}" NAME)
            string(REGEX REPLACE "^clang\\+\\+" "clang" c_name "${cxx_name}")
            string(REGEX REPLACE "^g\\+\\+" "gcc" c_name "${c_name}")
            if(NOT c_name STREQUAL cxx_name AND EXISTS "${cxx_dir}/${c_name}")
                set(CMAKE_C_COMPILER "${cxx_dir}/${c_name}")
            endif()
        endif()
        enable_language(C)
        convolver_debug_information(C)
        include(cmake/ConvolverPffft.cmake)
        set(pffft_c_source ${pffft_dir}/src/pffft.c ${pffft_dir}/src/pffft_common.c)
        set_source_files_properties(portable/fft_pffft.cpp PROPERTIES
            INCLUDE_DIRECTORIES "${pffft_dir}/include"
            COMPILE_DEFINITIONS "CONVOLVER_PFFFT_VERSION=\"${pffft_version}\"")
        set(fft_source portable/fft_pffft.cpp ${ooura_source} ${pffft_c_source})
        set(fft_library "")
        set_source_files_properties(${pffft_c_source} PROPERTIES
            INCLUDE_DIRECTORIES "${pffft_dir}/include/pffft;${pffft_dir}/src"
            COMPILE_DEFINITIONS "_USE_MATH_DEFINES;$<$<C_COMPILER_ID:MSVC>:_CRT_SECURE_NO_WARNINGS>"
            COMPILE_OPTIONS "$<IF:$<C_COMPILER_ID:MSVC>,/w,-w>")
        set_source_files_properties(${ooura_source} PROPERTIES
            COMPILE_OPTIONS "$<IF:$<CXX_COMPILER_ID:MSVC>,/w,-w>")
    elseif(fft_backend STREQUAL "OOURA")
        # Built-in split-radix FFT: no FFT library dependency.
        set(fft_source portable/fft_ooura.cpp ${ooura_source})
        set(fft_library "")
        # Third-party code is compiled as published, without the project's warnings.
        set_source_files_properties(${ooura_source} PROPERTIES
            COMPILE_OPTIONS "$<IF:$<CXX_COMPILER_ID:MSVC>,/w,-w>")
    else()
        message(FATAL_ERROR "CONVOLVER_FFT_BACKEND must be AUTO, FFTW, ACCELERATE, PFFFT or OOURA.")
    endif()
    # FFT-11: MSVC 19.52 on ARM64 produces wrong 16- and 32-point
    # inverses at /O2. Only Ooura needs strict floating point, including
    # when it handles PFFFT's short transforms. Keep optimisation enabled.
    if(CMAKE_CXX_COMPILER_ID STREQUAL "MSVC" AND CMAKE_CXX_COMPILER_ARCHITECTURE_ID STREQUAL "ARM64"
       AND (fft_backend STREQUAL "OOURA" OR fft_backend STREQUAL "PFFFT"))
        set_property(SOURCE ${ooura_source} APPEND PROPERTY COMPILE_OPTIONS /fp:strict)
    endif()
    if(NOT fft_backend STREQUAL "FFTW")
        list(APPEND fft_source portable/fft_estimate_only.cpp)
    endif()
    message(STATUS "Convolver FFT backend: ${fft_backend} (CONVOLVER_FFT_BACKEND=${CONVOLVER_FFT_BACKEND})")
    find_package(Threads REQUIRED)
    add_library(convolver_core STATIC portable/engine.cpp portable/partitions.cpp portable/kernels.cpp portable/attenuation.cpp
        ${fft_source})
    add_library(Convolver::core ALIAS convolver_core)
    set_target_properties(convolver_core PROPERTIES EXPORT_NAME core POSITION_INDEPENDENT_CODE ON)
    target_include_directories(convolver_core PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
    target_compile_features(convolver_core PUBLIC cxx_std_20)
    target_link_libraries(convolver_core PRIVATE ${fft_library} Threads::Threads)
    if(fft_backend STREQUAL "PFFFT")
        # Static linkage: without it pffft.h declares its functions dllimport
        # on Windows. Its symbols stay inside each plug-in, as Ooura's do: the
        # adapters export only their entry points (vst3.fft_symbols checks).
        target_compile_definitions(convolver_core PRIVATE PFFFT_STATIC_DEFINE)
        set_target_properties(convolver_core PROPERTIES C_VISIBILITY_PRESET hidden)
    endif()
    # PERF-4: on x86-64 the multiply-accumulate kernels are also compiled for AVX2
    # with FMA and chosen at run time (portable/kernels.cpp), so release binaries
    # keep the x86-64 baseline. The AVX2 set fuses multiplies with explicit
    # intrinsics; nothing is contracted implicitly (owner's decision, 24 October 2026).
    set(convolver_x86_64 OFF)
    if(APPLE AND CMAKE_OSX_ARCHITECTURES)
        if("x86_64" IN_LIST CMAKE_OSX_ARCHITECTURES)
            set(convolver_x86_64 ON)
        endif()
    elseif(MSVC AND CMAKE_CXX_COMPILER_ARCHITECTURE_ID)
        # The target, not the host: an ARM64 or ARM64EC build on an x64 machine has none.
        if(CMAKE_CXX_COMPILER_ARCHITECTURE_ID STREQUAL "x64")
            set(convolver_x86_64 ON)
        endif()
    elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64|x64)$" AND CMAKE_SIZEOF_VOID_P EQUAL 8)
        set(convolver_x86_64 ON)
    endif()
    option(CONVOLVER_AVX2_KERNELS "Add AVX2+FMA processing kernels chosen at run time (x86-64)" ${convolver_x86_64})
    if(CONVOLVER_AVX2_KERNELS)
        target_sources(convolver_core PRIVATE portable/kernels_avx2.cpp)
        target_compile_definitions(convolver_core PRIVATE CONVOLVER_AVX2_KERNELS)
        # No implicit contraction in either set, even with -march flags added by the
        # user (other targets have only the baseline and keep the default): the baseline stays unfused and the AVX2 set fuses only where its
        # intrinsics say. MSVC and clang-cl get the contraction pragma in
        # portable/kernels.inc; MSVC's /arch:AVX2 already allows FMA instructions.
        if(MSVC)
            set(contract_options "")
            set(avx2_options /arch:AVX2)
            if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
                list(APPEND avx2_options /clang:-mfma) # clang-cl: not implied by every version
            endif()
        elseif(APPLE AND CMAKE_OSX_ARCHITECTURES)
            # One compiler run per architecture: pass the flags to x86_64 only.
            set(contract_options -Xarch_x86_64 -ffp-contract=off)
            set(avx2_options -Xarch_x86_64 -mavx2 -Xarch_x86_64 -mfma ${contract_options})
        else()
            set(contract_options -ffp-contract=off)
            set(avx2_options -mavx2 -mfma ${contract_options})
        endif()
        set_source_files_properties(portable/kernels.cpp PROPERTIES COMPILE_OPTIONS "${contract_options}")
        set_source_files_properties(portable/kernels_avx2.cpp PROPERTIES COMPILE_OPTIONS "${avx2_options}")
    endif()
    add_library(convolver_host STATIC portable/host.cpp portable/figure_cache.cpp
        portable/host_processor.cpp portable/host_log.cpp portable/host_report.cpp
        portable/host_report_codec.cpp portable/host_report_text.cpp portable/host_instance.cpp
        portable/comparison_edit.cpp portable/blind_comparison.cpp portable/comparison_view.cpp
        portable/output_settings.cpp portable/alignment.cpp
        portable/recent_files.cpp portable/state.cpp portable/window_model.cpp portable/file_stamp.cpp
        portable/outputs_view.cpp portable/response_view.cpp
        portable/response_comparison.cpp portable/gain_rules.cpp portable/file_pair.cpp
        portable/reverb_notes.cpp portable/filter_delay.cpp)
    add_library(Convolver::host ALIAS convolver_host)
    set_target_properties(convolver_host PROPERTIES EXPORT_NAME host POSITION_INDEPENDENT_CODE ON)
    target_link_libraries(convolver_host PUBLIC Convolver::core)
    add_dependencies(convolver_host convolver_build_version) # The version in the Convolver log.
    # The speaker table of plugins/identities.json (PLUG-4), used by speaker_notice.
    target_include_directories(convolver_host PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
    set(native_targets convolver_core convolver_host)
    # EDGE-4: private, independent of the plug-in windows and installed API.
    # EDGE-2: the response analysis, with its own double-precision copy of
    # Ooura's transform, compiled whatever the engine's FFT backend.
    set(ooura_double_source portable/third_party/ooura/fftsg_double.cpp)
    add_library(convolver_analysis STATIC portable/combine.cpp portable/comparison.cpp portable/response.cpp
        portable/response_codec.cpp portable/response_worker.cpp ${ooura_double_source})
    # Third-party code is compiled as published, without the project's warnings;
    # strict floating point on MSVC ARM64 as for the single-precision copy (FFT-11).
    set_source_files_properties(${ooura_double_source} PROPERTIES
        COMPILE_OPTIONS "$<IF:$<CXX_COMPILER_ID:MSVC>,/w,-w>")
    if(CMAKE_CXX_COMPILER_ID STREQUAL "MSVC" AND CMAKE_CXX_COMPILER_ARCHITECTURE_ID STREQUAL "ARM64")
        set_property(SOURCE ${ooura_double_source} APPEND PROPERTY COMPILE_OPTIONS /fp:strict)
    endif()
    # EDGE-2 step 7: the plug-in windows' analysis thread.
    target_link_libraries(convolver_analysis PUBLIC Convolver::core PRIVATE Threads::Threads)
    # EDGE-2 step 7: the windows' Response workspace (response_view.cpp).
    target_link_libraries(convolver_host PUBLIC convolver_analysis)
    set_target_properties(convolver_analysis PROPERTIES POSITION_INDEPENDENT_CODE ON)
    list(APPEND native_targets convolver_analysis)
    # PLUG-3: preset files for every plug-in format, without any plug-in SDK.
    # Private to this build (not installed); adapters and the preset tool link it.
    add_library(convolver_presets STATIC portable/presets.cpp)
    set_target_properties(convolver_presets PROPERTIES POSITION_INDEPENDENT_CODE ON)
    target_include_directories(convolver_presets PUBLIC portable "${CMAKE_CURRENT_BINARY_DIR}/generated")
    target_link_libraries(convolver_presets PUBLIC Convolver::host)
    list(APPEND native_targets convolver_presets)
    # The .cfg loader, with no sound-file library: whoever links it chooses how
    # filter files are read (portable/sound_files.hpp). Convolver::io gives it
    # libsndfile; the Audio Unit gives it macOS's AudioToolbox, so the
    # component needs nothing beyond macOS.
    # IO-20: compiled once, as objects that Convolver::io carries inside
    # itself, so the installed package exports only Convolver::core and
    # Convolver::io. convolver_configuration, the same objects as a library,
    # is for this build's own targets and is not installed.
    add_library(convolver_configuration_objects OBJECT portable/config.cpp portable/config_parse.cpp
        portable/sound_files.cpp)
    set_target_properties(convolver_configuration_objects PROPERTIES POSITION_INDEPENDENT_CODE ON)
    target_include_directories(convolver_configuration_objects PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/include")
    target_compile_features(convolver_configuration_objects PUBLIC cxx_std_20)
    target_link_libraries(convolver_configuration_objects PUBLIC Convolver::core)
    add_library(convolver_configuration STATIC $<TARGET_OBJECTS:convolver_configuration_objects>)
    set_target_properties(convolver_configuration PROPERTIES POSITION_INDEPENDENT_CODE ON)
    target_link_libraries(convolver_configuration PUBLIC Convolver::core)
    target_include_directories(convolver_configuration PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
    list(APPEND native_targets convolver_configuration_objects convolver_configuration)
    # PLUG-9: a filter file as the state a plug-in saves, one step shared by
    # convolver-preset and the plug-ins that load files (LV2, Audio Unit).
    add_library(convolver_filter_file STATIC portable/filter_file.cpp)
    set_target_properties(convolver_filter_file PROPERTIES POSITION_INDEPENDENT_CODE ON)
    target_include_directories(convolver_filter_file PUBLIC portable)
    target_link_libraries(convolver_filter_file PUBLIC Convolver::host convolver_configuration)
    list(APPEND native_targets convolver_filter_file)
    # PLUG-26: a file chosen in a plug-in window, a filter file or a Convolver
    # .vstpreset; for the adapters with windows (VST3, Audio Unit), not LV2.
    add_library(convolver_chosen_file STATIC portable/chosen_file.cpp portable/aligned_copy.cpp
        portable/filter_set.cpp)
    set_target_properties(convolver_chosen_file PROPERTIES POSITION_INDEPENDENT_CODE ON)
    target_link_libraries(convolver_chosen_file PUBLIC convolver_filter_file convolver_presets)
    list(APPEND native_targets convolver_chosen_file)
    if(APPLE)
        # macOS's own sound-file reader, for the Audio Unit (AU-6).
        add_library(convolver_audio_toolbox STATIC portable/audio_toolbox.cpp)
        set_target_properties(convolver_audio_toolbox PROPERTIES POSITION_INDEPENDENT_CODE ON)
        target_include_directories(convolver_audio_toolbox PUBLIC portable)
        target_link_libraries(convolver_audio_toolbox PUBLIC convolver_configuration
            "-framework AudioToolbox" "-framework CoreFoundation")
        list(APPEND native_targets convolver_audio_toolbox)
    endif()
    if(CONVOLVER_BUILD_IO)
        find_package(ConvolverSndFile REQUIRED)
        add_library(convolver_io STATIC portable/io.cpp portable/inspection.cpp
            $<TARGET_OBJECTS:convolver_configuration_objects>)
        add_library(Convolver::io ALIAS convolver_io)
        # Position independent: the LV2 plug-in links it.
        set_target_properties(convolver_io PROPERTIES EXPORT_NAME io POSITION_INDEPENDENT_CODE ON)
        target_include_directories(convolver_io PUBLIC
            $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
            $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
        target_compile_features(convolver_io PUBLIC cxx_std_20)
        # Inspection reports the engine's own latency/tail/storage analysis.
        target_link_libraries(convolver_io PUBLIC Convolver::core PRIVATE SndFile::sndfile)
        list(APPEND native_targets convolver_io)
    endif()
    if(CONVOLVER_BUILD_CLI)
        # EDGE-21: local socket transport, built from source only.
        add_executable(convolver_stream portable/cli_entry.cpp portable/stream_main.cpp
            portable/stream_control.cpp)
        set_target_properties(convolver_stream PROPERTIES OUTPUT_NAME convolver-stream)
        target_link_libraries(convolver_stream PRIVATE Convolver::host Convolver::io Threads::Threads)
        if(WIN32)
            target_sources(convolver_stream PRIVATE portable/stream_channel_windows.cpp)
            target_link_libraries(convolver_stream PRIVATE ws2_32)
        else()
            target_sources(convolver_stream PRIVATE portable/stream_channel_posix.cpp)
        endif()
        if(MINGW)
            target_link_options(convolver_stream PRIVATE -municode)
        endif()
        list(APPEND native_targets convolver_stream)
        add_executable(convolver_cli portable/cli_entry.cpp portable/main.cpp portable/inspection_cli.cpp
            portable/cli_files.cpp portable/combine_cli.cpp portable/compare_cli.cpp portable/dither_advice.cpp)
        set_target_properties(convolver_cli PROPERTIES OUTPUT_NAME convolver)
        target_link_libraries(convolver_cli PRIVATE Convolver::core Convolver::io convolver_analysis)
        add_executable(convolver_preset_tool portable/cli_entry.cpp portable/preset_main.cpp portable/cli_files.cpp)
        set_target_properties(convolver_preset_tool PROPERTIES OUTPUT_NAME convolver-preset)
        target_link_libraries(convolver_preset_tool PRIVATE convolver_presets convolver_filter_file
            Convolver::io)
        # Equalizer APO export: a filter for system-wide playback on Windows.
        add_executable(convolver_equalizer_apo portable/cli_entry.cpp portable/equalizer_apo.cpp portable/equalizer_apo_main.cpp)
        target_include_directories(convolver_equalizer_apo PRIVATE portable)
        set_target_properties(convolver_equalizer_apo PROPERTIES OUTPUT_NAME convolver-equalizer-apo)
        target_link_libraries(convolver_equalizer_apo PRIVATE Convolver::io)
        foreach(tool IN ITEMS convolver_cli convolver_preset_tool convolver_equalizer_apo)
            add_dependencies(${tool} convolver_build_version)
            target_include_directories(${tool} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
            if(MINGW)
                target_link_options(${tool} PRIVATE -municode)
            endif()
            list(APPEND native_targets ${tool})
        endforeach()
    endif()
    # DIAG-51: Convolver Doctor, the Windows program that describes Convolver
    # on the computer it runs on. It links nothing of Convolver's, and the
    # C++ runtime is linked in, so it runs where the plug-in or the Visual
    # C++ Redistributable is missing or broken.
    if(WIN32)
        add_executable(convolver_doctor WIN32 portable/doctor.cpp portable/doctor_windows.cpp
            portable/doctor_main.cpp)
        if(MSVC)
            target_sources(convolver_doctor PRIVATE portable/doctor.manifest)
        else()
            target_sources(convolver_doctor PRIVATE portable/doctor.rc)
            target_link_options(convolver_doctor PRIVATE -municode -static)
        endif()
        add_dependencies(convolver_doctor convolver_build_version)
        target_include_directories(convolver_doctor PRIVATE portable "${CMAKE_CURRENT_BINARY_DIR}/generated")
        target_compile_definitions(convolver_doctor PRIVATE UNICODE _UNICODE)
        target_compile_features(convolver_doctor PRIVATE cxx_std_20)
        target_link_libraries(convolver_doctor PRIVATE advapi32 comdlg32 gdi32 shell32 user32)
        set_target_properties(convolver_doctor PROPERTIES OUTPUT_NAME convolver-doctor
            MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
        list(APPEND native_targets convolver_doctor)
    endif()
    if(CONVOLVER_BUILD_BENCHMARKS)
        # EDGE-4: one filter and two running side by side, and what comparing them needs.
        add_executable(convolver_comparison_benchmark tests/native/benchmarks/comparison.cpp)
        target_include_directories(convolver_comparison_benchmark PRIVATE portable)
        target_link_libraries(convolver_comparison_benchmark PRIVATE Convolver::host)
        list(APPEND native_targets convolver_comparison_benchmark)
        # EDGE-4: opening a bank of filters, and the host's switch of it.
        add_executable(convolver_banks_benchmark tests/native/benchmarks/banks.cpp)
        target_include_directories(convolver_banks_benchmark PRIVATE portable)
        target_link_libraries(convolver_banks_benchmark PRIVATE Convolver::host)
        list(APPEND native_targets convolver_banks_benchmark)
        add_executable(convolver_benchmark tests/native/benchmark.cpp)
        target_include_directories(convolver_benchmark PRIVATE portable)
        target_link_libraries(convolver_benchmark PRIVATE convolver_core)
        add_executable(convolver_kernel_benchmark tests/native/benchmarks/kernels.cpp)
        target_include_directories(convolver_kernel_benchmark PRIVATE portable)
        target_link_libraries(convolver_kernel_benchmark PRIVATE convolver_core)
        # FFT-10: a transform pair in frequency order and in the backend's own.
        add_executable(convolver_fft_order_benchmark tests/native/benchmarks/fft_order.cpp)
        target_include_directories(convolver_fft_order_benchmark PRIVATE portable)
        target_link_libraries(convolver_fft_order_benchmark PRIVATE convolver_core)
        # PERF-68: callback times with and without early transforms, in one process.
        add_executable(convolver_callback_peaks_benchmark tests/native/benchmarks/callback_peaks.cpp)
        target_include_directories(convolver_callback_peaks_benchmark PRIVATE portable)
        target_link_libraries(convolver_callback_peaks_benchmark PRIVATE convolver_core)
        # PERF-23, PLUG-87: the noise estimate's time, through the public API only.
        add_executable(convolver_estimate_benchmark tests/native/benchmarks/estimate.cpp)
        target_link_libraries(convolver_estimate_benchmark PRIVATE convolver_core)
        # PERF-55: many instances on one host thread, staggered.
        add_executable(convolver_instances_benchmark tests/native/benchmarks/instances.cpp)
        target_link_libraries(convolver_instances_benchmark PRIVATE Convolver::host
                              Threads::Threads)
        list(APPEND native_targets convolver_benchmark convolver_kernel_benchmark convolver_fft_order_benchmark
             convolver_callback_peaks_benchmark
             convolver_estimate_benchmark convolver_instances_benchmark)
        # PERF-79: zita-convolver is GPL-3.0-or-later, so this benchmark binary is
        # too. It is never installed or packaged.
        option(CONVOLVER_BENCHMARK_ZITA "Compare the core with system zita-convolver 4 on Linux" OFF)
        if(CONVOLVER_BENCHMARK_ZITA)
            if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
                message(FATAL_ERROR "CONVOLVER_BENCHMARK_ZITA needs Linux, where zita-convolver 4 is packaged")
            endif()
            find_path(ZITA_INCLUDE_DIR zita-convolver.h REQUIRED)
            find_library(ZITA_LIBRARY zita-convolver REQUIRED)
            add_executable(convolver_zita_benchmark tests/native/benchmarks/zita.cpp)
            target_include_directories(convolver_zita_benchmark SYSTEM PRIVATE "${ZITA_INCLUDE_DIR}")
            target_link_libraries(convolver_zita_benchmark PRIVATE convolver_core "${ZITA_LIBRARY}")
            list(APPEND native_targets convolver_zita_benchmark)
        endif()
        # PERF-2 experiment: non-uniform partitions and zero latency for long
        # reverbs. CONVOLVER_FFTCONVOLVER_DIR may name a checkout of
        # HiFi-LoFi/FFTConvolver (MIT, KlangFalter's engine) to compare it too;
        # run_long_reverb.sh fetches a pinned copy. Never part of the product.
        set(CONVOLVER_FFTCONVOLVER_DIR "" CACHE PATH
            "Optional FFTConvolver checkout for the long-reverb benchmark")
        add_executable(convolver_long_reverb_benchmark tests/native/benchmarks/long_reverb.cpp)
        target_include_directories(convolver_long_reverb_benchmark PRIVATE portable tests/native)
        target_link_libraries(convolver_long_reverb_benchmark PRIVATE convolver_core)
        if(CONVOLVER_FFTCONVOLVER_DIR)
            set(fftconvolver_sources
                "${CONVOLVER_FFTCONVOLVER_DIR}/AudioFFT.cpp"
                "${CONVOLVER_FFTCONVOLVER_DIR}/FFTConvolver.cpp"
                "${CONVOLVER_FFTCONVOLVER_DIR}/TwoStageFFTConvolver.cpp"
                "${CONVOLVER_FFTCONVOLVER_DIR}/Utilities.cpp")
            target_sources(convolver_long_reverb_benchmark PRIVATE ${fftconvolver_sources})
            set_source_files_properties(${fftconvolver_sources} PROPERTIES
                COMPILE_OPTIONS "$<IF:$<CXX_COMPILER_ID:MSVC>,/w,-w>")
            target_include_directories(convolver_long_reverb_benchmark SYSTEM PRIVATE "${CONVOLVER_FFTCONVOLVER_DIR}")
            target_compile_definitions(convolver_long_reverb_benchmark PRIVATE CONVOLVER_WITH_FFTCONVOLVER)
            if(fft_backend STREQUAL "FFTW")
                # The same FFT library as the engine, so only the partitioning differs.
                target_compile_definitions(convolver_long_reverb_benchmark PRIVATE AUDIOFFT_FFTW3)
                target_link_libraries(convolver_long_reverb_benchmark PRIVATE ${fft_library})
            elseif(fft_backend STREQUAL "ACCELERATE")
                target_compile_definitions(convolver_long_reverb_benchmark PRIVATE AUDIOFFT_APPLE_ACCELERATE)
                target_link_libraries(convolver_long_reverb_benchmark PRIVATE "-framework Accelerate")
            endif()
        endif()
        list(APPEND native_targets convolver_long_reverb_benchmark)
        if(CONVOLVER_BUILD_IO)
            # Startup, reset, replacement and loading at a host callback size (PERF-5).
            add_executable(convolver_callback_benchmark tests/native/callback_benchmark.cpp)
            target_include_directories(convolver_callback_benchmark PRIVATE portable)
            target_link_libraries(convolver_callback_benchmark PRIVATE convolver_core convolver_host Convolver::io)
            list(APPEND native_targets convolver_callback_benchmark)
        endif()
    endif()
    if(CONVOLVER_BUILD_TESTS)
        # Every native test executable is registered here (the Python-driven
        # native tests are added further down), so the check target builds it
        # and it gets the shared compile, warning and sanitizer settings
        # (applied to native_targets below), the test labels and the timeout.
        set(test_targets "")
        function(convolver_native_test name target)
            cmake_parse_arguments(PARSE_ARGV 2 arg "" "" "SOURCES;LIBRARIES;ARGS;LABELS")
            if(NOT arg_LABELS)
                set(arg_LABELS native real-libraries)
            endif()
            add_executable(${target} ${arg_SOURCES})
            target_include_directories(${target} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/portable")
            target_link_libraries(${target} PRIVATE ${arg_LIBRARIES})
            add_test(NAME ${name} COMMAND ${target} ${arg_ARGS})
            set_tests_properties(${name} PROPERTIES LABELS "${arg_LABELS}" TIMEOUT 120)
            set(test_targets ${test_targets} ${target} PARENT_SCOPE)
        endfunction()
        # TEST-11: all three use the analysis library's double-precision Ooura
        # transform regardless of the engine backend.
        convolver_native_test(native.comparison convolver_comparison_tests
            SOURCES tests/native/comparison_tests.cpp LIBRARIES convolver_analysis
            LABELS native real-libraries response-analysis)
        convolver_native_test(native.response convolver_response_tests
            SOURCES tests/native/response_tests.cpp LIBRARIES convolver_analysis
            LABELS native real-libraries response-analysis)
        # EDGE-22: filters in series against a direct cascade.
        convolver_native_test(native.combine convolver_combine_tests
            SOURCES tests/native/combine_tests.cpp LIBRARIES convolver_analysis
            LABELS native real-libraries response-analysis)
        convolver_native_test(native.decay_times convolver_decay_time_tests
            SOURCES tests/native/decay_time_tests.cpp LIBRARIES convolver_analysis
            LABELS native real-libraries response-analysis)
        convolver_native_test(native.response_worker convolver_response_worker_tests
            SOURCES tests/native/response_worker_tests.cpp LIBRARIES convolver_analysis)
        convolver_native_test(native.response_view convolver_response_view_tests
            SOURCES tests/native/response_view_tests.cpp LIBRARIES Convolver::host)
        # About 150 whole analyses: 5 s optimised, and with sanitizers 90 s on
        # a cloud session and up to 200 s in CI.
        set_tests_properties(native.decay_times PROPERTIES TIMEOUT 600)
        convolver_native_test(native.fft convolver_fft_tests
            SOURCES tests/native/fft_tests.cpp LIBRARIES convolver_core)
        if(fft_backend STREQUAL "PFFFT")
            # FFT-2: running out of memory while PFFFT prepares a transform
            # throws std::bad_alloc instead of crashing. The test builds its
            # own PFFFT whose malloc calls it can fail (pffft_allocation/).
            set(pffft_test_c tests/native/pffft_allocation/pffft.c tests/native/pffft_allocation/pffft_common.c)
            convolver_native_test(native.pffft_allocation convolver_pffft_allocation_tests
                SOURCES tests/native/pffft_allocation_tests.cpp portable/fft_pffft.cpp portable/fft_estimate_only.cpp
                    ${ooura_source} ${pffft_test_c})
            target_include_directories(convolver_pffft_allocation_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/include")
            target_compile_definitions(convolver_pffft_allocation_tests PRIVATE PFFFT_STATIC_DEFINE)
            target_compile_features(convolver_pffft_allocation_tests PRIVATE cxx_std_20)
            set_source_files_properties(${pffft_test_c} PROPERTIES
                INCLUDE_DIRECTORIES "${pffft_dir}/include/pffft;${pffft_dir}/src"
                COMPILE_DEFINITIONS "_USE_MATH_DEFINES;$<$<C_COMPILER_ID:MSVC>:_CRT_SECURE_NO_WARNINGS>"
                COMPILE_OPTIONS "$<IF:$<C_COMPILER_ID:MSVC>,/w,-w>")
        endif()
        # PERF-49: with 16,384-frame blocks the default layout's two
        # idle_after_tail cases took 12 to 15 s each in a Linux sanitizer
        # build with Ooura, 27 of the program's 49 s (5 s each before), and
        # the program timed out at 120 s on the macOS and Linux Ooura
        # runners (main's run 46900723976). They run as tests of their own,
        # beside the rest; a case added later joins native.engine.
        # A baseline-only build already exercises that set as "selected".
        set(engine_kernel_sets selected)
        if(CONVOLVER_AVX2_KERNELS)
            list(APPEND engine_kernel_sets baseline)
        endif()
        set(engine_idle_cases "")
        foreach(kernels IN LISTS engine_kernel_sets)
            list(APPEND engine_idle_cases "idle_after_tail (${kernels} kernels, default layout)")
        endforeach()
        convolver_native_test(native.engine convolver_engine_tests
            SOURCES tests/native/engine_tests.cpp LIBRARIES convolver_core
            ARGS --except ${engine_idle_cases})
        target_compile_definitions(convolver_engine_tests PRIVATE
            CONVOLVER_AVX2_KERNELS=$<BOOL:${CONVOLVER_AVX2_KERNELS}>)
        # CI-92: the rest took 76 s of the 120 s limit in Linux CI's Debug
        # sanitizer build with Ooura after PERF-35 (7 December 2026), and
        # timed out once on a slow runner (pull request #582's first run).
        # It measures no time, so a longer limit leaves it as strict.
        set_tests_properties(native.engine PROPERTIES TIMEOUT 300)
        foreach(kernels IN LISTS engine_kernel_sets)
            list(POP_FRONT engine_idle_cases idle_case)
            add_test(NAME native.engine.idle_${kernels} COMMAND convolver_engine_tests "${idle_case}")
            set_tests_properties(native.engine.idle_${kernels} PROPERTIES
                LABELS "native;real-libraries" TIMEOUT 300)
        endforeach()
        # PERF-2: the production partition layout with long sparse filters
        # against a direct reference; --soak runs it for hours (testing.md).
        convolver_native_test(native.engine_stress convolver_engine_stress
            SOURCES tests/native/engine_stress.cpp LIBRARIES convolver_core)
        # CI-55: 63 to over 120 seconds in Linux CI's Debug sanitizer build
        # with Ooura (45 to 90 with FFTW), slow runners about twice as slow,
        # before TEST-2 halved the reference's cost. It measures no time, so
        # a longer limit leaves it as strict.
        set_tests_properties(native.engine_stress PROPERTIES TIMEOUT 300)
        convolver_native_test(native.kernel_divergence convolver_kernel_divergence_tests
            SOURCES tests/native/kernel_divergence_tests.cpp LIBRARIES convolver_core)
        # PERF-15: subnormals flushed while processing, the caller's mode restored.
        convolver_native_test(native.denormals convolver_denormal_tests
            SOURCES tests/native/denormal_tests.cpp LIBRARIES Convolver::host)
        convolver_native_test(native.host convolver_host_tests
            SOURCES tests/native/host_tests.cpp LIBRARIES Convolver::host Threads::Threads)
        # PERF-50: quitting with a processor alive and a filter still to free;
        # ROBUST-64: a line logged after static destruction.
        add_test(NAME native.host.exit COMMAND convolver_host_tests --exit-with-a-filter-to-free)
        set_tests_properties(native.host.exit PROPERTIES LABELS "native;real-libraries" TIMEOUT 120)
        convolver_test_logs(native.host.exit)
        # ROBUST-1: filter changes repeated while an audio thread plays,
        # under an allocation guard; callback times reported, not judged.
        convolver_native_test(native.transition_stress convolver_transition_stress
            SOURCES tests/native/transition_stress.cpp LIBRARIES Convolver::host Threads::Threads)
        # PLUG-39 step 3: the playing processor's ownership, with two readers.
        convolver_native_test(native.playing_processor convolver_playing_processor_tests
            SOURCES tests/native/playing_processor_tests.cpp LIBRARIES Threads::Threads)
        # It links no Convolver library, so it asks for C++20 itself.
        target_compile_features(convolver_playing_processor_tests PRIVATE cxx_std_20)
        # PLUG-39 step 2: when the host has settled its rate and channels.
        convolver_native_test(native.host_settling convolver_host_settling_tests
            SOURCES tests/native/host_settling_tests.cpp LIBRARIES Convolver::host)
        # PLUG-90, ROBUST-19: the instance core every plug-in format uses, and its log lines.
        convolver_native_test(native.host_instance convolver_host_instance_tests
            SOURCES tests/native/host_instance_tests.cpp LIBRARIES Convolver::host)
        # PLUG-10: gain and mix.
        convolver_native_test(native.host_settings convolver_host_settings_tests
            SOURCES tests/native/host_settings_tests.cpp LIBRARIES Convolver::host)
        # EDGE-14, EDGE-26, EDGE-13: Match loudness, Width and Report filter delay.
        convolver_native_test(native.reverb_settings convolver_reverb_settings_tests
            SOURCES tests/native/reverb_settings_tests.cpp LIBRARIES Convolver::host)
        # EDGE-4: a filter replaced during playback, without a hole in the sound.
        convolver_native_test(native.replacement convolver_replacement_tests
            SOURCES tests/native/replacement_tests.cpp LIBRARIES Convolver::host Threads::Threads)
        # EDGE-4: two filters running side by side, and switching between them.
        convolver_native_test(native.pair convolver_pair_tests
            SOURCES tests/native/pair_tests.cpp LIBRARIES Convolver::host Threads::Threads)
        # EDGE-4: a bank of up to eight, two of which run, and the host's switch of it.
        convolver_native_test(native.bank convolver_bank_tests
            SOURCES tests/native/bank_tests.cpp LIBRARIES Convolver::host Threads::Threads)
        # EDGE-4: a pair of filters restored, chosen beside and saved.
        convolver_native_test(native.saved_pair convolver_saved_pair_tests
            SOURCES tests/native/saved_pair_tests.cpp LIBRARIES Convolver::host)
        convolver_native_test(native.comparison_edit convolver_comparison_edit_tests
            SOURCES tests/native/comparison_edit_tests.cpp LIBRARIES Convolver::host)
        convolver_native_test(native.blind_comparison convolver_blind_comparison_tests
            SOURCES tests/native/blind_comparison_tests.cpp LIBRARIES Convolver::host)
        convolver_native_test(native.file_versions convolver_file_versions_tests
            SOURCES tests/native/file_versions_tests.cpp LIBRARIES Convolver::host)
        # EDGE-4: random changes to a comparison, the same every time.
        convolver_native_test(native.comparison_model convolver_comparison_model_tests
            SOURCES tests/native/comparison_model_tests.cpp LIBRARIES Convolver::host)
        convolver_native_test(native.comparison_view convolver_comparison_view_tests
            SOURCES tests/native/comparison_view_tests.cpp LIBRARIES Convolver::host)
        # EDGE-20: each output's trim, polarity, mute, solo and delay.
        convolver_native_test(native.output_stage convolver_output_stage_tests
            SOURCES tests/native/output_stage_tests.cpp LIBRARIES Convolver::host Threads::Threads)
        # EDGE-20: what an instance holds for its outputs, saves and says.
        convolver_native_test(native.output_settings convolver_output_settings_tests
            SOURCES tests/native/output_settings_tests.cpp LIBRARIES Convolver::host)
        # EDGE-20: what every system's window shows of them, and what an action there means.
        convolver_native_test(native.outputs_view convolver_outputs_view_tests
            SOURCES tests/native/outputs_view_tests.cpp LIBRARIES Convolver::host)
        # PLUG-9: the editor report and Copy diagnostics.
        convolver_native_test(native.host_report convolver_host_report_tests
            SOURCES tests/native/host_report_tests.cpp LIBRARIES Convolver::host)
        # VST3-11: the windows' recent filter files.
        convolver_native_test(native.recent_files convolver_recent_files_tests
            SOURCES tests/native/recent_files_tests.cpp LIBRARIES Convolver::host)
        # DIAG-51: Convolver Doctor's report, from fake installations; on
        # Windows, the program itself on the computer running the tests.
        convolver_native_test(native.doctor convolver_doctor_tests
            SOURCES tests/native/doctor_tests.cpp portable/doctor.cpp LABELS native doctor)
        add_dependencies(convolver_doctor_tests convolver_build_version)
        target_include_directories(convolver_doctor_tests PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
        target_compile_features(convolver_doctor_tests PRIVATE cxx_std_20)
        if(TARGET convolver_doctor)
            add_test(NAME native.doctor_program COMMAND "${CMAKE_COMMAND}"
                "-DDOCTOR=$<TARGET_FILE:convolver_doctor>"
                "-DREPORT=${CMAKE_CURRENT_BINARY_DIR}/test-logs/doctor/report.txt"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/native/doctor_program.cmake")
            set_tests_properties(native.doctor_program PROPERTIES LABELS "native;doctor" TIMEOUT 120)
        endif()
        # PLUG-34: what the window does on every system.
        convolver_native_test(native.window_model convolver_window_model_tests
            SOURCES tests/native/window_model_tests.cpp LIBRARIES Convolver::host)
        # Keep the replacement allocation operators in the lifecycle library.
        # Timing and render comparisons use the normal allocator.
        add_library(convolver_test_lifecycle STATIC tests/plugins/lifecycle.cpp tests/plugins/audio_guard.cpp)
        target_link_libraries(convolver_test_lifecycle PUBLIC Convolver::host PRIVATE ${CMAKE_DL_LIBS})
        add_library(convolver_test_load_timing STATIC tests/plugins/load_timing.cpp tests/plugins/audio_thread.cpp)
        target_link_libraries(convolver_test_load_timing PUBLIC Convolver::host Threads::Threads)
        target_include_directories(convolver_test_load_timing PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
        add_dependencies(convolver_test_load_timing convolver_build_version)
        # PERF-69: the bare scheduler probe, which needs nothing but its
        # header (docs/develop/load-timing.md#the-audio-threads-scheduling).
        add_executable(convolver_scheduler_probe tests/plugins/scheduler_probe.cpp
            tests/plugins/audio_thread.cpp)
        target_compile_features(convolver_scheduler_probe PRIVATE cxx_std_20)
        target_link_libraries(convolver_scheduler_probe PRIVATE Threads::Threads)
        list(APPEND native_targets convolver_test_lifecycle convolver_test_load_timing
            convolver_scheduler_probe)
        if(TARGET convolver_cli AND (CONVOLVER_BUILD_VST3 OR CONVOLVER_BUILD_LV2 OR CONVOLVER_BUILD_AU))
            add_library(convolver_test_harness STATIC tests/plugins/harness.cpp)
            target_link_libraries(convolver_test_harness PUBLIC Convolver::io Convolver::host)
            target_include_directories(convolver_test_harness PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
            list(APPEND native_targets convolver_test_harness)
        endif()
        # PLUG-7: lifecycle sequences against the reference model.
        convolver_native_test(native.host_lifecycle convolver_host_lifecycle_tests
            SOURCES tests/native/host_lifecycle_tests.cpp LIBRARIES convolver_test_lifecycle
            ARGS ${CONVOLVER_LIFECYCLE_LENGTH})
        # PERF-10 to PERF-12: the load-timing harness, on made-up records and
        # briefly with a mock adapter (about 9 s of real time, 15 to 29 s on
        # the macOS CI runner). No FFT backend, build type or core-only shape
        # changes its result, so CI runs it once in each native job's full
        # build (CI-41, CI-86, label backend-independent;
        # docs/develop/ci.md#which-configurations-run-which-tests).
        convolver_native_test(native.load_timing_harness convolver_load_timing_harness_tests
            SOURCES tests/native/load_timing_harness_tests.cpp LIBRARIES convolver_test_load_timing
            LABELS native real-libraries backend-independent)
        convolver_native_test(native.state convolver_state_tests
            SOURCES tests/native/state_tests.cpp LIBRARIES Convolver::host)
        convolver_native_test(native.presets convolver_preset_tests
            SOURCES tests/native/preset_tests.cpp LIBRARIES convolver_presets)
        convolver_native_test(native.utilities convolver_utility_tests
            SOURCES tests/native/utility_tests.cpp LIBRARIES Convolver::core Threads::Threads)
        if(CONVOLVER_BUILD_IO)
            convolver_native_test(native.io convolver_io_tests
                SOURCES tests/native/io_tests.cpp LIBRARIES convolver_io SndFile::sndfile Threads::Threads)
            convolver_native_test(native.config_parse convolver_config_parse_tests
                SOURCES tests/native/config_parse_tests.cpp LIBRARIES convolver_io)
            convolver_native_test(native.inspection convolver_inspection_tests
                SOURCES tests/native/inspection_tests.cpp LIBRARIES convolver_io)
            convolver_native_test(native.limits convolver_limits_tests
                SOURCES tests/native/limits_tests.cpp LIBRARIES convolver_io Convolver::host)
            # PLUG-9: a refused filter file's short status text.
            convolver_native_test(native.filter_file convolver_filter_file_tests
                SOURCES tests/native/filter_file_tests.cpp
                LIBRARIES convolver_io convolver_chosen_file)
            # EDGE-19: a left and right pair, a folder of rates, and stepping through a folder.
            convolver_native_test(native.filter_set convolver_filter_set_tests
                SOURCES tests/native/filter_set_tests.cpp
                LIBRARIES convolver_io convolver_chosen_file)
            # EDGE-20: an aligned copy of a .cfg, and what an instance makes of one.
            convolver_native_test(native.aligned_copy convolver_aligned_copy_tests
                SOURCES tests/native/aligned_copy_tests.cpp
                LIBRARIES convolver_io convolver_chosen_file)
            # PLUG-45: the Try an Example filters, as a window loads them.
            include(cmake/ConvolverTryExamples.cmake)
            convolver_native_test(native.try_examples convolver_try_examples_tests
                SOURCES tests/native/try_examples_tests.cpp
                LIBRARIES convolver_io convolver_filter_file Convolver::host
                ARGS "${CONVOLVER_TRY_EXAMPLES_DIR}")
            add_dependencies(convolver_try_examples_tests convolver_try_examples)
            # HOST-17: journeys reverb users report, through the plug-ins' shared layer.
            # CI-74: the 30 s reverb at 64 and at 128-frame callbacks is a
            # test of its own each, so CTest runs them side by side; together
            # they took over 120 s on the macOS sanitizer runner (run
            # 46680631710), nearly all of the program's time. native.journeys
            # runs every other case, and a case added later joins it.
            convolver_native_test(native.journeys convolver_journey_tests
                SOURCES tests/native/journey_tests.cpp
                LIBRARIES convolver_io convolver_filter_file
                ARGS --except long_reverb_64 long_reverb_128)
            foreach(block IN ITEMS 64 128)
                add_test(NAME native.journeys.long_reverb_${block}
                    COMMAND convolver_journey_tests long_reverb_${block})
                set_tests_properties(native.journeys.long_reverb_${block} PROPERTIES
                    LABELS "native;real-libraries" TIMEOUT 300)
            endforeach()
            if(APPLE)
                # AU-6: macOS's reader, for the Audio Unit, against libsndfile's.
                # The reader exists only on macOS, so the test runs only there.
                convolver_native_test(native.audio_toolbox convolver_audio_toolbox_tests
                    SOURCES tests/native/audio_toolbox_tests.cpp
                    LIBRARIES convolver_io convolver_audio_toolbox)
            endif()
        endif()
        # Replay fuzz seeds and minimized regressions deterministically, without libFuzzer.
        set(fuzz_harnesses config_text config_list host_state host_transitions ir_file vst3_preset)
        if(CONVOLVER_BUILD_IO)
            foreach(harness IN LISTS fuzz_harnesses)
                convolver_native_test(fuzz.replay.${harness} convolver_fuzz_replay_${harness}
                    SOURCES tests/fuzz/fuzz_${harness}.cpp tests/fuzz/replay_main.cpp
                    LIBRARIES convolver_io convolver_presets Convolver::host
                    ARGS "${CMAKE_CURRENT_SOURCE_DIR}/tests/fuzz/seeds/${harness}"
                        "${CMAKE_CURRENT_SOURCE_DIR}/tests/fuzz/regressions/${harness}"
                    LABELS fuzz replay)
            endforeach()
        endif()
        list(APPEND native_targets ${test_targets})
    endif()
    if(CONVOLVER_BUILD_FUZZERS)
        if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang" OR NOT CONVOLVER_BUILD_IO)
            message(FATAL_ERROR "CONVOLVER_BUILD_FUZZERS needs Clang (with libFuzzer) and CONVOLVER_BUILD_IO.")
        endif()
        if(NOT DEFINED fuzz_harnesses)
            set(fuzz_harnesses config_text config_list host_state host_transitions ir_file vst3_preset)
        endif()
        foreach(harness IN LISTS fuzz_harnesses)
            add_executable(fuzz_${harness} tests/fuzz/fuzz_${harness}.cpp)
            target_include_directories(fuzz_${harness} PRIVATE portable)
            target_link_libraries(fuzz_${harness} PRIVATE convolver_io convolver_presets Convolver::host)
            target_link_options(fuzz_${harness} PRIVATE -fsanitize=fuzzer)
            list(APPEND native_targets fuzz_${harness})
        endforeach()
    endif()
    foreach(target IN LISTS native_targets)
        set_target_properties(${target} PROPERTIES CXX_EXTENSIONS OFF)
        set_target_properties(${target} PROPERTIES INSTALL_RPATH_USE_LINK_PATH TRUE)
        if(APPLE)
            set_target_properties(${target} PROPERTIES INSTALL_RPATH "@loader_path/../${CMAKE_INSTALL_LIBDIR}")
        elseif(UNIX)
            set_target_properties(${target} PROPERTIES INSTALL_RPATH "$ORIGIN/../${CMAKE_INSTALL_LIBDIR}")
        endif()
        convolver_warnings(${target})
        if(CONVOLVER_BUILD_FUZZERS)
            # Coverage instrumentation for libraries and harnesses alike.
            target_compile_options(${target} PRIVATE -fsanitize=fuzzer-no-link)
        endif()
        if(CONVOLVER_SANITIZERS)
            if(MSVC OR NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
                message(FATAL_ERROR "Native ASan/UBSan option requires GCC or Clang with sanitizer runtimes.")
            endif()
            convolver_sanitize(${target})
            target_link_options(${target} PUBLIC -fsanitize=address,undefined -fno-sanitize-recover=all)
        endif()
    endforeach()
    include(CMakePackageConfigHelpers)
    set(package_dir "${CMAKE_INSTALL_LIBDIR}/cmake/Convolver")
    # REL-19 (jrp, 27 November 2026): the installed C++ library is the core
    # and I/O. Convolver::host, the plug-ins' host layer, stays in this build
    # for the adapters and tools and is not installed, so it can change
    # without breaking an installed consumer. advice.hpp (Advice, the parts
    # of a message) stays in the source tree for the same reason (jrp, 28
    # November 2026): no installed header uses it.
    install(TARGETS convolver_core EXPORT ConvolverCoreTargets
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
    install(EXPORT ConvolverCoreTargets NAMESPACE Convolver:: DESTINATION ${package_dir})
    install(FILES include/convolver/engine.hpp DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/convolver)
    if(CONVOLVER_BUILD_IO)
        install(TARGETS convolver_io EXPORT ConvolverIOTargets
            ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
        install(EXPORT ConvolverIOTargets NAMESPACE Convolver:: DESTINATION ${package_dir})
        install(FILES include/convolver/io.hpp include/convolver/inspection.hpp
            DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/convolver)
    endif()
    if(CONVOLVER_BUILD_CLI)
        install(TARGETS convolver_cli convolver_preset_tool convolver_equalizer_apo
            RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
    endif()
    # FFT-2: the licences of what the installed library and tools contain,
    # as the plug-in packages carry them in licenses/. PFFFT's BSD-style
    # licence asks for its notice in every binary copy.
    set(license_dir "${CMAKE_INSTALL_DOCDIR}/licenses")
    install(FILES COPYING DESTINATION ${license_dir} RENAME Convolver.txt)
    # EDGE-2: the command line's response analysis compiles Ooura's
    # double-precision copy in, whatever the FFT backend.
    if(fft_backend STREQUAL "OOURA" OR fft_backend STREQUAL "PFFFT" OR CONVOLVER_BUILD_CLI)
        install(FILES portable/third_party/ooura/README.md DESTINATION ${license_dir} RENAME Ooura.txt)
    endif()
    if(fft_backend STREQUAL "PFFFT")
        install(FILES "${pffft_dir}/PFFFT.txt" DESTINATION ${license_dir} RENAME PFFFT.txt)
    endif()
    # IO-19: the package records whether this build installed Convolver::io.
    if(CONVOLVER_BUILD_IO)
        set(convolver_package_io TRUE)
    else()
        set(convolver_package_io FALSE)
    endif()
    configure_package_config_file(cmake/ConvolverConfig.cmake.in
        "${CMAKE_CURRENT_BINARY_DIR}/ConvolverConfig.cmake" INSTALL_DESTINATION ${package_dir})
    # Before 1.0 a minor version may break the API, so a consumer needs the
    # same minor; from 1.0 only a major version may (REL-19).
    if(PROJECT_VERSION_MAJOR EQUAL 0)
        set(package_compatibility SameMinorVersion)
    else()
        set(package_compatibility SameMajorVersion)
    endif()
    write_basic_package_version_file("${CMAKE_CURRENT_BINARY_DIR}/ConvolverConfigVersion.cmake"
        VERSION ${PROJECT_VERSION} COMPATIBILITY ${package_compatibility})
    install(FILES "${CMAKE_CURRENT_BINARY_DIR}/ConvolverConfig.cmake"
        "${CMAKE_CURRENT_BINARY_DIR}/ConvolverConfigVersion.cmake"
        cmake/FindConvolverFFTW.cmake cmake/FindConvolverSndFile.cmake DESTINATION ${package_dir})

endif()

if(CONVOLVER_BUILD_TESTS)
    if((CONVOLVER_BUILD_NATIVE AND CONVOLVER_BUILD_CLI) OR CONVOLVER_LEGACY_TESTS OR CONVOLVER_DOCUMENTATION_TESTS)
        find_package(Python3 3.8 REQUIRED COMPONENTS Interpreter)
    endif()
    if(CONVOLVER_BUILD_NATIVE AND CONVOLVER_BUILD_CLI)
        if(GIT_FOUND)
            add_test(NAME versioning COMMAND "${CMAKE_COMMAND}" -E env
                "CONVOLVER_TEST_CMAKE=${CMAKE_COMMAND}" "${Python3_EXECUTABLE}"
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/versioning_tests.py" --verbose)
            # TEST-29: it starts Git over 400 times and takes 34 to 55 seconds
            # on Windows CI, where a runner once slowed down for 100 seconds.
            # --verbose gives each finished test its own line, as CTest drops
            # an unfinished line of dots when it stops a test.
            set_tests_properties(versioning PROPERTIES LABELS "build;versioning;repository" TIMEOUT 300)
        endif()
        add_test(NAME identities COMMAND "${Python3_EXECUTABLE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/identities_tests.py")
        set_tests_properties(identities PROPERTIES LABELS "build;identities;repository")
        if(TARGET convolver_stream)
            add_test(NAME native.stream COMMAND "${Python3_EXECUTABLE}"
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/native/stream_tests.py" "$<TARGET_FILE:convolver_stream>")
            set_tests_properties(native.stream PROPERTIES LABELS "native;real-libraries;cli" TIMEOUT 180)
        endif()
        foreach(case IN ITEMS cli fft_planning inspection_cli pipewire_config compare_cli combine_cli null_test)
            add_test(NAME native.${case} COMMAND "${Python3_EXECUTABLE}"
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/native/${case}_tests.py" "$<TARGET_FILE:convolver_cli>")
            set_tests_properties(native.${case} PROPERTIES LABELS "native;real-libraries;cli" TIMEOUT 120)
        endforeach()
        # ROBUST-10: torture-test filters (a 60 s tail, unit impulse, delays, full-scale DC,
        # subnormal tail), generated by the test.
        add_test(NAME native.torture COMMAND "${Python3_EXECUTABLE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/native/torture_tests.py" "$<TARGET_FILE:convolver_cli>")
        set_tests_properties(native.torture PROPERTIES LABELS "native;real-libraries;cli" TIMEOUT 300)
        # FFMPEG-1: the guide's FFmpeg pipe, where FFmpeg is installed.
        find_program(CONVOLVER_FFMPEG ffmpeg)
        find_program(CONVOLVER_FFPROBE ffprobe)
        if(CONVOLVER_FFMPEG AND CONVOLVER_FFPROBE)
            add_test(NAME native.ffmpeg_pipe COMMAND "${Python3_EXECUTABLE}"
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/native/ffmpeg_pipe_tests.py" "$<TARGET_FILE:convolver_cli>"
                "${CONVOLVER_FFMPEG}" "${CONVOLVER_FFPROBE}")
            set_tests_properties(native.ffmpeg_pipe PROPERTIES LABELS "native;real-libraries;cli" TIMEOUT 120)
        endif()
        # PLUG-3: presets for every format, read back by independent decoders.
        add_test(NAME plugins.presets COMMAND "${CMAKE_COMMAND}" -E env "PYTHONDONTWRITEBYTECODE=1"
            "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/plugins/preset_tests.py"
            "$<TARGET_FILE:convolver_preset_tool>")
        set_tests_properties(plugins.presets PROPERTIES LABELS "plugins;real-libraries;cli" TIMEOUT 120)
        # Equalizer APO export, run through a model of Equalizer APO's commands.
        add_test(NAME export.equalizer_apo COMMAND "${CMAKE_COMMAND}" -E env "PYTHONDONTWRITEBYTECODE=1"
            "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/native/equalizer_apo_tests.py"
            "$<TARGET_FILE:convolver_equalizer_apo>")
        set_tests_properties(export.equalizer_apo PROPERTIES LABELS "native;real-libraries;cli" TIMEOUT 300)
        if(CONVOLVER_EQUALIZER_APO_BENCHMARK OR CONVOLVER_EQUALIZER_APO_CONFIG)
            if(NOT WIN32 OR NOT CONVOLVER_EQUALIZER_APO_BENCHMARK OR NOT CONVOLVER_EQUALIZER_APO_CONFIG)
                message(FATAL_ERROR "export.equalizer_apo.runtime runs on Windows and needs both "
                    "CONVOLVER_EQUALIZER_APO_BENCHMARK (Benchmark.exe) and CONVOLVER_EQUALIZER_APO_CONFIG "
                    "(the folder Equalizer APO's ConfigPath registry value names).")
            endif()
            add_test(NAME export.equalizer_apo.runtime COMMAND "${CMAKE_COMMAND}" -E env "PYTHONDONTWRITEBYTECODE=1"
                "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/native/equalizer_apo_tests.py"
                "$<TARGET_FILE:convolver_equalizer_apo>"
                --benchmark "${CONVOLVER_EQUALIZER_APO_BENCHMARK}" --config "${CONVOLVER_EQUALIZER_APO_CONFIG}")
            set_tests_properties(export.equalizer_apo.runtime PROPERTIES
                LABELS "native;real-libraries;cli;equalizer-apo" TIMEOUT 600)
        endif()
        add_test(NAME compatibility.corpus COMMAND "${CMAKE_COMMAND}" -E env "PYTHONDONTWRITEBYTECODE=1"
            "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/compatibility/run_corpus.py"
            "$<TARGET_FILE:convolver_cli>")
        set_tests_properties(compatibility.corpus PROPERTIES LABELS "compatibility;real-libraries;cli" TIMEOUT 300)
        # COMPAT-1: filters kept from published releases must reproduce the audio
        # those releases' command-line tools rendered.
        add_test(NAME upgrade.cli COMMAND "${CMAKE_COMMAND}" -E env "PYTHONDONTWRITEBYTECODE=1"
            "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/upgrade/run_upgrade.py"
            --cli "$<TARGET_FILE:convolver_cli>")
        set_tests_properties(upgrade.cli PROPERTIES LABELS "upgrade;real-libraries;cli" TIMEOUT 300)
        # DOC-1 and PLUG-2: the shared fixtures, and the documented first-use commands run
        # as written. The renders it leaves are the CLI reference for plug-in comparisons.
        add_test(NAME examples.fixtures COMMAND "${CMAKE_COMMAND}" -E env "PYTHONDONTWRITEBYTECODE=1"
            "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/plugins/fixtures.py" check
            "${CMAKE_CURRENT_SOURCE_DIR}/examples/first-use")
        add_test(NAME examples.first_use COMMAND "${CMAKE_COMMAND}" -E env "PYTHONDONTWRITEBYTECODE=1"
            "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/plugins/fixtures.py" run-documented
            --cli "$<TARGET_FILE:convolver_cli>" --work "${PROJECT_BINARY_DIR}/first-use")
        set_tests_properties(examples.first_use PROPERTIES LABELS "examples;real-libraries;cli"
            TIMEOUT 120 FIXTURES_SETUP first_use_renders)
        # The fixtures check reads the repository only, and no build option changes it
        # (docs/develop/ci.md#which-configurations-run-which-tests).
        set_tests_properties(examples.fixtures PROPERTIES LABELS "examples;repository" TIMEOUT 120)
    endif()
    if(CONVOLVER_LEGACY_TESTS)
        if(NOT legacy_default)
            message(FATAL_ERROR "Legacy extraction tests require native macOS/Linux with Clang. Set CONVOLVER_LEGACY_TESTS=OFF for other toolchains.")
        endif()
        include(CheckCXXSourceCompiles)
        set(CMAKE_REQUIRED_FLAGS "-std=c++17 -fms-extensions -fsanitize=address,undefined -fno-sanitize-recover=all")
        check_cxx_source_compiles("int main() { return 0; }" CONVOLVER_HAS_SANITIZERS)
        unset(CMAKE_REQUIRED_FLAGS)
        if(NOT CONVOLVER_HAS_SANITIZERS)
            message(FATAL_ERROR "Clang with ASan/UBSan runtimes is required for legacy tests.")
        endif()
        function(convolver_regression name labels)
            set(test_environment "CXX=${CMAKE_CXX_COMPILER}" "PYTHONDONTWRITEBYTECODE=1")
            if(APPLE AND CMAKE_OSX_SYSROOT)
                # Extraction harnesses invoke the compiler outside CMake.
                # Xcode's direct compiler path needs the selected SDK too.
                list(APPEND test_environment "SDKROOT=${CMAKE_OSX_SYSROOT}")
            endif()
            add_test(NAME regression.${name} COMMAND "${CMAKE_COMMAND}" -E env
                ${test_environment}
                "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/regression/${name}.py")
            set_tests_properties(regression.${name} PROPERTIES
                LABELS "regression;extracted-production;sanitizers;${labels}" TIMEOUT 300)
        endfunction()
        convolver_regression(core_regressions "dsp")
        convolver_regression(host_regressions "host;sample-conversion")
        convolver_regression(gain_regressions "gain")
        convolver_regression(branch_regressions "branches")
        convolver_regression(historical_diagnostics "diagnostics")
        convolver_regression(historical_io_regressions "io")
        convolver_regression(pipe_regressions "pipe;io")
        convolver_regression(pipe_dsp_regressions "pipe;dsp")
    endif()
    if(CONVOLVER_DOCUMENTATION_TESTS)
        add_test(NAME documentation COMMAND "${CMAKE_COMMAND}" -E env "PYTHONDONTWRITEBYTECODE=1"
            "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/regression/documentation_regressions.py")
        set_tests_properties(documentation PROPERTIES LABELS "docs;provenance;repository" TIMEOUT 30)
    endif()
    if(CONVOLVER_BUILD_NATIVE AND CONVOLVER_PACKAGE_TESTS)
        # IO-19: a core-only variant of the package file, which
        # packaging.consumer.stale-io puts beside a full build's I/O files.
        set(convolver_package_io FALSE)
        configure_package_config_file(cmake/ConvolverConfig.cmake.in
            "${CMAKE_CURRENT_BINARY_DIR}/consumer-core-only-config.cmake" INSTALL_DESTINATION ${package_dir})
        configure_file(tests/consumer/cache.cmake.in consumer-cache.cmake @ONLY)
        configure_file(tests/consumer/verify.cmake.in consumer-verification.cmake @ONLY)
        # One CTest entry per consumer, so they can run side by side. The
        # install step copies the consumer project and relocates the package
        # once for all of them. consumer_builds configure, build and test a
        # consumer; consumer_checks only configure one that a component's
        # refusal stops or whose parent has no CTest (CI-78), or start the
        # installed tools.
        set(consumer_builds installed-core source-core)
        set(consumer_checks source-no-ctest missing-component stale-io)
        if(CONVOLVER_BUILD_IO)
            list(APPEND consumer_builds installed-io)
        else()
            list(APPEND consumer_checks missing-io)
        endif()
        if(CONVOLVER_BUILD_CLI)
            list(APPEND consumer_checks installed-tools)
        endif()
        set(consumer_cases ${consumer_builds} ${consumer_checks})
        foreach(step IN ITEMS install LISTS consumer_cases)
            add_test(NAME packaging.consumer.${step} COMMAND "${CMAKE_COMMAND}" "-DCONFIG=$<CONFIG>"
                "-DSTEP=${step}" "-DTOOL_DIR=$<$<TARGET_EXISTS:convolver_cli>:$<TARGET_FILE_DIR:convolver_cli>>"
                -P "${CMAKE_CURRENT_BINARY_DIR}/consumer-verification.cmake")
            set_tests_properties(packaging.consumer.${step} PROPERTIES LABELS "packaging;consumer;real-libraries"
                TIMEOUT 180)
        endforeach()
        set_tests_properties(packaging.consumer.install PROPERTIES FIXTURES_SETUP consumer_package)
        list(TRANSFORM consumer_cases PREPEND packaging.consumer.)
        list(TRANSFORM consumer_builds PREPEND packaging.consumer.)
        set_tests_properties(${consumer_cases} PROPERTIES FIXTURES_REQUIRED consumer_package)
        # A build runs with --parallel 2, so CTest counts two CPUs for it
        # rather than running four such builds beside four other tests
        # (CI-22: other tests then ran on an oversubscribed runner). The
        # checks run one process at a time and keep the default one CPU
        # (CI-73): CTest starts a two-CPU test only when two CPUs are free
        # at once, so each check counted as two had waited for the end of
        # the run and then run alone.
        set_tests_properties(${consumer_builds} PROPERTIES PROCESSORS 2)
        # This one compiles the whole library: 113 to 119 s on Windows CI, and
        # more than 180 s on a runner where other tests took up to twice as
        # long as usual (27 December 2026).
        set_tests_properties(packaging.consumer.source-core PROPERTIES TIMEOUT 400)
        # The source-tree build is the longest consumer (18 s in a Linux
        # sanitizer build): as a two-CPU test it started only at the end of
        # the run, which then waited for it alone. Counted as one CPU, with a
        # COST (below), it starts first, and builds with one job to match
        # (tests/consumer/verify.cmake.in).
        set_tests_properties(packaging.consumer.source-core PROPERTIES PROCESSORS 1)
    endif()
    # CI-9: ctest --parallel starts the costliest ready tests first, so the
    # long ones do not start late and finish last. Each COST is about the
    # test's longest time in CI, in seconds (macOS Debug with sanitizers, 25
    # October 2026; native.engine_stress, native.engine and native.host on 16
    # November 2026, CI-38; native.engine_stress again from Linux's Ooura build
    # on 26 November 2026, CI-55; native.torture from macOS on 27 November 2026,
    # ROBUST-10). CI-73 raised or added the rest from the slowest of the five
    # macOS test runs and the Windows runs of the native workflow on main at
    # 58c2316 (run 46754493680, 1 December 2026); the two 30 s reverb cases
    # share the 152 s their program took there in proportion to their times
    # in a Linux sanitizer build (13.7 and 12.5 s). native.engine and its two
    # idle cases (PERF-49) share the 120 s the program reached on macOS
    # after PERF-49 in the same way (22.6, 14.7 and 12.2 s in a Linux
    # sanitizer build with Ooura); native.engine was raised to the 76 s it
    # took in Linux CI's Debug build with Ooura after PERF-35 (CI-92, 7
    # December 2026). TEST-2 halved native.engine_stress's (14 December
    # 2026). Once a run is under way, CTest fills each CPU that comes free
    # with the costliest ready test that fits in it, so a test that needs
    # two CPUs (PROCESSORS 2) and waits for a fixture, as the package
    # consumers do, gains nothing from a COST. packaging.consumer.install's
    # COST is not a time: it starts that fixture setup first, so the
    # one-CPU source-core consumer can follow at once (TEST-2). Fixture
    # setups still run before the tests that need them. A name not defined
    # in this build is skipped, so rename tests here too.
    # TEST-11: start the long analyses early even in a fresh build. In
    # PR #811's first Linux run, decay_times started late and finished last
    # in every Debug build. The stress test uses Engine.
    set(test_costs native.decay_times 230 native.comparison 110 native.response 100
        native.engine_stress 220 upgrade.cli 20 native.journeys.long_reverb_64 79
        native.journeys.long_reverb_128 73 native.engine 76 native.engine.idle_baseline 36
        native.engine.idle_selected 30 native.cli 55 native.torture 50
        compatibility.corpus 45 native.fft_planning 36 versioning 36 native.host 35
        native.compare_cli 29 native.limits 28 native.load_timing_harness 27 native.kernel_divergence 25
        native.host_settings 20 native.host_lifecycle 20
        packaging.consumer.install 200 packaging.consumer.source-core 60)
    while(test_costs)
        list(POP_FRONT test_costs test_name test_cost)
        if(TEST ${test_name})
            set_tests_properties(${test_name} PROPERTIES COST ${test_cost})
        endif()
    endwhile()
    add_custom_target(check COMMAND "${CMAKE_CTEST_COMMAND}" --output-on-failure -C "$<CONFIG>"
        WORKING_DIRECTORY "${CMAKE_BINARY_DIR}" USES_TERMINAL VERBATIM)
    if(CONVOLVER_BUILD_NATIVE)
        add_dependencies(check ${native_targets})
    endif()
endif()

# PLUG-45: the plug-in windows' Try an Example filters, also in the package.
if(CONVOLVER_BUILD_VST3 OR CONVOLVER_BUILD_AU OR CONVOLVER_PACKAGE_PLUGINS)
    include(cmake/ConvolverTryExamples.cmake)
endif()

# PLUG-112: before the VST3 adapter, whose Linux view starts the program.
if(CONVOLVER_BUILD_LINUX_WINDOW)
    if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux" OR NOT CONVOLVER_BUILD_NATIVE)
        message(FATAL_ERROR "The prototype window program needs Linux and the portable core")
    endif()
    add_subdirectory(plugins/window)
endif()

if(CONVOLVER_BUILD_VST3)
    if(NOT CONVOLVER_BUILD_NATIVE)
        message(FATAL_ERROR "VST3 requires the portable core")
    endif()
    add_subdirectory(plugins/vst3)
endif()

if(CONVOLVER_BUILD_LV2)
    if(NOT CONVOLVER_BUILD_NATIVE)
        message(FATAL_ERROR "LV2 requires the portable core")
    endif()
    add_subdirectory(plugins/lv2)
endif()

if(CONVOLVER_BUILD_AU)
    if(NOT APPLE OR NOT CONVOLVER_BUILD_NATIVE)
        message(FATAL_ERROR "The Audio Unit adapter needs macOS and the portable core")
    endif()
    add_subdirectory(plugins/au)
endif()

if(CONVOLVER_PACKAGE_PLUGINS)
    include(cmake/ConvolverPluginPackaging.cmake)
endif()
