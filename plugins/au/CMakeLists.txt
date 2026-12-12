# SPDX-License-Identifier: GPL-2.0-or-later
# The Audio Unit (AUv2 effect) adapter, Convolver.component, on Apple's
# AudioUnitSDK (Apache-2.0). The built component is distributed under
# GPL-3.0-or-later (owner's decision, 21 October 2026); see NOTICE.txt.
cmake_minimum_required(VERSION 3.20)
set(CONVOLVER_AU_SDK "" CACHE PATH "AudioUnitSDK source directory, the newest release (docs/develop/build.md)")
if(NOT EXISTS "${CONVOLVER_AU_SDK}/include/AudioUnitSDK/AUBase.h")
    message(FATAL_ERROR "Set CONVOLVER_AU_SDK to an AudioUnitSDK source directory; "
        "scripts/release/sources.py --latest --fetch ... audiounitsdk unpacks the newest release "
        "(docs/develop/build.md#supporting-libraries)")
endif()

# The SDK as published, compiled as C++23 (it needs std::expected).
file(GLOB ausdk_sources CONFIGURE_DEPENDS "${CONVOLVER_AU_SDK}/src/AudioUnitSDK/*.cpp")
add_library(convolver_ausdk STATIC ${ausdk_sources})
target_include_directories(convolver_ausdk SYSTEM PUBLIC "${CONVOLVER_AU_SDK}/include")
target_compile_features(convolver_ausdk PUBLIC cxx_std_23)
target_compile_options(convolver_ausdk PRIVATE -w)
set_target_properties(convolver_ausdk PROPERTIES CXX_EXTENSIONS OFF POSITION_INDEPENDENT_CODE ON
    CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON)
target_link_libraries(convolver_ausdk PUBLIC "-framework AudioToolbox" "-framework CoreAudio"
    "-framework CoreFoundation" "-framework CoreMIDI")

# The exact SDK, for the Convolver log (CI-6).
include("${PROJECT_SOURCE_DIR}/cmake/ConvolverSdkDescription.cmake")
convolver_sdk_description("AudioUnitSDK" "${CONVOLVER_AU_SDK}")

# The adapter itself, shared by the component and its tests.
add_library(convolver_au_adapter STATIC effect.cpp effect_state.cpp effect_properties.cpp)
target_include_directories(convolver_au_adapter PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}"
    "${PROJECT_SOURCE_DIR}/portable" "${Convolver_BINARY_DIR}/generated")
# Filter files chosen in the window are read with macOS's AudioToolbox, not
# libsndfile (jrp's decision, 30 October 2026), so the component links nothing
# beyond macOS, which tests/au/bundle_tests.py checks. LIBSNDFILE reads them
# as the other platforms and the tools do, as a fallback; the component then
# needs libsndfile wherever it runs (jrp, 30 October 2026).
set(CONVOLVER_AU_FILE_READER "AUDIOTOOLBOX" CACHE STRING
    "How the Audio Unit reads filter files: AUDIOTOOLBOX (macOS's own) or LIBSNDFILE")
set_property(CACHE CONVOLVER_AU_FILE_READER PROPERTY STRINGS AUDIOTOOLBOX LIBSNDFILE)
string(TOUPPER "${CONVOLVER_AU_FILE_READER}" au_file_reader)
if(au_file_reader STREQUAL "AUDIOTOOLBOX")
    set(au_reader_library convolver_audio_toolbox)
elseif(au_file_reader STREQUAL "LIBSNDFILE")
    if(NOT TARGET convolver_io)
        message(FATAL_ERROR "CONVOLVER_AU_FILE_READER=LIBSNDFILE needs CONVOLVER_BUILD_IO")
    endif()
    set(au_reader_library convolver_io)
    message(WARNING "CONVOLVER_AU_FILE_READER=LIBSNDFILE: the component links libsndfile, which "
        "every Mac that loads it must have. Use AUDIOTOOLBOX for components you distribute.")
else()
    message(FATAL_ERROR "CONVOLVER_AU_FILE_READER must be AUDIOTOOLBOX or LIBSNDFILE")
