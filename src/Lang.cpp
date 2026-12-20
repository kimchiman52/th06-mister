#include "Lang.hpp"

#include "AnmIdx.hpp"
#include "AnmManager.hpp"
#include "FileSystem.hpp"
#include "i18n.hpp"
#include "lang/LangPack.hpp"
#include "lang/MsgPatch.hpp"
#include "lang/TextLayout.hpp"

#include <SDL2/SDL.h>
#include <SDL2/SDL_ttf.h>
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <sys/stat.h>
#include <thread>


namespace Lang
{
namespace
{
const char *const kNames[COUNT] = {"japanese", "english", "korean", "chinese", "french", "spanish"};
const char *const kCodes[COUNT] = {"ja", "en", "ko", "zh-hans", "fr", "es"};

// The translated text's fonts: Noto Sans SemiCondensed for Latin script (narrower than the CJK font's half-width
// Latin, so long lines fit), Noto Sans Mono CJK JP for Korean and Chinese and for what the Latin font lacks.
const char *const kLatinFont = "NotoSans-SemiCondensed.ttf";

LangPack s_Packs[COUNT];
std::atomic<bool> s_Ready[COUNT];
std::atomic<int> s_Wanted{JA};
bool s_Fixed; // TH06_LANG given

// Our texture for translated text: 1024 x 1024, rows of 16 px. Rows 0-15 stand for text.anm's sprite rows (the game
// never shows two texts in one row at once), rows 16-31 for music01.anm's, 32-47 for music02.anm's (the music room's
// titles), 48-63 for any other file's.
constexpr i32 kTex = 263; // a texture slot no ANM file uses (ANM_FILE_* end at 46)
constexpr i32 kTexW = 1024, kTexH = 1024, kRows = kTexH / 16;
u8 *s_TexData;
AnmLoadedSprite s_Sprites[kRows];
const AnmLoadedSprite *s_Orig[kRows];
SDL_Surface *s_Buf; // the 2x drawing buffer, as the game's g_TextBufferSurface
TTF_Font *s_Latin, *s_Cjk;
bool s_FontsTried;
std::vector<int> s_Tabs; // thcrap keeps tab stops between lines
f32 s_LastWidth;

struct Geom
{
    i32 w;      // sprite width, screen px
    i32 wa, wb; // the room for the text inside the sprite
    i32 align;  // 0 left, 1 centre, 2 right
    f32 posX;   // < 0: the VM's own position
};
// Each kind's room, chosen so the text stays where the game shows it (same anchor side) and inside the playfield (32 to
// 416) or the screen: dialogue starts at 48 instead of 96 (the box is drawn 40 to 408 for it); the spell name keeps its
// right edge at 384 (the sprite's centre 256 + 128), the bomb name its left edge at 64 (centre 192 - 128).
const Geom kGeom[KIND_COUNT] = {
    /* DIALOGUE */ {352, 0, 352, 0, 48.0f},
    /* INTRO */ {384, 0, 320, 2, -1.0f},
    /* BOMB */ {440, 92, 440, 0, -1.0f},
    /* SPELL */ {440, 0, 348, 2, -1.0f},
    /* STAGE */ {256, 0, 256, 1, -1.0f},
    /* SONG */ {256, 0, 256, 2, -1.0f},
    /* ENDING */ {560, 0, 560, 0, 40.0f},
    /* MUSIC_TITLE */ {256, 0, 256, 0, -1.0f},
    /* MUSIC_COMMENT */ {560, 0, 560, 0, 40.0f},
    /* RESULT_SPELL */ {256, 0, 256, 0, -1.0f},
    /* RESULT_NAME */ {256, 0, 256, 1, -1.0f},
};

Id FromName(const char *s)
{
    for (int i = 0; i < COUNT; i++)
    {
        if (std::strncmp(s, kNames[i], std::strlen(kNames[i])) == 0 || std::strcmp(s, kCodes[i]) == 0)
        {
            return (Id)i;
        }
    }
    return JA;
}

// th06-mister.cfg's last active "language = NAME" line (the OSD writes it); -1 if none
int ReadCfg()
{
    FILE *f = std::fopen("th06-mister.cfg", "r");
    if (f == NULL)
    {
        return -1;
    }
    char line[256];
    int found = -1;
    while (std::fgets(line, sizeof(line), f) != NULL)
    {
        const char *c = line + std::strspn(line, " \t");
        if (std::strncmp(c, "language", 8) != 0)
        {
            continue;
        }
        c += 8;
        c += std::strspn(c, " \t");
        if (*c != '=')
        {
            continue;
        }
        c++;
        c += std::strspn(c, " \t");
        found = FromName(c);
    }
    std::fclose(f);
    return found;
}

void LoadPacks()
{
    const u64 t0 = SDL_GetTicks64();
    for (int i = 1; i < COUNT; i++)
    {
        char path[64];
        std::snprintf(path, sizeof(path), "lang/%s.txt", kCodes[i]);
        if (s_Packs[i].Load(path))
        {
            s_Ready[i].store(true, std::memory_order_release);
        }
        else
        {
            std::fprintf(stderr, "th06 lang: no %s\n", path);
        }
    }
    std::fprintf(stderr, "th06 lang: packs loaded in %u ms (a thread of their own)\n", (unsigned)(SDL_GetTicks64() - t0));
}

const char *Basename(const char *path)
{
    const char *b = path;
    for (const char *p = path; *p; p++)
    {
        if (*p == '/' || *p == '\\')
        {
            b = p + 1;
        }
    }
    return b;
}

bool IsOurs(const AnmLoadedSprite *s)
{
    return s >= &s_Sprites[0] && s < &s_Sprites[kRows];
}

// TTF_SetFontSize empties the font's glyph cache (SDL_ttf 2.22): set a size only when it changes, so a run of lines at
// one size renders from the cache
void SetSize(TTF_Font *font, int px)
{
    static TTF_Font *fonts[2];
    static int sizes[2];
    for (int i = 0; i < 2; i++)
    {
        if (fonts[i] == font || fonts[i] == NULL)
        {
            if (fonts[i] != font || sizes[i] != px)
            {
                TTF_SetFontSize(font, px);
            }
            fonts[i] = font;
            sizes[i] = px;
            return;
        }
    }
    TTF_SetFontSize(font, px);
}

void OpenFonts()
{
    if (s_FontsTried)
    {
        return;
    }
    s_FontsTried = true;
    s_Cjk = TTF_OpenFontIndex(TH_CJK_FONT_FILENAME, 30, TH_CJK_FONT_FACE);
    if (s_Cjk == NULL)
    {
        s_Cjk = TTF_OpenFont(TH_FALLBACK_FONT_FILENAME, 30);
    }
    s_Latin = TTF_OpenFont(kLatinFont, 30);
    if (s_Latin == NULL)
    {
        std::fprintf(stderr, "th06 lang: no %s, Latin text in the CJK font\n", kLatinFont);
    }
}

// The 2x drawing buffer: as wide as the longest line of any pack at 2x (922 px, a Spanish note line) and more
bool EnsureBuf()
{
    if (s_Buf == NULL)
    {
        s_Buf = SDL_CreateRGBSurfaceWithFormat(0, 2048, 64, 32, SDL_PIXELFORMAT_RGBA32);
        if (s_Buf != NULL)
        {
            SDL_SetSurfaceBlendMode(s_Buf, SDL_BLENDMODE_NONE);
        }
    }
    return s_Buf != NULL;
}

bool EnsureTexture()
{
    if (s_TexData != NULL)
    {
        return true;
    }
    s_TexData = (u8 *)std::calloc((size_t)kTexW * kTexH, 4);
    if (s_TexData == NULL || !EnsureBuf())
    {
        return false;
    }
    g_AnmManager->CreateEmptyTexture(kTex, kTexW, kTexH, TEX_FMT_A8R8G8B8);
    g_AnmManager->textures[kTex].textureData = s_TexData;
    g_AnmManager->SetCurrentTexture(g_AnmManager->textures[kTex].handle);
    g_GfxBackend->SetTextureImage(kTexW, kTexH, PIXEL_RGBA, PIXEL_UNSIGNED_BYTE, s_TexData);
    return true;
}

// The game's colour gradient over the drawn text (TextHelper::InvertAlpha: darker toward the bottom), for a buffer of
// [w] x [h] px standing for the game's 640 px wide one
void Gradient(i32 w, i32 h, i32 fontHeight)
{
    const i32 area = 512 * (fontHeight * 2 + 6);
    SDL_LockSurface(s_Buf);
    for (i32 y = 0; y < h; y++)
    {
        u8 *p = (u8 *)s_Buf->pixels + y * s_Buf->pitch;
        for (i32 x = 0; x < w; x++, p += 4)
        {
            const i32 i = y * 640 + x * 640 / std::max(w, 1);
            if (i >= area)
            {
                break;
            }
            if (p[3])
            {
                // the game's p - p * i / area / 2 (/ 4 for blue), with i / area as a 16-bit fraction
                const u32 f = (u32)(((u64)i << 16) / area);
                p[0] = p[0] - (u8)((p[0] * f) >> 17);
                p[1] = p[1] - (u8)((p[1] * f) >> 17);
                p[2] = p[2] - (u8)((p[2] * f) >> 18);
            }
        }
    }
    SDL_UnlockSurface(s_Buf);
}
// Draws [text] as [kind] into one 16 px row of [kTexW] RGBA pixels (the game's look: shadow, gradient, halved 2x
// drawing); returns the drawn width in screen px, -1 without fonts. [naturalW2]: the line's width before any narrowing,
// at 2x.
i32 RenderRow(Kind kind, Id lang, i32 fontHeight, ZunColor textColor, ZunColor shadowColor, const char *text, u8 *rowData,
              i32 *naturalW2)
{
    const Geom &g = kGeom[kind];
    if (!EnsureBuf())
    {
        return -1;
    }
    OpenFonts();
    const bool latin = lang == EN || lang == FR || lang == ES;
    TextLayout::FontSet fonts;
    fonts.main = latin && s_Latin != NULL ? s_Latin : s_Cjk;
    fonts.fallback = fonts.main == s_Cjk ? NULL : s_Cjk;
    if (fonts.main == NULL)
    {
        return -1;
    }

    SetSize(fonts.main, fontHeight * 2);
    if (fonts.fallback != NULL)
    {
        SetSize(fonts.fallback, fontHeight * 2);
    }
    // the text's baseline where MS Gothic's is (TextHelper::RenderTextToTexture)
    const i32 baselineShift = std::max(0, TTF_FontAscent(fonts.main) - (i32)(fontHeight * 2 * 0.86f + 0.5f));

    TextLayout::Line line;
    const i32 room = g.wb - g.wa;
    TextLayout::Lay(text, fonts, room * 2, s_Tabs, line);
    const i32 left = std::min(0, line.left);
    const i32 contentW2 = std::max(line.right - left + 3, 2); // + the shadow's 3 px
    const i32 bufW = std::min(contentW2 + 2, s_Buf->w);
    if (naturalW2 != NULL)
    {
        *naturalW2 = contentW2;
    }
    const i32 bufH = fontHeight * 2 + 6;

    // only what the last line drew is cleared
    static i32 dirtyW = 0;
    SDL_Rect clear{0, 0, std::max(dirtyW, bufW), s_Buf->h};
    SDL_FillRect(s_Buf, &clear, 0);
    dirtyW = bufW;
    // each run rendered once, in the text colour; its shadow is the same coverage in the shadow colour, copied whole
    // at (+3, +2) as the game's shadow blit (no blending); then the text over it where its alpha is not 0
    const SDL_Color tc{(u8)(textColor & 0xff), (u8)((textColor >> 8) & 0xff), (u8)((textColor >> 16) & 0xff), 0xff};
    const u8 sr = shadowColor & 0xff, sg = (shadowColor >> 8) & 0xff, sb = (shadowColor >> 16) & 0xff;
    std::vector<std::pair<SDL_Surface *, SDL_Point>> drawn;
    for (const TextLayout::Run &r : line.runs)
    {
        const int old = TTF_GetFontStyle(r.font);
        TTF_SetFontStyle(r.font, r.style);
        SDL_Surface *rs = TTF_RenderUTF8_Blended(r.font, r.text.c_str(), tc);
        TTF_SetFontStyle(r.font, old);
        SDL_Surface *t = rs != NULL ? SDL_ConvertSurfaceFormat(rs, SDL_PIXELFORMAT_RGBA32, 0) : NULL;
        SDL_FreeSurface(rs);
        if (t != NULL)
        {
            const i32 dy = r.font != fonts.main ? TTF_FontAscent(fonts.main) - TTF_FontAscent(r.font) : 0;
            drawn.push_back({t, SDL_Point{r.x - left, -baselineShift + dy}});
        }
    }
    SDL_LockSurface(s_Buf);
    for (int pass = shadowColor != COLOR_WHITE ? 0 : 1; pass < 2; pass++)
    {
        for (auto &[t, at] : drawn)
        {
            const i32 ox = at.x + (pass == 0 ? 3 : 0), oy = at.y + (pass == 0 ? 2 : 0);
            for (i32 y = std::max(0, -oy); y < t->h && oy + y < s_Buf->h; y++)
            {
                const u8 *src = (const u8 *)t->pixels + y * t->pitch;
                u8 *dst = (u8 *)s_Buf->pixels + (oy + y) * s_Buf->pitch;
                for (i32 x = std::max(0, -ox); x < t->w && ox + x < s_Buf->w; x++)
                {
                    const u8 *sp = src + x * 4;
                    u8 *dp = dst + (ox + x) * 4;
                    if (pass == 0)
                    {
                        dp[0] = sr;
                        dp[1] = sg;
                        dp[2] = sb;
                        dp[3] = sp[3];
                    }
                    else if (sp[3] != 0)
                    {
                        std::memcpy(dp, sp, 4);
                    }
                }
            }
        }
    }
    SDL_UnlockSurface(s_Buf);
    for (auto &d : drawn)
    {
        SDL_FreeSurface(d.first);
    }
    Gradient(bufW, bufH, fontHeight);

    // Into our texture's row: halved as the game halves its 2x drawing; a line wider than its room is narrowed to fit
    // (the fit rule's last step), never cut
    i32 dstW = (contentW2 + 1) / 2;
    i32 srcW = contentW2;
    if (dstW > room)
    {
        dstW = room;
    }
    const i32 dx = g.align == 0 ? g.wa : g.align == 1 ? g.wa + (room - dstW) / 2 : g.wb - dstW;
    std::memset(rowData, 0, (size_t)16 * kTexW * 4);
    SDL_Surface *rowSurf =
        SDL_CreateRGBSurfaceWithFormatFrom(rowData, kTexW, 16, 32, kTexW * 4, SDL_PIXELFORMAT_RGBA32);
    if (rowSurf != NULL)
    {
        SDL_Rect src{0, 0, std::max(srcW, 1), fontHeight * 2 - 2};
        SDL_Rect dst{dx, 0, std::max(dstW, 1), 16};
        SDL_SoftStretchLinear(s_Buf, &src, rowSurf, &dst);
        SDL_FreeSurface(rowSurf);
    }
    return dstW;
}
} // namespace

void Init()
{
    const char *e = std::getenv("TH06_LANG");
    if (e != NULL)
    {
        s_Fixed = true;
        s_Wanted = FromName(e);
    }
    else
    {
        const int c = ReadCfg();
        s_Wanted = c < 0 ? JA : c;
    }
    if (std::getenv("TH06_LANGTEST") == NULL) // the fit test loads them itself
    {
        std::thread(LoadPacks).detach();
    }
}

void Poll()
{
    (void)Current(); // opens the fonts once a translation is wanted
    static u32 calls;
    static struct timespec seen;
    static off_t seenSize = -1;
    struct stat st;
    if (s_Fixed || calls++ % 60 != 0 || stat("th06-mister.cfg", &st) != 0)
    {
        return;
    }
    if (st.st_mtim.tv_sec == seen.tv_sec && st.st_mtim.tv_nsec == seen.tv_nsec && st.st_size == seenSize)
    {
        return;
    }
    seen = st.st_mtim;
    seenSize = st.st_size;
    const int c = ReadCfg();
    if (c >= 0 && c != s_Wanted.load())
    {
        s_Wanted = c;
        std::fprintf(stderr, "th06 lang: %s (taken up at frame %u)\n", kNames[c], calls);
    }
}

Id Current()
{
    // the fonts are opened as soon as a translation is wanted and ready (at the start or at the switch, ~30 ms on the
    // board once), not at a draw in play
    static bool opened;
    if (!opened && s_Wanted.load() != JA && s_Ready[s_Wanted.load()].load(std::memory_order_acquire) && TTF_WasInit())
    {
        opened = true;
        OpenFonts();
    }
    const int w = s_Wanted.load();
    return w != JA && s_Ready[w].load(std::memory_order_acquire) ? (Id)w : JA;
}

const LangPack *Pack(Id lang)
{
    return lang != JA && lang < COUNT && s_Ready[lang].load(std::memory_order_acquire) ? &s_Packs[lang] : NULL;
}

const char *Name(Id lang)
{
    return lang < COUNT ? kNames[lang] : "?";
}

void RestoreSprite(AnmVm *vm)
{
    if (IsOurs(vm->sprite))
    {
        vm->sprite = s_Orig[vm->sprite - s_Sprites];
    }
}

f32 LastWidth()
{
    return s_LastWidth;
}

bool DrawText(AnmVm *vm, Kind kind, Id lang, ZunColor textColor, ZunColor shadowColor, const char *text)
{
    RestoreSprite(vm);
    if (lang == JA || Pack(lang) == NULL || vm->sprite == NULL || !EnsureTexture())
    {
        return false;
    }
    const Geom &g = kGeom[kind];
    // Test hook TH06_LANG_NOFIT=1: the translation drawn by the game's own code (its font, its 256 px sprites, its
    //   byte-count widths): the picture without this file's fit, for comparison and for the fit test's failing run
    static const bool noFit = std::getenv("TH06_LANG_NOFIT") != NULL;
    if (noFit)
    {
        if (g.align == 0)
        {
            g_AnmManager->DrawVmTextFmt(vm, textColor, shadowColor, "%s", text);
        }
        else if (g.align == 2)
        {
            g_AnmManager->DrawStringFormat(vm, textColor, shadowColor, "%s", text);
        }
        else
        {
            g_AnmManager->DrawStringFormat2(vm, textColor, shadowColor, "%s", text);
        }
        s_LastWidth = std::strlen(text) * 15 / 2.0f;
        return true;
    }
    // Test hook TH06_LANGTIME=1: each translated draw's time on the game thread, to stderr
    static const bool timeHook = std::getenv("TH06_LANGTIME") != NULL;
    const u64 t0 = timeHook ? SDL_GetPerformanceCounter() : 0;
    const AnmLoadedSprite *orig = vm->sprite;
    const i32 base = orig->sourceFileIndex == ANM_FILE_TEXT      ? 0
                     : orig->sourceFileIndex == ANM_FILE_MUSIC01 ? 16
                     : orig->sourceFileIndex == ANM_FILE_MUSIC02 ? 32
                                                                 : 48;
    const i32 row = base + ((i32)orig->startPixelInclusive.y / 16) % 16;
    u8 *rowData = s_TexData + (size_t)row * 16 * kTexW * 4;
    // the game's DrawTextToSprite passes the VM's font width as the text's height
    const i32 dstW = RenderRow(kind, lang, vm->fontWidth > 0 ? vm->fontWidth : 15, textColor, shadowColor, text, rowData,
                               NULL);
    if (dstW < 0)
    {
        return false;
    }
    g_AnmManager->SetCurrentTexture(g_AnmManager->textures[kTex].handle);
    g_GfxBackend->SetTextureSubImageRGBA(0, row * 16, kTexW, 16, rowData);

    AnmLoadedSprite &s = s_Sprites[row];
    s = *orig;
    s.sourceFileIndex = kTex;
    s.startPixelInclusive = ZunVec2(0.0f, (f32)(row * 16));
    s.endPixelInclusive = ZunVec2((f32)g.w, (f32)(row * 16 + 16));
    s.textureWidth = (f32)kTexW;
    s.textureHeight = (f32)kTexH;
    s.uvStart.x = (s.startPixelInclusive.x + 0.5f) / s.textureWidth;
    s.uvEnd.x = (s.endPixelInclusive.x - 0.5f) / s.textureWidth;
    s.uvStart.y = (s.startPixelInclusive.y + 0.5f) / s.textureHeight;
    s.uvEnd.y = (s.endPixelInclusive.y - 0.5f) / s.textureHeight;
    s.widthPx = (f32)g.w;
    s.heightPx = 16.0f;
    s_Orig[row] = orig;
    vm->sprite = &s;
    if (g.posX >= 0.0f)
    {
        vm->pos.x = g.posX;
    }
    vm->flags.isVisible = true;
    s_LastWidth = (f32)dstW;
    if (timeHook)
    {
        std::fprintf(stderr, "th06 lang: draw kind %d %.2f ms\n", kind,
                     (SDL_GetPerformanceCounter() - t0) * 1000.0 / SDL_GetPerformanceFrequency());
    }
    return true;
}

std::vector<std::string> WrapComment(Id lang, const std::vector<std::string> &lines, size_t maxLines)
{
    OpenFonts();
    const bool latin = lang == EN || lang == FR || lang == ES;
    TextLayout::FontSet fonts;
    fonts.main = latin && s_Latin != NULL ? s_Latin : s_Cjk;
    fonts.fallback = fonts.main == s_Cjk ? NULL : s_Cjk;
    if (fonts.main == NULL)
    {
        return lines;
    }
    SetSize(fonts.main, 30);
    if (fonts.fallback != NULL)
    {
        SetSize(fonts.fallback, 30);
    }
    const i32 room2 = (kGeom[KIND_MUSIC_COMMENT].wb - kGeom[KIND_MUSIC_COMMENT].wa) * 2 - 4;
    std::vector<std::string> out;
    bool broke = false;
    for (const std::string &l : lines)
    {
        if (l.empty() && broke)
        {
            broke = false; // a blank line after a broken one gives way
            continue;
        }
        broke = false;
        if (l == "@" || TextLayout::PlainWidth(l.c_str(), fonts, TTF_STYLE_NORMAL) <= room2)
        {
            out.push_back(l);
            continue;
        }
        // break at the last space that keeps the piece inside the room
        std::string rest = l;
        while (TextLayout::PlainWidth(rest.c_str(), fonts, TTF_STYLE_NORMAL) > room2)
        {
            size_t cut = std::string::npos;
            for (size_t sp = rest.find(' '); sp != std::string::npos; sp = rest.find(' ', sp + 1))
            {
                if (TextLayout::PlainWidth(rest.substr(0, sp).c_str(), fonts, TTF_STYLE_NORMAL) > room2)
                {
                    break;
                }
                cut = sp;
            }
            if (cut == std::string::npos || cut == 0)
            {
                break;
            }
            out.push_back(rest.substr(0, cut));
            rest = rest.substr(cut + 1);
        }
        out.push_back(rest);
        broke = true;
    }
    return out.size() <= maxLines ? out : lines;
}

u8 *PatchMsg(const char *path, u8 *data, Id lang)
{
    const LangPack *pack = Pack(lang);
    if (pack == NULL || data == NULL)
    {
        return data;
    }
    const std::string file = Basename(path);
    std::vector<uint8_t> out = MsgPatch::PatchMsg(
        data, g_LastFileSize, [&](int entry) { return pack->MsgHasEntry(file, entry); },
        [&](int entry, const char *key) { return pack->MsgBox(file, entry, key); });
    u8 *buf = (u8 *)std::malloc(out.size() + 1);
    if (buf == NULL)
    {
        return data;
    }
    std::memcpy(buf, out.data(), out.size());
    buf[out.size()] = 0;
    std::free(data);
    g_LastFileSize = (u32)out.size();
    return buf;
}

u8 *PatchEnd(const char *path, u8 *data, Id lang)
{
    const LangPack *pack = Pack(lang);
    if (pack == NULL || data == NULL)
    {
        return data;
    }
    const std::string file = Basename(path);
    std::vector<uint8_t> out =
        MsgPatch::PatchEnd(data, g_LastFileSize, [&](int line) { return pack->EndBlock(file, line); });
    u8 *buf = (u8 *)std::malloc(out.size() + 1);
    if (buf == NULL)
    {
        return data;
    }
    std::memcpy(buf, out.data(), out.size());
    buf[out.size()] = 0;
    std::free(data);
    g_LastFileSize = (u32)out.size();
    return buf;
}

bool RunFitTest()
{
    const char *dir = std::getenv("TH06_LANGTEST");
    if (dir == NULL)
    {
        return false;
    }
    // With TH06_LANG_NOFIT=1 the lines are measured as the game's own drawing has them (its CJK font, its 256 px
    // sprite): the run that must fail
    const bool noFit = std::getenv("TH06_LANG_NOFIT") != NULL;
    if (!TTF_WasInit())
    {
        TTF_Init();
    }
    std::string path = std::string(dir) + "/fit.txt";
    FILE *out = std::fopen(path.c_str(), "w");
    if (out == NULL)
    {
        return true;
    }
    std::vector<u8> row((size_t)kTexW * 16 * 4);
    i32 totalCut = 0;
    for (int lang = EN; lang < COUNT; lang++)
    {
        char packPath[64];
        std::snprintf(packPath, sizeof(packPath), "lang/%s.txt", kCodes[lang]);
        if (!s_Ready[lang].load() && s_Packs[lang].Load(packPath))
        {
            s_Ready[lang].store(true);
        }
        const LangPack &pack = s_Packs[lang];
        struct Count
        {
            i32 lines, narrowed, cut;
            f32 minScale;
        } counts[KIND_COUNT] = {};
        for (Count &c : counts)
        {
            c.minScale = 1.0f;
        }
        std::vector<LangPack::Item> items = pack.AllText();
        // the music room comments, by track, wrapped as the music room wraps them (8 lines)
        for (int track = 1; track < 64; track++)
        {
            const std::vector<std::string> *lines = pack.Comment(track);
            if (lines != NULL)
            {
                for (const std::string &l : WrapComment((Id)lang, *lines, 8))
                {
                    if (l != "@")
                    {
                        items.push_back({"comment-drawn", l});
                    }
                }
            }
        }
        for (const LangPack::Item &it : items)
        {
            std::vector<std::pair<Kind, std::string>> uses;
            const std::string &c = it.category;
            if (c == "dlg")
            {
                uses.push_back({KIND_DIALOGUE, it.text});
            }
            else if (c == "intro")
            {
                uses.push_back({KIND_INTRO, it.text});
            }
            else if (c == "end")
            {
                uses.push_back({KIND_ENDING, it.text});
            }
            else if (c == "spell")
            {
                uses.push_back({KIND_SPELL, it.text});
                uses.push_back({KIND_RESULT_SPELL, it.text});
            }
            else if (c == "stage")
            {
                uses.push_back({KIND_STAGE, it.text});
            }
            else if (c == "theme")
            {
                const char *fmt = pack.String("th06 BGM In-game format");
                char buf[512];
                std::snprintf(buf, sizeof(buf), fmt != NULL ? fmt : "%s", it.text.c_str());
                uses.push_back({KIND_SONG, buf});
                uses.push_back({KIND_MUSIC_TITLE, it.text});
            }
            else if (c == "comment-drawn")
            {
                uses.push_back({KIND_MUSIC_COMMENT, it.text});
            }
            else if (c.compare(0, 17, "string:th06 Bomb ") == 0)
            {
                uses.push_back({KIND_BOMB, it.text});
            }
            else if (c.compare(0, 18, "string:th06 Stats ") == 0)
            {
                uses.push_back({KIND_RESULT_NAME, it.text});
            }
            if (c == "theme")
            {
                const char *fmt = pack.String("Music Room Numbered Title");
                char buf[512];
                std::snprintf(buf, sizeof(buf), fmt != NULL ? fmt : "No.%2d  %s", 99, it.text.c_str());
                uses.push_back({KIND_MUSIC_COMMENT, buf});
            }
            for (auto &[kind, text] : uses)
            {
                const Geom &g = kGeom[kind];
                const i32 fontHeight = kind == KIND_SONG ? 16 : 15;
                Count &n = counts[kind];
                n.lines++;
                s_Tabs.clear();
                bool cut = false;
                f32 scale = 1.0f;
                if (noFit)
                {
                    // the game's drawing: the CJK font at the game's size, a 256 px sprite; what passes its right
                    // edge is lost
                    OpenFonts();
                    TextLayout::FontSet f;
                    f.main = s_Cjk;
                    f.fallback = NULL;
                    SetSize(s_Cjk, fontHeight * 2);
                    const i32 w = (TextLayout::PlainWidth(text.c_str(), f, TTF_STYLE_NORMAL) + 3 + 1) / 2;
                    cut = w > 256;
                }
                else
                {
                    i32 natural2 = 0;
                    std::fill(row.begin(), row.end(), 0);
                    const i32 dstW = RenderRow(kind, (Id)lang, fontHeight, 0xffffff, 0, text.c_str(), row.data(),
                                               &natural2);
                    // the lit columns: inside the kind's room, and as wide as the drawing should be (a line cut in the
                    // 2x buffer would come out narrower)
                    i32 lo = kTexW, hi = -1;
                    for (i32 y = 0; y < 16; y++)
                    {
                        for (i32 x = 0; x < kTexW; x++)
                        {
                            if (row[((size_t)y * kTexW + x) * 4 + 3] != 0)
                            {
                                lo = std::min(lo, x);
                                hi = std::max(hi, x);
                            }
                        }
                    }
                    scale = natural2 > 0 ? std::min(1.0f, (f32)dstW * 2.0f / natural2) : 1.0f;
                    const bool blank = hi < 0;
                    cut = dstW < 0 || natural2 > s_Buf->w || (!blank && (lo < g.wa || hi > g.wb));
                }
                if (scale < 0.999f)
                {
                    n.narrowed++;
                    n.minScale = std::min(n.minScale, scale);
                }
                if (cut)
                {
                    n.cut++;
                    totalCut++;
                    std::fprintf(out, "CUT %s kind %d: %s\n", kNames[lang], kind, text.c_str());
                }
            }
        }
        static const char *const kindNames[KIND_COUNT] = {"dialogue", "intro",         "bomb",         "spell",
                                                          "stage",    "song",          "ending",       "music title",
                                                          "music comment", "result spell", "result name"};
        for (int k = 0; k < KIND_COUNT; k++)
        {
            if (counts[k].lines != 0)
            {
                std::fprintf(out, "%-8s %-14s lines %4d  narrowed %3d (narrowest %3.0f%%)  cut %d\n", kNames[lang],
                             kindNames[k], counts[k].lines, counts[k].narrowed, counts[k].minScale * 100.0f,
                             counts[k].cut);
            }
        }
    }
    std::fprintf(out, "%s: %d lines cut off\n", totalCut == 0 ? "PASS" : "FAIL", totalCut);
    std::fclose(out);
    std::printf("th06 lang fit test: %s (%d cut), %s\n", totalCut == 0 ? "PASS" : "FAIL", totalCut, path.c_str());
    return true;
}
} // namespace Lang
