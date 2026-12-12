set(stockfish_root "${CMAKE_CURRENT_LIST_DIR}/stockfish")
set(lucky_net_dir "${CMAKE_CURRENT_LIST_DIR}/nnue")

set(stockfish_src
    ${stockfish_root}/src/attacks.cpp
    ${stockfish_root}/src/benchmark.cpp
    ${stockfish_root}/src/bitboard.cpp
    ${stockfish_root}/src/engine.cpp
    ${stockfish_root}/src/evaluate.cpp
    ${stockfish_root}/src/main.cpp
    ${stockfish_root}/src/memory.cpp
    ${stockfish_root}/src/misc.cpp
    ${stockfish_root}/src/movegen.cpp
    ${stockfish_root}/src/movepick.cpp
    ${stockfish_root}/src/position.cpp
    ${stockfish_root}/src/score.cpp
    ${stockfish_root}/src/search.cpp
    ${stockfish_root}/src/thread.cpp
    ${stockfish_root}/src/timeman.cpp
    ${stockfish_root}/src/tt.cpp
    ${stockfish_root}/src/tune.cpp
    ${stockfish_root}/src/uci.cpp
    ${stockfish_root}/src/ucioption.cpp
    ${stockfish_root}/src/syzygy/tbprobe.cpp
    ${stockfish_root}/src/nnue/nnue_accumulator.cpp
    ${stockfish_root}/src/nnue/nnue_misc.cpp
    ${stockfish_root}/src/nnue/network.cpp
    ${stockfish_root}/src/nnue/features/full_threats.cpp
    ${stockfish_root}/src/nnue/features/half_ka_v2_hm.cpp
    ${stockfish_root}/src/nnue/features/pp_3wide.cpp
)

add_executable(stockfish ${stockfish_src})

target_include_directories(stockfish PRIVATE "${stockfish_root}/src")

target_compile_definitions(stockfish PRIVATE
    USE_AVX2
    USE_SSE41
    USE_SSSE3
    USE_SSE2
    USE_POPCNT
    USE_PEXT
)

target_compile_options(stockfish PRIVATE
    /arch:AVX2
    /GS-
)

target_link_options(stockfish PRIVATE
    /STACK:8388608
)

set_target_properties(stockfish PROPERTIES
    OUTPUT_NAME "stockfish"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/engines"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/engines"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/engines"
    PDB_OUTPUT_DIRECTORY "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/engines"
)

add_custom_command(TARGET stockfish POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${lucky_net_dir}"
        "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/engines/networks"
    VERBATIM
)
