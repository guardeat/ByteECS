# User-facing build options. See docs/architecture.md §9.

set(BYTEE_ECS_ASSERTS "AUTO" CACHE STRING "BYTEE_ECS_ASSERT: AUTO (unless NDEBUG), ON, OFF")
set_property(CACHE BYTEE_ECS_ASSERTS PROPERTY STRINGS AUTO ON OFF)
if(NOT BYTEE_ECS_ASSERTS MATCHES "^(AUTO|ON|OFF)$")
    message(FATAL_ERROR "BYTEE_ECS_ASSERTS='${BYTEE_ECS_ASSERTS}' is invalid. Valid values: AUTO, ON, OFF")
endif()

option(BYTEE_ECS_WARNINGS_AS_ERRORS "Treat warnings as errors in ByteECS targets (tests, benchmarks)" ON)
option(BYTEE_ECS_LTO "Link-time optimization for Release builds" ${PROJECT_IS_TOP_LEVEL})
option(BYTEE_ECS_BUILD_TESTS "Build ByteECS tests" ${PROJECT_IS_TOP_LEVEL})
option(BYTEE_ECS_BUILD_BENCHMARKS "Build ByteECS micro-benchmarks" ${PROJECT_IS_TOP_LEVEL})

set(BYTEE_ECS_SANITIZE "" CACHE STRING "Sanitizer for top-level builds: address (ASan+UBSan) or thread (TSan)")
set_property(CACHE BYTEE_ECS_SANITIZE PROPERTY STRINGS "" address thread)
if(NOT BYTEE_ECS_SANITIZE MATCHES "^(|address|thread)$")
    message(FATAL_ERROR "BYTEE_ECS_SANITIZE='${BYTEE_ECS_SANITIZE}' is invalid. Valid values: address, thread")
endif()
