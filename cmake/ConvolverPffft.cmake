# SPDX-License-Identifier: GPL-2.0-or-later
# Resolve once per build tree. Release candidates and source-tree consumer
# tests provide the same stamped upstream tree they already unpacked.
set(CONVOLVER_PFFFT_SOURCE_DIR "" CACHE PATH "PFFFT source directory unpacked by scripts/release/sources.py")
if(CONVOLVER_PFFFT_SOURCE_DIR)
    set(pffft_dir "${CONVOLVER_PFFFT_SOURCE_DIR}")
else()
    set(pffft_deps "${CMAKE_CURRENT_BINARY_DIR}/_deps")
    set(pffft_dir "${pffft_deps}/pffft")
    if(FETCHCONTENT_FULLY_DISCONNECTED AND NOT EXISTS "${pffft_dir}/.convolver-source.json")
        message(FATAL_ERROR "Offline PFFFT build needs CONVOLVER_PFFFT_SOURCE_DIR or a previously configured build tree")
    endif()
    if(NOT EXISTS "${pffft_dir}/.convolver-source.json")
        find_package(Python3 3.8 REQUIRED COMPONENTS Interpreter)
        execute_process(COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/release/sources.py"
            --latest --fetch --cache "${pffft_deps}/archives" --destination "${pffft_deps}" pffft
            COMMAND_ERROR_IS_FATAL ANY)
    endif()
endif()

file(READ "${pffft_dir}/.convolver-source.json" pffft_record)
string(JSON pffft_version GET "${pffft_record}" version)
string(JSON pffft_revision GET "${pffft_record}" revision)
# Earlier releases do not check allocations in pffft_new_setup (FFT-2).
if(pffft_version VERSION_LESS "1.3.2")
    message(FATAL_ERROR "PFFFT 1.3.2 or newer is required for safe setup allocation")
endif()
message(STATUS "Convolver PFFFT: ${pffft_version} (${pffft_revision})")
file(SHA256 "${pffft_dir}/PFFFT.txt" pffft_notice_sha256)
