cmake_minimum_required(VERSION 3.20)
project(logic_system_queue_regression LANGUAGES CXX)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
find_package(Threads REQUIRED)
get_filename_component(project_root "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)

enable_testing()
foreach(server ChatServer ChatServer2)
    set(source "${project_root}/${server}/LogicSystem.cpp")
    set(generated "${CMAKE_CURRENT_BINARY_DIR}/${server}_fixture.cpp")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${source}"
        "${CMAKE_CURRENT_SOURCE_DIR}/fixture.cpp.in" "${CMAKE_CURRENT_SOURCE_DIR}/generate.py")
    execute_process(COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/generate.py" "${source}"
        "${CMAKE_CURRENT_SOURCE_DIR}/fixture.cpp.in" "${generated}"
        COMMAND_ERROR_IS_FATAL ANY)
    add_executable(${server}_queue_test "${generated}")
    target_compile_features(${server}_queue_test PRIVATE cxx_std_17)
    target_link_libraries(${server}_queue_test PRIVATE Threads::Threads)
    if(MSVC)
        target_compile_options(${server}_queue_test PRIVATE /W4 /WX /utf-8)
    endif()
    add_test(NAME ${server}_queue_behavior COMMAND ${server}_queue_test)
    set_tests_properties(${server}_queue_behavior PROPERTIES TIMEOUT 15)
endforeach()
