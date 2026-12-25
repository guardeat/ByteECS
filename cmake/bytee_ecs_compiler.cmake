# Compiler setup for ByteECS-owned targets (tests, benchmarks): language level, warnings, LTO, sanitizers, formatting.

include(CheckIPOSupported)

# Checked once per configure (each check compiles a test project).
if(BYTEE_ECS_LTO)
    check_ipo_supported(RESULT bytee_ecs_ipo_supported OUTPUT bytee_ecs_ipo_output LANGUAGES CXX)
    if(NOT bytee_ecs_ipo_supported)
        message(FATAL_ERROR "BYTEE_ECS_LTO=ON but LTO is not supported: ${bytee_ecs_ipo_output}")
    endif()
endif()

# C++23, warnings (as errors unless disabled) and LTO.
function(bytee_ecs_configure_target target)
    target_compile_features(${target} PRIVATE cxx_std_23)
    set_target_properties(${target} PROPERTIES CXX_EXTENSIONS OFF)

    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive- /utf-8 /Zc:__cplusplus /Zc:preprocessor)
        file(TO_NATIVE_PATH "${PROJECT_SOURCE_DIR}/" source_prefix)
        target_compile_options(${target} PRIVATE "/d1trimfile:${source_prefix}")
        if(BYTEE_ECS_WARNINGS_AS_ERRORS)
            target_compile_options(${target} PRIVATE /WX)
        endif()
    else()
        target_compile_options(${target} PRIVATE
            -Wall -Wextra -Wpedantic
            -Wshadow -Wconversion -Wsign-conversion -Wdouble-promotion -Wcast-qual
            -Wnon-virtual-dtor -Woverloaded-virtual -Wold-style-cast
            -Wnull-dereference -Wimplicit-fallthrough -Wformat=2 -Wmisleading-indentation
        )
        # GCC warns about fields a designated initializer leaves out; they take their defaults, on purpose.
        if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
            target_compile_options(${target} PRIVATE -Wno-missing-field-initializers)
        endif()
        # Source locations (asserts) show paths relative to the source tree, never absolute ones.
        target_compile_options(${target} PRIVATE "-fmacro-prefix-map=${PROJECT_SOURCE_DIR}/=")
        if(BYTEE_ECS_WARNINGS_AS_ERRORS)
            target_compile_options(${target} PRIVATE -Werror)
        endif()
    endif()

    if(BYTEE_ECS_LTO)
        set_target_properties(${target} PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION_RELEASE ON
            INTERPROCEDURAL_OPTIMIZATION_RELWITHDEBINFO ON
        )
    endif()
endfunction()

# Sanitizers apply to everything in a top-level build.
macro(bytee_ecs_enable_sanitizers)
    if(BYTEE_ECS_SANITIZE STREQUAL "address")
        if(MSVC)
            # ASan is incompatible with run-time checks (/RTC1, in CMake's Debug flags) and incremental linking.
            string(REPLACE "/RTC1" "" CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG}")
            add_compile_options(/fsanitize=address)
            add_link_options(/INCREMENTAL:NO)
        else()
            add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer)
            add_link_options(-fsanitize=address,undefined)
        endif()
    elseif(BYTEE_ECS_SANITIZE STREQUAL "thread")
        if(MSVC)
            message(FATAL_ERROR "BYTEE_ECS_SANITIZE=thread is not supported by MSVC")
        endif()
        add_compile_options(-fsanitize=thread -fno-omit-frame-pointer)
        add_link_options(-fsanitize=thread)
    endif()
endmacro()

# `format` rewrites all sources with clang-format; `format_check` fails if any file is not formatted.
function(bytee_ecs_add_format_targets)
    find_program(BYTEE_ECS_CLANG_FORMAT clang-format)
    if(NOT BYTEE_ECS_CLANG_FORMAT)
        return()
    endif()
    file(GLOB_RECURSE sources CONFIGURE_DEPENDS
        "${PROJECT_SOURCE_DIR}/include/*.hpp"
        "${PROJECT_SOURCE_DIR}/tests/*.hpp" "${PROJECT_SOURCE_DIR}/tests/*.cpp"
        "${PROJECT_SOURCE_DIR}/benchmarks/*.hpp" "${PROJECT_SOURCE_DIR}/benchmarks/*.cpp"
    )
    add_custom_target(format
        COMMAND "${BYTEE_ECS_CLANG_FORMAT}" -i ${sources}
        WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
        COMMENT "Formatting sources with clang-format"
        VERBATIM
    )
    add_custom_target(format_check
        COMMAND "${BYTEE_ECS_CLANG_FORMAT}" --dry-run --Werror ${sources}
        WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
        COMMENT "Checking source formatting"
        VERBATIM
    )
endfunction()
