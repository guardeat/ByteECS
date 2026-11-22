# Third-party code for tests and benchmarks only (the library itself has no dependencies), pinned by SHA-256.

include(FetchContent)

# doctest: header-only test framework; its own CMake is not used.
function(bytee_ecs_fetch_doctest)
    if(TARGET bytee_ecs_doctest)
        return()
    endif()
    FetchContent_Declare(doctest
        URL https://github.com/doctest/doctest/archive/refs/tags/v2.4.12.tar.gz
        URL_HASH SHA256=73381c7aa4dee704bd935609668cf41880ea7f19fa0504a200e13b74999c2d70
        SOURCE_SUBDIR do-not-build
    )
    FetchContent_MakeAvailable(doctest)
    add_library(bytee_ecs_doctest INTERFACE)
    target_include_directories(bytee_ecs_doctest SYSTEM INTERFACE "${doctest_SOURCE_DIR}")
endfunction()
