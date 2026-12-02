cmake_minimum_required(VERSION 3.20)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(manager LANGUAGES CXX)
    set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
endif()

find_package(CLI11 CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(fmt CONFIG REQUIRED)

# Standalone builds pull in the shared comm module directly.
if(NOT TARGET comm_protobuf)
    add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../comm" "${CMAKE_CURRENT_BINARY_DIR}/comm")
endif()

# Transforms and forward kinematics. Pure math, no I/O.
add_library(manager_kinematics STATIC
    src/transform.cpp
    src/kinematics.cpp
)
target_compile_features(manager_kinematics PUBLIC cxx_std_17)
target_include_directories(manager_kinematics PUBLIC include)

# Robot pose from the PLC over ADS.
add_library(manager_robot_pose STATIC
    src/robot_pose.cpp
)
target_compile_features(manager_robot_pose PUBLIC cxx_std_17)
target_include_directories(manager_robot_pose PUBLIC include)
target_link_libraries(manager_robot_pose PUBLIC comm_ads)

# Robot files and camera poses from config/.
add_library(manager_config STATIC
    src/config.cpp
)
target_compile_features(manager_config PUBLIC cxx_std_17)
target_include_directories(manager_config PUBLIC include)
target_link_libraries(manager_config
    PUBLIC
        manager_kinematics # config.hpp uses DhJoint and Transform.
        nlohmann_json::nlohmann_json # config.hpp returns nlohmann::json.
)

option(MANAGER_RERUN "Stream to a Rerun viewer when RERUN_HOST is set" ON)
set(MANAGER_RERUN_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../rerun" CACHE PATH
    "Shared Rerun connection library")

add_executable(manager
    src/main.cpp
    src/run.cpp
    src/logger.cpp
)

set(MANAGER_OUTPUT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/bin" CACHE PATH "Executable output directory")
set_target_properties(manager PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${MANAGER_OUTPUT_DIR}")

target_compile_features(manager PRIVATE cxx_std_17)
target_include_directories(manager PRIVATE include)
target_link_libraries(manager PRIVATE
    CLI11::CLI11
    nlohmann_json::nlohmann_json
    fmt::fmt
    comm_protobuf
    manager_robot_pose
    manager_config
)

if(MANAGER_RERUN)
    if(NOT TARGET rerun_logger) # May already be added by cam_node.
        add_subdirectory("${MANAGER_RERUN_DIR}" "${CMAKE_BINARY_DIR}/rerun_logger")
    endif()
    target_sources(manager PRIVATE src/viewer_sink.cpp)
    target_link_libraries(manager PRIVATE rerun_logger)
    target_compile_definitions(manager PRIVATE MANAGER_WITH_RERUN=1)
endif()

# Prints the robot pose read from the PLC: bin/ads_pose_probe [--robot ...]
add_executable(ads_pose_probe tools/ads_pose_probe.cpp)
set_target_properties(ads_pose_probe PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${MANAGER_OUTPUT_DIR}")
target_link_libraries(ads_pose_probe PRIVATE CLI11::CLI11 fmt::fmt manager_robot_pose manager_config)

option(MANAGER_BUILD_TESTS "Build manager unit tests" ON)
if(MANAGER_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
