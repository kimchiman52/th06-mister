#pragma once
// TextLayout: thcrap's layout markup for translated text, laid out with SDL_ttf. Game-independent (th06 and th07).
//
// Markup (thcrap_tsa layout.cpp layout_tokenize / layout_parse_tabs / layout_parse_font, same rules):
//   <cmds$text$param...>  a command token; plain text outside it. cmds letters: l / c / r align [text] in the room up to
//   the tab end, t sets a tab stop, s hides [text], b bold, i italic (u underline is taken as nothing). The tab end is
//   [param]'s width from here; an empty [param] = the box's right edge; no [param] = the next stored tab stop (kept
//   between lines, as thcrap keeps them in Layout_Tabs), else the box's edge on the line's last token, else the text's
//   own width.
// Glyphs the main font lacks are drawn with the fallback font (SDL_ttf draws one font per call, so a line is cut into
// runs by font).
#include <SDL2/SDL_ttf.h>
#include <string>
#include <vector>

namespace TextLayout
{
struct FontSet
{
    TTF_Font *main = nullptr;
    TTF_Font *fallback = nullptr; // may be null
};

struct Run
{
    std::string text;
    TTF_Font *font;
    int style; // TTF_STYLE_*
    int x;     // pen position from the line's start, px at the fonts' current size
    int w;     // advance width
};

struct Line
{
    std::vector<Run> runs;
    TTF_Font *main = nullptr; // runs of other fonts are drawn on its baseline
    int left = 0;  // smallest run x (can be < 0 when a c / r token is wider than its room)
    int right = 0; // largest run x + w
};

// Lays out [s] (UTF-8 with markup) into [out]. [boxWidth]: the right edge for empty tab params. [tabs]: stored tab
// stops, read and written.
void Lay(const char *s, const FontSet &fonts, int boxWidth, std::vector<int> &tabs, Line &out);

// Width of plain [s] (no markup) with fallback runs, at the fonts' current size and the given style.
int PlainWidth(const char *s, const FontSet &fonts, int style);

// Draws [line] into [dst] (32-bit surface) with its pen origin at (x, y) (y: the main font's top): each run rendered with
// TTF_RenderUTF8_Blended in [color] and alpha-blended in. Returns false if a run could not be rendered.
bool Draw(const Line &line, SDL_Surface *dst, int x, int y, SDL_Color color);
} // namespace TextLayout
