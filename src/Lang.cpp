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
#include <condition_variable>
#include <cstring>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <thread>
#include <unistd.h>
#include <unordered_map>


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
bool s_Unanchored[kRows]; // the VM showing the row had its anchor-left flag taken off (byCentre)
f32 s_OrigScaleX[kRows];  // the VM's own matrix x scale (SetActiveSprite: the sprite's width / its texture's), which
                          // Draw2 sizes the sprite by
std::vector<int> s_Tabs; // thcrap keeps tab stops between lines
f32 s_LastWidth;

// What one thread draws with: SDL_ttf fonts and the 2x buffer are used by one thread each (the game thread's, and the
// draw-ahead thread's)
struct Renderer
{
    SDL_Surface *buf = NULL; // the 2x drawing buffer, as the game's g_TextBufferSurface
    TTF_Font *latin = NULL, *cjk = NULL;
    bool fontsTried = false;
    TTF_Font *sized[2] = {};
    int sizes[2] = {};
    i32 dirtyW = 0;
};
Renderer s_Main;
std::mutex s_FontOpen; // FreeType's library is shared: fonts are opened one at a time

struct Geom
{
    i32 w;      // sprite width, screen px
    i32 wa, wb; // the room for the text inside the sprite
    i32 align;  // 0 left, 1 centre, 2 right
    f32 posX;   // < 0: the VM's own position
    bool byCentre = false; // a sprite the game places by its left edge (anchor left) placed by its centre instead,
                           // so that a wider one grows to the left as well
};
// Each kind's room, chosen so the text stays where the game shows it (same anchor side) and inside the playfield (32 to
// 416) or the screen: dialogue starts at 48 instead of 96 (the box is drawn 40 to 408 for it); the spell name keeps its
// right edge at 384 (the sprite's centre 256 + 128), the bomb name its left edge at 64 (centre 192 - 128). The stage
// title stays centred on the playfield (its sprite is placed by its centre 224: now 36 to 412); the song line's sprite
// is placed by its left edge P (text.anm script 1 slides P to 127.5 in the playfield): placed by its centre at P
// instead and 512 wide, it keeps its right edge at P + 256 (screen 414) and its text may start at P - 124 (screen 36);
// the result screen's spell names (placed by their left edge, 108) may run to 395, before the counts (from about 400).
const Geom kGeom[KIND_COUNT] = {
    /* DIALOGUE */ {352, 0, 352, 0, 48.0f},
    /* INTRO */ {384, 0, 320, 2, -1.0f},
    /* BOMB */ {440, 92, 440, 0, -1.0f},
    /* SPELL */ {440, 0, 348, 2, -1.0f},
    /* STAGE */ {376, 0, 376, 1, -1.0f},
    /* SONG */ {512, 132, 512, 2, -1.0f, true},
    /* ENDING */ {560, 0, 560, 0, 40.0f},
    /* MUSIC_TITLE */ {256, 0, 256, 0, -1.0f},
    /* MUSIC_COMMENT */ {560, 0, 560, 0, 40.0f},
    /* RESULT_SPELL */ {288, 0, 287, 0, -1.0f},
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
void SetSize(Renderer &r, TTF_Font *font, int px)
{
    for (int i = 0; i < 2; i++)
    {
        if (r.sized[i] == font || r.sized[i] == NULL)
        {
            if (r.sized[i] != font || r.sizes[i] != px)
            {
                TTF_SetFontSize(font, px);
            }
            r.sized[i] = font;
            r.sizes[i] = px;
            return;
        }
    }
    TTF_SetFontSize(font, px);
}

void OpenFonts(Renderer &r)
{
    if (r.fontsTried)
    {
        return;
    }
    r.fontsTried = true;
    std::lock_guard<std::mutex> lock(s_FontOpen);
    r.cjk = TTF_OpenFontIndex(TH_CJK_FONT_FILENAME, 30, TH_CJK_FONT_FACE);
    if (r.cjk == NULL)
    {
        r.cjk = TTF_OpenFont(TH_FALLBACK_FONT_FILENAME, 30);
    }
    r.latin = TTF_OpenFont(kLatinFont, 30);
    if (r.latin == NULL && &r == &s_Main)
    {
        std::fprintf(stderr, "th06 lang: no %s, Latin text in the CJK font\n", kLatinFont);
    }
}

// The 2x drawing buffer: as wide as the longest line of any pack at 2x (922 px, a Spanish note line) and more
bool EnsureBuf(Renderer &r)
{
    if (r.buf == NULL)
    {
        r.buf = SDL_CreateRGBSurfaceWithFormat(0, 2048, 64, 32, SDL_PIXELFORMAT_RGBA32);
        if (r.buf != NULL)
        {
            SDL_SetSurfaceBlendMode(r.buf, SDL_BLENDMODE_NONE);
        }
    }
    return r.buf != NULL;
}

bool EnsureTexture()
{
    if (s_TexData != NULL)
    {
        return true;
    }
    s_TexData = (u8 *)std::calloc((size_t)kTexW * kTexH, 4);
    if (s_TexData == NULL || !EnsureBuf(s_Main))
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
void Gradient(SDL_Surface *buf, i32 w, i32 h, i32 fontHeight)
{
    const i32 area = 512 * (fontHeight * 2 + 6);
    SDL_LockSurface(buf);
    for (i32 y = 0; y < h; y++)
    {
        u8 *p = (u8 *)buf->pixels + y * buf->pitch;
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
    SDL_UnlockSurface(buf);
}
// Draws [text] as [kind] into one 16 px row of [kTexW] RGBA pixels (the game's look: shadow, gradient, halved 2x
// drawing); returns the drawn width in screen px, -1 without fonts. [naturalW2]: the line's width before any narrowing,
// at 2x.
i32 RenderRow(Renderer &r, Kind kind, Id lang, i32 fontHeight, ZunColor textColor, ZunColor shadowColor,
              const char *text, u8 *rowData, i32 *naturalW2, std::vector<int> &tabs)
{
    const Geom &g = kGeom[kind];
    if (!EnsureBuf(r))
    {
        return -1;
    }
    SDL_Surface *const buf = r.buf;
    OpenFonts(r);
    const bool latin = lang == EN || lang == FR || lang == ES;
    TextLayout::FontSet fonts;
    fonts.main = latin && r.latin != NULL ? r.latin : r.cjk;
    fonts.fallback = fonts.main == r.cjk ? NULL : r.cjk;
    if (fonts.main == NULL)
    {
        return -1;
    }

    SetSize(r, fonts.main, fontHeight * 2);
    if (fonts.fallback != NULL)
    {
        SetSize(r, fonts.fallback, fontHeight * 2);
    }
    // the text's baseline where MS Gothic's is (TextHelper::RenderTextToTexture)
    const i32 baselineShift = std::max(0, TTF_FontAscent(fonts.main) - (i32)(fontHeight * 2 * 0.86f + 0.5f));

    TextLayout::Line line;
    const i32 room = g.wb - g.wa;
    TextLayout::Lay(text, fonts, room * 2, tabs, line);
    const i32 left = std::min(0, line.left);
    const i32 contentW2 = std::max(line.right - left + 3, 2); // + the shadow's 3 px
    const i32 bufW = std::min(contentW2 + 2, buf->w);
    if (naturalW2 != NULL)
    {
        *naturalW2 = contentW2;
    }
    const i32 bufH = fontHeight * 2 + 6;

    // only what the last line drew is cleared
    SDL_Rect clear{0, 0, std::max(r.dirtyW, bufW), buf->h};
    SDL_FillRect(buf, &clear, 0);
    r.dirtyW = bufW;
    // each run rendered once, in the text colour; its shadow is the same coverage in the shadow colour, copied whole
    // at (+3, +2) as the game's shadow blit (no blending); then the text over it where its alpha is not 0
    const SDL_Color tc{(u8)(textColor & 0xff), (u8)((textColor >> 8) & 0xff), (u8)((textColor >> 16) & 0xff), 0xff};
    const u8 sr = shadowColor & 0xff, sg = (shadowColor >> 8) & 0xff, sb = (shadowColor >> 16) & 0xff;
    std::vector<std::pair<SDL_Surface *, SDL_Point>> drawn;
    for (const TextLayout::Run &run : line.runs)
    {
        const int old = TTF_GetFontStyle(run.font);
        TTF_SetFontStyle(run.font, run.style);
        SDL_Surface *rs = TTF_RenderUTF8_Blended(run.font, run.text.c_str(), tc);
        TTF_SetFontStyle(run.font, old);
        SDL_Surface *t = rs != NULL ? SDL_ConvertSurfaceFormat(rs, SDL_PIXELFORMAT_RGBA32, 0) : NULL;
        SDL_FreeSurface(rs);
        if (t != NULL)
        {
            const i32 dy = run.font != fonts.main ? TTF_FontAscent(fonts.main) - TTF_FontAscent(run.font) : 0;
            drawn.push_back({t, SDL_Point{run.x - left, -baselineShift + dy}});
        }
    }
    SDL_LockSurface(buf);
    for (int pass = shadowColor != COLOR_WHITE ? 0 : 1; pass < 2; pass++)
    {
        for (auto &[t, at] : drawn)
        {
            const i32 ox = at.x + (pass == 0 ? 3 : 0), oy = at.y + (pass == 0 ? 2 : 0);
            for (i32 y = std::max(0, -oy); y < t->h && oy + y < buf->h; y++)
            {
                const u8 *src = (const u8 *)t->pixels + y * t->pitch;
                u8 *dst = (u8 *)buf->pixels + (oy + y) * buf->pitch;
                for (i32 x = std::max(0, -ox); x < t->w && ox + x < buf->w; x++)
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
    SDL_UnlockSurface(buf);
    for (auto &d : drawn)
    {
        SDL_FreeSurface(d.first);
    }
    Gradient(buf, bufW, bufH, fontHeight);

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
        SDL_SoftStretchLinear(buf, &src, rowSurf, &dst);
        SDL_FreeSurface(rowSurf);
    }
    return dstW;
}

// ---- drawing ahead: a thread of its own (with its own fonts and buffer) draws the texts a stage will show before they
// are shown, so the game thread only copies the row in. Lines whose markup reads or sets the tab stops kept between lines
// are left to the game thread (those stops follow the game thread's order of draws).
struct Job
{
    Kind kind;
    Id lang;
    i32 fontHeight;
    ZunColor textColor, shadowColor;
    std::string text;
    i32 state = 0; // 0 waiting, 1 being drawn, 2 drawn, 3 failed or dropped
    i32 dstW = 0;
    std::vector<u8> pixels; // 16 rows of the kind's sprite width (kGeom w), RGBA
};
// never destroyed: the thread still waits on them when the game exits (glibc's condition variable destructor would wait
// for it)
std::mutex &s_AheadMutex = *new std::mutex;
std::condition_variable &s_AheadWork = *new std::condition_variable, &s_AheadDone = *new std::condition_variable;
std::deque<std::shared_ptr<Job>> &s_AheadQueue = *new std::deque<std::shared_ptr<Job>>;
std::unordered_map<std::string, std::shared_ptr<Job>> &s_AheadCache =
    *new std::unordered_map<std::string, std::shared_ptr<Job>>;
bool s_AheadThread;
int s_AheadLang = JA; // the language the base set (titles, songs, bombs, spells) was queued for
const bool s_NoAhead = std::getenv("TH06_NOAHEAD") != NULL;

std::string AheadKey(Kind kind, Id lang, i32 fontHeight, ZunColor textColor, ZunColor shadowColor, const char *text)
{
    char head[64];
    std::snprintf(head, sizeof(head), "%d/%d/%d/%x/%x/", kind, lang, fontHeight, (unsigned)textColor,
                  (unsigned)shadowColor);
    return std::string(head) + text;
}

void AheadThread()
{
    // below the game thread: it takes the second core's spare time
    setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), 10);
    Renderer r;
    std::vector<int> tabs;
    std::vector<u8> row((size_t)16 * kTexW * 4);
    std::unique_lock<std::mutex> lock(s_AheadMutex);
    for (;;)
    {
        while (s_AheadQueue.empty())
        {
            s_AheadWork.wait(lock);
        }
        std::shared_ptr<Job> j = s_AheadQueue.front();
        s_AheadQueue.pop_front();
        if (j->state != 0)
        {
            continue;
        }
        j->state = 1;
        lock.unlock();
        tabs.clear();
        const i32 dstW = RenderRow(r, j->kind, j->lang, j->fontHeight, j->textColor, j->shadowColor, j->text.c_str(),
                                   row.data(), NULL, tabs);
        const i32 w = kGeom[j->kind].w;
        std::vector<u8> px((size_t)16 * w * 4);
        for (i32 y = 0; y < 16; y++)
        {
            std::memcpy(&px[(size_t)y * w * 4], &row[(size_t)y * kTexW * 4], (size_t)w * 4);
        }
        lock.lock();
        j->pixels = std::move(px);
        j->dstW = dstW;
        j->state = dstW >= 0 ? 2 : 3;
        s_AheadDone.notify_all();
    }
}

// Whether [text]'s layout depends on the tab stops kept between lines or sets them: a markup token without its own
// tab end (<cmds$text> with no second $) reads them, a t command writes them (TextLayout::Lay)
bool UsesTabs(const char *text)
{
    for (const char *p = std::strchr(text, '<'); p != NULL; p = std::strchr(p + 1, '<'))
    {
        const char *end = std::strchr(p, '>');
        if (end == NULL)
        {
            return true;
        }
        const char *d1 = (const char *)std::memchr(p, '$', end - p);
        const char *d2 = d1 != NULL ? (const char *)std::memchr(d1 + 1, '$', end - d1 - 1) : NULL;
        if (d2 == NULL || std::memchr(p, 't', d1 - p) != NULL)
        {
            return true;
        }
    }
    return false;
}

// Queues one text (the caller holds s_AheadMutex)
void QueueLocked(Kind kind, Id lang, i32 fontHeight, ZunColor textColor, ZunColor shadowColor, const char *text)
{
    if (text == NULL || UsesTabs(text))
    {
        return;
    }
    const std::string key = AheadKey(kind, lang, fontHeight, textColor, shadowColor, text);
    if (s_AheadCache.count(key) != 0)
    {
        return;
    }
    auto j = std::make_shared<Job>();
    j->kind = kind;
    j->lang = lang;
    j->fontHeight = fontHeight;
    j->textColor = textColor;
    j->shadowColor = shadowColor;
    j->text = text;
    s_AheadCache[key] = j;
    s_AheadQueue.push_back(j);
    if (!s_AheadThread)
    {
        s_AheadThread = true;
        std::thread(AheadThread).detach();
    }
    s_AheadWork.notify_one();
}

// Drops the texts of [kind] (KIND_COUNT: every kind) that are not in language [keep] (COUNT: none kept)
void DropLocked(Kind kind, int keep)
{
    for (auto it = s_AheadCache.begin(); it != s_AheadCache.end();)
    {
        if ((kind == KIND_COUNT || it->second->kind == kind) && it->second->lang != keep && it->second->state != 1)
        {
            if (it->second->state == 0)
            {
                it->second->state = 3; // still queued: skipped
            }
            it = s_AheadCache.erase(it);
        }
        else
        {
            ++it;
        }
    }
}

// The base set of a language, queued when it becomes the language: every stage's title and song lines, the bomb names
// and every spell card name, in the colours and font sizes Gui draws them with (the stage start, ShowBombNamePortrait,
// ShowSpellcard)
void QueueBase(Id lang)
{
    const LangPack *pack = Pack(lang);
    std::lock_guard<std::mutex> lock(s_AheadMutex);
    DropLocked(KIND_COUNT, lang);
    if (pack == NULL || s_NoAhead)
    {
        return;
    }
    const ZunColor cyan = COLOR_RGB(COLOR_LIGHTCYAN), black = COLOR_RGB(COLOR_BLACK);
    const char *fmt = pack->String("th06 BGM In-game format");
    for (int stage = 1; stage <= 7; stage++)
    {
        QueueLocked(KIND_STAGE, lang, 15, cyan, black, pack->Stage(stage));
        for (int song = 0; song < 2; song++)
        {
            const char *title = pack->Theme(stage * 2 + song);
            if (title != NULL)
            {
                char line[512];
                std::snprintf(line, sizeof(line), fmt != NULL ? fmt : "\xe2\x99\xaa%s", title);
                QueueLocked(KIND_SONG, lang, 16, cyan, black, line);
            }
        }
    }
    for (const char *id : {"th06 Bomb Reimu A", "th06 Bomb Reimu B", "th06 Bomb Marisa A", "th06 Bomb Marisa B"})
    {
        QueueLocked(KIND_BOMB, lang, 15, 0xf0f0ff, 0x0, pack->String(id));
    }
    for (int n = 0; n < 64; n++)
    {
        QueueLocked(KIND_SPELL, lang, 15, 0xfff0f0, black, pack->Spell(n));
    }
}

// The drawing made ahead for exactly this draw, copied into [rowData] (a kTexW-wide row of 16 px): its width, or -1
i32 TakeAhead(Kind kind, Id lang, i32 fontHeight, ZunColor textColor, ZunColor shadowColor, const char *text,
              u8 *rowData)
{
    if (s_NoAhead)
    {
        return -1;
    }
    std::unique_lock<std::mutex> lock(s_AheadMutex);
    auto it = s_AheadCache.find(AheadKey(kind, lang, fontHeight, textColor, shadowColor, text));
    if (it == s_AheadCache.end())
    {
        return -1;
    }
    std::shared_ptr<Job> j = it->second;
    while (j->state == 1)
    {
        s_AheadDone.wait(lock);
    }
    if (j->state != 2)
    {
        return -1;
    }
    const i32 w = kGeom[kind].w;
    std::memset(rowData, 0, (size_t)16 * kTexW * 4);
    for (i32 y = 0; y < 16; y++)
    {
        std::memcpy(rowData + (size_t)y * kTexW * 4, &j->pixels[(size_t)y * w * 4], (size_t)w * 4);
    }
    return j->dstW;
}
} // namespace

void Ahead(Kind kind, Id lang, ZunColor textColor, ZunColor shadowColor, i32 fontHeight, const char *text)
{
    if (lang == JA || s_NoAhead || Pack(lang) == NULL || !TTF_WasInit())
    {
        return;
    }
    std::lock_guard<std::mutex> lock(s_AheadMutex);
    QueueLocked(kind, lang, fontHeight, textColor, shadowColor, text);
}

void ForgetAhead(Kind kind)
{
    std::lock_guard<std::mutex> lock(s_AheadMutex);
    DropLocked(kind, COUNT);
}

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
        OpenFonts(s_Main);
    }
    const int w = s_Wanted.load();
    const Id cur = w != JA && s_Ready[w].load(std::memory_order_acquire) ? (Id)w : JA;
    // a language that became the language: its stage titles, songs, bombs and spells drawn ahead
    if (cur != s_AheadLang && TTF_WasInit())
    {
        s_AheadLang = cur;
        QueueBase(cur);
    }
    return cur;
}

