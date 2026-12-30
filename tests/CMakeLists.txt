bytee_ecs_fetch_doctest()

find_package(Threads REQUIRED)
add_executable(bytee_ecs_tests
    main.cpp
    test_bulk.cpp
    test_config.cpp
    test_config_disabled.cpp
    test_copy.cpp
    test_defer.cpp
    test_entity_slots.cpp
    test_parallel_each.cpp
    test_query.cpp
    test_signature_index.cpp
    test_smoke.cpp
    test_storage.cpp
    test_type_id.cpp
    test_world.cpp
)
target_include_directories(bytee_ecs_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(bytee_ecs_tests PRIVATE bytee::ecs bytee_ecs_doctest Threads::Threads)
bytee_ecs_configure_target(bytee_ecs_tests)
add_test(NAME bytee_ecs_tests COMMAND bytee_ecs_tests)

# Death tests: the program must abort with the expected report (asserts compiled in).
function(bytee_ecs_add_death_test name source expected)
    add_executable(${name} ${source})
    target_link_libraries(${name} PRIVATE bytee::ecs)
    target_compile_definitions(${name} PRIVATE BYTEE_ECS_ENABLE_ASSERTS)
    bytee_ecs_configure_target(${name})
    add_test(NAME ${name}
        COMMAND "${CMAKE_COMMAND}" "-DEXECUTABLE=$<TARGET_FILE:${name}>" "-DEXPECTED=${expected}"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/death/expect_abort.cmake"
    )
endfunction()

bytee_ecs_add_death_test(bytee_ecs_assert_failure death/assert_failure.cpp
    "tests[/\\\\]death[/\\\\]assert_failure.cpp:8: in '[^']*main[^']*'.*condition: row < size.*message:   row 7 out of range [[]0, 4[)]")
bytee_ecs_add_death_test(bytee_ecs_default_construct_without_value death/default_construct_without_value.cpp
    "is not default-constructible: add it with a value")
bytee_ecs_add_death_test(bytee_ecs_destroyed_entity death/destroyed_entity.cpp
    "invalid or destroyed entity [(]0, 1[)]")
bytee_ecs_add_death_test(bytee_ecs_change_during_each death/change_during_each.cpp
    "structural change during each[(][)]: use defer[(][)] and flush[(][)] afterwards")
bytee_ecs_add_death_test(bytee_ecs_copy_uncopyable death/copy_uncopyable.cpp
    "message:   component .*unique_ptr.* cannot be copied")