endif()
message(STATUS "Audio Unit file reader: ${au_file_reader}")
# PLUG-26: a file chosen in the window, a filter file or a Convolver .vstpreset.
target_link_libraries(convolver_au_adapter PUBLIC convolver_ausdk Convolver::host
    convolver_chosen_file ${au_reader_library})
# Public: the window test reads with the same reader.
target_compile_definitions(convolver_au_adapter PUBLIC "CONVOLVER_AU_READER_${au_file_reader}=1")
# What au.bundle accepts: only macOS's libraries, unless a fallback (this
# reader, or CONVOLVER_FFT_BACKEND=FFTW) links another.
if(au_file_reader STREQUAL "AUDIOTOOLBOX" AND NOT fft_backend STREQUAL "FFTW")
    set(au_bundle_libraries system-only)
else()
    set(au_bundle_libraries any-libraries)
endif()
convolver_warnings(convolver_au_adapter)
set_target_properties(convolver_au_adapter PROPERTIES CXX_EXTENSIONS OFF POSITION_INDEPENDENT_CODE ON
    CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON)

# AU-6: Convolver's window, in AppKit (Objective-C++ with ARC): the view the
# VST3 plug-in shows too (plugins/editor/mac/), with the Audio Unit's view
# factory, compiled into the component and the window test. Objective-C
# classes share one namespace per process, so their names carry the version:
# two Convolver builds loaded in one host keep their own windows. The .mm
# files compile as CXX, as the VST3 plug-in's do (its CMakeLists.txt):
# enabling OBJCXX here breaks a build with both plug-ins, such as the preview
# candidates, because the VST3 SDK's directory, added before, has no rules for
# it.
string(REPLACE "." "_" au_class_version "${Convolver_VERSION}")
set(au_view_factory "ConvolverAUViewFactory_${au_class_version}")
set(mac_editor "${PROJECT_SOURCE_DIR}/plugins/editor/mac")
set(au_view_sources "${CMAKE_CURRENT_SOURCE_DIR}/view_factory.mm"
    "${mac_editor}/diagnostic_view.mm" "${mac_editor}/setting_rows.mm")
set_source_files_properties(${au_view_sources} PROPERTIES
    COMPILE_OPTIONS "-fobjc-arc"
    COMPILE_DEFINITIONS "CONVOLVER_AU_VIEW_FACTORY=${au_view_factory};CONVOLVER_DIAGNOSTIC_VIEW=ConvolverDiagnosticView_${au_class_version};CONVOLVER_SETTING_ROWS=ConvolverSettingRows_${au_class_version};CONVOLVER_SETTING=ConvolverSetting_${au_class_version}"
    INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR};${mac_editor}")
# The unit names the factory class and finds its own bundle for hosts.
target_compile_definitions(convolver_au_adapter PRIVATE
    "CONVOLVER_AU_VIEW_FACTORY_NAME=\"${au_view_factory}\""
    "CONVOLVER_AU_BUNDLE_ID=\"${CONVOLVER_ID_AU_BUNDLE}\"")

# AudioComponent versions are 0xMMMMmmbb: one byte each for minor and patch.
# Hosts rescan a component when its version changes, so a clamped number can
# hide an update from them.
set(au_minor ${Convolver_VERSION_MINOR})
set(au_patch ${Convolver_VERSION_PATCH})
if(au_minor GREATER 255 OR au_patch GREATER 255)
    message(WARNING "VERSION ${Convolver_VERSION}: an Audio Unit version holds at most 255 in its "
        "minor and patch numbers, so the component reports 255. Start a new minor version "
        "(docs/develop/versioning.md) so that hosts notice the update.")
    if(au_minor GREATER 255)
        set(au_minor 255)
    endif()
    if(au_patch GREATER 255)
        set(au_patch 255)
    endif()
endif()
math(EXPR CONVOLVER_AU_VERSION "(${Convolver_VERSION_MAJOR} << 16) | (${au_minor} << 8) | ${au_patch}")

add_library(convolver_au MODULE factory.cpp ${au_view_sources})
set_target_properties(convolver_au PROPERTIES
    BUNDLE TRUE BUNDLE_EXTENSION component OUTPUT_NAME Convolver
    MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/Info.plist.in"
    CXX_EXTENSIONS OFF CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON)
