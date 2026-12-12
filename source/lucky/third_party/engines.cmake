if(CMAKE_SCRIPT_MODE_FILE)
    if(ENGINE STREQUAL "lc0")
        if(NOT DEFINED ENV{PATH})
            set(ENV{PATH} "")
        endif()

        set(ENV{PATH} "${NINJA_DIR};$ENV{PATH}")

        set(lc0_ready FALSE)

        if(EXISTS "${BINDIR}/build.ninja")
            file(TO_CMAKE_PATH "${SRCDIR}" lc0_src)
            file(READ "${BINDIR}/build.ninja" lc0_ninja)
            string(REPLACE "\\" "/" lc0_ninja "${lc0_ninja}")
            string(FIND "${lc0_ninja}" "${lc0_src}" lc0_found)

            if(NOT lc0_found EQUAL -1)
                set(lc0_ready TRUE)
            endif()
        endif()

        if(NOT lc0_ready)
            file(REMOVE_RECURSE "${BINDIR}")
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
                RESULT_VARIABLE engine_rc
            )

            if(NOT engine_rc EQUAL 0)
                message(FATAL_ERROR "lc0 meson setup failed")
            endif()
        endif()

        execute_process(
            COMMAND "${MESON}" compile -C "${BINDIR}"
            RESULT_VARIABLE engine_rc
        )

        if(NOT engine_rc EQUAL 0)
            message(FATAL_ERROR "lc0 compile failed")
        endif()

        return()
    endif()

    if(ENGINE STREQUAL "stockfish-net")
        if(NOT OUTDIR)
            message(FATAL_ERROR "network fetch needs OUTDIR")
        endif()

        function(fetch_net dest)
            if(EXISTS "${dest}")
                return()
            endif()

            get_filename_component(folder "${dest}" DIRECTORY)
            file(MAKE_DIRECTORY "${folder}")

            foreach(url ${ARGN})
                message(STATUS "downloading ${url}")
                file(DOWNLOAD "${url}" "${dest}.part" TIMEOUT 600 INACTIVITY_TIMEOUT 60 SHOW_PROGRESS TLS_VERIFY ON STATUS st)
                list(GET st 0 code)

                if(code EQUAL 0)
                    file(RENAME "${dest}.part" "${dest}")
                    return()
                endif()

                file(REMOVE "${dest}.part")
            endforeach()

            message(FATAL_ERROR "failed to download ${dest}")
        endfunction()

        fetch_net("${OUTDIR}/networks/nn-1a298aa575a0.nnue"
            "https://tests.stockfishchess.org/api/nn/nn-1a298aa575a0.nnue"
            "https://github.com/official-stockfish/networks/raw/master/nn-1a298aa575a0.nnue"
        )
        fetch_net("${OUTDIR}/networks/maia-1100.pb.gz"
            "https://github.com/CSSLab/maia-chess/releases/download/v1.0/maia-1100.pb.gz"
        )
        fetch_net("${OUTDIR}/networks/maia-1500.pb.gz"
            "https://github.com/CSSLab/maia-chess/releases/download/v1.0/maia-1500.pb.gz"
        )
        fetch_net("${OUTDIR}/networks/maia-1900.pb.gz"
            "https://github.com/CSSLab/maia-chess/releases/download/v1.0/maia-1900.pb.gz"
        )
        return()
    endif()

    if(NOT CLANG OR NOT CLANGXX OR NOT OUTDIR OR NOT WORK OR NOT ROOT OR NOT ENGINE)
        message(FATAL_ERROR "engine build needs CLANG, CLANGXX, OUTDIR, WORK, ROOT, and ENGINE")
    endif()

    file(MAKE_DIRECTORY "${OUTDIR}" "${OUTDIR}/networks" "${WORK}")

    function(tail_text text out)
        string(LENGTH "${text}" length)

        if(length GREATER 5000)
            math(EXPR start "${length} - 5000")
            string(SUBSTRING "${text}" ${start} 5000 text)
        endif()

        set(${out} "${text}" PARENT_SCOPE)
    endfunction()

    function(run_logged log)
        execute_process(
            COMMAND ${ARGN}
            OUTPUT_VARIABLE out
            ERROR_VARIABLE err
            RESULT_VARIABLE engine_rc
        )
        file(WRITE "${log}" "${out}\n${err}\n")

        if(NOT engine_rc EQUAL 0)
            tail_text("${err}\n${out}" shown)
            message(FATAL_ERROR "${ENGINE} failed (${engine_rc})\n${shown}")
        endif()
    endfunction()

    function(ensure_file dest url)
        if(EXISTS "${dest}")
            return()
        endif()

        get_filename_component(folder "${dest}" DIRECTORY)
        file(MAKE_DIRECTORY "${folder}")
        message(STATUS "downloading ${url}")
        file(DOWNLOAD "${url}" "${dest}.part" TIMEOUT 600 INACTIVITY_TIMEOUT 60 SHOW_PROGRESS TLS_VERIFY ON STATUS st)
        list(GET st 0 code)

        if(NOT code EQUAL 0)
            file(REMOVE "${dest}.part")
            list(GET st 1 why)
            message(FATAL_ERROR "download failed ${url} ${why}")
        endif()

        file(RENAME "${dest}.part" "${dest}")
    endfunction()

    function(forward_path path out)
        file(TO_CMAKE_PATH "${path}" path)
        set(${out} "${path}" PARENT_SCOPE)
    endfunction()

    function(write_rsp path)
        set(body "")

        foreach(arg ${ARGN})
            string(APPEND body "${arg}\n")
        endforeach()

        file(WRITE "${path}" "${body}")
    endfunction()

    function(allow_windows_incbin path)
        file(READ "${path}" text)
        string(FIND "${text}" "__MINGW64__) || defined(_WIN32)" found)

        if(NOT found EQUAL -1)
            return()
        endif()

        string(REPLACE "__MINGW64__)" "__MINGW64__) || defined(_WIN32)" text "${text}")
        file(WRITE "${path}" "${text}")
    endfunction()

    function(write_header path)
        set(body "")

        foreach(pair ${ARGN})
            string(REPLACE "=" ";" pair "${pair}")
            list(GET pair 0 name)
            list(GET pair 1 value)
            string(APPEND body "#define ${name} \"${value}\"\n")
        endforeach()

        file(WRITE "${path}" "${body}")
    endfunction()

    set(common_link "-Wl,/STACK:8388608" "-fms-runtime-lib=static")

    if(ENGINE STREQUAL "berserk")
        allow_windows_incbin("${ROOT}/berserk/src/incbin.h")
        set(net "${OUTDIR}/networks/berserk-6fd12bbd95c8.nn")
        ensure_file("${net}" "https://github.com/jhonnold/berserk-networks/releases/download/networks/berserk-6fd12bbd95c8.nn")
        forward_path("${net}" net_fwd)
        write_header("${WORK}/berserk_config.h" "VERSION=20261210" "EVALFILE=${net_fwd}")
        file(GLOB sources "${ROOT}/berserk/src/*.c" "${ROOT}/berserk/src/nn/*.c")
        list(APPEND sources "${ROOT}/berserk/src/pyrrhic/tbprobe.c" "${ROOT}/winpthread/pthread.c")
        write_rsp("${WORK}/berserk.rsp"
            -std=gnu11 -O3 -DNDEBUG -DWIN32
            -include "${WORK}/berserk_config.h"
            -mavx2 -mbmi -mfma -mpopcnt -msse4.1
            "-I${ROOT}/winpthread"
            -D_CRT_SECURE_NO_WARNINGS
            ${sources}
            ${common_link}
            -o "${OUTDIR}/berserk.exe"
        )
        message(STATUS "building berserk")
        run_logged("${WORK}/berserk.log" "${CLANG}" "@${WORK}/berserk.rsp")
    elseif(ENGINE STREQUAL "obsidian")
        allow_windows_incbin("${ROOT}/obsidian/src/incbin.h")
        set(net "${WORK}/net89perm.bin")
        ensure_file("${net}" "https://github.com/gab8192/Obsidian-nets/releases/download/nets/net89perm.bin")

        forward_path("${net}" net_fwd)
        write_header("${WORK}/obsidian_config.h" "EvalFile=${net_fwd}")
        file(GLOB sources "${ROOT}/obsidian/src/*.cpp")
        list(APPEND sources "${ROOT}/obsidian/src/fathom/src/tbprobe.c")
        write_rsp("${WORK}/obsidian.rsp"
            -std=c++17 -O3 -DNDEBUG
            -include "${WORK}/obsidian_config.h"
            -mavx2 -mbmi -mfma -mpopcnt -msse4.1
            -fno-exceptions
            ${sources}
            ${common_link}
            -o "${OUTDIR}/obsidian.exe"
        )
        message(STATUS "building obsidian")
        run_logged("${WORK}/obsidian.log" "${CLANGXX}" "@${WORK}/obsidian.rsp")
    elseif(ENGINE STREQUAL "plentychess")
        set(raw "${WORK}/0200r.bin")
        set(processed "${WORK}/plenty-processed.bin")
        ensure_file("${raw}" "https://github.com/Yoshie2000/PlentyNetworks/releases/download/0200r/0200r.bin")

        if(NOT EXISTS "${processed}")
            write_rsp("${WORK}/process-net.rsp"
                -std=c++17 -O2 -DARCH_X86 -march=haswell
                "${ROOT}/plentychess/tools/process_net.cpp"
                ${common_link}
                -o "${WORK}/process_net.exe"
            )
            message(STATUS "building plentychess process_net")
            run_logged("${WORK}/process-net.log" "${CLANGXX}" "@${WORK}/process-net.rsp")
            message(STATUS "processing plentychess network")
            run_logged("${WORK}/process-run.log" "${WORK}/process_net.exe" "false" "${raw}" "${processed}")
        endif()

        forward_path("${processed}" net_fwd)
        write_header("${WORK}/plenty_config.h" "EVALFILE=${net_fwd}")
        file(GLOB sources "${ROOT}/plentychess/src/*.cpp")
        list(APPEND sources "${ROOT}/plentychess/src/fathom/src/tbprobe.c")
        write_rsp("${WORK}/plentychess.rsp"
            -std=c++17 -O3 -DNDEBUG -DARCH_X86 -march=haswell
            -include "${WORK}/plenty_config.h"
            ${sources}
            ${common_link}
            -o "${OUTDIR}/plentychess.exe"
        )
        message(STATUS "building plentychess")
        run_logged("${WORK}/plentychess.log" "${CLANGXX}" "@${WORK}/plentychess.rsp")
    elseif(ENGINE STREQUAL "caissa")
        allow_windows_incbin("${ROOT}/caissa/src/backend/incbin.h")
        file(READ "${ROOT}/caissa/version.txt" version)
        string(STRIP "${version}" version)
        set(net "${WORK}/eval-ti-2-120B-permuted.pnn")
        ensure_file("${net}" "https://github.com/Witek902/Caissa-Nets/releases/download/eval-ti-2-120B-permuted/eval-ti-2-120B-permuted.pnn")
        forward_path("${net}" net_fwd)
        write_header("${WORK}/caissa_config.h" "CAISSA_VERSION=${version}" "CAISSA_EVALFILE=${net_fwd}")
        file(GLOB sources "${ROOT}/caissa/src/backend/*.cpp" "${ROOT}/caissa/src/frontend/*.cpp")
        list(APPEND sources "${ROOT}/caissa/src/backend/syzygy/tbprobe.cpp")
        write_rsp("${WORK}/caissa.rsp"
            -std=c++20 -O3 -DNDEBUG -DCONFIGURATION_FINAL
            -include "${WORK}/caissa_config.h"
            -DUSE_SSE -DUSE_SSE2 -DUSE_SSE4 -DUSE_POPCNT -DUSE_AVX -DUSE_AVX2 -DUSE_BMI2
            -mavx2 -mfma -mbmi2 -mpopcnt
            -fno-rtti -fno-exceptions
            "-I${ROOT}/caissa/src/backend"
            "-I${ROOT}/caissa/src/frontend"
            -Wno-unused-function -Wno-switch -Wno-attributes
            -Wno-missing-field-initializers -Wno-multichar
            -Wno-unused-parameter -Wno-unused-variable -Wno-unused-private-field
            ${sources}
            ${common_link}
            -ladvapi32
            -o "${OUTDIR}/caissa.exe"
        )
        message(STATUS "building caissa")
        run_logged("${WORK}/caissa.log" "${CLANGXX}" "@${WORK}/caissa.rsp")
    else()
        message(FATAL_ERROR "unknown engine ${ENGINE}")
    endif()

    return()
