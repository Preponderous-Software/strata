// What the full C ABI (capi.cpp) and the simple-renderer-only one
// (render/simple/capi.cpp) share: the last error's text, and in
// capi_common.cpp the functions that need no engine.
#pragma once

#include "strata/strata.h"
#include "struct_layout.hpp"

namespace strata::capi {

void setError(const char* message);  // what strata_last_error returns
StrataStatus invalid(const char* message);  // setError, then INVALID_ARGUMENT

}  // namespace strata::capi
