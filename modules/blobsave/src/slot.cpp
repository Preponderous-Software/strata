#include "strata/blobsave/slot.hpp"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#elif !defined(__EMSCRIPTEN__)
#include <cerrno>
#include <fcntl.h>
#include <unistd.h>
#endif

namespace fs = std::filesystem;

namespace strata::blobsave {

namespace detail {
SyncObserver syncObserver;
}

namespace {

#if !defined(_WIN32) && !defined(__EMSCRIPTEN__)
// fsync() on a descriptor opened with `flags`, retried when interrupted.
bool fsyncPath(const std::string& path, int flags) {
    int fd;
    do {
        fd = ::open(path.c_str(), flags | O_CLOEXEC);
    } while (fd < 0 && errno == EINTR);
    if (fd < 0) return false;
    int rc;
    do {
        rc = ::fsync(fd);
    } while (rc != 0 && errno == EINTR);
    ::close(fd);
    return rc == 0;
}
#endif

// fs::rename, but on Windows with MOVEFILE_WRITE_THROUGH when `durable`, so
// the rename has reached the disk when it returns (Windows has no directory
// fsync to do it afterwards).
void renameFile(const fs::path& from, const fs::path& to, bool durable, std::error_code& ec) {
#if defined(_WIN32)
    if (durable) {
        if (MoveFileExW(from.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            ec.clear();
        } else {
            ec = std::error_code(static_cast<int>(GetLastError()), std::system_category());
        }
        return;
    }
#else
    (void)durable;
#endif
    fs::rename(from, to, ec);
}

}  // namespace

bool syncFile(const std::string& path) {
#if defined(__EMSCRIPTEN__)
    // MEMFS/IDBFS: nothing to flush here; the page's FS.syncfs persists it.
    std::error_code ec;
    return fs::is_regular_file(path, ec);
#elif defined(_WIN32)
    const HANDLE h = CreateFileW(fs::path(path).c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                                 OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    const bool ok = FlushFileBuffers(h) != 0;
    CloseHandle(h);
    return ok;
#else
    return fsyncPath(path, O_WRONLY);
#endif
}

bool syncDirectory(const std::string& dir) {
#if defined(__EMSCRIPTEN__) || defined(_WIN32)
    // Emscripten: see syncFile. Windows: renames are written through instead.
    std::error_code ec;
    return fs::is_directory(dir, ec);
#else
    return fsyncPath(dir, O_RDONLY | O_DIRECTORY);
#endif
}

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
    // Make the new bytes durable before any rename can put them in place: a
    // rename that reaches the disk before the data would leave an empty or
    // partly written current save after a power cut.
    if (policy.syncToDisk) {
        if (!syncFile(tmp.string())) {
            fs::remove(tmp, ec);
            return fail("could not flush " + tmp.string() + " to the disk");
        }
        if (detail::syncObserver) detail::syncObserver("file", tmp.string());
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
            renameFile(cur, prev, policy.syncToDisk, ec);
            if (ec) return fail("could not keep the previous save: " + ec.message());
        } else if (policy.keepDamaged) {
            const fs::path damaged = files.damaged;
            fs::remove(damaged, ec);
            renameFile(cur, damaged, policy.syncToDisk, ec);
            if (ec) return fail("could not set the damaged save aside: " + ec.message());
        } else {
            fs::remove(cur, ec);
        }
    }
    renameFile(tmp, cur, policy.syncToDisk, ec);
    if (ec) return fail("could not move the new save into place: " + ec.message());
    // And the renames themselves. The save is in place whatever this returns,
    // so a directory that cannot be synced does not fail the write.
    if (policy.syncToDisk) {
        fs::path dir = cur.parent_path();
        if (dir.empty()) dir = ".";
        if (syncDirectory(dir.string()) && detail::syncObserver) detail::syncObserver("dir", dir.string());
    }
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
