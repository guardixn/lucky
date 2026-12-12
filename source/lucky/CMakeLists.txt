file(GLOB_RECURSE lucky_src CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/*.cxx")
list(FILTER lucky_src EXCLUDE REGEX "[/\\\\]third_party[/\\\\]")

add_executable(lucky WIN32 ${lucky_src})

target_include_directories(lucky PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/chess-library/include"
)

target_link_libraries(lucky PRIVATE
    imgui::imgui
    implot::implot
    glaze::glaze
    spdlog::spdlog
    ${OpenCV_LIBS}
    d3d11
    dxgi
    d3dcompiler
    user32
    gdi32
    dwmapi
    comdlg32
)

lucky_target_flags(lucky)

set_target_properties(lucky PROPERTIES OUTPUT_NAME "lucky")

include("${CMAKE_CURRENT_SOURCE_DIR}/third_party/stockfish.cmake")
include("${CMAKE_CURRENT_SOURCE_DIR}/third_party/lc0.cmake")
add_dependencies(lucky stockfish)
add_dependencies(lucky lc0)

add_custom_command(TARGET lucky POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${lucky_net_dir}"
        "$<TARGET_FILE_DIR:lucky>/nnue"
    COMMAND ${CMAKE_COMMAND} -E make_directory
        "$<TARGET_FILE_DIR:lucky>/engines"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "$<TARGET_FILE:stockfish>"
        "$<TARGET_FILE_DIR:lucky>/engines/stockfish.exe"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${lc0_exe}"
        "$<TARGET_FILE_DIR:lucky>/engines/lc0.exe"
    VERBATIM
)
