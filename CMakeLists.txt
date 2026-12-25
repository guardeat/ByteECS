cmake_minimum_required(VERSION 3.25)

# std::format needs macOS 13.3+ (libc++ availability). Must be set before project().
if(NOT DEFINED CMAKE_OSX_DEPLOYMENT_TARGET)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "13.3" CACHE STRING "Minimum macOS version")
endif()

project(ByteECS
    VERSION 0.1.0
    DESCRIPTION "Fast, header-only archetype Entity Component System (ByteEngine)"
    LANGUAGES CXX
)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

include(bytee_ecs_options)
include(bytee_ecs_compiler)
include(bytee_ecs_dependencies)

if(PROJECT_IS_TOP_LEVEL)
    if(NOT CMAKE_CONFIGURATION_TYPES AND NOT CMAKE_BUILD_TYPE)
        set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type" FORCE)
    endif()
    set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/bin")
    bytee_ecs_enable_sanitizers()
    bytee_ecs_add_format_targets()
endif()

# bytee::ecs — header-only.
add_library(bytee_ecs INTERFACE)
add_library(bytee::ecs ALIAS bytee_ecs)
target_include_directories(bytee_ecs INTERFACE $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)
target_compile_features(bytee_ecs INTERFACE cxx_std_23)
if(BYTEE_ECS_ASSERTS STREQUAL "ON")
    target_compile_definitions(bytee_ecs INTERFACE BYTEE_ECS_ENABLE_ASSERTS)
elseif(BYTEE_ECS_ASSERTS STREQUAL "OFF")
    target_compile_definitions(bytee_ecs INTERFACE BYTEE_ECS_DISABLE_ASSERTS)
endif()

if(BYTEE_ECS_BUILD_BENCHMARKS)
    add_subdirectory(benchmarks)
endif()

if(BYTEE_ECS_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
