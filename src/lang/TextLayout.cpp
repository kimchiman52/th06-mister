#include "TextLayout.hpp"

#include <algorithm>
#include <cstring>

namespace TextLayout
{
namespace
{
// One UTF-8 code point at [p] (advances [p]); malformed bytes come back as themselves.
Uint32 NextCodepoint(const char *&p)
{
    const unsigned char c = (unsigned char)*p++;
    int extra = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : c >= 0xc0 ? 1 : 0;
    Uint32 cp = extra == 3 ? c & 0x07 : extra == 2 ? c & 0x0f : extra == 1 ? c & 0x1f : c;
    while (extra-- > 0 && (*p & 0xc0) == 0x80)
    {
        cp = (cp << 6) | (*p++ & 0x3f);
    }
    return cp;
}

int SizeWith(TTF_Font *font, int style, const std::string &text)
{
    if (text.empty())
    {
        return 0;
    }
    const int old = TTF_GetFontStyle(font);
    if (old != style)
    {
        TTF_SetFontStyle(font, style);
    }
    int w = 0, h = 0;
    TTF_SizeUTF8(font, text.c_str(), &w, &h);
    if (old != style)
    {
        TTF_SetFontStyle(font, old);
    }
    return w;
}

// Cuts [s] into runs of one font each: the main font where it has the glyph, else the fallback (if it has it).
void SplitRuns(const std::string &s, const FontSet &fonts, int style, std::vector<Run> &out)
{
    const char *p = s.c_str();
    const char *end = p + s.size();
    while (p < end)
    {
        const char *start = p;
        const Uint32 cp = NextCodepoint(p);
        TTF_Font *f = fonts.main;
        if (fonts.fallback != nullptr && !TTF_GlyphIsProvided32(fonts.main, cp) &&
            TTF_GlyphIsProvided32(fonts.fallback, cp))
        {
            f = fonts.fallback;
        }
        if (!out.empty() && out.back().font == f && out.back().style == style && out.back().w < 0)
        {
            out.back().text.append(start, p - start);
        }
        else
        {
            out.push_back(Run{std::string(start, p - start), f, style, 0, -1});
        }
    }
}

int Width(const std::string &s, const FontSet &fonts, int style)
{
    std::vector<Run> runs;
    SplitRuns(s, fonts, style, runs);
    int w = 0;
    for (const Run &r : runs)
    {
        w += SizeWith(r.font, r.style, r.text);
    }
    return w;
}

struct Token
{
    bool command;
    std::vector<std::string> params; // command: cmds, text, params...; plain: the text
};

// thcrap layout_match: from '<', '$' at nesting 0 ends a parameter, the '>' that closes the '<' ends the token.
// Returns the parameters and the bytes taken in [len].
std::vector<std::string> Match(const char *str, size_t avail, size_t &len)
{
    std::vector<std::string> ret;
    if (avail == 0 || str[0] != '<')
    {
        len = 0;
        return ret;
    }
    size_t i = 1;
    const char *s = str + 1;
    int n = 0;
    for (const char *p = s; i < avail && n >= 0; i++, p++)
    {
        n += *p == '<';
        n -= *p == '>';
        if ((n == 0 && *p == '$') || (n == -1 && *p == '>'))
        {
            ret.emplace_back(s, p - s);
            s = p + 1;
        }
    }
    len = s - str;
    return ret;
}

std::vector<Token> Tokenize(const char *str)
{
    std::vector<Token> out;
    const size_t total = std::strlen(str);
    size_t i = 0;
    while (i < total)
    {
        const char *cur = str + i;
        size_t curLen = total - i;
        size_t matchLen = 0;
        std::vector<std::string> m = Match(cur, curLen, matchLen);
        if (m.size() > 1)
        {
            out.push_back(Token{true, m});
            curLen = matchLen;
        }
        else
        {
            const char *next = (const char *)std::memchr(cur + 1, '<', curLen - 1);
            if (next != nullptr)
            {
                curLen = next - cur;
            }
            out.push_back(Token{false, {std::string(cur, curLen)}});
        }
        i += curLen;
    }
    return out;
}
} // namespace

int PlainWidth(const char *s, const FontSet &fonts, int style)
{
    return Width(s, fonts, style);
}

void Lay(const char *s, const FontSet &fonts, int boxWidth, std::vector<int> &tabs, Line &out)
{
    out.runs.clear();
    out.main = fonts.main;
    out.left = 0;
    out.right = 0;
    const std::vector<Token> tokens = Tokenize(s);
    int curX = 0;
    size_t curTab = 0;
    bool first = true;
    for (size_t t = 0; t < tokens.size(); t++)
    {
        const Token &tok = tokens[t];
        int style = TTF_STYLE_NORMAL;
        const std::string *draw = &tok.params[tok.command ? 1 : 0];
        int curW;
        if (tok.command)
        {
            const std::string &cmd = tok.params[0];
            for (char c : cmd)
            {
                style |= c == 'b' ? TTF_STYLE_BOLD : c == 'i' ? TTF_STYLE_ITALIC : 0;
            }
            curW = Width(*draw, fonts, style);
            // layout_parse_tabs
            int tabEnd;
            if (tok.params.size() > 2)
            {
                tabEnd = tok.params[2].empty() ? boxWidth : curX + Width(tok.params[2], fonts, style);
            }
            else if (curTab < tabs.size())
            {
                tabEnd = tabs[curTab];
            }
            else if (!tabs.empty() && t == tokens.size() - 1)
            {
                tabEnd = boxWidth;
            }
            else
            {
                tabEnd = curX + curW;
            }
            int layoutCmds = (int)cmd.size();
            for (char c : cmd)
            {
                switch (c)
                {
                case 's':
                    tabEnd = curX;
                    draw = nullptr;
                    break;
                case 't':
                    tabEnd = curW;
                    for (size_t j = 2; j < tok.params.size(); j++)
                    {
                        tabEnd = std::max(Width(tok.params[j], fonts, style), tabEnd);
                    }
                    tabEnd += curX;
                    if (tabs.size() <= curTab)
                    {
                        tabs.resize(curTab + 1, 0);
                    }
                    tabs[curTab] = tabEnd;
                    break;
                case 'l':
                    break;
                case 'c':
                    curX += (tabEnd - curX) / 2 - curW / 2;
                    break;
                case 'r':
                    curX = tabEnd - curW;
                    break;
                default:
                    layoutCmds--;
                    break;
                }
            }
            if (layoutCmds > 0)
            {
                curTab++;
                curW = tabEnd - curX;
            }
        }
        else
        {
            curW = Width(*draw, fonts, style);
        }
        if (draw != nullptr && !draw->empty())
        {
            std::vector<Run> runs;
            SplitRuns(*draw, fonts, style, runs);
            int x = curX;
            for (Run &r : runs)
            {
                r.x = x;
                r.w = SizeWith(r.font, r.style, r.text);
                x += r.w;
                out.left = first ? r.x : std::min(out.left, r.x);
                out.right = first ? r.x + r.w : std::max(out.right, r.x + r.w);
                first = false;
                out.runs.push_back(std::move(r));
            }
        }
        curX += curW;
    }
}

bool Draw(const Line &line, SDL_Surface *dst, int x, int y, SDL_Color color)
{
    bool ok = true;
    for (const Run &r : line.runs)
    {
        const int old = TTF_GetFontStyle(r.font);
        if (old != r.style)
        {
            TTF_SetFontStyle(r.font, r.style);
        }
        SDL_Surface *s = TTF_RenderUTF8_Blended(r.font, r.text.c_str(), color);
        if (old != r.style)
        {
            TTF_SetFontStyle(r.font, old);
        }
        if (s == nullptr)
        {
            ok = false;
            continue;
        }
        SDL_SetSurfaceBlendMode(s, SDL_BLENDMODE_BLEND);
        const int dy = line.main != nullptr && r.font != line.main ? TTF_FontAscent(line.main) - TTF_FontAscent(r.font) : 0;
        SDL_Rect d{x + r.x, y + dy, s->w, s->h};
        SDL_BlitSurface(s, nullptr, dst, &d);
        SDL_FreeSurface(s);
    }
    return ok;
}
} // namespace TextLayout
