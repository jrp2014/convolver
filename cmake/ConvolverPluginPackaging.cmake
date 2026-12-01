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
# CONVOLVER_DEBUG_SYMBOLS (the VST3 bundle's own CMakeLists keeps its). The
# CLI's symbols are convolver-cli.*, apart from the plug-in's Convolver.*.
convolver_keep_symbols(convolver_cli NAME convolver-cli)
foreach(tool IN ITEMS convolver_preset_tool convolver_equalizer_apo)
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
        execute_process(COMMAND "${GIT_EXECUTABLE}" rev-parse HEAD WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
            OUTPUT_VARIABLE source_commit OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
        execute_process(COMMAND "${GIT_EXECUTABLE}" status --porcelain --untracked-files=normal
            WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}" OUTPUT_VARIABLE source_status COMMAND_ERROR_IS_FATAL ANY)
        if(source_status)
            set(source_dirty true)
        endif()
    endif()
endif()
# REL-29: the compile options of every target the packaged binaries are built
# from, theirs and those of the libraries they link, and of each target's
# sources, keyed "target" and "target source". verify_artifact.py refuses a
# processor-specific option in any of them but the AVX2 kernels' own file.
# Also each of those targets' directories' CMAKE_C(XX)_FLAGS(_RELEASE), keyed
# "directory path", which a subdirectory can change. Not seen: an imported
# target that is neither global nor visible here (one made by pkg-config in
# a subdirectory, such as the LV2 headers'), whose options the Linux
# candidate's run without AVX2 (without_avx2.py) covers at run time.
# Unevaluated: a generator expression is recorded as written, with each $
# escaped as \u0024 so that file(GENERATE) leaves it alone.
function(convolver_record_options key)
    if(ARGN)
        list(JOIN ARGN " " options)
        string(REPLACE "\\" "\\\\" options "${options}")
        string(REPLACE "\"" "\\\"" options "${options}")
        string(JSON convolver_compile_options SET "${convolver_compile_options}" "${key}" "\"${options}\"")
        set(convolver_compile_options "${convolver_compile_options}" PARENT_SCOPE)
    endif()
endfunction()
set(convolver_scan_pending ${convolver_packaged_plugins} ${convolver_packaged_tools})
set(convolver_scan_seen "")
set(convolver_compile_options "{}")
while(convolver_scan_pending)
    list(POP_FRONT convolver_scan_pending convolver_scan_target)
    # $<LINK_ONLY:Threads::Threads> and the like name a target too.
    string(REGEX REPLACE "^\\$<[A-Z_]+:([^$<>]+)>$" "\\1" convolver_scan_target "${convolver_scan_target}")
    if(NOT TARGET "${convolver_scan_target}" OR convolver_scan_target IN_LIST convolver_scan_seen)
        continue()
    endif()
    list(APPEND convolver_scan_seen "${convolver_scan_target}")
    get_target_property(convolver_scan_aliased "${convolver_scan_target}" ALIASED_TARGET)
    if(convolver_scan_aliased)
        list(APPEND convolver_scan_pending "${convolver_scan_aliased}")
        continue()
    endif()
    get_target_property(convolver_scan_type "${convolver_scan_target}" TYPE)
    set(convolver_scan_properties INTERFACE_COMPILE_OPTIONS INTERFACE_LINK_LIBRARIES)
    get_target_property(convolver_scan_imported "${convolver_scan_target}" IMPORTED)
    if(NOT convolver_scan_type STREQUAL "INTERFACE_LIBRARY" AND NOT convolver_scan_imported)
        list(APPEND convolver_scan_properties COMPILE_OPTIONS COMPILE_FLAGS LINK_LIBRARIES SOURCES)
    endif()
    set(convolver_scan_options "")
    set(convolver_scan_sources "")
    foreach(convolver_scan_property IN LISTS convolver_scan_properties)
        get_target_property(convolver_scan_value "${convolver_scan_target}" ${convolver_scan_property})
        if(NOT convolver_scan_value)
            continue()
        elseif(convolver_scan_property MATCHES "LINK_LIBRARIES$")
            list(APPEND convolver_scan_pending ${convolver_scan_value})
        elseif(convolver_scan_property STREQUAL "SOURCES")
            set(convolver_scan_sources ${convolver_scan_value})
        else()
            list(APPEND convolver_scan_options ${convolver_scan_value})
        endif()
    endforeach()
    convolver_record_options("${convolver_scan_target}" ${convolver_scan_options})
    get_target_property(convolver_scan_dir "${convolver_scan_target}" SOURCE_DIR)
    # A subdirectory can change the global flags for its own targets.
    set(convolver_scan_options "")
    foreach(convolver_scan_variable IN ITEMS CMAKE_CXX_FLAGS CMAKE_CXX_FLAGS_RELEASE CMAKE_C_FLAGS CMAKE_C_FLAGS_RELEASE)
        get_directory_property(convolver_scan_value DIRECTORY "${convolver_scan_dir}"
            DEFINITION ${convolver_scan_variable})
        list(APPEND convolver_scan_options ${convolver_scan_value})
    endforeach()
    cmake_path(RELATIVE_PATH convolver_scan_dir BASE_DIRECTORY "${PROJECT_SOURCE_DIR}"
        OUTPUT_VARIABLE convolver_scan_relative)
    convolver_record_options("directory ${convolver_scan_relative}" ${convolver_scan_options})
    foreach(convolver_scan_source IN LISTS convolver_scan_sources)
        if(convolver_scan_source MATCHES "^\\$<TARGET_OBJECTS:([^$<>]+)>$")
            # An OBJECT library's code is in the package too.
            list(APPEND convolver_scan_pending "${CMAKE_MATCH_1}")
            continue()
        elseif(convolver_scan_source MATCHES "\\$<")
            continue()
        endif()
        # A relative name would be looked up in this directory, not the target's.
        cmake_path(ABSOLUTE_PATH convolver_scan_source BASE_DIRECTORY "${convolver_scan_dir}" NORMALIZE)
        set(convolver_scan_options "")
        foreach(convolver_scan_property IN ITEMS COMPILE_OPTIONS COMPILE_FLAGS)
            get_source_file_property(convolver_scan_value "${convolver_scan_source}"
                TARGET_DIRECTORY "${convolver_scan_target}" ${convolver_scan_property})
            if(convolver_scan_value)
                list(APPEND convolver_scan_options ${convolver_scan_value})
            endif()
        endforeach()
        if(convolver_scan_options)
            cmake_path(RELATIVE_PATH convolver_scan_source BASE_DIRECTORY "${PROJECT_SOURCE_DIR}")
            convolver_record_options("${convolver_scan_target} ${convolver_scan_source}" ${convolver_scan_options})
        endif()
    endforeach()
endwhile()
string(REPLACE "$" "\\u0024" convolver_compile_options "${convolver_compile_options}")
# Generated from the actual configure/build, never hand-copied into policy.
file(GENERATE OUTPUT "${CMAKE_BINARY_DIR}/release-build-info-$<CONFIG>.json" CONTENT
"{\n  \"version\": \"${PROJECT_VERSION}\",\n  \"source_dirty\": ${source_dirty},\n  \"source_commit\": \"${source_commit}\",\n  \"backend\": \"${fft_backend}\",\n  \"pffft_version\": \"${pffft_version}\",\n  \"pffft_revision\": \"${pffft_revision}\",\n  \"pffft_notice_sha256\": \"${pffft_notice_sha256}\",\n  \"compiler\": \"${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}\",\n  \"configuration\": \"$<CONFIG>\",\n  \"flags\": \"${CMAKE_CXX_FLAGS} ${CMAKE_CXX_FLAGS_RELEASE}\",\n  \"c_flags\": \"${CMAKE_C_FLAGS} ${CMAKE_C_FLAGS_RELEASE}\",\n  \"runtime\": \"${CMAKE_MSVC_RUNTIME_LIBRARY}\",\n  \"compile_options\": ${convolver_compile_options}\n}\n")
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
    install(FILES "${PROJECT_SOURCE_DIR}/plugins/au/GPL-3.0.txt" DESTINATION licenses
        COMPONENT PluginDistribution)
endif()
if(TARGET convolver_lv2)
    # LV2/convolver.lv2: the library and its two Turtle files, as the build
    # folder's bundle; users copy it to ~/.lv2 (docs/use/install.md).
    get_target_property(lv2_library_dir convolver_lv2 LIBRARY_OUTPUT_DIRECTORY)
    install(DIRECTORY "${lv2_library_dir}/" DESTINATION "LV2/${CONVOLVER_ID_LV2_BUNDLE}"
        COMPONENT PluginDistribution USE_SOURCE_PERMISSIONS)
endif()
install(TARGETS ${convolver_packaged_tools} RUNTIME DESTINATION bin COMPONENT PluginDistribution)
set(examples_dir "${CMAKE_CURRENT_BINARY_DIR}/plugin-presets/$<CONFIG>")
add_custom_command(OUTPUT "${examples_dir}/examples.json"
    COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/scripts/release/generate_examples.py"
        --output "${examples_dir}" --converter "$<TARGET_FILE:convolver_preset_tool>"
    DEPENDS convolver_preset_tool "${PROJECT_SOURCE_DIR}/scripts/release/generate_examples.py"
        "${PROJECT_SOURCE_DIR}/tests/plugins/fixtures.py"
    VERBATIM)
add_custom_target(convolver_plugin_examples ALL DEPENDS "${examples_dir}/examples.json")
install(DIRECTORY "${examples_dir}/" DESTINATION presets COMPONENT PluginDistribution)
install(FILES "${PROJECT_SOURCE_DIR}/examples/plugin-presets/README.md" DESTINATION presets COMPONENT PluginDistribution)
# The first-use examples (DOC-1) for the user journeys (REL-2): each folder's
# filter, input.wav and expected.wav, plus a preset made from its filter and
# named after the example, such as first-use-stereo.vstpreset. Their
# README describes a source build, so the guides in docs/use/ take its place.
set(first_use_source "${PROJECT_SOURCE_DIR}/examples/first-use")
set(first_use_presets "${CMAKE_CURRENT_BINARY_DIR}/first-use-presets/$<CONFIG>")
add_custom_command(OUTPUT "${first_use_presets}/stamp"
    COMMAND "${CMAKE_COMMAND}" -E rm -rf "${first_use_presets}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${first_use_presets}/mono" "${first_use_presets}/stereo"
        "${first_use_presets}/crossover"
    COMMAND convolver_preset_tool "${first_use_source}/mono/impulse.wav" "${first_use_presets}/mono/first-use-mono.vstpreset"
    COMMAND convolver_preset_tool "${first_use_source}/stereo/filter.cfg" "${first_use_presets}/stereo/first-use-stereo.vstpreset"
    COMMAND convolver_preset_tool "${first_use_source}/crossover/filter.cfg"
        "${first_use_presets}/crossover/first-use-crossover.vstpreset"
    COMMAND "${CMAKE_COMMAND}" -E touch "${first_use_presets}/stamp"
    # This file too, so a renamed preset reaches an existing build folder.
    DEPENDS convolver_preset_tool "${CMAKE_CURRENT_LIST_FILE}" "${first_use_source}/mono/impulse.wav" "${first_use_source}/stereo/filter.cfg"
        "${first_use_source}/stereo/room.wav" "${first_use_source}/crossover/filter.cfg"
        "${first_use_source}/crossover/crossover.wav"
    VERBATIM)
add_custom_target(convolver_first_use_presets ALL DEPENDS "${first_use_presets}/stamp")
install(DIRECTORY "${first_use_source}/" DESTINATION examples/first-use COMPONENT PluginDistribution
    PATTERN README.md EXCLUDE)
install(DIRECTORY "${first_use_presets}/" DESTINATION examples/first-use COMPONENT PluginDistribution
    PATTERN stamp EXCLUDE)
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
    VERBATIM)