target_link_libraries(convolver_au PRIVATE convolver_au_adapter "-framework AppKit")
# CI-47: the adapter's warnings for the component's own sources too (the
# factory and the window).
convolver_warnings(convolver_au)
# Export only the factory, so the host process sees none of the engine's symbols.
target_link_options(convolver_au PRIVATE "LINKER:-exported_symbol,_ConvolverAUFactory")
add_dependencies(convolver_au convolver_build_version)
# Preview candidates keep the component's debugging symbols outside the bundle
# (CONVOLVER_DEBUG_SYMBOLS): Convolver-au.dSYM, apart from the VST3 plug-in's
# Convolver.dSYM, since both executables are called Convolver. It strips the
# executable, so it comes before the signature below.
convolver_keep_symbols(convolver_au NAME Convolver-au)
# Licence notices inside the bundle, then an ad-hoc signature over the whole of
# it, the last step that changes the bundle. A built-in FFT brings its own
# (FFT-7): Accelerate is part of macOS, while PFFFT and Ooura are compiled in.
set(au_fft_notices)
set(au_licenses "$<TARGET_BUNDLE_CONTENT_DIR:convolver_au>/Resources/licenses")
if(fft_backend STREQUAL "PFFFT" OR fft_backend STREQUAL "OOURA")
    list(APPEND au_fft_notices COMMAND "${CMAKE_COMMAND}" -E copy
        "${PROJECT_SOURCE_DIR}/portable/third_party/ooura/README.md" "${au_licenses}/Ooura.txt")
endif()
if(fft_backend STREQUAL "PFFFT")
    list(APPEND au_fft_notices COMMAND "${CMAKE_COMMAND}" -E copy
        "${pffft_dir}/PFFFT.txt" "${au_licenses}/PFFFT.txt")
endif()
add_custom_command(TARGET convolver_au POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_BUNDLE_CONTENT_DIR:convolver_au>/Resources/licenses"
    COMMAND "${CMAKE_COMMAND}" -E copy "${CMAKE_CURRENT_SOURCE_DIR}/NOTICE.txt"
        "$<TARGET_BUNDLE_CONTENT_DIR:convolver_au>/Resources/licenses/NOTICE.txt"
    COMMAND "${CMAKE_COMMAND}" -E copy "${CMAKE_CURRENT_SOURCE_DIR}/GPL-3.0.txt"
        "$<TARGET_BUNDLE_CONTENT_DIR:convolver_au>/Resources/licenses/GPL-3.0.txt"
    COMMAND "${CMAKE_COMMAND}" -E copy "${CONVOLVER_AU_SDK}/LICENSE.txt"
        "$<TARGET_BUNDLE_CONTENT_DIR:convolver_au>/Resources/licenses/AudioUnitSDK-LICENSE.txt"
    ${au_fft_notices}
    COMMAND codesign --force --sign - --timestamp=none "$<TARGET_BUNDLE_DIR:convolver_au>"
    VERBATIM)

