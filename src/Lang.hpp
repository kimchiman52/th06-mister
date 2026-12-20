#pragma once
#include <string>
#include <vector>
// mister: the Language setting (MiSTer_TH06's OSD line "Language", th06-mister.cfg "language = ..."): the game's text in
// a thpatch translation. Japanese is the game as it always was: none of the code here changes anything then.
//
// The setting is taken up while the game runs, each kind of text at its next natural load point (see Poll):
//   spell / bomb / character names and the program's own strings at their next draw; dialogue at the next stage start
//   (Gui::LoadMsg); an ending when it starts; the music room when it opens.
// Text only ever changes how text is drawn: no game state, replay or score file byte depends on the language (spell
// names are translated when drawn, by spell number, never copied into the score record).
#include "AnmVm.hpp"
#include "ZunColor.hpp"
#include "inttypes.hpp"

class LangPack;

namespace Lang
{
enum Id
{
    JA = 0,
    EN,
    KO,
    ZH,
    FR,
    ES,
    COUNT
};

// Where a text is drawn: decides its room on screen, its alignment and its font size.
enum Kind
{
    KIND_DIALOGUE,      // text.anm 0x702/0x703, the dialogue box (made wider for a translation)
    KIND_INTRO,         // 0x704/0x705, boss name and title, right-aligned
    KIND_BOMB,          // 0x706, the player's bomb name, left-aligned
    KIND_SPELL,         // 0x707, the boss's spell card name, right-aligned
    KIND_STAGE,         // 0x700, the stage title, centred
    KIND_SONG,          // 0x701, the "♪ title" line, right-aligned
    KIND_ENDING,        // ending text, one line in one wide sprite
    KIND_MUSIC_TITLE,   // music room list (music01.anm)
    KIND_MUSIC_COMMENT, // music room comment lines, one line in one wide sprite
    KIND_RESULT_SPELL,  // result screen spell card list
    KIND_RESULT_NAME,   // result screen character names, centred
    KIND_COUNT
};

// At start: the first language (TH06_LANG, else th06-mister.cfg), and the packs loaded on a thread of their own.
void Init();
// Once a frame from the game's update: every 60th call th06-mister.cfg is looked at (file time and size) and read when
// it changed. TH06_LANG (a test hook) fixes the language and turns this off.
void Poll();
// The language now (Japanese while its pack is still loading or missing).
Id Current();
const LangPack *Pack(Id lang);
const char *Name(Id lang);

// Draws [text] (UTF-8, layout markup) into [vm] as [kind] in [lang]'s font. Returns false and does nothing (but put
// back the VM's own sprite) for Japanese: the caller then draws as the game always did.
bool DrawText(AnmVm *vm, Kind kind, Id lang, ZunColor textColor, ZunColor shadowColor, const char *text);
// Queues [text] to be drawn ahead as [kind] (a thread of its own; DrawText then only copies it in): a stage's dialogue
// and intro lines when its msg file loads. Titles, songs, bombs and spells are queued by the module itself when a
// language becomes the language. Test hook TH06_NOAHEAD=1: nothing is drawn ahead.
void Ahead(Kind kind, Id lang, ZunColor textColor, ZunColor shadowColor, i32 fontHeight, const char *text);
// Forgets the texts of [kind] drawn ahead (a new stage's msg file replaces the last one's lines).
void ForgetAhead(Kind kind);
// For the game's own text draws: a VM that showed a translation gets its own sprite back first.
void RestoreSprite(AnmVm *vm);

// Pictures: the language's replacement for the game's picture [path] ("lang/<code>/<name>", read from the card, not
// the DATs), or null (Japanese, or no replacement): taken when a screen loads its pictures. ImageRect: sprite [index]
// of the .anm [anmPath] as laid out for the replaced picture (x, y, w, h), false = the game's own.
const char *ImageFor(const char *path, Id lang);
bool ImageRect(const char *anmPath, int index, Id lang, f32 out[4]);
// The last translated draw's text width in screen px (spell / bomb bar length).
f32 LastWidth();

// Music room comment lines of a translation, made to fit: a line wider than the comment's room is broken at spaces into
// the next lines when the comment then still has at most [maxLines] lines (blank lines after a broken one give way);
// otherwise the lines as they are (each is narrowed to fit when drawn).
std::vector<std::string> WrapComment(Id lang, const std::vector<std::string> &lines, size_t maxLines);

// Dialogue / ending files: the translation of [lang] put in after loading (MsgPatch). Takes the game's buffer (from
// FileSystem::OpenPath, g_LastFileSize bytes) and returns it, or a new malloc'd buffer with the old one freed;
// g_LastFileSize is set to the new size.
u8 *PatchMsg(const char *path, u8 *data, Id lang);
u8 *PatchEnd(const char *path, u8 *data, Id lang);

// Test hook TH06_LANGTEST=DIR: draws every line of every pack as the game would, checks that nothing is cut off and
// writes a report to DIR; then the game ends. Returns true when it ran.
bool RunFitTest();
} // namespace Lang
