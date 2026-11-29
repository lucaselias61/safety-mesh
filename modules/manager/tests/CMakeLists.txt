# Unit tests. No PLC, no camera.

# Decodes both PLC layouts of ST_RobotPose.
add_executable(manager_robot_pose_test robot_pose_test.cpp)
target_link_libraries(manager_robot_pose_test PRIVATE manager_robot_pose)
add_test(NAME manager_robot_pose COMMAND manager_robot_pose_test)

# Joint positions of arms worked out by hand. Math only.
add_executable(manager_kinematics_test kinematics_test.cpp)
target_link_libraries(manager_kinematics_test PRIVATE manager_kinematics)
add_test(NAME manager_kinematics COMMAND manager_kinematics_test)

# Camera pose files in cam_node calibrate's format.
add_executable(manager_transform_test transform_test.cpp)
target_link_libraries(manager_transform_test PRIVATE manager_config)
add_test(NAME manager_transform COMMAND manager_transform_test)

# Robot and camera files, written to a temp folder.
add_executable(manager_config_test config_test.cpp)
target_link_libraries(manager_config_test PRIVATE manager_config)
add_test(NAME manager_config COMMAND manager_config_test)
