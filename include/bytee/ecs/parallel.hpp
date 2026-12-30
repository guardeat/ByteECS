#pragma once

// What parallel_each() needs to use several threads. ByteECS has no threads of its own: the program passes an object
// that splits loops, such as ByteRuntime's JobPool.

#include <concepts>
#include <cstddef>

namespace bytee::ecs {

// `jobs.parallel_for(count, range_size, function)` calls `function(begin, end)` for ranges of at most `range_size` that
// cover [0, count) once, on any threads, and returns when all are done.
template <class Jobs_>
concept ParallelLoops = requires(Jobs_& jobs, std::size_t count, void (*function)(std::size_t, std::size_t)) {
    jobs.parallel_for(count, count, function);
};

} // namespace bytee::ecs
