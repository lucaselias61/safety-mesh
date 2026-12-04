# Unit tests, one executable per *_test.cpp. No PLC, no camera.
file(GLOB test_files CONFIGURE_DEPENDS *_test.cpp)
foreach(file ${test_files})
    get_filename_component(name ${file} NAME_WE)
    add_executable(manager_${name} ${file})
    target_link_libraries(manager_${name} PRIVATE manager_core)
    add_test(NAME manager_${name} COMMAND manager_${name})
endforeach()
