# SPDX-License-Identifier: GPL-2.0-or-later
# PLUG-45: the "Try an example" filters, generated once into the build folder
# (examples/try/generate.py). A distribution ships one copy (REL-46).
# Standalone plug-in builds keep the examples inside the bundle.
include_guard(GLOBAL)
find_package(Python3 3.8 REQUIRED COMPONENTS Interpreter)
set(CONVOLVER_TRY_EXAMPLES_DIR "${CMAKE_BINARY_DIR}/try-examples")
set(convolver_try_generator "${CMAKE_CURRENT_LIST_DIR}/../examples/try/generate.py")
add_custom_command(OUTPUT "${CONVOLVER_TRY_EXAMPLES_DIR}/examples.json"
    COMMAND "${CMAKE_COMMAND}" -E rm -rf "${CONVOLVER_TRY_EXAMPLES_DIR}"
    COMMAND "${Python3_EXECUTABLE}" "${convolver_try_generator}" --output "${CONVOLVER_TRY_EXAMPLES_DIR}"
    DEPENDS "${convolver_try_generator}"
    COMMENT "Generating the Try an Example filters"
    VERBATIM)
add_custom_target(convolver_try_examples ALL DEPENDS "${CONVOLVER_TRY_EXAMPLES_DIR}/examples.json")

# The folder inside a bundle's Contents/Resources that the window lists
# (view::try_examples_folder in portable/window_model.hpp).
set(CONVOLVER_TRY_EXAMPLES_BUNDLE_FOLDER "Examples")

# The commands that put the examples into `contents` (a bundle's Contents
# folder), for `target`'s POST_BUILD step before it is signed. The target
# waits for the examples and, with the Makefile and Ninja generators, links
# again when they change, so its POST_BUILD step does not leave an old copy
# in the bundle (Xcode and Visual Studio ignore LINK_DEPENDS: rebuild the
# plug-in there after the examples change; release builds start clean).
function(convolver_try_examples_copy target out contents)
    # The packaged Mac plug-ins share examples/try. Remove any stale copy
    # from a previous standalone build before signing, never after it.
    if(APPLE AND CONVOLVER_PACKAGE_PLUGINS)
        set(${out}
            COMMAND "${CMAKE_COMMAND}" -E rm -rf "${contents}/Resources/${CONVOLVER_TRY_EXAMPLES_BUNDLE_FOLDER}"
            PARENT_SCOPE)
        return()
    endif()
    add_dependencies(${target} convolver_try_examples)
    set_property(TARGET ${target} APPEND PROPERTY LINK_DEPENDS "${CONVOLVER_TRY_EXAMPLES_DIR}/examples.json")
    set(${out}
        COMMAND "${CMAKE_COMMAND}" -E rm -rf "${contents}/Resources/${CONVOLVER_TRY_EXAMPLES_BUNDLE_FOLDER}"
        COMMAND "${CMAKE_COMMAND}" -E copy_directory "${CONVOLVER_TRY_EXAMPLES_DIR}"
            "${contents}/Resources/${CONVOLVER_TRY_EXAMPLES_BUNDLE_FOLDER}"
        PARENT_SCOPE)
endfunction()