if(CONVOLVER_BUILD_TESTS)
    find_package(Python3 3.8 REQUIRED COMPONENTS Interpreter)
    # AU-specific checks, through the Audio Unit API with the unit registered in-process.
    add_executable(convolver_au_tests "${PROJECT_SOURCE_DIR}/tests/au/adapter_tests.cpp")
    target_link_libraries(convolver_au_tests PRIVATE convolver_au_adapter convolver_presets)
    add_test(NAME au.adapter COMMAND convolver_au_tests)
    # The bundle: identities from the registry, one exported symbol, notices, signature.
    add_test(NAME au.bundle COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tests/au/bundle_tests.py"
        "${PROJECT_SOURCE_DIR}/plugins/identities.json" "$<TARGET_BUNDLE_DIR:convolver_au>" "${PROJECT_VERSION}"
        ${au_bundle_libraries} ${fft_backend})
    set_tests_properties(au.adapter au.bundle PROPERTIES LABELS "au;real-libraries" TIMEOUT 180)
    # CI-27: the adapter test's log, and the file it rotated to, reach the CI
    # evidence after the test aborts or is killed.
    add_test(NAME au.log_evidence COMMAND "${CMAKE_COMMAND}" -E env "PYTHONDONTWRITEBYTECODE=1"
        "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tests/au/log_evidence_tests.py"
        "$<TARGET_FILE:convolver_au_tests>")
    set_tests_properties(au.log_evidence PROPERTIES LABELS "au;real-libraries" TIMEOUT 120)
    set(au_test_targets convolver_au convolver_au_tests)
    # PLUG-2: the shared harness, against the oracle and the CLI renders that
    # examples.first_use leaves behind.
    if(TARGET convolver_cli AND CONVOLVER_BUILD_NATIVE)
        add_executable(convolver_au_harness "${PROJECT_SOURCE_DIR}/tests/au/harness_tests.cpp")
        target_link_libraries(convolver_au_harness PRIVATE convolver_test_harness convolver_au_adapter convolver_presets Convolver::io)
        add_test(NAME au.harness COMMAND convolver_au_harness "${PROJECT_BINARY_DIR}/first-use/fixtures.txt")
        set_tests_properties(au.harness PROPERTIES LABELS "au;real-libraries;plug2"
            TIMEOUT 300 FIXTURES_REQUIRED first_use_renders COST 60)
        list(APPEND au_test_targets convolver_au_harness)
    endif()
    # AU-6: the window, opened off screen on a unit registered in-process.
    add_executable(convolver_au_editor_tests "${PROJECT_SOURCE_DIR}/tests/au/editor_tests.mm"
        ${au_view_sources})
    set_source_files_properties("${PROJECT_SOURCE_DIR}/tests/au/editor_tests.mm" PROPERTIES
        COMPILE_OPTIONS "-fobjc-arc"
        COMPILE_DEFINITIONS "CONVOLVER_DIAGNOSTIC_VIEW=ConvolverDiagnosticView_${au_class_version};CONVOLVER_SETTING_ROWS=ConvolverSettingRows_${au_class_version};CONVOLVER_SETTING=ConvolverSetting_${au_class_version};CONVOLVER_AU_VIEW_FACTORY=${au_view_factory}"
        INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR};${mac_editor}")
    set_target_properties(convolver_au_editor_tests PROPERTIES CXX_STANDARD 23 CXX_EXTENSIONS OFF)
    target_link_libraries(convolver_au_editor_tests PRIVATE convolver_au_adapter convolver_presets
        "-framework AppKit")
    add_test(NAME au.editor COMMAND convolver_au_editor_tests)
    set_tests_properties(au.editor PROPERTIES LABELS "au;real-libraries" TIMEOUT 180)
    list(APPEND au_test_targets convolver_au_editor_tests)
    # PLUG-7: lifecycle sequences against the reference model.
    add_executable(convolver_au_lifecycle "${PROJECT_SOURCE_DIR}/tests/au/lifecycle_tests.cpp")
    target_link_libraries(convolver_au_lifecycle PRIVATE convolver_test_lifecycle convolver_test_load_timing
            convolver_au_adapter convolver_presets)
    add_test(NAME au.lifecycle COMMAND convolver_au_lifecycle ${CONVOLVER_LIFECYCLE_LENGTH})
    # COST: the longest tests start first under ctest --parallel (CI-9).
    set_tests_properties(au.lifecycle PROPERTIES LABELS "au;real-libraries;plug7" TIMEOUT 600 COST 25)
    # The loading-responsiveness timings (TODO.md).
    add_test(NAME au.load_timing COMMAND convolver_au_lifecycle --load-timing
        "${PROJECT_BINARY_DIR}/au-load-timing")
    # Alone, so that other tests do not take its machine (RUN_SERIAL);
    # skipped, not passed, when an entry did not qualify (PERF-10).
    set_tests_properties(au.load_timing PROPERTIES LABELS "au;real-libraries;timing" TIMEOUT 600
        RUN_SERIAL TRUE SKIP_RETURN_CODE 77)
    list(APPEND au_test_targets convolver_au_lifecycle)
    # PERF-69 EXPERIMENT (temporary, to be reverted): the time-constraint thread
    # and the old thread alternating on one runner, to compare the holds.
    add_test(NAME au.load_timing_ab_1_rt COMMAND convolver_au_lifecycle --load-timing
        "${PROJECT_BINARY_DIR}/au-load-timing-ab-1")
    set_tests_properties(au.load_timing_ab_1_rt PROPERTIES LABELS "au;real-libraries;timing" TIMEOUT 600
        RUN_SERIAL TRUE SKIP_RETURN_CODE 77)
    add_test(NAME au.load_timing_ab_2_std COMMAND convolver_au_lifecycle --load-timing
        "${PROJECT_BINARY_DIR}/au-load-timing-ab-2" --standard-thread)
    set_tests_properties(au.load_timing_ab_2_std PROPERTIES LABELS "au;real-libraries;timing" TIMEOUT 600
        RUN_SERIAL TRUE SKIP_RETURN_CODE 77)
    add_test(NAME au.load_timing_ab_3_std COMMAND convolver_au_lifecycle --load-timing
        "${PROJECT_BINARY_DIR}/au-load-timing-ab-3" --standard-thread)
    set_tests_properties(au.load_timing_ab_3_std PROPERTIES LABELS "au;real-libraries;timing" TIMEOUT 600
        RUN_SERIAL TRUE SKIP_RETURN_CODE 77)
    add_test(NAME au.load_timing_ab_4_rt COMMAND convolver_au_lifecycle --load-timing
        "${PROJECT_BINARY_DIR}/au-load-timing-ab-4")
    set_tests_properties(au.load_timing_ab_4_rt PROPERTIES LABELS "au;real-libraries;timing" TIMEOUT 600
        RUN_SERIAL TRUE SKIP_RETURN_CODE 77)
    add_test(NAME au.load_timing_ab_5_rt COMMAND convolver_au_lifecycle --load-timing
        "${PROJECT_BINARY_DIR}/au-load-timing-ab-5")
    set_tests_properties(au.load_timing_ab_5_rt PROPERTIES LABELS "au;real-libraries;timing" TIMEOUT 600
        RUN_SERIAL TRUE SKIP_RETURN_CODE 77)
    add_test(NAME au.load_timing_ab_6_std COMMAND convolver_au_lifecycle --load-timing
        "${PROJECT_BINARY_DIR}/au-load-timing-ab-6" --standard-thread)
    set_tests_properties(au.load_timing_ab_6_std PROPERTIES LABELS "au;real-libraries;timing" TIMEOUT 600
        RUN_SERIAL TRUE SKIP_RETURN_CODE 77)
    foreach(target IN ITEMS convolver_au_tests convolver_au_harness convolver_au_lifecycle
            convolver_au_editor_tests)
        if(TARGET ${target})
            set_target_properties(${target} PROPERTIES CXX_EXTENSIONS OFF)
            target_include_directories(${target} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
            # CI-47: the adapter's warnings for the tests too.
            convolver_warnings(${target})
        endif()
    endforeach()
    add_dependencies(check ${au_test_targets})
    # CI-9: everything the au.* tests and their examples.first_use fixture run,
    # so a job that runs only `ctest -L au` can build this rather than every
    # test (as convolver_lv2_tests does for LV2). A new test's target joins
    # au_test_targets above.
    add_custom_target(convolver_au_suite)
    add_dependencies(convolver_au_suite ${au_test_targets})
    if(TARGET convolver_cli)
        add_dependencies(convolver_au_suite convolver_cli)
    endif()
    # DIAG-1: each test's Convolver log, and the recent filters beside it, in a
    # folder of its own in the build folder (CI-76), au.lifecycle's included.
    # au.adapter and au.editor read what their log gained (CI-27); au.editor
    # counts the recent filters. Deferred to the end of this folder.
    cmake_language(DEFER CALL convolver_test_logs)
endif()

# The adapter, the SDK (only Convolver's targets link it) and the tests.
convolver_sanitize(convolver_ausdk convolver_au_adapter convolver_au convolver_au_tests
    convolver_au_harness convolver_au_lifecycle convolver_au_editor_tests)
