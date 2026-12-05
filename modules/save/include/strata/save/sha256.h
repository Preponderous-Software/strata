// SHA-256 (FIPS 180-4). Saves are named and checked by it (RFC 0019 §6): the
// hash is verified BEFORE the USD parser sees a byte, because a damaged crate
// file can make the parser load wrong state silently or try to allocate
// hundreds of GB.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

#include "strata/blobsave/sha256.hpp"

namespace strata::save {

// The hasher itself is modules/blobsave's (dependency-free, shared with the
// small games' save container).
using blobsave::Sha256;
using blobsave::toHex;

std::string sha256Hex(const void* data, size_t n);
std::string sha256Hex(const std::string& s);

// Hash a file's bytes as they are on disk. Returns false if it cannot be read.
// `size` (optional) receives the byte count.
bool sha256File(const std::string& path, std::string& hex, uint64_t* size = nullptr);

}  // namespace strata::save