endif()

set(engine_dir "${CMAKE_CURRENT_LIST_DIR}/engines")
set(engine_out "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/engines")
set(engine_work "${CMAKE_BINARY_DIR}/engine-work")
set(runtime_nets
    "${engine_out}/networks/nn-1a298aa575a0.nnue"
    "${engine_out}/networks/maia-1100.pb.gz"
    "${engine_out}/networks/maia-1500.pb.gz"
    "${engine_out}/networks/maia-1900.pb.gz"
)

file(GLOB stockfish_src CONFIGURE_DEPENDS
    "${engine_dir}/stockfish/src/*.cpp"
    "${engine_dir}/stockfish/src/syzygy/*.cpp"
    "${engine_dir}/stockfish/src/nnue/*.cpp"
    "${engine_dir}/stockfish/src/nnue/features/*.cpp"
)

add_executable(stockfish ${stockfish_src})
target_include_directories(stockfish PRIVATE "${engine_dir}/stockfish/src")
target_compile_definitions(stockfish PRIVATE
    USE_AVX2
    USE_SSE41
    USE_SSSE3
    USE_SSE2
    USE_POPCNT
    USE_PEXT
)
target_compile_options(stockfish PRIVATE /arch:AVX2 /GS-)
target_link_options(stockfish PRIVATE /STACK:8388608)
set_target_properties(stockfish PROPERTIES
    OUTPUT_NAME "stockfish"
    RUNTIME_OUTPUT_DIRECTORY "${engine_out}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${engine_out}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${engine_out}"
    PDB_OUTPUT_DIRECTORY "${engine_out}"
)
add_custom_command(
    OUTPUT ${runtime_nets}
    COMMAND ${CMAKE_COMMAND}
        -DENGINE=stockfish-net
        -DOUTDIR=${engine_out}
        -P "${CMAKE_CURRENT_LIST_FILE}"
    VERBATIM
    COMMENT "Fetching networks"
)
add_custom_target(runtime_nets DEPENDS ${runtime_nets})
add_dependencies(stockfish runtime_nets)

