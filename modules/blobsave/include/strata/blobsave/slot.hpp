// A save slot on disk: the current save, the previous one, and the temporary
// file a new save is written to before it is renamed into place.
//
// writeSlot never leaves the slot without a readable save: the new bytes go to
// <name>.tmp first and are flushed to the disk; a good current save is kept as
// <name>.prev; only then is the temporary file renamed over <name>, and the
// renames are made durable too. A damaged current save never replaces a good
// previous one. loadSlot falls back to the previous save when the current one
// is missing or refused.
//
// The container format is not assumed here: the game passes `accepts`, which
// is normally its full decoder (container, fields and plausibility).
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace strata::blobsave {

struct SlotFiles {
    std::string current;   // <dir>/<name>
    std::string previous;  // <dir>/<name>.prev
    std::string temp;      // <dir>/<name>.tmp
    std::string damaged;   // <dir>/<name>.damaged (used with WritePolicy::keepDamaged)
    std::string dir;
};
SlotFiles slotFiles(const std::string& dir, const std::string& name);

// Whether `bytes` are a save the game would load; `why` (optional) gets the
// reason when not.
using Accepts = std::function<bool(const std::vector<uint8_t>& bytes, std::string* why)>;

struct WritePolicy {
    bool checkBeforeWrite = false;  // refuse to write bytes `accepts` refuses
    bool readBack = false;          // re-read the temporary file and compare before it replaces anything
    bool keepDamaged = false;       // a damaged current save is renamed to .damaged, not deleted
    // Flush the temporary file to the disk before it is renamed into place, and
    // the renames after (syncFile, then syncDirectory, below). On by default:
    // without it a power cut soon after a save can leave a renamed but empty or
    // partly written current save. Turn it off only where a lost save does not matter.
    bool syncToDisk = true;
};

// Writes `bytes` to the slot (creating its directory). False, with `error`
// set, if anything failed; the slot then still holds what it held before, or
// the previous save if the failure came after the current one was moved aside.
bool writeSlot(const SlotFiles& files, const std::vector<uint8_t>& bytes, const Accepts& accepts,
               const WritePolicy& policy, std::string* error);

struct LoadResult {
    bool ok = false;
    bool fromPrevious = false;  // the current save was missing or refused; the previous one was loaded
    std::string message;        // what happened, for the player
};

// Calls `load` on the current save's bytes, then on the previous save's if the
// current one is missing or refused. `load` decodes into the game's state and
// returns false (with a reason) on anything it does not accept.
LoadResult loadSlot(const SlotFiles& files, const Accepts& load);

// Whether either the current or the previous save exists, good or not.
bool hasSlot(const SlotFiles& files);

// Flushes a file's contents to the disk before returning: fsync() on POSIX,
// FlushFileBuffers() on Windows. Under Emscripten it does nothing and returns
// true: the browser build's files live in memory (MEMFS, IDBFS) and reach
// IndexedDB only when the page calls FS.syncfs, which the games do after
// every save. False if the file cannot be opened or the flush fails.
bool syncFile(const std::string& path);

// Makes the renames done in a directory durable: fsync() of the directory on
// POSIX. Windows has no equivalent call; writeSlot renames there with
// MoveFileEx(MOVEFILE_WRITE_THROUGH) instead, and this returns true. Nothing
// under Emscripten (see syncFile). writeSlot treats a failure as harmless (the
// new save is already in place), so it never fails a save over it.
bool syncDirectory(const std::string& dir);

namespace detail {
// For tests: when set, called after every successful syncFile ("file") and
// syncDirectory ("dir") that writeSlot makes, with the path synced.
using SyncObserver = std::function<void(const std::string& what, const std::string& path)>;
extern SyncObserver syncObserver;
}  // namespace detail

// The whole file; false if it cannot be opened or a read fails.
bool readFile(const std::string& path, std::vector<uint8_t>& out);

// Where a game keeps its default slot: %APPDATA%\<windowsName>\default on
// Windows, $XDG_DATA_HOME/<unixName>/default (or ~/.local/share/...) elsewhere.
std::string defaultSlotDir(const std::string& windowsName, const std::string& unixName);

}  // namespace strata::blobsave