add_custom_target(convolver_packaged_guides ALL DEPENDS "${guides_dir}.stamp")
install(DIRECTORY "${guides_dir}/" DESTINATION docs COMPONENT PluginDistribution)
install(DIRECTORY "${PROJECT_SOURCE_DIR}/docs/use/images/" DESTINATION docs/use/images
    COMPONENT PluginDistribution)
install(FILES "${PROJECT_SOURCE_DIR}/COPYING" DESTINATION licenses RENAME Convolver.txt COMPONENT PluginDistribution)
if(fft_backend STREQUAL "OOURA" OR fft_backend STREQUAL "PFFFT")
    # The vendored Ooura FFT's notice and provenance, which quote its licence.
    # The PFFFT backend compiles Ooura in too, for transforms under 32 points.
    install(FILES "${PROJECT_SOURCE_DIR}/portable/third_party/ooura/README.md" DESTINATION licenses
        RENAME Ooura.txt COMPONENT PluginDistribution)
endif()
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
    endforeach()
    set(validator_argument)
    # As plugins/vst3: the SDK's validator cannot load an instrumented bundle.
    if(CONVOLVER_VST3_RUNTIME_VALIDATION AND NOT CONVOLVER_SANITIZERS)
        set(validator_argument --validator "$<TARGET_FILE:validator>")
    endif()
    add_test(NAME release.stage COMMAND "${Python3_EXECUTABLE}"
        "${PROJECT_SOURCE_DIR}/tests/release/staging.py" --build "${CMAKE_BINARY_DIR}"
        --cmake "${CMAKE_COMMAND}" --config "$<CONFIG>"
        ${validator_argument} --probe "$<TARGET_FILE:convolver_vst3_package_probe>")
    set_tests_properties(release.stage PROPERTIES LABELS "packaging;vst3;real-libraries" TIMEOUT 180)
    add_dependencies(check convolver_plugin_examples convolver_first_use_presets convolver_vst3_package_probe)
    # release.stage carries the vst3 label and installs the whole distribution.
    add_dependencies(convolver_vst3_suite convolver_vst3_package_probe convolver_plugin_examples
        convolver_first_use_presets convolver_packaged_guides ${convolver_packaged_plugins}
        ${convolver_packaged_tools})
endif()
set(CPACK_PACKAGE_NAME Convolver)
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_FILE_NAME "Convolver-${PROJECT_VERSION}-${CMAKE_SYSTEM_NAME}-${CMAKE_SYSTEM_PROCESSOR}")
set(CPACK_GENERATOR "ZIP;TGZ")
set(CPACK_COMPONENTS_ALL PluginDistribution)
set(CPACK_ARCHIVE_COMPONENT_INSTALL ON)
set(CPACK_COMPONENTS_GROUPING ALL_COMPONENTS_IN_ONE)
include(CPack)
