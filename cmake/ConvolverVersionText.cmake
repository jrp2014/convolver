# SPDX-License-Identifier: GPL-2.0-or-later
# REL-26: the text of a plug-in package's VERSION.txt, which names its release
# channel: a developer preview's says so, any other channel's says it is a
# release. contract.py's version_lines() holds the same text, and
# scripts/release/verify_artifact.py checks the staged file against it for
# the release policy's channel. As a script, for tests:
#   cmake -DVERSION=X.Y.Z -DCHANNEL=name -DOUTPUT=file -P ConvolverVersionText.cmake
function(convolver_version_text out version channel)
    if(channel STREQUAL "developer-preview")
        set(text "Convolver ${version}\nDeveloper preview; production qualification incomplete.\n")
    else()
        set(text "Convolver ${version}\nRelease.\n")
    endif()
    set(${out} "${text}" PARENT_SCOPE)
endfunction()

if(CMAKE_SCRIPT_MODE_FILE STREQUAL CMAKE_CURRENT_LIST_FILE)
    if(NOT DEFINED VERSION OR NOT DEFINED CHANNEL OR NOT DEFINED OUTPUT)
        message(FATAL_ERROR "VERSION, CHANNEL and OUTPUT are required")
    endif()
    convolver_version_text(text "${VERSION}" "${CHANNEL}")
    file(WRITE "${OUTPUT}" "${text}")
endif()
