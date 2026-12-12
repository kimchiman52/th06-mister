// Tate (see Tate.hpp): the region maps and the backend's helpers.
#include "Tate.hpp"
#include "Supervisor.hpp"
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace
{
// 0 off, 1 right (clockwise: the window's left edge is the portrait's top), 2 left
int g_Turn = -1;
Tate::Region g_Region = Tate::PLAYFIELD;

// portrait = (game - src) * k + dst, per region
struct Map
{
    f32 k, srcX, srcY, dstX, dstY;
};
const Map kMaps[3] = {
    {1.25f, 32.0f, 16.0f, 0.0f, 24.0f}, // PLAYFIELD: 384x448 -> 480x560 under the 24-line strip
    {1.0f, 0.0f, 0.0f, 0.0f, 0.0f},     // HUD: game coordinates are portrait coordinates
    {0.75f, 0.0f, 0.0f, 0.0f, 140.0f},  // FULL: 640x480 -> 480x360 in the middle of the 640 lines
};

// layout B's HUD: each sidebar row (label at x 432, value at x 496, 16 lines tall from y) moved to its place
struct Row
{
    f32 y, dstX, dstY;
};
const Row kRows[] = {
    {58.0f, 16.0f, 4.0f},     // 最高得点 hiscore
    {82.0f, 240.0f, 4.0f},    // 得点 score
    {122.0f, 16.0f, 592.0f},  // Player (life stars)
    {146.0f, 224.0f, 592.0f}, // Bomb (bomb stars)
    {186.0f, 16.0f, 614.0f},  // Power (bar / MAX)
    {206.0f, 224.0f, 614.0f}, // Graze
    {226.0f, 352.0f, 614.0f}, // 点 point items
};

// a game point (GL conventions: y up from the window's bottom) to the window (GL conventions)
void ToWindow(const Map &m, f32 gx, f32 gyUp, f32 *wx, f32 *wy)
{
    f32 px = (gx - m.srcX) * m.k + m.dstX;
    f32 py = (480.0f - gyUp - m.srcY) * m.k + m.dstY;
    if (g_Turn == 1)
        *wx = py, *wy = px;
    else
        *wx = 640.0f - py, *wy = 480.0f - px;
}

// a game rectangle (GL conventions) to the window rectangle it lands on
void MapRect(const Map &m, f32 x, f32 y, f32 w, f32 h, i32 out[4])
{
    f32 ax, ay, bx, by;
    ToWindow(m, x, y, &ax, &ay);
    ToWindow(m, x + w, y + h, &bx, &by);
    out[0] = (i32)std::lround(std::fmin(ax, bx));
    out[1] = (i32)std::lround(std::fmin(ay, by));
    out[2] = (i32)std::lround(std::fmax(ax, bx)) - out[0];
    out[3] = (i32)std::lround(std::fmax(ay, by)) - out[1];
}
} // namespace

bool Tate::On()
{
    if (g_Turn < 0)
    {
        const char *t = std::getenv("TH06_TATE");
        const char *r = std::getenv("TH06_RENDERER");
        g_Turn = t == NULL ? 0 : !std::strcmp(t, "right") ? 1 : !std::strcmp(t, "left") ? 2 : 0;
        // only the fixed-function backend maps viewports (the MiSTer's); the others draw the game as it was
        if (g_Turn != 0 && (r == NULL || std::strcmp(r, "ff") != 0))
            g_Turn = 0;
    }
    return g_Turn != 0;
}

void Tate::BeginFrame()
{
    if (!On())
        return;
    g_Region = (g_Supervisor.curState == SUPERVISOR_STATE_GAMEMANAGER ||
                g_Supervisor.curState == SUPERVISOR_STATE_GAMEMANAGER_REINIT)
                   ? PLAYFIELD
                   : FULL;
}

Tate::Region Tate::Get()
{
    return g_Region;
}

void Tate::Set(Region region)
{
    g_Region = region;
}

bool Tate::HudPos(f32 *x, f32 *y)
{
    if (!On())
        return true;
    for (const Row &r : kRows)
    {
        if (*x >= 416.0f && *y >= r.y - 4.0f && *y < r.y + 16.0f)
        {
            *x = r.dstX + (*x - 432.0f);
            *y = r.dstY + (*y - r.y);
            return true;
        }
    }
    return false;
}

void Tate::MapViewport(i32 x, i32 y, i32 w, i32 h, i32 out[4])
{
    MapRect(kMaps[g_Region], (f32)x, (f32)y, (f32)w, (f32)h, out);
}

void Tate::TurnProjection(const f32 in[16], f32 out[16])
{
    // element (row r, column c) at [c * 4 + r]; the clip-space x and y rows turned:
    // right: x' = -y, y' = x; left: x' = y, y' = -x
    std::memcpy(out, in, 16 * sizeof(f32));
    for (int c = 0; c < 4; c++)
    {
        f32 rx = in[c * 4 + 0], ry = in[c * 4 + 1];
        out[c * 4 + 0] = g_Turn == 1 ? -ry : ry;
        out[c * 4 + 1] = g_Turn == 1 ? rx : -rx;
    }
}

void Tate::ReadPixels(i32 x, i32 y, i32 w, i32 h, u8 *out, void (*read)(i32, i32, i32, i32, u8 *))
{
    // the game reads back only the playfield (the pause and retry menus' background), so the PLAYFIELD map
    const Map &m = kMaps[PLAYFIELD];
    i32 r[4];
    MapRect(m, (f32)x, (f32)y, (f32)w, (f32)h, r);
    if (r[0] < 0)
        r[2] += r[0], r[0] = 0;
    if (r[1] < 0)
        r[3] += r[1], r[1] = 0;
    if (r[0] + r[2] > 640)
        r[2] = 640 - r[0];
    if (r[1] + r[3] > 480)
        r[3] = 480 - r[1];
    if (r[2] <= 0 || r[3] <= 0)
    {
        std::memset(out, 0, (size_t)w * h * 4);
        return;
    }
    std::vector<u8> win((size_t)r[2] * r[3] * 4);
    read(r[0], r[1], r[2], r[3], win.data());
    // each pixel of the untilted rectangle from the window pixel its centre lands on
    for (i32 oy = 0; oy < h; oy++)
    {
        for (i32 ox = 0; ox < w; ox++)
        {
            f32 wx, wy;
            ToWindow(m, x + ox + 0.5f, y + oy + 0.5f, &wx, &wy);
            i32 sx = (i32)std::floor(wx) - r[0], sy = (i32)std::floor(wy) - r[1];
            sx = sx < 0 ? 0 : sx >= r[2] ? r[2] - 1 : sx;
            sy = sy < 0 ? 0 : sy >= r[3] ? r[3] - 1 : sy;
            std::memcpy(out + ((size_t)oy * w + ox) * 4, win.data() + ((size_t)sy * r[2] + sx) * 4, 4);
        }
    }
}

void Tate::FullFrameRect(i32 out[4])
{
    MapRect(kMaps[FULL], 0.0f, 0.0f, 640.0f, 480.0f, out);
}
