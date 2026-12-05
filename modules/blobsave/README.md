# modules/blobsave

The binary save container of the small Strata games (Kindling's format, used
by Kindling, Atman, Familiar and Sisyphus), with the save slot around it. No
GL, no dependencies, C++17 only; nothing here is part of the C ABI. Link
`strata::blobsave`.

A game keeps its own state encoding (which fields, in which order, from which
version) and its own plausibility checks. This module owns everything around
them:

| Header | What it gives you |
|---|---|
| `strata/blobsave/container.hpp` | `seal()` and `open()`: the container below, parameterised by a `Format` (magic, oldest and newest version read, what the checksum covers). `open()` refuses a file for one `Status` before a byte of the payload is handed out. |
| `strata/blobsave/bytes.hpp` | `Writer` and `Reader`: little-endian `value(x)` for bools, floats, enums and integers, with a fixed encoding; the reader refuses to read past the end and stays refused. Describe the fields once, as a template over the two. |
| `strata/blobsave/slot.hpp` | `writeSlot()`, `loadSlot()`, `hasSlot()`, `defaultSlotDir()`: temporary file and rename, the replaced save kept as `.prev`, the previous save loaded when the current one is refused. |
| `strata/blobsave/sha256.hpp` | `Sha256`, `sha256()`, `toHex()`. |

## The container

```
magic      8 bytes, the game's ("KINDLING", "ATMANSAV", "FAMILIAR", "SISYPHUS")
version    u32 little-endian
length     u64 little-endian, bytes of payload
payload    the game's fields
sha256     32 bytes, over the payload (Checksum::Payload)
           or over magic, version, length and payload (Checksum::HeaderAndPayload)
```

`open()` checks in the order the games always did, so a file is refused for
the same reason as before:

- `Checksum::Payload`: magic, version in `[oldest, newest]`, length, checksum;
- `Checksum::HeaderAndPayload`: magic, length, checksum, version.

With `Checksum::Payload` the version is not hashed: a flipped version bit that
lands on another version the game reads passes `open()`, and only the game's
decoder (which must consume the payload exactly) catches it. A new format
should use `Checksum::HeaderAndPayload`.

## The slot

```cpp
namespace bs = strata::blobsave;
const bs::Format kFormat{{'M', 'Y', 'G', 'A', 'M', 'E', 'S', 'V'}, 1, 3, bs::Checksum::HeaderAndPayload};

bs::SlotFiles files = bs::slotFiles(dir, "mygame.save");  // + .prev, .tmp, .damaged
auto accepts = [](const std::vector<uint8_t>& b, std::string* why) { World w; return decodeSave(b, w, why); };
bs::WritePolicy policy;           // all off: Kindling's behaviour
policy.checkBeforeWrite = true;   // never write bytes the game would refuse
policy.readBack = true;           // compare the temporary file with what was meant
policy.keepDamaged = true;        // set a refused current save aside, never delete it
// policy.syncToDisk is on by default: flush the new save before the rename, and the rename after
bs::writeSlot(files, encodeSave(world), accepts, policy, &error);
bs::LoadResult r = bs::loadSlot(files, [&](const auto& b, std::string* why) { return decodeSave(b, world, why); });
```

`writeSlot` writes `<name>.tmp` and flushes it to the disk, then, if the current save is one `accepts`
takes, moves it to `<name>.prev`; a refused current save is deleted (or kept
as `<name>.damaged`) and never replaces a good previous one. Only then is the
temporary file renamed over `<name>`, and the directory flushed so the
renames are durable too. A crash, or a power cut, at any point leaves either
the old current save or the previous save loadable.

What the flush is on each platform (`WritePolicy::syncToDisk`, on by default;
`syncFile()` and `syncDirectory()`):

| Platform | The temporary file | The renames |
|---|---|---|
| Linux, macOS, other POSIX | `fsync()` | `fsync()` of the directory (best effort: the save is already in place) |
| Windows | `FlushFileBuffers()` | `MoveFileEx(MOVEFILE_REPLACE_EXISTING \| MOVEFILE_WRITE_THROUGH)` |
| Emscripten | nothing | nothing: the files live in MEMFS/IDBFS and reach IndexedDB when the page calls `FS.syncfs`, which the games do after every save |

A temporary file that cannot be flushed fails the write; the slot keeps what
it had. Files go through
`std::filesystem`, so the same code serves Linux, Windows (MSVC) and the
browser build (Emscripten's IDBFS or NODERAWFS).

## Building it without the renderer

A game's save code and tests are engine-free. It can build just this module:

```cmake
FetchContent_Declare(strata
  GIT_REPOSITORY https://github.com/Preponderous-Software/strata.git
  GIT_TAG <full commit sha>
  SOURCE_SUBDIR modules/blobsave)   # leave this out when building the engine too
FetchContent_MakeAvailable(strata)
target_link_libraries(mygame_save PUBLIC strata::blobsave)
```

A full Strata build adds the module itself (`STRATA_WITH_BLOBSAVE`, on by
default), and it also builds on its own: `cmake -S modules/blobsave -B build`.

## Tests

`strata-blobsave-tests` (run by `ctest`): SHA-256 against the published
answers; the field encodings byte for byte; real saves from the four games
(`tests/fixtures/`) re-sealed byte-identical; every truncation and bit flip
refused; wrong magic, versions outside the range and the refusal order; and
the slot: round trip, the new save flushed before the rename and the rename
after, previous save kept and fallen back to, a damaged
current save never replacing a good previous one, a crash before and between
the renames, and the write policies.
