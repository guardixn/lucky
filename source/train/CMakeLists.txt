file(GLOB_RECURSE train_src CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/*.cxx")

add_executable(lucky_train ${train_src})

target_include_directories(lucky_train PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")

target_link_libraries(lucky_train PRIVATE ${OpenCV_LIBS})
lucky_target_flags(lucky_train)
set_target_properties(lucky_train PROPERTIES OUTPUT_NAME "lucky-train")
