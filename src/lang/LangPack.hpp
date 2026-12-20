#pragma once
// LangPack: one language's translated text, read from the pack file made by mister/lang/thpatch2pack.py (its header
// has the format). Game-independent: th06 and th07 packs have the same records.
#include "MsgPatch.hpp"

#include <map>
#include <string>
#include <vector>

class LangPack
{
  public:
    // Reads [path]; false if it cannot be read (the pack stays empty).
    bool Load(const char *path);

    // The text for a key, or null when the pack has none (the caller keeps the game's own text then).
    const char *String(const std::string &id) const;
    const char *Spell(int number) const;
    const char *Theme(int track) const;
    const char *Stage(int stage) const;
    // Music room comment lines of [track] ("@" = the numbered title), or null.
    const std::vector<std::string> *Comment(int track) const;
    const MsgPatch::Box *MsgBox(const std::string &file, int entry, const std::string &key) const;
    bool MsgHasEntry(const std::string &file, int entry) const;
    const std::vector<std::string> *EndBlock(const std::string &file, int line) const;

    // Every text line of the pack with its category (for the fit test): dlg, intro, end, spell, stage, theme, comment,
    // string.
    struct Item
    {
        std::string category;
        std::string text;
    };
    std::vector<Item> AllText() const;

    // A replaced picture of that name (the file's name, e.g. "front.png") in the pack's picture folder.
    bool HasImage(const std::string &name) const;
    // Sprite [index] of [anm] ("front.anm") as the replaced pictures lay it out: x, y, w, h; false = the game's own.
    bool ImageRect(const std::string &anm, int index, float out[4]) const;

  private:
    std::map<std::string, std::string> strings;
    std::map<int, std::string> spells, themes, stages;
    std::map<int, std::vector<std::string>> comments;
    std::map<std::string, MsgPatch::Box> boxes;    // "file\tentry\tkey"
    std::map<std::string, bool> msgEntries;        // "file\tentry"
    std::map<std::string, std::vector<std::string>> endBlocks; // "file\tline"
    std::map<std::string, bool> images;
    std::map<std::string, std::vector<float>> rects; // "anm\tindex": x y w h
};
