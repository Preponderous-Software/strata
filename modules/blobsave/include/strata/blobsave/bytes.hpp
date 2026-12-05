// Little-endian field writers and bounds-checked readers for a save's payload.
// A game describes its state once, as a template over the writer or reader
// (`io.value(x)` for every field), and gets both directions from it.
//
// Encodings (fixed; saves on disk depend on them):
//   bool       1 byte, 0 or 1 (a reader refuses anything else)
//   float      4 bytes, the IEEE 754 bit pattern
//   enum       4 bytes, the value as a signed 32-bit integer
//   integers   sizeof(T) bytes, two's complement, little-endian
// `double` is refused at compile time: no format here has one, and a silent
// numeric conversion would lose its bits.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <type_traits>
#include <vector>

namespace strata::blobsave {

namespace detail {
template <class T>
constexpr bool kSupported = std::is_same_v<T, bool> || std::is_same_v<T, float> || std::is_enum_v<T> ||
                            std::is_integral_v<T>;
}

// Appends little-endian bytes to `out`.
class Writer {
public:
    std::vector<uint8_t> out;

    void raw(uint64_t v, int bytes) {
        for (int i = 0; i < bytes; ++i) out.push_back(static_cast<uint8_t>(v >> (8 * i)));
    }
    void bytes(const void* data, size_t n) {
        const auto* p = static_cast<const uint8_t*>(data);
        out.insert(out.end(), p, p + n);
    }
    template <class T>
    void value(const T& v) {
        static_assert(detail::kSupported<T>, "blobsave writes bool, float, enums and integers only");
        if constexpr (std::is_same_v<T, bool>) {
            raw(v ? 1 : 0, 1);
        } else if constexpr (std::is_same_v<T, float>) {
            uint32_t bits;
            std::memcpy(&bits, &v, 4);
            raw(bits, 4);
        } else if constexpr (std::is_enum_v<T>) {
            raw(static_cast<uint64_t>(static_cast<int64_t>(v)), 4);
        } else {
            raw(static_cast<uint64_t>(v), static_cast<int>(sizeof(T)));
        }
    }
};

// Reads little-endian bytes from [p, p + n), refusing to read past the end:
// once a read would overrun, `ok` is false for good and every later read gives
// zero. A payload parsed completely has `ok && at == n`.
class Reader {
public:
    Reader(const uint8_t* data, size_t size) : p(data), n(size) {}

    const uint8_t* p;
    size_t n;
    size_t at = 0;
    bool ok = true;

    uint64_t raw(int bytes) {
        if (!ok || n - at < static_cast<size_t>(bytes)) {
            ok = false;
            return 0;
        }
        uint64_t v = 0;
        for (int i = 0; i < bytes; ++i) v |= static_cast<uint64_t>(p[at + i]) << (8 * i);
        at += static_cast<size_t>(bytes);
        return v;
    }
    // Copies `size` bytes out, or fails (and copies nothing) if fewer are left.
    bool bytes(void* dst, size_t size) {
        if (!ok || n - at < size) {
            ok = false;
            return false;
        }
        if (size) std::memcpy(dst, p + at, size);
        at += size;
        return true;
    }
    template <class T>
    void value(T& v) {
        static_assert(detail::kSupported<T>, "blobsave reads bool, float, enums and integers only");
        if constexpr (std::is_same_v<T, bool>) {
            const uint64_t b = raw(1);
            if (b > 1) ok = false;
            v = b != 0;
        } else if constexpr (std::is_same_v<T, float>) {
            const auto bits = static_cast<uint32_t>(raw(4));
            std::memcpy(&v, &bits, 4);
        } else if constexpr (std::is_enum_v<T>) {
            v = static_cast<T>(static_cast<int32_t>(static_cast<uint32_t>(raw(4))));
        } else {
            v = static_cast<T>(raw(static_cast<int>(sizeof(T))));
        }
    }
    bool done() const { return ok && at == n; }
};

}  // namespace strata::blobsave
