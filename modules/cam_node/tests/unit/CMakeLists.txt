# Unit tests. No camera, no GPU.

# Renders its own test board.
add_executable(cam_node_world_pose_test world_pose_test.cpp)
target_link_libraries(cam_node_world_pose_test PRIVATE
    cam_node_world_pose ${OpenCV_LIBS} nlohmann_json::nlohmann_json)
target_compile_definitions(cam_node_world_pose_test PRIVATE
    CAM_NODE_CONFIG_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../../config")
add_test(NAME cam_node_world_pose COMMAND cam_node_world_pose_test)

# Reads the presets in config/presets.
add_executable(cam_node_preset_test preset_test.cpp)
target_link_libraries(cam_node_preset_test PRIVATE cam_node_core)
target_compile_definitions(cam_node_preset_test PRIVATE
    CAM_NODE_CONFIG_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../../config")
add_test(NAME cam_node_preset COMMAND cam_node_preset_test)

# Reads config/streams.json and temporary files.
add_executable(cam_node_streams_test streams_test.cpp)
target_link_libraries(cam_node_streams_test PRIVATE cam_node_core)
target_compile_definitions(cam_node_streams_test PRIVATE
    CAM_NODE_CONFIG_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../../config")
add_test(NAME cam_node_streams COMMAND cam_node_streams_test)

add_executable(cam_node_inference_config_test inference_config_test.cpp)
target_link_libraries(cam_node_inference_config_test PRIVATE cam_node_core)
target_compile_definitions(cam_node_inference_config_test PRIVATE
    CAM_NODE_CONFIG_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../../config")
add_test(NAME cam_node_inference_config COMMAND cam_node_inference_config_test)

# Makes its own depth frames with a librealsense software device.
add_executable(cam_node_geometry_test geometry_test.cpp)
target_link_libraries(cam_node_geometry_test PRIVATE cam_node_core)
add_test(NAME cam_node_geometry COMMAND cam_node_geometry_test)