const LangPack *Pack(Id lang)
{
    return lang != JA && lang < COUNT && s_Ready[lang].load(std::memory_order_acquire) ? &s_Packs[lang] : NULL;
}

const char *ImageFor(const char *path, Id lang)
{
    const LangPack *pk = Pack(lang);
    const char *base = Basename(path);
    if (pk == NULL || !pk->HasImage(base))
    {
        return NULL;
    }
    static char buf[128];
    std::snprintf(buf, sizeof(buf), "lang/%s/%s", kCodes[lang], base);
    return buf;
}

bool ImageRect(const char *anmPath, int index, Id lang, f32 out[4])
{
    const LangPack *pk = Pack(lang);
    return pk != NULL && pk->ImageRect(Basename(anmPath), index, out);
}

const char *Name(Id lang)
{
    return lang < COUNT ? kNames[lang] : "?";
}

void RestoreSprite(AnmVm *vm)
{
    if (IsOurs(vm->sprite))
    {
        const i32 row = vm->sprite - s_Sprites;
        if (s_Unanchored[row])
        {
            vm->flags.anchor |= AnmVmAnchor_Left;
        }
        vm->matrix.m[0][0] = s_OrigScaleX[row];
        vm->sprite = s_Orig[row];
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
    const i32 fontHeight = vm->fontWidth > 0 ? vm->fontWidth : 15;
    i32 dstW = TakeAhead(kind, lang, fontHeight, textColor, shadowColor, text, rowData);
    const bool ahead = dstW >= 0;
    if (!ahead)
    {
        dstW = RenderRow(s_Main, kind, lang, fontHeight, textColor, shadowColor, text, rowData, NULL, s_Tabs);
    }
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
    // Draw2 sizes a sprite by the VM's matrix, set for the game's own sprite: as wide as ours now
    s_OrigScaleX[row] = vm->matrix.m[0][0];
    vm->matrix.m[0][0] *= (f32)g.w / std::max(orig->widthPx, 1.0f);
    s_Unanchored[row] = g.byCentre && (vm->flags.anchor & AnmVmAnchor_Left) != 0;
    if (s_Unanchored[row])
    {
        vm->flags.anchor &= ~AnmVmAnchor_Left;
    }
    vm->flags.isVisible = true;
    s_LastWidth = (f32)dstW;
    if (timeHook)
    {
        std::fprintf(stderr, "th06 lang: draw kind %d %.2f ms%s\n", kind,
                     (SDL_GetPerformanceCounter() - t0) * 1000.0 / SDL_GetPerformanceFrequency(),
                     ahead ? " (drawn ahead)" : "");
        if (!ahead)
        {
            std::fprintf(stderr, "th06 lang: not drawn ahead: kind %d font %d colours %x/%x \"%s\"\n", kind, fontHeight,
                         (unsigned)textColor, (unsigned)shadowColor, text);
        }
    }
    return true;
}

std::vector<std::string> WrapComment(Id lang, const std::vector<std::string> &lines, size_t maxLines)
{
    OpenFonts(s_Main);
    const bool latin = lang == EN || lang == FR || lang == ES;
    TextLayout::FontSet fonts;
    fonts.main = latin && s_Main.latin != NULL ? s_Main.latin : s_Main.cjk;
    fonts.fallback = fonts.main == s_Main.cjk ? NULL : s_Main.cjk;
    if (fonts.main == NULL)
    {
        return lines;
    }
    SetSize(s_Main, fonts.main, 30);
    if (fonts.fallback != NULL)
    {
        SetSize(s_Main, fonts.fallback, 30);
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
                    OpenFonts(s_Main);
                    TextLayout::FontSet f;
                    f.main = s_Main.cjk;
                    f.fallback = NULL;
                    SetSize(s_Main, s_Main.cjk, fontHeight * 2);
                    const i32 w = (TextLayout::PlainWidth(text.c_str(), f, TTF_STYLE_NORMAL) + 3 + 1) / 2;
                    cut = w > 256;
                }
                else
                {
                    i32 natural2 = 0;
                    std::fill(row.begin(), row.end(), 0);
                    const i32 dstW = RenderRow(s_Main, kind, (Id)lang, fontHeight, 0xffffff, 0, text.c_str(), row.data(),
                                               &natural2, s_Tabs);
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
                    cut = dstW < 0 || natural2 > s_Main.buf->w || (!blank && (lo < g.wa || hi > g.wb));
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
