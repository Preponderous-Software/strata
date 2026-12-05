// Unit tests for the save container module (modules/blobsave).
//
// The fixtures are real saves copied unchanged from the games that use this
// container (tests/fixtures/README.md). Re-sealing their payloads must give
// the same bytes, which shows the container writes exactly what those games
// wrote before they moved onto it.
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "strata/blobsave/bytes.hpp"
#include "strata/blobsave/container.hpp"
#include "strata/blobsave/sha256.hpp"
#include "strata/blobsave/slot.hpp"
#include "test.hpp"

using namespace strata::blobsave;
namespace fs = std::filesystem;

namespace {

std::vector<uint8_t> fixture(const std::string& name) {
    std::vector<uint8_t> b;
    readFile(std::string(STRATA_BLOBSAVE_FIXTURES) + "/" + name, b);
    return b;
}

std::string hexOf(const std::string& s) { return toHex(sha256(s.data(), s.size())); }
std::string hexOf(const std::vector<uint8_t>& b) { return toHex(sha256(b.data(), b.size())); }

struct Game {
    const char* file;
    Format format;
    uint32_t version;      // the fixture's format version
    const char* fileHash;  // sha256 of the fixture as committed in the game
};

// Each game's container parameters, as their save.cpp had them.
const Format kAtman{{'A', 'T', 'M', 'A', 'N', 'S', 'A', 'V'}, 1, 2, Checksum::Payload};
const Format kFamiliar{{'F', 'A', 'M', 'I', 'L', 'I', 'A', 'R'}, 1, 3, Checksum::HeaderAndPayload};
const Format kKindling{{'K', 'I', 'N', 'D', 'L', 'I', 'N', 'G'}, 1, 1, Checksum::Payload};
const Format kSisyphus{{'S', 'I', 'S', 'Y', 'P', 'H', 'U', 'S'}, 1, 7, Checksum::Payload};

const Game kGames[] = {
    {"atman-v1-three-pots.save", kAtman, 1, "afd4e14f75122a145c050cdcba5994aba724097c0b3b8aa1795dadcd7657b5af"},
    {"atman-v2-after-the-fourth.save", kAtman, 2, "c0e9efed84a2dd0a756f76fbefa264f8580b156acd71d6ec73a2f6a1f913fd55"},
    {"familiar-v3-witchcraft.save", kFamiliar, 3, "c4dbe9378367637085a526a8e29123254622e82ed78556fae2bc9d0eb6771fdc"},
    {"kindling-v1-repair.save", kKindling, 1, "7a0f8ea2ac9fc92a3e497f5f6e9f9e9c0db3f1e1167c70c0e8a98d8f3cce3dbf"},
    {"sisyphus-v7-after-summit.save", kSisyphus, 7, "456780d5e01ec5713da578d3463953a5722075a3e4188ec6ead8ec8e9d838e30"},
};

// A small format for the slot tests: the payload is one u32.
const Format kToy{{'T', 'O', 'Y', 'S', 'A', 'V', 'E', '!'}, 1, 2, Checksum::HeaderAndPayload};

std::vector<uint8_t> toySave(uint32_t n) {
    Writer w;
    w.value(n);
    return seal(kToy, w.out);
}

// The toy game's decoder: the container, then its one field.
bool toyDecode(const std::vector<uint8_t>& bytes, uint32_t& out, std::string* why) {
    const Opened o = open(kToy, bytes);
    if (!o.ok()) {
        if (why) *why = "refused (" + std::to_string(static_cast<int>(o.status)) + ")";
        return false;
    }
    Reader r(o.payload, o.size);
    uint32_t n = 0;
    r.value(n);
    if (!r.done()) {
        if (why) *why = "does not parse";
        return false;
    }
    out = n;
    return true;
}

Accepts toyAccepts() {
    return [](const std::vector<uint8_t>& b, std::string* why) {
        uint32_t n = 0;
        return toyDecode(b, n, why);
    };
}

std::string freshDir(const std::string& name) {
    const fs::path p = fs::path("blobsave-test-out") / name;
    std::error_code ec;
    fs::remove_all(p, ec);
    return p.string();
}

void writeBytes(const std::string& path, const std::vector<uint8_t>& b) {
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    f.write(reinterpret_cast<const char*>(b.data()), static_cast<std::streamsize>(b.size()));
}

std::vector<uint8_t> bytesAt(const std::string& path) {
    std::vector<uint8_t> b;
    readFile(path, b);
    return b;
}

}  // namespace

