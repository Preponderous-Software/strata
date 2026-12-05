#include "strata/blobsave/slot.hpp"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>

namespace fs = std::filesystem;

namespace strata::blobsave {

SlotFiles slotFiles(const std::string& dir, const std::string& name) {
    SlotFiles f;
    f.dir = dir;
    f.current = (fs::path(dir) / name).string();
    f.previous = f.current + ".prev";
    f.temp = f.current + ".tmp";
    f.damaged = f.current + ".damaged";
    return f;
}

bool readFile(const std::string& path, std::vector<uint8_t>& out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    out.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    return !f.bad();
}

bool writeSlot(const SlotFiles& files, const std::vector<uint8_t>& bytes, const Accepts& accepts,
               const WritePolicy& policy, std::string* error) {
    auto fail = [error](const std::string& why) {
        if (error) *error = why;
        return false;
    };
    std::error_code ec;
    fs::create_directories(files.dir, ec);
    // Never write a save the game could not read back.
    if (policy.checkBeforeWrite) {
        std::string why;
        if (!accepts(bytes, &why)) return fail("the save would not read back (" + why + ")");
    }
    const fs::path tmp = files.temp;
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        f.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        f.flush();
        if (!f) return fail("could not write " + tmp.string());
    }
    // And check what reached the disk before it replaces anything.
    if (policy.readBack) {
        std::vector<uint8_t> back;
        if (!readFile(tmp.string(), back) || back != bytes) {
            fs::remove(tmp, ec);
            return fail("the save did not reach the disk intact");
        }
    }
    // Keep what was there as the previous save, then move the new one in. A
    // damaged save never replaces a good previous one: it is discarded, or set
    // aside as .damaged (never deleted, in case it can be mended).
    const fs::path cur = files.current, prev = files.previous;
    if (fs::exists(cur, ec)) {
        std::vector<uint8_t> old;
        if (readFile(cur.string(), old) && accepts(old, nullptr)) {
            fs::remove(prev, ec);
            fs::rename(cur, prev, ec);
            if (ec) return fail("could not keep the previous save: " + ec.message());
        } else if (policy.keepDamaged) {
            const fs::path damaged = files.damaged;
            fs::remove(damaged, ec);
            fs::rename(cur, damaged, ec);
            if (ec) return fail("could not set the damaged save aside: " + ec.message());
        } else {
            fs::remove(cur, ec);
        }
    }
    fs::rename(tmp, cur, ec);
    if (ec) return fail("could not move the new save into place: " + ec.message());
    return true;
}

LoadResult loadSlot(const SlotFiles& files, const Accepts& load) {
    LoadResult r;
    std::vector<uint8_t> bytes;
    std::string why;
    const bool haveCurrent = readFile(files.current, bytes);
    if (haveCurrent && load(bytes, &why)) {
        r.ok = true;
        r.message = "Loaded your save.";
        return r;
    }
    std::string whyPrev;
    if (readFile(files.previous, bytes) && load(bytes, &whyPrev)) {
        r.ok = true;
        r.fromPrevious = true;
        r.message = haveCurrent ? "Your latest save was refused (" + why + "). Loaded the one before it."
                                : "Loaded your previous save.";
        return r;
    }
    r.message = haveCurrent ? "Your save was refused (" + why + ") and there is no good earlier save."
                            : "No save to load.";
    return r;
}

bool hasSlot(const SlotFiles& files) {
    std::error_code ec;
    return fs::exists(files.current, ec) || fs::exists(files.previous, ec);
}

std::string defaultSlotDir(const std::string& windowsName, const std::string& unixName) {
#ifdef _WIN32
    (void)unixName;
    char* appData = nullptr;
    size_t len = 0;
    std::string base = ".";
    if (_dupenv_s(&appData, &len, "APPDATA") == 0 && appData) base = appData;
    std::free(appData);
    return (fs::path(base) / windowsName / "default").string();
#else
    (void)windowsName;
    const char* xdg = std::getenv("XDG_DATA_HOME");
    if (xdg && *xdg) return (fs::path(xdg) / unixName / "default").string();
    const char* home = std::getenv("HOME");
    return (fs::path(home ? home : ".") / ".local" / "share" / unixName / "default").string();
#endif
}

}  // namespace strata::blobsave
