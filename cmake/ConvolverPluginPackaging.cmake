# SPDX-License-Identifier: GPL-2.0-or-later
# Optional distribution, separate from the C++ library package and exports.
# The package ships the VST3 plug-in, on macOS the Audio Unit too (PLUG-5,
# AU-5), the LV2 bundle when it is built (LV2-5, Linux candidates), the CLI and the shared tools (PLUG-3 presets, HOST-4 Equalizer APO
# export).
if(NOT TARGET convolver_vst3 OR NOT TARGET convolver_cli OR NOT TARGET convolver_preset_tool
   OR NOT TARGET convolver_equalizer_apo)
    message(FATAL_ERROR "CONVOLVER_PACKAGE_PLUGINS requires VST3, I/O and the CLI tools "
        "(CONVOLVER_BUILD_VST3, CONVOLVER_BUILD_IO and CONVOLVER_BUILD_CLI)")
endif()
if(APPLE AND NOT TARGET convolver_au)
    message(FATAL_ERROR "CONVOLVER_PACKAGE_PLUGINS on macOS also packages the Audio Unit: add "
        "-DCONVOLVER_BUILD_AU=ON and CONVOLVER_AU_SDK (docs/develop/build.md#audio-unit)")
endif()
set(convolver_packaged_tools convolver_cli convolver_preset_tool convolver_equalizer_apo)
# DIAG-51: Windows packages also carry Convolver Doctor, beside the tools.
if(WIN32)
    list(APPEND convolver_packaged_tools convolver_doctor)
endif()
# CONVOLVER_DEBUG_SYMBOLS (the VST3 bundle's own CMakeLists keeps its). The
# CLI's symbols are convolver-cli.*, apart from the plug-in's Convolver.*.
convolver_keep_symbols(convolver_cli NAME convolver-cli)
foreach(tool IN LISTS convolver_packaged_tools)
    if(tool STREQUAL "convolver_cli")
        continue()
    endif()
    convolver_keep_symbols(${tool})
endforeach()
find_package(Python3 3.8 REQUIRED COMPONENTS Interpreter)
get_target_property(convolver_bundle convolver_vst3 SMTG_PLUGIN_PACKAGE_PATH)
if(APPLE)
    # TARGET_BUNDLE_DIR follows the actual configuration under Ninja Multi-Config too.
    set(convolver_bundle "$<TARGET_BUNDLE_DIR:convolver_vst3>")
endif()
set(convolver_packaged_plugins convolver_vst3)
if(TARGET convolver_au)
    list(APPEND convolver_packaged_plugins convolver_au)
endif()
if(TARGET convolver_lv2)
    # plugins/lv2/CMakeLists.txt keeps its symbols (convolver-lv2.debug).
    list(APPEND convolver_packaged_plugins convolver_lv2)
endif()
# The window programs in the VST3 bundle (Linux). plugins/window keeps
# their symbols, before they are copied there (REL-67).
list(APPEND convolver_packaged_plugins ${convolver_window_faces})
set_target_properties(${convolver_packaged_plugins} ${convolver_packaged_tools} PROPERTIES
    SKIP_BUILD_RPATH TRUE INSTALL_RPATH "" INSTALL_RPATH_USE_LINK_PATH FALSE)
set(CONVOLVER_DISTRIBUTION_LICENSE_DIR "" CACHE PATH "Notices produced by build_dependencies.py")
if(CONVOLVER_DISTRIBUTION_LICENSE_DIR)
    install(DIRECTORY "${CONVOLVER_DISTRIBUTION_LICENSE_DIR}/" DESTINATION licenses COMPONENT PluginDistribution)
endif()
set(source_commit "unknown")
set(source_dirty false)
if(EXISTS "${PROJECT_SOURCE_DIR}/SOURCE_COMMIT")
    file(STRINGS "${PROJECT_SOURCE_DIR}/SOURCE_COMMIT" source_commit LIMIT_COUNT 1)
