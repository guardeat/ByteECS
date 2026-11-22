// A failing BYTEE_ECS_ASSERT reports the condition, a formatted message and the location, then aborts.

#include <bytee/ecs/config.hpp>

int main() {
    const int row = 7;
    const int size = 4;
    BYTEE_ECS_ASSERT(row < size, "row {} out of range [0, {})", row, size);
    return 0;
}
