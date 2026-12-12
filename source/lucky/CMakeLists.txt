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
add_dependencies(lucky stockfish)

add_custom_command(TARGET lucky POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${lucky_net_dir}"
        "$<TARGET_FILE_DIR:lucky>/nnue"
    VERBATIM
)

file(GLOB_RECURSE lucky_test_src CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/*.cxx")
list(FILTER lucky_test_src EXCLUDE REGEX "[/\\\\]third_party[/\\\\]")
list(FILTER lucky_test_src EXCLUDE REGEX "[/\\\\]entry[/\\\\]entry\\.cxx")

add_executable(lucky_tests "${CMAKE_SOURCE_DIR}/source/tests/tests.cxx" ${lucky_test_src})
target_include_directories(lucky_tests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/chess-library/include"
)
target_link_libraries(lucky_tests PRIVATE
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
lucky_target_flags(lucky_tests)
add_dependencies(lucky_tests stockfish)
