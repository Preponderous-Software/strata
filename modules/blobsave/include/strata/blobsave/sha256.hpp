// SHA-256 (FIPS 180-4): the checksum a save container is verified with before
// a byte of its payload is read. Dependency-free; modules/save uses it too.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace strata::blobsave {

class Sha256 {
public:
    Sha256() { reset(); }
    void reset();
    void update(const void* data, size_t n);
    std::array<uint8_t, 32> finish();  // resets afterwards

private:
    void block(const uint8_t* p);
    uint32_t h_[8];
    uint8_t buf_[64];
    size_t used_ = 0;
    uint64_t total_ = 0;
};

// The digest of `n` bytes at once.
std::array<uint8_t, 32> sha256(const void* data, size_t n);
// Every byte as two lowercase hex digits, most significant first.
std::string toHex(const std::array<uint8_t, 32>& d);

}  // namespace strata::blobsave
