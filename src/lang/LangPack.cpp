#include "LangPack.hpp"

#include <cstdio>
#include <cstdlib>

namespace
{
std::string Unescape(const std::string &s)
{
    std::string r;
    r.reserve(s.size());
    for (size_t i = 0; i < s.size(); i++)
    {
        if (s[i] == '\\' && i + 1 < s.size())
        {
            i++;
            r += s[i] == 't' ? '\t' : s[i] == 'n' ? '\n' : s[i];
        }
        else
        {
            r += s[i];
        }
    }
    return r;
}

// Cuts [s] at tabs into at most [n] fields (the last takes the rest).
std::vector<std::string> Fields(const std::string &s, size_t n)
{
    std::vector<std::string> f;
    size_t start = 0;
    while (f.size() + 1 < n)
    {
        size_t t = s.find('\t', start);
        if (t == std::string::npos)
        {
            break;
        }
        f.push_back(s.substr(start, t - start));
        start = t + 1;
    }
    f.push_back(s.substr(start));
    return f;
}

std::string Key(const std::string &a, int b)
{
    return a + "\t" + std::to_string(b);
}
} // namespace

bool LangPack::Load(const char *path)
{
    FILE *f = std::fopen(path, "rb");
    if (f == nullptr)
    {
        return false;
    }
    std::string data;
    char buf[65536];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0)
    {
        data.append(buf, n);
    }
    std::fclose(f);

    std::vector<std::string> lines;
    size_t start = 0;
    while (start < data.size())
    {
        size_t nl = data.find('\n', start);
        if (nl == std::string::npos)
        {
            nl = data.size();
        }
        lines.push_back(data.substr(start, nl - start));
        start = nl + 1;
    }
    for (size_t i = 0; i < lines.size(); i++)
    {
        const std::string &l = lines[i];
        if (l.size() < 2 || l[1] != ' ')
        {
            continue;
        }
        const std::string rest = l.substr(2);
        switch (l[0])
        {
        case 'S': {
            auto f2 = Fields(rest, 2);
            if (f2.size() == 2)
            {
                strings[Unescape(f2[0])] = Unescape(f2[1]);
            }
            break;
        }
        case 'P':
        case 'T':
        case 'G': {
            auto f2 = Fields(rest, 2);
            if (f2.size() == 2)
            {
                auto &m = l[0] == 'P' ? spells : l[0] == 'T' ? themes : stages;
                m[std::atoi(f2[0].c_str())] = Unescape(f2[1]);
            }
            break;
        }
        case 'C': {
            auto f3 = Fields(rest, 3);
            if (f3.size() == 3)
            {
                auto &v = comments[std::atoi(f3[0].c_str())];
                const size_t at = (size_t)std::atoi(f3[1].c_str());
                if (v.size() <= at)
                {
                    v.resize(at + 1);
                }
                v[at] = Unescape(f3[2]);
            }
            break;
        }
        case 'B': {
            auto f4 = Fields(rest, 4);
            if (f4.size() == 4)
            {
                const int entry = std::atoi(f4[1].c_str());
                const size_t count = (size_t)std::atoi(f4[3].c_str());
                MsgPatch::Box box;
                for (size_t j = 0; j < count && i + 1 < lines.size(); j++)
                {
                    const std::string &bl = lines[++i];
                    if (bl.size() >= 2 && bl[0] == 'L' && bl[1] == '\t')
                    {
                        box.push_back({true, Unescape(bl.substr(2))});
                    }
                    else
                    {
                        box.push_back({false, std::string()});
                    }
                }
                boxes[Key(f4[0], entry) + "\t" + Unescape(f4[2])] = std::move(box);
                msgEntries[Key(f4[0], entry)] = true;
            }
            break;
        }
        case 'E': {
            auto f3 = Fields(rest, 3);
            if (f3.size() == 3)
            {
                const size_t count = (size_t)std::atoi(f3[2].c_str());
                std::vector<std::string> block;
                for (size_t j = 0; j < count && i + 1 < lines.size(); j++)
                {
                    const std::string &bl = lines[++i];
                    block.push_back(bl.size() >= 2 ? Unescape(bl.substr(2)) : std::string());
                }
                endBlocks[Key(f3[0], std::atoi(f3[1].c_str()))] = std::move(block);
            }
            break;
        }
        case 'F':
            images[rest] = true;
            break;
        case 'R': {
            auto f6 = Fields(rest, 6);
            if (f6.size() == 6)
            {
                rects[f6[0] + "\t" + f6[1]] = {(float)std::atof(f6[2].c_str()), (float)std::atof(f6[3].c_str()),
                                               (float)std::atof(f6[4].c_str()), (float)std::atof(f6[5].c_str())};
            }
            break;
        }
        default:
            break;
        }
    }
    return true;
}

bool LangPack::HasImage(const std::string &name) const
{
    return images.count(name) != 0;
}

bool LangPack::ImageRect(const std::string &anm, int index, float out[4]) const
{
    auto it = rects.find(anm + "\t" + std::to_string(index));
    if (it == rects.end())
    {
        return false;
    }
    for (int i = 0; i < 4; i++)
    {
        out[i] = it->second[i];
    }
    return true;
}

const char *LangPack::String(const std::string &id) const
{
    auto it = strings.find(id);
    return it == strings.end() ? nullptr : it->second.c_str();
}

const char *LangPack::Spell(int number) const
{
    auto it = spells.find(number);
    return it == spells.end() ? nullptr : it->second.c_str();
}

const char *LangPack::Theme(int track) const
{
    auto it = themes.find(track);
    return it == themes.end() ? nullptr : it->second.c_str();
}

const char *LangPack::Stage(int stage) const
{
    auto it = stages.find(stage);
    return it == stages.end() ? nullptr : it->second.c_str();
}

const std::vector<std::string> *LangPack::Comment(int track) const
{
    auto it = comments.find(track);
    return it == comments.end() ? nullptr : &it->second;
}

const MsgPatch::Box *LangPack::MsgBox(const std::string &file, int entry, const std::string &key) const
{
    auto it = boxes.find(Key(file, entry) + "\t" + key);
    return it == boxes.end() ? nullptr : &it->second;
}

bool LangPack::MsgHasEntry(const std::string &file, int entry) const
{
    return msgEntries.count(Key(file, entry)) != 0;
}

const std::vector<std::string> *LangPack::EndBlock(const std::string &file, int line) const
{
    auto it = endBlocks.find(Key(file, line));
    return it == endBlocks.end() ? nullptr : &it->second;
}

std::vector<LangPack::Item> LangPack::AllText() const
{
    std::vector<Item> r;
    for (auto &[k, box] : boxes)
    {
        const bool intro = k.find("_h1_") != std::string::npos;
        for (auto &l : box)
        {
            if (l.valid)
            {
                r.push_back({intro ? "intro" : "dlg", l.text});
            }
        }
    }
    for (auto &[k, b] : endBlocks)
    {
        for (auto &l : b)
        {
            r.push_back({"end", l});
        }
    }
    for (auto &[k, v] : spells)
    {
        r.push_back({"spell", v});
    }
    for (auto &[k, v] : stages)
    {
        r.push_back({"stage", v});
    }
    for (auto &[k, v] : themes)
    {
        r.push_back({"theme", v});
    }
    for (auto &[k, v] : comments)
    {
        for (auto &l : v)
        {
            r.push_back({"comment", l});
        }
    }
    for (auto &[k, v] : strings)
    {
        r.push_back({"string:" + k, v});
    }
    return r;
}
