# Live tests, one executable per *_test.cpp. Need the configured RealSense camera connected.
# Every test here gets the live label: run with ctest -L live, skip with -LE live.
set_property(DIRECTORY PROPERTY LABELS live)

file(GLOB test_files CONFIGURE_DEPENDS *_test.cpp)
foreach(file ${test_files})
    get_filename_component(name ${file} NAME_WE)
    add_executable(cam_node_${name} ${file})
    target_link_libraries(cam_node_${name} PRIVATE cam_node_core)
    add_test(NAME cam_node_${name} COMMAND cam_node_${name})
    # Start, global time settling and the measuring window take about 10 s.
    set_tests_properties(cam_node_${name} PROPERTIES TIMEOUT 120)
endforeach()
