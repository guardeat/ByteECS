bytee_ecs_fetch_doctest()

add_executable(bytee_ecs_tests
    main.cpp
    test_smoke.cpp
)
target_link_libraries(bytee_ecs_tests PRIVATE bytee::ecs bytee_ecs_doctest)
bytee_ecs_configure_target(bytee_ecs_tests)
add_test(NAME bytee_ecs_tests COMMAND bytee_ecs_tests)
