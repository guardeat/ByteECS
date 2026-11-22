# User-facing build options. See docs/architecture.md §9.

option(BYTEE_ECS_WARNINGS_AS_ERRORS "Treat warnings as errors in BECS targets (tests, benchmarks)" ON)
option(BYTEE_ECS_LTO "Link-time optimization for Release builds" ${PROJECT_IS_TOP_LEVEL})
option(BYTEE_ECS_BUILD_TESTS "Build BECS tests" ${PROJECT_IS_TOP_LEVEL})

set(BYTEE_ECS_SANITIZE "" CACHE STRING "Sanitizer for top-level builds: address (ASan+UBSan) or thread (TSan)")
set_property(CACHE BYTEE_ECS_SANITIZE PROPERTY STRINGS "" address thread)
if(NOT BYTEE_ECS_SANITIZE MATCHES "^(|address|thread)$")
    message(FATAL_ERROR "BYTEE_ECS_SANITIZE='${BYTEE_ECS_SANITIZE}' is invalid. Valid values: address, thread")
endif()
