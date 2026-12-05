// The save container shared by the small Strata games (Kindling's format):
//
//   magic      8 bytes, the game's ("KINDLING", "ATMANSAV", ...)
//   version    u32 little-endian, the game's format version
//   length     u64 little-endian, bytes of payload
//   payload    the game's own fields (see bytes.hpp)
//   sha256     32 bytes, over the payload, or over everything before it
//
// open() checks the whole container before a byte of the payload is handed
// out, so a damaged or truncated file is refused, never half-read.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace strata::blobsave {

constexpr size_t kHeaderSize = 8 + 4 + 8;  // magic, version, length
constexpr size_t kDigestSize = 32;

// What the checksum covers.
enum class Checksum {
    // The payload only (Kindling, Atman, Sisyphus). The version and length are
    // checked against the file's size and the accepted range, not hashed.
    Payload,
    // Magic, version, length and payload (Familiar). Prefer it for a new
    // format: a damaged version is caught by the checksum.
    HeaderAndPayload,
};

struct Format {
    std::array<char, 8> magic;
    uint32_t oldest = 1;  // the oldest version still read
    uint32_t newest = 1;  // the version written
    Checksum checksum = Checksum::Payload;
};

enum class Status {
    Ok,
    NotThisFormat,   // shorter than an empty container, or another magic
    UnknownVersion,  // outside [oldest, newest]
    WrongLength,     // truncated, or bytes after the digest
    Damaged,         // the checksum does not match
};

struct Opened {
    Status status = Status::NotThisFormat;
    uint32_t version = 0;               // read from the header (set unless NotThisFormat)
    const uint8_t* payload = nullptr;   // into the bytes given to open(); only when Ok
    size_t size = 0;                    // payload bytes; only when Ok
    bool ok() const { return status == Status::Ok; }
};

// The container around `payload`, at format.newest.
std::vector<uint8_t> seal(const Format& format, const std::vector<uint8_t>& payload);
// The same at an explicit version (for writing fixtures of older formats).
std::vector<uint8_t> seal(const Format& format, uint32_t version, const uint8_t* payload, size_t size);

// Checks, in the order the existing games do (so each refuses a file for the
// same reason as before):
//   Payload:          magic, version, length, checksum
//   HeaderAndPayload: magic, length, checksum, version
Opened open(const Format& format, const uint8_t* bytes, size_t size);
inline Opened open(const Format& format, const std::vector<uint8_t>& bytes) {
    return open(format, bytes.data(), bytes.size());
}

}  // namespace strata::blobsave
