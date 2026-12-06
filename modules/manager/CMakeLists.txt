cmake_minimum_required(VERSION 3.20)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(manager LANGUAGES CXX)
    set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
endif()

find_package(CLI11 CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(fmt CONFIG REQUIRED)
find_package(Threads REQUIRED)

# Standalone builds pull in the shared comm module directly.
if(NOT TARGET comm_protobuf)
    add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../comm" "${CMAKE_CURRENT_BINARY_DIR}/comm")
endif()

# Everything but the CLI and logging. Shared by the app, tools and tests.
add_library(manager_core STATIC
    src/config.cpp
    src/detections.cpp
    src/distances.cpp
    src/kinematics.cpp
    src/robot_pose.cpp
    src/transform.cpp
)
target_compile_features(manager_core PUBLIC cxx_std_17)
target_include_directories(manager_core PUBLIC include)
target_link_libraries(manager_core PUBLIC
    comm_ads
    comm_telegram
    Threads::Threads
    nlohmann_json::nlohmann_json
)

option(MANAGER_RERUN "Stream to a Rerun viewer when RERUN_HOST is set" ON)
set(MANAGER_RERUN_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../rerun" CACHE PATH
    "Shared Rerun connection library")

add_executable(manager
    src/main.cpp
    src/run.cpp
    src/guard.cpp
    src/logger.cpp
)

set(MANAGER_OUTPUT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/bin" CACHE PATH "Executable output directory")
set_target_properties(manager PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${MANAGER_OUTPUT_DIR}")

target_compile_features(manager PRIVATE cxx_std_17)
target_include_directories(manager PRIVATE include)
target_link_libraries(manager PRIVATE
    CLI11::CLI11
    fmt::fmt
    comm_protobuf
    manager_core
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
target_link_libraries(ads_pose_probe PRIVATE CLI11::CLI11 fmt::fmt manager_core)

option(MANAGER_BUILD_TESTS "Build manager unit tests" ON)
# Live tests need the robot PLCs to run, so they are opt-in.
option(MANAGER_LIVE_TESTS "Build manager live tests (ctest label: live)" OFF)
if(MANAGER_BUILD_TESTS OR MANAGER_LIVE_TESTS)
    enable_testing()
endif()
if(MANAGER_BUILD_TESTS)
    add_subdirectory(tests/unit)
endif()
if(MANAGER_LIVE_TESTS)
    add_subdirectory(tests/live)
endif()
