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
file(READ "${REPORT}" report)
message(STATUS "The report (status ${status}):\n${report}")
foreach(part "Convolver Doctor " "Read-only: Convolver Doctor changed nothing" "\r\nComputer\r\n"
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
    string(FIND "${report}" "attention:\r\n- " at)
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
