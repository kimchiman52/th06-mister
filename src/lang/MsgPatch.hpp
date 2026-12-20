#pragma once
// MsgPatch: translated dialogue and ending text put into the game's own files after loading, by the rules of thcrap
// (thcrap_tsa th06_msg.cpp patch_msg with the MSG_TH06 format, used by th06 and th07; patch_end_th06). Game-independent.
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace MsgPatch
{
// One line of a translated box; valid = false is thcrap's JSON null / a missing line (the original line is dropped).
struct Line
{
    bool valid;
    std::string text;
};
using Box = std::vector<Line>;

// Looks up the box of [entry] with key [key] ("time_index" or "time_h1_index"); null if the translation has none.
using BoxLookup = std::function<const Box *(int entry, const char *key)>;
// Whether the translation has anything for [entry] (thcrap: the jdiff has that entry's object).
using EntryLookup = std::function<bool(int entry)>;

// Patches a .msg file (u32 entry count, u32 entry offsets, then commands {u16 time; u8 type; u8 length; data}; text =
// type 3 {u16 side; u16 line; char text[]} or type 8, the boss title, keyed "h1"). Returns the new file.
std::vector<uint8_t> PatchMsg(const uint8_t *in, size_t size, const EntryLookup &hasEntry, const BoxLookup &box);

// Patches a th06 .end file (lines ending in "\0\n"; '@' lines are commands): a translated block replaces the text
// lines from line [n] (0-based, counting every line) to the next command. Returns the new file.
using EndLookup = std::function<const std::vector<std::string> *(int line)>;
std::vector<uint8_t> PatchEnd(const uint8_t *in, size_t size, const EndLookup &block);
} // namespace MsgPatch
