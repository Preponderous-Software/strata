// One table per ABI struct, shared by the full C ABI (capi.cpp) and the
// simple-renderer-only one (render/simple/capi.cpp).
#pragma once

#include <cstdint>

namespace strata::layout {

struct FieldTable {
    int32_t size;
    const int32_t* offsets;
    int32_t count;
};

// nullptr for an unknown STRATA_STRUCT_* id.
const FieldTable* fieldTable(int32_t structId);

}  // namespace strata::layout
