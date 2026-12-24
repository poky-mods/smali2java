cmake_minimum_required(VERSION 3.16)
project(smali2java VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

option(S2J_BUILD_CLI "Build the smali2java command line tool" ON)
option(S2J_BUILD_TESTS "Build unit tests" OFF)

add_library(smali2java STATIC
    src/diagnostics.cpp
    src/descriptor.cpp
    src/parser.cpp
    src/opcodes.cpp
    src/cfg.cpp
    src/types.cpp
    src/expr.cpp
    src/stmt.cpp
    src/analysis.cpp
    src/expressions.cpp
    src/structurer.cpp
    src/decompiler.cpp
    src/writer.cpp
    src/converter.cpp
)

target_include_directories(smali2java PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(smali2java PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()

if(S2J_BUILD_CLI)
    add_executable(s2j tools/s2j.cpp)
    target_link_libraries(s2j PRIVATE smali2java)
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(s2j PRIVATE -Wall -Wextra -Wno-unused-parameter)
    endif()
endif()

if(S2J_BUILD_TESTS)
    enable_testing()
    file(GLOB S2J_TEST_SOURCES tests/*.cpp)
    foreach(test_src ${S2J_TEST_SOURCES})
        get_filename_component(test_name ${test_src} NAME_WE)
        add_executable(${test_name} ${test_src})
        target_compile_definitions(${test_name} PRIVATE S2J_TEST_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
        target_link_libraries(${test_name} PRIVATE smali2java)
        add_test(NAME ${test_name} COMMAND ${test_name}
                 WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
    endforeach()
endif()

include(GNUInstallDirs)
install(TARGETS smali2java ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
install(DIRECTORY include/s2j DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
