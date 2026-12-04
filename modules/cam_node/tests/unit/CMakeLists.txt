# Unit tests, one executable per *_test.cpp. No camera, no GPU.
file(GLOB test_files CONFIGURE_DEPENDS *_test.cpp)
foreach(file ${test_files})
    get_filename_component(name ${file} NAME_WE)
    add_executable(cam_node_${name} ${file})
    target_link_libraries(cam_node_${name} PRIVATE cam_node_core ${OpenCV_LIBS})
    target_compile_definitions(cam_node_${name} PRIVATE
        CAM_NODE_CONFIG_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../../config")
    add_test(NAME cam_node_${name} COMMAND cam_node_${name})
endforeach()
