// Work in two lanes, which a host may run on two threads (strata_set_parallel).
#pragma once

#include <cstdint>

#include "strata/strata.h"

namespace strata::render::simple {

inline constexpr int kLanes = 2;

struct ParallelHost {
    StrataParallelRun run = nullptr;
    void* user = nullptr;
};
inline ParallelHost& parallelHost() {
    static ParallelHost host;
    return host;
}

// fn(lane) for both lanes. A lane takes every other item of its list, which
// shares uneven work out well enough.
template <class F>
void inLanes(F&& fn) {
    const StrataRangeJob job = [](void* f, int32_t from, int32_t to) {
        for (int32_t lane = from; lane < to; ++lane) (*static_cast<F*>(f))(static_cast<int>(lane));
    };
    const ParallelHost& host = parallelHost();
    if (host.run != nullptr) {
        host.run(job, &fn, kLanes, host.user);
    } else {
        job(&fn, 0, kLanes);
    }
}

}  // namespace strata::render::simple
