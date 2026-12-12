set(lc0_root "${CMAKE_CURRENT_LIST_DIR}/lc0")
set(lc0_build "${CMAKE_BINARY_DIR}/lc0")
set(lc0_exe "${lc0_build}/lc0.exe")

execute_process(
    COMMAND python -c "import sysconfig; print(sysconfig.get_path('scripts'))"
    OUTPUT_VARIABLE lc0_python_scripts
    OUTPUT_STRIP_TRAILING_WHITESPACE
)

find_program(MESON_EXE NAMES meson meson.exe HINTS "${lc0_python_scripts}")
find_program(NINJA_EXE NAMES ninja ninja.exe HINTS "${lc0_python_scripts}")

if(NOT MESON_EXE OR NOT NINJA_EXE)
    message(FATAL_ERROR "meson and ninja are required to build lc0")
endif()

add_custom_command(
    OUTPUT "${lc0_exe}"
    COMMAND ${CMAKE_COMMAND}
        -DMESON=${MESON_EXE}
        -DNINJA_DIR=${lc0_python_scripts}
        -DSRCDIR=${lc0_root}
        -DBINDIR=${lc0_build}
        -P "${CMAKE_CURRENT_LIST_DIR}/lc0-build.cmake"
    DEPENDS "${lc0_root}/meson.build"
    VERBATIM
)

add_custom_target(lc0 DEPENDS "${lc0_exe}")
