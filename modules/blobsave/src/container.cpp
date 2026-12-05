#include "strata/blobsave/container.hpp"

#include <cstring>

#include "strata/blobsave/bytes.hpp"
#include "strata/blobsave/sha256.hpp"

namespace strata::blobsave {

std::vector<uint8_t> seal(const Format& format, const std::vector<uint8_t>& payload) {
    return seal(format, format.newest, payload.data(), payload.size());
}

std::vector<uint8_t> seal(const Format& format, uint32_t version, const uint8_t* payload, size_t size) {
    Writer file;
    file.out.reserve(kHeaderSize + size + kDigestSize);
    file.bytes(format.magic.data(), 8);
    file.value(version);
    file.value(static_cast<uint64_t>(size));
    file.bytes(payload, size);
    const std::array<uint8_t, 32> digest = format.checksum == Checksum::Payload
                                               ? sha256(payload, size)
                                               : sha256(file.out.data(), file.out.size());
    file.bytes(digest.data(), digest.size());
    return file.out;
}

Opened open(const Format& format, const uint8_t* bytes, size_t size) {
    Opened o;
    if (size < kHeaderSize + kDigestSize || std::memcmp(bytes, format.magic.data(), 8) != 0) return o;
    Reader head(bytes + 8, kHeaderSize - 8);
    uint32_t version = 0;
    uint64_t length = 0;
    head.value(version);
    head.value(length);
    o.version = version;
    const bool versionOk = version >= format.oldest && version <= format.newest;
    const bool lengthOk = length == size - kHeaderSize - kDigestSize;
    const uint8_t* payload = bytes + kHeaderSize;
    auto digestOk = [&] {
        const std::array<uint8_t, 32> d = format.checksum == Checksum::Payload
                                              ? sha256(payload, static_cast<size_t>(length))
                                              : sha256(bytes, kHeaderSize + static_cast<size_t>(length));
        return std::memcmp(d.data(), payload + length, kDigestSize) == 0;
    };
    if (format.checksum == Checksum::Payload) {
        if (!versionOk) return o.status = Status::UnknownVersion, o;
        if (!lengthOk) return o.status = Status::WrongLength, o;
        if (!digestOk()) return o.status = Status::Damaged, o;
    } else {
        if (!lengthOk) return o.status = Status::WrongLength, o;
        if (!digestOk()) return o.status = Status::Damaged, o;
        if (!versionOk) return o.status = Status::UnknownVersion, o;
    }
    o.status = Status::Ok;
    o.payload = payload;
    o.size = static_cast<size_t>(length);
    return o;
}

}  // namespace strata::blobsave
