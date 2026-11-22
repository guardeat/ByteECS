#pragma once

// A component that counts constructions, destructions and moves, so tests can prove storage neither leaks nor
// destroys twice. Counters are per test (call reset() first); tests are single-threaded.

#include <string>

namespace bytee::ecs::tests {

struct LifetimeCounts {
    int alive = 0;
    int constructed = 0;
    int destroyed = 0;
    int moved = 0;
};

class Tracked {
private:
    static inline LifetimeCounts counts_;
    std::string value_ = "default value that is long enough to live on the heap";

public:
    static void reset() noexcept { counts_ = {}; }
    [[nodiscard]] static const LifetimeCounts& counts() noexcept { return counts_; }

    Tracked() { born(); }
    explicit Tracked(std::string value)
        : value_(std::move(value)) {
        born();
    }
    Tracked(const Tracked& other)
        : value_(other.value_) {
        born();
    }
    Tracked(Tracked&& other) noexcept
        : value_(std::move(other.value_)) {
        born();
        ++counts_.moved;
    }
    Tracked& operator=(const Tracked&) = default;
    Tracked& operator=(Tracked&&) noexcept = default;
    ~Tracked() {
        --counts_.alive;
        ++counts_.destroyed;
    }

    [[nodiscard]] const std::string& value() const noexcept { return value_; }

private:
    static void born() noexcept {
        ++counts_.alive;
        ++counts_.constructed;
    }
};

} // namespace bytee::ecs::tests
