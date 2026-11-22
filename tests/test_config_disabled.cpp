// Disabled asserts evaluate neither the condition nor the message arguments. This translation unit forces them off;
// it includes nothing else from the library (all translation units of a program must otherwise agree).

#if defined(BYTEE_ECS_ENABLE_ASSERTS)
    #undef BYTEE_ECS_ENABLE_ASSERTS
#endif
#define BYTEE_ECS_DISABLE_ASSERTS
#include <bytee/ecs/config.hpp>

#include <doctest/doctest.h>

TEST_CASE("Disabled asserts do not evaluate their operands") {
    int calls = 0;
    const auto count = [&calls] { return ++calls; };
    BYTEE_ECS_ASSERT(count() == 0, "message {}", count());
    CHECK(calls == 0);
}
