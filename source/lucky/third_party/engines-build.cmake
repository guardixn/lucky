if(NOT CLANG OR NOT CLANGXX OR NOT OUTDIR OR NOT WORK OR NOT ROOT OR NOT ENGINE)
	message(FATAL_ERROR "engines-build needs CLANG, CLANGXX, OUTDIR, WORK, ROOT, and ENGINE")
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
		RESULT_VARIABLE rc
	)
	file(WRITE "${log}" "${out}\n${err}\n")
	if(NOT rc EQUAL 0)
		tail_text("${err}\n${out}" shown)
		message(FATAL_ERROR "${ENGINE} failed (${rc})\n${shown}")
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

set(common_link "-Wl,/STACK:8388608" "-fms-runtime-lib=static")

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

if(ENGINE STREQUAL "berserk")
	allow_windows_incbin("${ROOT}/berserk/src/incbin.h")
	set(net "${OUTDIR}/networks/berserk-6fd12bbd95c8.nn")
	ensure_file("${net}" "https://github.com/jhonnold/berserk-networks/releases/download/networks/berserk-6fd12bbd95c8.nn")
	forward_path("${net}" net_fwd)
	write_header("${WORK}/berserk_config.h" "VERSION=20261210" "EVALFILE=${net_fwd}")
	set(sources
		"${ROOT}/berserk/src/attacks.c"
		"${ROOT}/berserk/src/bench.c"
		"${ROOT}/berserk/src/berserk.c"
		"${ROOT}/berserk/src/board.c"
		"${ROOT}/berserk/src/datagen.c"
		"${ROOT}/berserk/src/eval.c"
		"${ROOT}/berserk/src/history.c"
		"${ROOT}/berserk/src/move.c"
		"${ROOT}/berserk/src/movegen.c"
		"${ROOT}/berserk/src/movepick.c"
		"${ROOT}/berserk/src/options.c"
		"${ROOT}/berserk/src/perft.c"
		"${ROOT}/berserk/src/random.c"
		"${ROOT}/berserk/src/search.c"
		"${ROOT}/berserk/src/see.c"
		"${ROOT}/berserk/src/tb.c"
		"${ROOT}/berserk/src/thread.c"
		"${ROOT}/berserk/src/transposition.c"
		"${ROOT}/berserk/src/tune.c"
		"${ROOT}/berserk/src/uci.c"
		"${ROOT}/berserk/src/util.c"
		"${ROOT}/berserk/src/zobrist.c"
		"${ROOT}/berserk/src/nn/accumulator.c"
		"${ROOT}/berserk/src/nn/evaluate.c"
		"${ROOT}/berserk/src/nn/threats.c"
		"${ROOT}/berserk/src/pyrrhic/tbprobe.c"
		"${ROOT}/winpthread/pthread.c"
	)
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
endif()

if(ENGINE STREQUAL "obsidian")
	allow_windows_incbin("${ROOT}/obsidian/src/incbin.h")
	set(net "${ROOT}/obsidian/net89perm.bin")
	if(NOT EXISTS "${net}")
		set(net "${OUTDIR}/networks/net89perm.bin")
		ensure_file("${net}" "https://github.com/gab8192/Obsidian-nets/releases/download/nets/net89perm.bin")
	endif()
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
endif()

if(ENGINE STREQUAL "plentychess")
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
	set(sources
		"${ROOT}/plentychess/src/engine.cpp"
		"${ROOT}/plentychess/src/board.cpp"
		"${ROOT}/plentychess/src/move.cpp"
		"${ROOT}/plentychess/src/uci.cpp"
		"${ROOT}/plentychess/src/search.cpp"
		"${ROOT}/plentychess/src/thread.cpp"
		"${ROOT}/plentychess/src/evaluation.cpp"
		"${ROOT}/plentychess/src/tt.cpp"
		"${ROOT}/plentychess/src/magic.cpp"
		"${ROOT}/plentychess/src/bitboard.cpp"
		"${ROOT}/plentychess/src/history.cpp"
		"${ROOT}/plentychess/src/nnue.cpp"
		"${ROOT}/plentychess/src/time.cpp"
		"${ROOT}/plentychess/src/spsa.cpp"
		"${ROOT}/plentychess/src/zobrist.cpp"
		"${ROOT}/plentychess/src/datagen.cpp"
		"${ROOT}/plentychess/src/threat-inputs.cpp"
		"${ROOT}/plentychess/src/debug.cpp"
		"${ROOT}/plentychess/src/fathom/src/tbprobe.c"
	)
	write_rsp("${WORK}/plentychess.rsp"
		-std=c++17 -O3 -DNDEBUG -DARCH_X86 -march=haswell
		-include "${WORK}/plenty_config.h"
		${sources}
		${common_link}
		-o "${OUTDIR}/plentychess.exe"
	)
	message(STATUS "building plentychess")
	run_logged("${WORK}/plentychess.log" "${CLANGXX}" "@${WORK}/plentychess.rsp")
endif()

if(ENGINE STREQUAL "caissa")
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
endif()