else()
    find_package(Git QUIET)
    if(Git_FOUND)
        execute_process(COMMAND "${GIT_EXECUTABLE}" rev-parse --show-toplevel
            WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
            OUTPUT_VARIABLE git_root OUTPUT_STRIP_TRAILING_WHITESPACE RESULT_VARIABLE git_root_rc ERROR_QUIET)
        set(in_git_root FALSE)
        if(git_root_rc EQUAL 0 AND git_root)
            file(REAL_PATH "${git_root}" real_git_root)
            file(REAL_PATH "${PROJECT_SOURCE_DIR}" real_source_dir)
            cmake_path(COMPARE "${real_git_root}" EQUAL "${real_source_dir}" in_git_root)
        endif()
        if(in_git_root)
            execute_process(COMMAND "${GIT_EXECUTABLE}" rev-parse HEAD WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
                OUTPUT_VARIABLE source_commit OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
            execute_process(COMMAND "${GIT_EXECUTABLE}" status --porcelain --untracked-files=normal
                WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}" OUTPUT_VARIABLE source_status COMMAND_ERROR_IS_FATAL ANY)
            if(source_status)
                set(source_dirty true)
            endif()
        endif()
    endif()
endif()
# REL-29: verify_artifact.py checks the compile options of these targets and
# of everything they are built from, as CMake's file API reports them for
# Release (candidate.py asks for that report before configuring).
# REL-52: each string escaped as JSON (cmake/ConvolverJson.cmake), so flags
# holding quotes or backslashes leave the file valid.
include(ConvolverJson)
set(convolver_packaged_json)
foreach(target IN LISTS convolver_packaged_plugins convolver_packaged_tools)
    convolver_json_string(json "${target}")
    list(APPEND convolver_packaged_json "${json}")
endforeach()
list(JOIN convolver_packaged_json ", " convolver_packaged_json)
convolver_json_string(convolver_json_version "${PROJECT_VERSION}")
convolver_json_string(convolver_json_source_commit "${source_commit}")
convolver_json_string(convolver_json_backend "${fft_backend}")
convolver_json_string(convolver_json_pffft_version "${pffft_version}")
convolver_json_string(convolver_json_pffft_revision "${pffft_revision}")
convolver_json_string(convolver_json_pffft_notice_sha256 "${pffft_notice_sha256}")
convolver_json_string(convolver_json_compiler "${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}")
convolver_json_string(convolver_json_flags "${CMAKE_CXX_FLAGS} ${CMAKE_CXX_FLAGS_RELEASE}")
convolver_json_string(convolver_json_c_flags "${CMAKE_C_FLAGS} ${CMAKE_C_FLAGS_RELEASE}")
convolver_json_string(convolver_json_runtime "${CMAKE_MSVC_RUNTIME_LIBRARY}")
# Generated from the actual configure/build, never hand-copied into policy.
file(GENERATE OUTPUT "${CMAKE_BINARY_DIR}/release-build-info-$<CONFIG>.json" CONTENT
"{\n  \"version\": ${convolver_json_version},\n  \"source_dirty\": ${source_dirty},\n  \"source_commit\": ${convolver_json_source_commit},\n  \"backend\": ${convolver_json_backend},\n  \"pffft_version\": ${convolver_json_pffft_version},\n  \"pffft_revision\": ${convolver_json_pffft_revision},\n  \"pffft_notice_sha256\": ${convolver_json_pffft_notice_sha256},\n  \"compiler\": ${convolver_json_compiler},\n  \"configuration\": \"$<CONFIG>\",\n  \"flags\": ${convolver_json_flags},\n  \"c_flags\": ${convolver_json_c_flags},\n  \"runtime\": ${convolver_json_runtime},\n  \"packaged_targets\": [${convolver_packaged_json}]\n}\n")
# The SDK supplies the whole bundle path, including configuration expressions.
install(DIRECTORY "${convolver_bundle}" DESTINATION VST3 COMPONENT PluginDistribution USE_SOURCE_PERMISSIONS)
if(TARGET convolver_au)
    # The installers put Components/ in /Library/Audio/Plug-Ins/Components.
    # The bundle is signed when it is built, and copying it keeps the signature.
    install(DIRECTORY "$<TARGET_BUNDLE_DIR:convolver_au>" DESTINATION Components
        COMPONENT PluginDistribution USE_SOURCE_PERMISSIONS)
    # The component as a whole is GPL-3.0-or-later (its NOTICE.txt explains why).
    install(FILES "${PROJECT_SOURCE_DIR}/plugins/au/NOTICE.txt" DESTINATION licenses
        RENAME Convolver-AU.txt COMPONENT PluginDistribution)
endif()
# The tools, and the VST3 and LV2 plug-ins outside macOS, contain libsndfile,
# whose Apple ALAC code is Apache-2.0, so they are distributed as
# GPL-3.0-or-later (jrp, 5 December 2026; Convolver-libsndfile.txt says why).
# GPL-3.0.txt also serves the Audio Unit.
install(FILES "${PROJECT_SOURCE_DIR}/plugins/au/GPL-3.0.txt"
    "${PROJECT_SOURCE_DIR}/packaging/licenses/Apache-2.0.txt"
    "${PROJECT_SOURCE_DIR}/packaging/licenses/Convolver-libsndfile.txt"
    DESTINATION licenses COMPONENT PluginDistribution)
if(TARGET convolver_lv2)
    # LV2/convolver.lv2: the library and its two Turtle files, as the build
    # folder's bundle; users copy it to ~/.lv2 (docs/use/install.md).
    get_target_property(lv2_library_dir convolver_lv2 LIBRARY_OUTPUT_DIRECTORY)
    install(DIRECTORY "${lv2_library_dir}/" DESTINATION "LV2/${CONVOLVER_ID_LV2_BUNDLE}"
        COMPONENT PluginDistribution USE_SOURCE_PERMISSIONS)
endif()
install(TARGETS ${convolver_packaged_tools} RUNTIME DESTINATION bin COMPONENT PluginDistribution)
set(examples_dir "${CMAKE_CURRENT_BINARY_DIR}/plugin-examples/$<CONFIG>")
add_custom_command(OUTPUT "${examples_dir}/examples.json"
    COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/scripts/release/generate_examples.py"
        --output "${examples_dir}" --converter "$<TARGET_FILE:convolver_preset_tool>"
    DEPENDS convolver_preset_tool "${PROJECT_SOURCE_DIR}/scripts/release/generate_examples.py"
        "${PROJECT_SOURCE_DIR}/tests/plugins/fixtures.py"
    VERBATIM)
add_custom_target(convolver_plugin_examples ALL DEPENDS "${examples_dir}/examples.json")
# REL-32: examples/, beside examples/first-use/, since each example is an IR
# file and a .cfg as well as a preset.
install(DIRECTORY "${examples_dir}/" DESTINATION examples COMPONENT PluginDistribution)
install(FILES "${PROJECT_SOURCE_DIR}/examples/plugin-presets/README.md" DESTINATION examples COMPONENT PluginDistribution)
# REL-46: Windows keeps the filters in its movable VST3 bundle. The Mac
# plug-ins share the tools' copy. Linux has only the tools' copy.
if(NOT WIN32)
    install(DIRECTORY "${CONVOLVER_TRY_EXAMPLES_DIR}/" DESTINATION examples/try COMPONENT PluginDistribution)
endif()
install(FILES "${PROJECT_SOURCE_DIR}/examples/try/README.md" DESTINATION examples/try COMPONENT PluginDistribution)
# The first-use examples (DOC-1) for the user journeys (REL-2): each folder's
# filter, input.wav and expected.wav, plus a preset made from its filter and
# named after the example, such as first-use-stereo.vstpreset. Their
# README describes a source build, so the guides in docs/use/ take its place.
set(first_use_source "${PROJECT_SOURCE_DIR}/examples/first-use")
set(first_use_presets "${CMAKE_CURRENT_BINARY_DIR}/first-use-presets/$<CONFIG>")
add_custom_command(OUTPUT "${first_use_presets}/stamp"
    COMMAND "${CMAKE_COMMAND}" -E rm -rf "${first_use_presets}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${first_use_presets}/mono" "${first_use_presets}/stereo"
        "${first_use_presets}/crossover" "${first_use_presets}/formats"
    COMMAND convolver_preset_tool "${first_use_source}/mono/impulse.wav" "${first_use_presets}/mono/first-use-mono.vstpreset"
    COMMAND convolver_preset_tool "${first_use_source}/stereo/filter.cfg" "${first_use_presets}/stereo/first-use-stereo.vstpreset"
    COMMAND convolver_preset_tool "${first_use_source}/crossover/filter.cfg"
        "${first_use_presets}/crossover/first-use-crossover.vstpreset"
    # EDGE-1, PLUG-135: the whole list, for a host without a file chooser.
    COMMAND convolver_preset_tool --whole-list "${first_use_source}/formats/formats.txt"
        "${first_use_presets}/formats/first-use-formats.vstpreset"
    COMMAND "${CMAKE_COMMAND}" -E touch "${first_use_presets}/stamp"
    # This file too, so a renamed preset reaches an existing build folder.
    DEPENDS convolver_preset_tool "${CMAKE_CURRENT_LIST_FILE}" "${first_use_source}/mono/impulse.wav" "${first_use_source}/stereo/filter.cfg"
        "${first_use_source}/stereo/room.wav" "${first_use_source}/crossover/filter.cfg"
        "${first_use_source}/crossover/crossover.wav" "${first_use_source}/formats/formats.txt"
        "${first_use_source}/formats/stereo-96000.cfg" "${first_use_source}/formats/room-96000.wav"
    VERBATIM)
add_custom_target(convolver_first_use_presets ALL DEPENDS "${first_use_presets}/stamp")
install(DIRECTORY "${first_use_source}/" DESTINATION examples/first-use COMPONENT PluginDistribution
    PATTERN README.md EXCLUDE)
install(DIRECTORY "${first_use_presets}/" DESTINATION examples/first-use COMPONENT PluginDistribution
    PATTERN stamp EXCLUDE)
# REL-41: the smoke test's listening clip, and a 44100 Hz copy for hosts
# such as GarageBand, which the build generates rather than Git keeping it.
set(host_audio "${CMAKE_CURRENT_BINARY_DIR}/host-audio")
add_custom_command(OUTPUT "${host_audio}/transients-44100-stereo.wav"
    COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/examples/host-audio/generate.py"
        --rate 44100 --output "${host_audio}"
    DEPENDS "${PROJECT_SOURCE_DIR}/examples/host-audio/generate.py"
    VERBATIM)
add_custom_target(convolver_host_audio ALL DEPENDS "${host_audio}/transients-44100-stereo.wav")
install(FILES "${PROJECT_SOURCE_DIR}/examples/host-audio/transients-48000-stereo.wav"
    "${host_audio}/transients-44100-stereo.wav" DESTINATION examples/host-audio COMPONENT PluginDistribution)
# EDGE-5: the null test's recording, response and exact expected output, which
# the build works out with whole-number arithmetic, and the script that does,
# so a reader can work them out again.
set(null_test_source "${PROJECT_SOURCE_DIR}/examples/null-test")
set(null_test "${CMAKE_CURRENT_BINARY_DIR}/null-test")
add_custom_command(OUTPUT "${null_test}/expected.wav"
    COMMAND "${Python3_EXECUTABLE}" "${null_test_source}/reference.py" --write "${null_test}"
    DEPENDS "${null_test_source}/reference.py"
    VERBATIM)
add_custom_target(convolver_null_test ALL DEPENDS "${null_test}/expected.wav")
install(FILES "${null_test_source}/README.md" "${null_test_source}/reference.py" "${null_test}/input.wav"
    "${null_test}/reverb.wav" "${null_test}/expected.wav" DESTINATION examples/null-test COMPONENT PluginDistribution)
# Every user page (docs/use/), with links to other pages pointing at the source
# repository's copy at the packaged commit.
file(GLOB guide_sources CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/docs/use/*.md")
list(SORT guide_sources)
set(packaged_guides)
foreach(guide IN LISTS guide_sources)
    file(RELATIVE_PATH guide_path "${PROJECT_SOURCE_DIR}" "${guide}")
    list(APPEND packaged_guides "${guide_path}")
endforeach()
# Their images (the VST Compatible logo) ship at the same path, so the guides
# show them offline; package_docs.py refuses an image link it cannot resolve.
file(GLOB guide_images CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/docs/use/images/*")
set(guides_dir "${CMAKE_CURRENT_BINARY_DIR}/packaged-docs")
add_custom_command(OUTPUT "${guides_dir}.stamp"
    COMMAND "${CMAKE_COMMAND}" -E rm -rf "${guides_dir}"
    COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/scripts/release/package_docs.py"
        --source "${PROJECT_SOURCE_DIR}" --output "${guides_dir}" --version "${PROJECT_VERSION}"
        --revision "${source_commit}" --stamp "${guides_dir}.stamp" --packaged-dir docs/use/images
        ${packaged_guides}
    DEPENDS ${guide_sources} ${guide_images} "${PROJECT_SOURCE_DIR}/scripts/release/package_docs.py"
        "${PROJECT_SOURCE_DIR}/scripts/helpers.py"
    VERBATIM)
add_custom_target(convolver_packaged_guides ALL DEPENDS "${guides_dir}.stamp")
install(DIRECTORY "${guides_dir}/" DESTINATION docs COMPONENT PluginDistribution)
install(DIRECTORY "${PROJECT_SOURCE_DIR}/docs/use/images/" DESTINATION docs/use/images
    COMPONENT PluginDistribution)
install(FILES "${PROJECT_SOURCE_DIR}/COPYING" DESTINATION licenses RENAME Convolver.txt COMPONENT PluginDistribution)
# The vendored Ooura FFT's notice and provenance, which quote its licence.
# The PFFFT backend compiles Ooura in too, for transforms under 32 points, and
# every package's command line does, for its response analysis (EDGE-2).
install(FILES "${PROJECT_SOURCE_DIR}/portable/third_party/ooura/README.md" DESTINATION licenses
    RENAME Ooura.txt COMPONENT PluginDistribution)
if(fft_backend STREQUAL "PFFFT")
    # PFFFT's licence and every copyright notice in the sources compiled (FFT-2).
    install(FILES "${pffft_dir}/PFFFT.txt" DESTINATION licenses
        RENAME PFFFT.txt COMPONENT PluginDistribution)
endif()
# REL-26: the release policy's channel, which candidate.py passes.
set(CONVOLVER_RELEASE_CHANNEL "developer-preview" CACHE STRING
    "The release channel VERSION.txt names (the release policy's channel)")
include(ConvolverVersionText)
convolver_version_text(version_text "${PROJECT_VERSION}" "${CONVOLVER_RELEASE_CHANNEL}")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/plugin-VERSION.txt" "${version_text}")
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/plugin-VERSION.txt" DESTINATION . RENAME VERSION.txt COMPONENT PluginDistribution)
# Relocation is mandatory for release archives, tested with actual SDK tools.
if(CONVOLVER_BUILD_TESTS)
    foreach(release_test IN ITEMS manifest source artifact installer gate docs symbols)
        add_test(NAME release.${release_test} COMMAND "${Python3_EXECUTABLE}"
            "${PROJECT_SOURCE_DIR}/tests/release/${release_test}_tests.py")
        set_tests_properties(release.${release_test} PROPERTIES
            LABELS "packaging;backend-independent"
            TIMEOUT 60
            ENVIRONMENT "PYTHONDONTWRITEBYTECODE=1")
    endforeach()
    set(validator_argument)
    # As plugins/vst3: the SDK's validator cannot load an instrumented bundle.
    if(CONVOLVER_VST3_RUNTIME_VALIDATION AND NOT CONVOLVER_SANITIZERS)
        set(validator_argument --validator "$<TARGET_FILE:validator>")
    endif()
    add_test(NAME release.stage COMMAND "${Python3_EXECUTABLE}"
        "${PROJECT_SOURCE_DIR}/tests/release/staging.py" --build "${CMAKE_BINARY_DIR}"
        --cmake "${CMAKE_COMMAND}" --config "$<CONFIG>"
        ${validator_argument} --probe "$<TARGET_FILE:convolver_vst3_package_probe>"
        --try-examples "$<TARGET_FILE:convolver_try_examples_tests>")
    set_tests_properties(release.stage PROPERTIES LABELS "packaging;vst3;real-libraries" TIMEOUT 180)
    # Its probe starts the staged plug-in, which logs (DIAG-1, CI-76).
    convolver_test_logs(release.stage)
    # The probe loads every staged list. Its dependency generates the files
    # even where no bundle copy builds them first (PLUG-94).
    add_dependencies(check convolver_plugin_examples convolver_first_use_presets convolver_host_audio
        convolver_null_test convolver_packaged_guides ${convolver_packaged_plugins} ${convolver_packaged_tools}
        convolver_vst3_package_probe convolver_try_examples_tests)
    # release.stage carries the vst3 label and installs the whole distribution.
    add_dependencies(convolver_vst3_suite convolver_vst3_package_probe convolver_plugin_examples
        convolver_first_use_presets convolver_host_audio convolver_null_test convolver_packaged_guides ${convolver_packaged_plugins}
        ${convolver_packaged_tools} convolver_try_examples_tests)
endif()
set(CPACK_PACKAGE_NAME Convolver)
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_FILE_NAME "Convolver-${PROJECT_VERSION}-${CMAKE_SYSTEM_NAME}-${CMAKE_SYSTEM_PROCESSOR}")
set(CPACK_GENERATOR "ZIP;TGZ")
set(CPACK_COMPONENTS_ALL PluginDistribution)
set(CPACK_ARCHIVE_COMPONENT_INSTALL ON)
set(CPACK_COMPONENTS_GROUPING ALL_COMPONENTS_IN_ONE)
include(CPack)
