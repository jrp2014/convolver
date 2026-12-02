# SPDX-License-Identifier: GPL-2.0-or-later
# REL-29: record the compile options of the targets a package is built from,
# as CMake resolves them for each configuration and language, for
# scripts/release/verify_artifact.py to check.
#
# convolver_record_compile_options(<folder> <target>...) follows each target's
# links (static and OBJECT libraries, $<TARGET_OBJECTS:...> sources included)
# to every target whose code is compiled into it, and writes for each one
# <folder>/<config>-<language>/<target>.txt, one line a scope, a tab between
# scope and options:
#
#   <target>                  its COMPILE_OPTIONS as the compiler gets them: its
#                             own and every linked library's interface options,
#                             with configuration and language conditions
#                             resolved; and its COMPILE_FLAGS
#   <target> <source>         that source's COMPILE_OPTIONS and COMPILE_FLAGS,
#                             resolved the same way (path from the top source folder)
#   directory <folder>        CMAKE_<LANG>_FLAGS and, for Release,
#                             CMAKE_<LANG>_FLAGS_RELEASE in the folder that
#                             made the target (path from the top source folder)
#
# Interface and imported libraries get no file: their options reach the
# targets that link them.
function(convolver_record_compile_options folder)
    set(pending ${ARGN})
    set(seen "")
    while(pending)
        list(POP_FRONT pending target)
        if(NOT TARGET "${target}" OR target IN_LIST seen)
            continue()
        endif()
        list(APPEND seen "${target}")
        get_target_property(aliased "${target}" ALIASED_TARGET)
        if(aliased)
            list(APPEND pending "${aliased}")
            continue()
        endif()
        get_target_property(type "${target}" TYPE)
        get_target_property(imported "${target}" IMPORTED)
        if(type STREQUAL "INTERFACE_LIBRARY" OR imported)
            continue()
        endif()
        # Every name in the links, conditional ones too: a library linked only
        # in Release is checked like any other.
        get_target_property(links "${target}" LINK_LIBRARIES)
        if(links)
            string(REGEX MATCHALL "[A-Za-z0-9_.+-]+(::[A-Za-z0-9_.+-]+)*" names "${links}")
            list(APPEND pending ${names})
        endif()
        get_target_property(dir "${target}" SOURCE_DIR)
        set(lines "")
        get_target_property(sources "${target}" SOURCES)
        foreach(source IN LISTS sources)
            if(source MATCHES "^\\$<TARGET_OBJECTS:([^$<>]+)>$")
                list(APPEND pending "${CMAKE_MATCH_1}")
                continue()
            elseif(source MATCHES "\\$<")
                continue()
            endif()
            # A relative name would be looked up in this directory, not the target's.
            cmake_path(ABSOLUTE_PATH source BASE_DIRECTORY "${dir}" NORMALIZE)
            set(options "")
            foreach(property IN ITEMS COMPILE_OPTIONS COMPILE_FLAGS)
                get_source_file_property(value "${source}" TARGET_DIRECTORY "${target}" ${property})
                if(value)
                    list(APPEND options ${value})
                endif()
            endforeach()
            if(options)
                cmake_path(RELATIVE_PATH source BASE_DIRECTORY "${PROJECT_SOURCE_DIR}")
                list(JOIN options " " options)
                string(APPEND lines "${target} ${source}\t${options}\n")
            endif()
        endforeach()
        # A subdirectory can change the global flags for its own targets.
        # Escaped, so that a comma or > in them cannot end the expression.
        set(flags "")
        get_property(languages GLOBAL PROPERTY ENABLED_LANGUAGES)
        list(REMOVE_ITEM languages NONE)
        foreach(language IN LISTS languages)
            set(value "")
            foreach(suffix IN ITEMS "" _RELEASE)
                get_directory_property(part DIRECTORY "${dir}" DEFINITION CMAKE_${language}_FLAGS${suffix})
                string(REPLACE ">" "$<ANGLE-R>" part "${part}")
                string(REPLACE "," "$<COMMA>" part "${part}")
                string(REPLACE ";" "$<SEMICOLON>" part "${part}")
                if(suffix)
                    set(part "$<$<CONFIG:Release>:${part}>")
                endif()
                string(APPEND value " ${part}")
            endforeach()
            string(APPEND flags "$<$<COMPILE_LANGUAGE:${language}>:${value}>")
        endforeach()
        cmake_path(RELATIVE_PATH dir BASE_DIRECTORY "${PROJECT_SOURCE_DIR}")
        set(options "$<JOIN:$<TARGET_PROPERTY:COMPILE_OPTIONS>, > $<TARGET_PROPERTY:COMPILE_FLAGS>")
        file(GENERATE OUTPUT "${folder}/$<CONFIG>-$<COMPILE_LANGUAGE>/${target}.txt"
            CONTENT "${target}\t${options}\n${lines}directory ${dir}\t${flags}\n"
            TARGET "${target}")
    endwhile()
endfunction()
