# SPDX-License-Identifier: GPL-2.0-or-later
# REL-52: a CMake value as a JSON string, quotes included, for files CMake
# writes by hand (release-build-info-<config>.json): backslashes, quotes and
# control characters are escaped, so compiler flags such as
# -DNAME="a\b" leave the file valid JSON. As a script, for tests:
#   cmake -DVALUE=text -DOUTPUT=file -P ConvolverJson.cmake
# writes {"value": <VALUE as a JSON string>} to OUTPUT.
function(convolver_json_string out value)
    string(REPLACE "\\" "\\\\" value "${value}")
    string(REPLACE "\"" "\\\"" value "${value}")
    string(REPLACE "\n" "\\n" value "${value}")
    string(REPLACE "\r" "\\r" value "${value}")
    string(REPLACE "\t" "\\t" value "${value}")
    # The other control characters, which JSON allows only escaped.
    foreach(code RANGE 1 31)
        if(NOT code EQUAL 9 AND NOT code EQUAL 10 AND NOT code EQUAL 13)
            string(ASCII ${code} character)
            math(EXPR high "${code} / 16")
            math(EXPR low "${code} % 16")
            string(SUBSTRING "0123456789abcdef" ${low} 1 low)
            string(REPLACE "${character}" "\\u00${high}${low}" value "${value}")
        endif()
    endforeach()
    set(${out} "\"${value}\"" PARENT_SCOPE)
endfunction()

if(CMAKE_SCRIPT_MODE_FILE STREQUAL CMAKE_CURRENT_LIST_FILE)
    if(NOT DEFINED VALUE OR NOT DEFINED OUTPUT)
        message(FATAL_ERROR "VALUE and OUTPUT are required")
    endif()
    convolver_json_string(json "${VALUE}")
    file(WRITE "${OUTPUT}" "{\"value\": ${json}}\n")
endif()