set(lc0_root "${engine_dir}/lc0")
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
        -DENGINE=lc0
        -DMESON=${MESON_EXE}
        -DNINJA_DIR=${lc0_python_scripts}
        -DSRCDIR=${lc0_root}
        -DBINDIR=${lc0_build}
        -P "${CMAKE_CURRENT_LIST_FILE}"
    DEPENDS "${lc0_root}/meson.build"
    VERBATIM
)
add_custom_target(lc0 DEPENDS "${lc0_exe}")

find_program(LUCKY_CLANG NAMES clang clang.exe HINTS "C:/Program Files/LLVM/bin")
find_program(LUCKY_CLANGXX NAMES clang++ clang++.exe HINTS "C:/Program Files/LLVM/bin")

if(NOT LUCKY_CLANG OR NOT LUCKY_CLANGXX)
    message(FATAL_ERROR "clang is required to build obsidian, plentychess, berserk, and caissa")
endif()

set(engine_names berserk obsidian plentychess caissa)

foreach(engine_name ${engine_names})
    if(engine_name STREQUAL "berserk")
        file(GLOB_RECURSE engine_deps CONFIGURE_DEPENDS
            "${engine_dir}/berserk/src/*"
            "${engine_dir}/winpthread/*"
        )
    elseif(engine_name STREQUAL "obsidian")
        file(GLOB_RECURSE engine_deps CONFIGURE_DEPENDS "${engine_dir}/obsidian/src/*")
    elseif(engine_name STREQUAL "plentychess")
        file(GLOB_RECURSE engine_deps CONFIGURE_DEPENDS
            "${engine_dir}/plentychess/src/*"
            "${engine_dir}/plentychess/tools/*"
            "${engine_dir}/plentychess/network.txt"
        )
    else()
        file(GLOB engine_deps CONFIGURE_DEPENDS
            "${engine_dir}/caissa/src/backend/*.cpp"
            "${engine_dir}/caissa/src/backend/*.hpp"
            "${engine_dir}/caissa/src/backend/*.h"
            "${engine_dir}/caissa/src/frontend/*.cpp"
            "${engine_dir}/caissa/src/frontend/*.hpp"
            "${engine_dir}/caissa/src/backend/syzygy/*"
            "${engine_dir}/caissa/version.txt"
        )
    endif()

    add_custom_command(
        OUTPUT "${engine_out}/${engine_name}.exe"
        COMMAND ${CMAKE_COMMAND}
            -DCLANG=${LUCKY_CLANG}
            -DCLANGXX=${LUCKY_CLANGXX}
            -DOUTDIR=${engine_out}
            -DWORK=${engine_work}
            -DROOT=${engine_dir}
            -DENGINE=${engine_name}
            -P "${CMAKE_CURRENT_LIST_FILE}"
        DEPENDS "${CMAKE_CURRENT_LIST_FILE}" ${engine_deps}
        VERBATIM
        COMMENT "Building ${engine_name}"
    )
    add_custom_target(${engine_name} DEPENDS "${engine_out}/${engine_name}.exe")
endforeach()