// ---------------------------------------------------------------- SHA-256

TEST(blobsave_sha256_published_answers) {
    CHECK(hexOf(std::string()) == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    CHECK(hexOf(std::string("abc")) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    CHECK(hexOf(std::string("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq")) ==
          "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
    CHECK(hexOf(std::string(1000000, 'a')) == "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
    // Where padding spills into a second block (55/56) and a full block (64).
    CHECK(hexOf(std::string(55, 'a')) == "9f4390f8d30c2dd92ec9f095b65e2b9ae9b0a925a5258e241c9f1e910f734318");
    CHECK(hexOf(std::string(56, 'a')) == "b35439a4ac6f0948b6d6f9e3c6af0f5f590ce20f1bde7090ef7970686ec6738a");
    CHECK(hexOf(std::string(64, 'a')) == "ffe054fe7ae0cb6dc65c3af9b61d5209f439851db43d0ba5997337df154668eb");
}

TEST(blobsave_sha256_in_pieces_and_reuse) {
    const std::string msg(300, 'x');
    const std::string whole = hexOf(msg);
    for (size_t step : {size_t(1), size_t(7), size_t(63), size_t(64), size_t(65)}) {
        Sha256 h;
        for (size_t i = 0; i < msg.size(); i += step) h.update(msg.data() + i, std::min(step, msg.size() - i));
        CHECK(toHex(h.finish()) == whole);
        h.update("abc", 3);  // finish() left it ready for the next message
        CHECK(toHex(h.finish()) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    }
}

// ---------------------------------------------------------------- fields

enum class Small : uint8_t { A = 0, B = 200 };
enum class Signed : int32_t { Minus = -2 };

TEST(blobsave_field_encodings_are_fixed) {
    Writer w;
    w.value(true);
    w.value(false);
    w.value(1.5f);
    w.value(Small::B);
    w.value(Signed::Minus);
    w.value(static_cast<int16_t>(-2));
    w.value(static_cast<uint64_t>(0x0102030405060708ull));
    w.value('Z');
    const std::vector<uint8_t> expect = {
        1, 0,                                            // bools
        0x00, 0x00, 0xc0, 0x3f,                          // 1.5f
        200, 0, 0, 0,                                    // enum, 4 bytes
        0xfe, 0xff, 0xff, 0xff,                          // enum -2
        0xfe, 0xff,                                      // int16 -2
        8, 7, 6, 5, 4, 3, 2, 1,                          // u64
        'Z'};
    CHECK(w.out == expect);

    Reader r(w.out.data(), w.out.size());
    bool t = false, f = true;
    float x = 0;
    Small s = Small::A;
    Signed m{};
    int16_t i16 = 0;
    uint64_t u64 = 0;
    char c = 0;
    r.value(t);
    r.value(f);
    r.value(x);
    r.value(s);
    r.value(m);
    r.value(i16);
    r.value(u64);
    r.value(c);
    CHECK(r.done());
    CHECK(t && !f && x == 1.5f && s == Small::B && m == Signed::Minus && i16 == -2 &&
          u64 == 0x0102030405060708ull && c == 'Z');
}

TEST(blobsave_reader_refuses_overruns_and_bad_bools) {
    const uint8_t two[] = {2};
    Reader b(two, 1);
    bool v = false;
    b.value(v);
    CHECK(!b.ok);

    const uint8_t three[] = {1, 2, 3};
    Reader r(three, 3);
    uint32_t n = 7;
    r.value(n);
    CHECK(!r.ok);
    CHECK(n == 0);
    uint8_t small = 9;
    r.value(small);  // still refused after the first overrun
    CHECK(!r.ok && small == 0 && !r.done());

    Reader q(three, 3);
    uint8_t out[3] = {};
    CHECK(!q.bytes(out, 4));
    Reader q2(three, 3);
    CHECK(q2.bytes(out, 3) && out[2] == 3 && q2.done());
}

// ---------------------------------------------------------------- the games' files

TEST(blobsave_golden_fixtures_open_and_reseal_byte_identical) {
    for (const Game& g : kGames) {
        const std::vector<uint8_t> file = fixture(g.file);
        REQUIRE(!file.empty());
        CHECK(hexOf(file) == g.fileHash);
        const Opened o = open(g.format, file);
        CHECK(o.ok());
        CHECK(o.version == g.version);
        if (!o.ok()) continue;
        CHECK(o.size == file.size() - kHeaderSize - kDigestSize);
        const std::vector<uint8_t> again = seal(g.format, o.version, o.payload, o.size);
        CHECK(again == file);
        if (o.version == g.format.newest) CHECK(seal(g.format, std::vector<uint8_t>(o.payload, o.payload + o.size)) == file);
    }
}

TEST(blobsave_checksum_scope_matters) {
    for (const Game& g : kGames) {
        Format other = g.format;
        other.checksum = g.format.checksum == Checksum::Payload ? Checksum::HeaderAndPayload : Checksum::Payload;
        CHECK(open(other, fixture(g.file)).status == Status::Damaged);
    }
}

TEST(blobsave_every_truncation_and_extension_is_refused) {
    for (const Game& g : kGames) {
        const std::vector<uint8_t> file = fixture(g.file);
        for (size_t n = 0; n < file.size(); ++n) {
            const Opened o = open(g.format, file.data(), n);
            CHECK(o.status == (n < kHeaderSize + kDigestSize ? Status::NotThisFormat : Status::WrongLength));
        }
        std::vector<uint8_t> longer = file;
        longer.push_back(0);
        CHECK(open(g.format, longer).status == Status::WrongLength);
    }
}

TEST(blobsave_bit_flips_are_refused) {
    for (const Game& g : kGames) {
        const std::vector<uint8_t> file = fixture(g.file);
        // Every bit of a small file; a large one gets every header and digest
        // bit and an even spread through the payload.
        const size_t bits = file.size() * 8;
        const size_t stride = bits > 40000 ? 997 : 1;
        size_t flips = 0;
        std::vector<uint8_t> b = file;
        for (size_t bit = 0; bit < bits; ++bit) {
            const size_t byte = bit / 8;
            const bool edge = byte < kHeaderSize || byte >= file.size() - kDigestSize;
            if (!edge && bit % stride != 0) continue;
            b[byte] ^= static_cast<uint8_t>(1u << (bit % 8));
            const Opened o = open(g.format, b);
            ++flips;
            if (o.ok()) {
                // Only possible where the checksum does not cover the header:
                // a flipped version bit that lands on another version this
                // game reads. The game's decoder then refuses the payload,
                // which no longer parses (the games' tests check that).
                const bool versionBit = byte >= 8 && byte < 12;
                CHECK(g.format.checksum == Checksum::Payload && versionBit && o.version != g.version);
            }
            b[byte] = file[byte];
        }
        CHECK(flips >= (kHeaderSize + kDigestSize) * 8);
    }
}

TEST(blobsave_wrong_magic_is_another_format) {
    for (const Game& g : kGames)
        for (const Game& other : kGames)
            if (g.format.magic != other.format.magic) CHECK(open(g.format, fixture(other.file)).status == Status::NotThisFormat);
    std::vector<uint8_t> b = fixture(kGames[0].file);
    b[0] ^= 0x20;  // "aTMANSAV"
    CHECK(open(kAtman, b).status == Status::NotThisFormat);
}

TEST(blobsave_versions_outside_the_range_are_refused) {
    const std::vector<uint8_t> payload = {1, 2, 3};
    for (Checksum c : {Checksum::Payload, Checksum::HeaderAndPayload}) {
        Format f{{'V', 'E', 'R', 'S', 'I', 'O', 'N', 'S'}, 2, 4, c};
        for (uint32_t v : {0u, 1u, 5u, 0xffffffffu}) {
            const Opened o = open(f, seal(f, v, payload.data(), payload.size()));
            CHECK(o.status == Status::UnknownVersion);
            CHECK(o.version == v);
        }
        for (uint32_t v : {2u, 3u, 4u}) {
            const std::vector<uint8_t> b = seal(f, v, payload.data(), payload.size());
            const Opened o = open(f, b);
            CHECK(o.ok() && o.version == v && o.size == 3 && o.payload[2] == 3);
        }
        CHECK(open(f, seal(f, payload)).version == 4);  // seal writes the newest
    }
}

TEST(blobsave_refusal_order_matches_the_games) {
    // A newer version AND a broken checksum: the payload-checksum games said
    // "different version"; Familiar (header in the checksum) said "damaged".
    const std::vector<uint8_t> payload = {9, 9};
    for (Checksum c : {Checksum::Payload, Checksum::HeaderAndPayload}) {
        Format f{{'O', 'R', 'D', 'E', 'R', '-', '-', '-'}, 1, 1, c};
        std::vector<uint8_t> b = seal(f, 2, payload.data(), payload.size());
        b.back() ^= 1;
        CHECK(open(f, b).status == (c == Checksum::Payload ? Status::UnknownVersion : Status::Damaged));
        // A wrong length is found before the checksum is computed, in both.
        b.pop_back();
        f.newest = 2;
        CHECK(open(f, b).status == Status::WrongLength);
    }
}

TEST(blobsave_empty_payload_round_trips) {
    const std::vector<uint8_t> b = seal(kToy, {});
    const Opened o = open(kToy, b);
    CHECK(o.ok() && o.size == 0);
}

// ---------------------------------------------------------------- slots

TEST(blobsave_slot_round_trip_and_previous_kept) {
    const SlotFiles s = slotFiles(freshDir("round-trip"), "toy.save");
    CHECK(!hasSlot(s));
    uint32_t n = 0;
    LoadResult r = loadSlot(s, [&](const std::vector<uint8_t>& b, std::string* why) { return toyDecode(b, n, why); });
    CHECK(!r.ok && r.message == "No save to load.");

    std::string err;
    CHECK(writeSlot(s, toySave(1), toyAccepts(), {}, &err));
    CHECK(hasSlot(s) && !fs::exists(s.previous) && !fs::exists(s.temp));
    CHECK(writeSlot(s, toySave(2), toyAccepts(), {}, &err));
    CHECK(bytesAt(s.current) == toySave(2));
    CHECK(bytesAt(s.previous) == toySave(1));
    r = loadSlot(s, [&](const std::vector<uint8_t>& b, std::string* why) { return toyDecode(b, n, why); });
    CHECK(r.ok && !r.fromPrevious && n == 2 && r.message == "Loaded your save.");
}

TEST(blobsave_slot_falls_back_to_the_previous_save) {
    const SlotFiles s = slotFiles(freshDir("fallback"), "toy.save");
    std::string err;
    CHECK(writeSlot(s, toySave(1), toyAccepts(), {}, &err));
    CHECK(writeSlot(s, toySave(2), toyAccepts(), {}, &err));
    std::vector<uint8_t> bad = toySave(2);
    bad[kHeaderSize] ^= 0x40;
    writeBytes(s.current, bad);
    uint32_t n = 0;
    const LoadResult r =
        loadSlot(s, [&](const std::vector<uint8_t>& b, std::string* why) { return toyDecode(b, n, why); });
    CHECK(r.ok && r.fromPrevious && n == 1);
    CHECK(r.message == "Your latest save was refused (refused (4)). Loaded the one before it.");

    // Both damaged: nothing loads and the reason is the current save's.
    writeBytes(s.previous, bad);
    n = 0;
    const LoadResult none =
        loadSlot(s, [&](const std::vector<uint8_t>& b, std::string* why) { return toyDecode(b, n, why); });
    CHECK(!none.ok && n == 0);
    CHECK(none.message == "Your save was refused (refused (4)) and there is no good earlier save.");
}

TEST(blobsave_slot_damaged_current_never_replaces_a_good_previous) {
    for (bool keep : {false, true}) {
        const SlotFiles s = slotFiles(freshDir(keep ? "damaged-kept" : "damaged-discarded"), "toy.save");
        std::string err;
        CHECK(writeSlot(s, toySave(1), toyAccepts(), {}, &err));
        CHECK(writeSlot(s, toySave(2), toyAccepts(), {}, &err));
        std::vector<uint8_t> bad = toySave(2);
        bad.resize(bad.size() - 1);
        writeBytes(s.current, bad);
        WritePolicy p;
        p.keepDamaged = keep;
        CHECK(writeSlot(s, toySave(3), toyAccepts(), p, &err));
        CHECK(bytesAt(s.current) == toySave(3));
        CHECK(bytesAt(s.previous) == toySave(1));  // the good one, not the damaged one
        CHECK(fs::exists(s.damaged) == keep);
        if (keep) CHECK(bytesAt(s.damaged) == bad);
    }
}

TEST(blobsave_slot_crash_before_rename_keeps_the_old_save) {
    // A crash after the temporary file was (partly) written, before any
    // rename: the slot still loads the save it had, and the next write
    // replaces the stale temporary file.
    const SlotFiles s = slotFiles(freshDir("crash-tmp"), "toy.save");
    std::string err;
    CHECK(writeSlot(s, toySave(1), toyAccepts(), {}, &err));
    std::vector<uint8_t> half = toySave(2);
    half.resize(half.size() / 2);
    writeBytes(s.temp, half);
    uint32_t n = 0;
    LoadResult r = loadSlot(s, [&](const std::vector<uint8_t>& b, std::string* why) { return toyDecode(b, n, why); });
    CHECK(r.ok && !r.fromPrevious && n == 1);
    CHECK(writeSlot(s, toySave(3), toyAccepts(), {}, &err));
    CHECK(bytesAt(s.current) == toySave(3) && bytesAt(s.previous) == toySave(1) && !fs::exists(s.temp));
}

TEST(blobsave_slot_crash_between_the_renames_loads_the_previous_save) {
    // The current save was moved to .prev and the process died before the
    // temporary file was renamed into place: there is no current save.
    const SlotFiles s = slotFiles(freshDir("crash-between"), "toy.save");
    std::string err;
    CHECK(writeSlot(s, toySave(1), toyAccepts(), {}, &err));
    fs::rename(s.current, s.previous);
    writeBytes(s.temp, toySave(2));
    CHECK(hasSlot(s));
    uint32_t n = 0;
    LoadResult r = loadSlot(s, [&](const std::vector<uint8_t>& b, std::string* why) { return toyDecode(b, n, why); });
    CHECK(r.ok && r.fromPrevious && n == 1 && r.message == "Loaded your previous save.");
    CHECK(writeSlot(s, toySave(3), toyAccepts(), {}, &err));
    CHECK(bytesAt(s.current) == toySave(3) && bytesAt(s.previous) == toySave(1));
}

TEST(blobsave_slot_policies_refuse_bad_bytes) {
    const SlotFiles s = slotFiles(freshDir("policies"), "toy.save");
    std::string err;
    CHECK(writeSlot(s, toySave(1), toyAccepts(), {}, &err));
    std::vector<uint8_t> bad = toySave(2);
    bad.back() ^= 1;
    WritePolicy p;
    p.checkBeforeWrite = true;
    CHECK(!writeSlot(s, bad, toyAccepts(), p, &err));
    CHECK(err == "the save would not read back (refused (4))");
    CHECK(bytesAt(s.current) == toySave(1) && !fs::exists(s.temp));

    // Without the check, bytes the game refuses are written (as before);
    // the previous save stays good.
    CHECK(writeSlot(s, bad, toyAccepts(), {}, &err));
    CHECK(bytesAt(s.previous) == toySave(1));

    p.readBack = true;
    CHECK(writeSlot(s, toySave(5), toyAccepts(), p, &err));
    CHECK(bytesAt(s.current) == toySave(5));
}

TEST(blobsave_slot_write_reports_a_failure) {
    // The slot's directory is a file: nothing can be written into it.
    const std::string dir = freshDir("not-a-dir");
    fs::create_directories(fs::path(dir).parent_path());
    writeBytes(dir, {1});
    const SlotFiles s = slotFiles(dir, "toy.save");
    std::string err;
    CHECK(!writeSlot(s, toySave(1), toyAccepts(), {}, &err));
    CHECK(err.rfind("could not write ", 0) == 0);
    fs::remove(dir);
}

TEST(blobsave_sync_file_and_directory) {
    const std::string dir = freshDir("sync");
    fs::create_directories(dir);
    const std::string file = (fs::path(dir) / "some.save").string();
    writeBytes(file, toySave(1));
    CHECK(syncFile(file));
    CHECK(bytesAt(file) == toySave(1));  // flushing changes nothing
    CHECK(!syncFile(file + ".missing"));
    CHECK(syncDirectory(dir));
    CHECK(!syncDirectory((fs::path(dir) / "missing").string()));
}

TEST(blobsave_slot_syncs_the_new_save_before_the_rename_and_the_rename_after) {
    CHECK(WritePolicy{}.syncToDisk);  // on unless a game turns it off
    const SlotFiles s = slotFiles(freshDir("sync-order"), "toy.save");
    std::string err;
    CHECK(writeSlot(s, toySave(1), toyAccepts(), {}, &err));

    std::vector<std::string> events;
    detail::syncObserver = [&](const std::string& what, const std::string& path) {
        events.push_back(what);
        if (what == "file") {
            // The temporary file holds the new save and nothing was renamed yet.
            CHECK(path == s.temp);
            CHECK(bytesAt(s.temp) == toySave(2));
            CHECK(bytesAt(s.current) == toySave(1));
        } else {
            // Both renames are done: this makes them durable.
            CHECK(fs::equivalent(path, s.dir));
            CHECK(bytesAt(s.current) == toySave(2));
            CHECK(bytesAt(s.previous) == toySave(1));
            CHECK(!fs::exists(s.temp));
        }
    };
    CHECK(writeSlot(s, toySave(2), toyAccepts(), {}, &err));
    CHECK((events == std::vector<std::string>{"file", "dir"}));

    // With every other policy on, the order is the same.
    events.clear();
    WritePolicy strict;
    strict.checkBeforeWrite = strict.readBack = strict.keepDamaged = true;
    detail::syncObserver = [&](const std::string& what, const std::string&) { events.push_back(what); };
    CHECK(writeSlot(s, toySave(3), toyAccepts(), strict, &err));
    CHECK((events == std::vector<std::string>{"file", "dir"}));

    // Turned off: the same files, nothing flushed.
    events.clear();
    WritePolicy noSync;
    noSync.syncToDisk = false;
    CHECK(writeSlot(s, toySave(4), toyAccepts(), noSync, &err));
    CHECK(events.empty());
    CHECK(bytesAt(s.current) == toySave(4) && bytesAt(s.previous) == toySave(3) && !fs::exists(s.temp));
    detail::syncObserver = nullptr;
}

TEST(blobsave_default_slot_dir) {
#ifndef _WIN32
    const char* oldXdg = std::getenv("XDG_DATA_HOME");
    const char* oldHome = std::getenv("HOME");
    const std::string saved = oldXdg ? oldXdg : "", savedHome = oldHome ? oldHome : "";
    setenv("XDG_DATA_HOME", "/data", 1);
    CHECK(defaultSlotDir("Toy", "toy") == "/data/toy/default");
    setenv("XDG_DATA_HOME", "", 1);
    setenv("HOME", "/home/someone", 1);
    CHECK(defaultSlotDir("Toy", "toy") == "/home/someone/.local/share/toy/default");
    if (oldXdg) setenv("XDG_DATA_HOME", saved.c_str(), 1);
    else unsetenv("XDG_DATA_HOME");
    if (oldHome) setenv("HOME", savedHome.c_str(), 1);
#else
    const std::string d = defaultSlotDir("Toy", "toy");
    CHECK(d.size() > 12 && d.substr(d.size() - 12) == "\\Toy\\default");
#endif
}
