if(NOT DEFINED ENV{PATH})
    set(ENV{PATH} "")
endif()

set(ENV{PATH} "${NINJA_DIR};$ENV{PATH}")

if(NOT EXISTS "${BINDIR}/build.ninja")
    execute_process(
        COMMAND "${MESON}" setup "${BINDIR}" "${SRCDIR}"
            --backend=ninja
            --buildtype=release
            -Ddefault_library=static
            -Dplain_cuda=false
            -Dcudnn=false
            -Dnvcc=false
            -Donnx=false
            -Dopencl=false
            -Ddx=false
            -Dmkl=false
            -Ddnnl=false
            -Donednn=false
            -Dopenblas=false
            -Dispc=false
            -Dgtest=false
            -Dcutlass=false
            -Dtensorflow=false
            -Dpython_bindings=false
            -Dblas=true
        RESULT_VARIABLE lc0_setup
    )

    if(NOT lc0_setup EQUAL 0)
        message(FATAL_ERROR "lc0 meson setup failed")
    endif()
endif()

execute_process(
    COMMAND "${MESON}" compile -C "${BINDIR}"
    RESULT_VARIABLE lc0_compile
)

if(NOT lc0_compile EQUAL 0)
    message(FATAL_ERROR "lc0 compile failed")
endif()
