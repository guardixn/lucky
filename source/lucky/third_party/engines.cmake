set(extra_root "${CMAKE_CURRENT_LIST_DIR}")
set(extra_work "${CMAKE_BINARY_DIR}/engine-work")
set(extra_out "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/engines")
set(extra_script "${CMAKE_CURRENT_LIST_DIR}/engines-build.cmake")

find_program(LUCKY_CLANG NAMES clang clang.exe HINTS "C:/Program Files/LLVM/bin")
find_program(LUCKY_CLANGXX NAMES clang++ clang++.exe HINTS "C:/Program Files/LLVM/bin")

if(NOT LUCKY_CLANG OR NOT LUCKY_CLANGXX)
	message(FATAL_ERROR "clang is required to build obsidian, plentychess, berserk, and caissa")
endif()

set(extra_names berserk obsidian plentychess caissa)

foreach(extra_name ${extra_names})
	if(extra_name STREQUAL "berserk")
		file(GLOB_RECURSE extra_deps CONFIGURE_DEPENDS
			"${extra_root}/berserk/src/*"
			"${extra_root}/winpthread/*"
		)
	elseif(extra_name STREQUAL "obsidian")
		file(GLOB_RECURSE extra_deps CONFIGURE_DEPENDS "${extra_root}/obsidian/src/*")
		if(EXISTS "${extra_root}/obsidian/net89perm.bin")
			list(APPEND extra_deps "${extra_root}/obsidian/net89perm.bin")
		endif()
	elseif(extra_name STREQUAL "plentychess")
		file(GLOB_RECURSE extra_deps CONFIGURE_DEPENDS
			"${extra_root}/plentychess/src/*"
			"${extra_root}/plentychess/tools/*"
			"${extra_root}/plentychess/network.txt"
		)
	else()
		file(GLOB extra_deps CONFIGURE_DEPENDS
			"${extra_root}/caissa/src/backend/*.cpp"
			"${extra_root}/caissa/src/backend/*.hpp"
			"${extra_root}/caissa/src/backend/*.h"
			"${extra_root}/caissa/src/frontend/*.cpp"
			"${extra_root}/caissa/src/frontend/*.hpp"
			"${extra_root}/caissa/src/backend/syzygy/*"
			"${extra_root}/caissa/version.txt"
		)
	endif()

	add_custom_command(
		OUTPUT "${extra_out}/${extra_name}.exe"
		COMMAND ${CMAKE_COMMAND}
			-DCLANG=${LUCKY_CLANG}
			-DCLANGXX=${LUCKY_CLANGXX}
			-DOUTDIR=${extra_out}
			-DWORK=${extra_work}
			-DROOT=${extra_root}
			-DENGINE=${extra_name}
			-P "${extra_script}"
		DEPENDS "${extra_script}" ${extra_deps}
		VERBATIM
		COMMENT "Building ${extra_name}"
	)
	add_custom_target(${extra_name} DEPENDS "${extra_out}/${extra_name}.exe")
endforeach()
