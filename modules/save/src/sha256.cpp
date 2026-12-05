#include "strata/save/sha256.h"

#include <cstdio>
#ifdef _WIN32
#include <filesystem>
#endif

namespace strata::save {

std::string sha256Hex(const void* data, size_t n) {
    Sha256 h;
    h.update(data, n);
    return toHex(h.finish());
}

std::string sha256Hex(const std::string& s) { return sha256Hex(s.data(), s.size()); }

bool sha256File(const std::string& path, std::string& hex, uint64_t* size) {
#ifdef _WIN32
    std::FILE* f = nullptr;
    if (::_wfopen_s(&f, std::filesystem::u8path(path).c_str(), L"rb") != 0) f = nullptr;  // UTF-8 path
#else
    std::FILE* f = std::fopen(path.c_str(), "rb");
#endif
    if (!f) return false;
    Sha256 h;
    uint8_t buf[1 << 16];
    uint64_t total = 0;
    size_t n;
    while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) {
        h.update(buf, n);
        total += n;
    }
    const bool ok = !std::ferror(f);
    std::fclose(f);
    if (!ok) return false;
    hex = toHex(h.finish());
    if (size) *size = total;
    return true;
}

}  // namespace strata::save
