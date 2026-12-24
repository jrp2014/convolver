# SPDX-License-Identifier: GPL-2.0-or-later
# DIAG-51: run Convolver Doctor on the computer running the tests, as a user
# would with --save, and check that it wrote a whole report: status 0
# (nothing needs attention) or 1 (something does) are both a report.
if(NOT DOCTOR OR NOT REPORT)
    message(FATAL_ERROR "Give -DDOCTOR=<convolver-doctor.exe> -DREPORT=<file>")
endif()
get_filename_component(folder "${REPORT}" DIRECTORY)
file(MAKE_DIRECTORY "${folder}")
file(REMOVE "${REPORT}")
execute_process(COMMAND "${DOCTOR}" --save "${REPORT}" RESULT_VARIABLE status TIMEOUT 100)
if(NOT status MATCHES "^[01]$")
    message(FATAL_ERROR "convolver-doctor --save exited with ${status}, not 0 or 1")
endif()
# On Windows, file(READ) turns CRLF into LF, so the saved bytes are checked
# in hexadecimal: a UTF-8 byte order mark, then Windows line ends.
file(READ "${REPORT}" bytes HEX)
string(FIND "${bytes}" "efbbbf" at)
if(NOT at EQUAL 0)
    message(FATAL_ERROR "The saved report does not start with a UTF-8 byte order mark")
endif()
string(FIND "${bytes}" "0d0a436f6d70757465720d0a" at)
if(at EQUAL -1)
    message(FATAL_ERROR "The saved report lacks \"Computer\" on a line of its own ending in CRLF")
endif()
file(READ "${REPORT}" report)
string(REPLACE "\r\n" "\n" report "${report}")
message(STATUS "The report (status ${status}):\n${report}")
foreach(part "Convolver Doctor " "Read-only: Convolver Doctor changed nothing" "\nComputer\n"
        "  Windows: " "  Processor: " "Installed apps" "Plug-ins in the folders hosts scan"
        "Which copy each kind of host finds")
    string(FIND "${report}" "${part}" at)
    if(at EQUAL -1)
        message(FATAL_ERROR "The report lacks \"${part}\"")
    endif()
endforeach()
if(status EQUAL 0)
    string(FIND "${report}" "Nothing needs attention." at)
else()
    string(FIND "${report}" "attention:\n- " at)
endif()
if(at EQUAL -1)
    message(FATAL_ERROR "Status ${status} does not match the report's summary")
endif()
# A usage error is status 2.
execute_process(COMMAND "${DOCTOR}" --save RESULT_VARIABLE status TIMEOUT 100
    OUTPUT_QUIET ERROR_QUIET)
if(NOT status EQUAL 2)
    message(FATAL_ERROR "convolver-doctor --save with no file exited with ${status}, not 2")
endif()
