# Live tests, one executable per *_test.cpp. Need the robot PLCs.
# Every test here gets the live label: run with ctest -L live, skip with -LE live.
set_property(DIRECTORY PROPERTY LABELS live)

file(GLOB test_files CONFIGURE_DEPENDS *_test.cpp)
foreach(file ${test_files})
    get_filename_component(name ${file} NAME_WE)
    add_executable(manager_${name} ${file})
    target_link_libraries(manager_${name} PRIVATE manager_core)
    add_test(NAME manager_${name} COMMAND manager_${name})
    # A few ADS timeouts and the 1 s update check per robot.
    set_tests_properties(manager_${name} PROPERTIES TIMEOUT 60)
endforeach()
