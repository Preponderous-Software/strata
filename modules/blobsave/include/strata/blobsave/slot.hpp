// A save slot on disk: the current save, the previous one, and the temporary
// file a new save is written to before it is renamed into place.
//
// writeSlot never leaves the slot without a readable save: the new bytes go to
// <name>.tmp first; a good current save is kept as <name>.prev; only then is
// the temporary file renamed over <name>. A damaged current save never
// replaces a good previous one. loadSlot falls back to the previous save when
// the current one is missing or refused.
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

// The whole file; false if it cannot be opened or a read fails.
bool readFile(const std::string& path, std::vector<uint8_t>& out);

// Where a game keeps its default slot: %APPDATA%\<windowsName>\default on
// Windows, $XDG_DATA_HOME/<unixName>/default (or ~/.local/share/...) elsewhere.
std::string defaultSlotDir(const std::string& windowsName, const std::string& unixName);

}  // namespace strata::blobsave
