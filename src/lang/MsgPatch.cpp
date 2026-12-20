#include "MsgPatch.hpp"

#include <cstdio>
#include <cstring>

namespace MsgPatch
{
namespace
{
// MSG_TH06: opcode 3 = hard line, opcode 8 = hard line keyed "h1" (the boss name / title)
const char *OpType(uint8_t op, bool &known)
{
    known = op == 3 || op == 8;
    return op == 8 ? "h1" : nullptr;
}

uint16_t Get16(const std::vector<uint8_t> &b, size_t at)
{
    return (uint16_t)(b[at] | (b[at + 1] << 8));
}

void Put16(std::vector<uint8_t> &b, size_t at, uint16_t v)
{
    b[at] = (uint8_t)v;
    b[at + 1] = (uint8_t)(v >> 8);
}

size_t FullLen(const std::vector<uint8_t> &b, size_t cmd)
{
    return 4 + b[cmd + 3];
}

struct State
{
    const EntryLookup &hasEntry;
    const BoxLookup &boxOf;
    std::vector<uint8_t> out;
    size_t cmdOut = 0;
    int entry = 0, time = 0, ind = 0;
    bool diffEntry = false;
    const Box *diffLines = nullptr;
    bool lastLineOpSet = false;
    const char *lastLineOpType = nullptr;
    size_t lastLineCmd = 0;
    size_t curLine = 0;

    // diff_line_cur: the current line if it is valid TSA text, cut to whole code points that fit the opcode (0xFF
    // bytes with the 4 parameter bytes and the terminating 0)
    bool LineCur(std::string &line) const
    {
        if (diffLines == nullptr || curLine >= diffLines->size() || !(*diffLines)[curLine].valid)
        {
            return false;
        }
        const std::string &s = (*diffLines)[curLine].text;
        if (!s.empty() && s[0] == '|')
        {
            const char *p2 = std::strchr(s.c_str() + 1, ',');
            if (p2 == nullptr || std::strchr(p2 + 1, ',') == nullptr)
            {
                return false;
            }
        }
        const size_t limit = 0xFF - 1 - 4;
        size_t len = 0;
        while (len < s.size())
        {
            size_t next = len + 1;
            while (next < s.size() && ((unsigned char)s[next] & 0xc0) == 0x80)
            {
                next++;
            }
            if (next > limit)
            {
                break;
            }
            len = next;
        }
        line.assign(s, 0, len);
        return true;
    }

    // REP_HARD_LINE on the command at [cmd]: line number = cur_line, text = [line]
    void ReplaceLine(size_t cmd, const std::string &line)
    {
        const size_t newLen = 4 + line.size() + 1;
        const size_t oldFull = FullLen(out, cmd);
        std::vector<uint8_t> data(out.begin() + cmd + 4, out.begin() + cmd + 8);
        out.erase(out.begin() + cmd + 4, out.begin() + cmd + oldFull);
        data.insert(data.end(), line.begin(), line.end());
        data.push_back(0);
        out.insert(out.begin() + cmd + 4, data.begin(), data.end());
        out[cmd + 3] = (uint8_t)newLen;
        Put16(out, cmd + 6, (uint16_t)curLine);
        lastLineCmd = cmd;
    }

    bool ReplaceNextDiffLine(const char *opType)
    {
        if (diffLines == nullptr)
        {
            char key[64];
            ind++;
            if (opType != nullptr)
            {
                std::snprintf(key, sizeof(key), "%d_%s_%d", time, opType, ind);
            }
            else
            {
                std::snprintf(key, sizeof(key), "%d_%d", time, ind);
            }
            diffLines = boxOf(entry, key);
        }
        if (diffLines != nullptr)
        {
            std::string line;
            const bool ret = LineCur(line);
            if (ret)
            {
                ReplaceLine(cmdOut, line);
                lastLineOpSet = true;
                lastLineOpType = opType;
            }
            curLine++;
            return ret;
        }
        return true;
    }

    // box_end: the box's lines beyond the original ones are added after the last replaced line
    void BoxEnd()
    {
        if (!lastLineOpSet)
        {
            return;
        }
        while (diffLines != nullptr && curLine < diffLines->size())
        {
            std::string line;
            if (LineCur(line))
            {
                const size_t at = lastLineCmd + FullLen(out, lastLineCmd);
                std::vector<uint8_t> cmd(out.begin() + lastLineCmd, out.begin() + lastLineCmd + 8);
                cmd.push_back(0); // a placeholder text, replaced next
                cmd[3] = 5;
                out.insert(out.begin() + at, cmd.begin(), cmd.end());
                ReplaceLine(at, line);
                cmdOut += FullLen(out, at);
            }
            curLine++;
        }
        curLine = 0;
        diffLines = nullptr;
    }

    // process_op for a hard line (the only text opcode th06 / th07 have). Returns whether the output advances.
    bool HardLine(const char *opType)
    {
        const uint16_t lineNum = Get16(out, cmdOut + 6);
        if (lineNum == 0)
        {
            BoxEnd();
            if (lastLineOpSet)
            {
                const char *last = lastLineOpType;
                if ((last == nullptr && last != opType) || (last != nullptr && opType == nullptr) ||
                    (last != nullptr && opType != nullptr && std::strcmp(last, opType) == 0))
                {
                    ind = -1;
                }
            }
        }
        curLine = lineNum;
        return ReplaceNextDiffLine(opType);
    }
};
} // namespace

std::vector<uint8_t> PatchMsg(const uint8_t *in, size_t size, const EntryLookup &hasEntry, const BoxLookup &box)
{
    if (size < 4)
    {
        return std::vector<uint8_t>(in, in + size);
    }
    uint32_t entryCount;
    std::memcpy(&entryCount, in, 4);
    const size_t headerSize = 4 + (size_t)entryCount * 4;
    if (headerSize > size)
    {
        return std::vector<uint8_t>(in, in + size);
    }
    State st{hasEntry, box};
    st.out.assign(in, in + headerSize);
    st.cmdOut = headerSize;
    std::vector<uint32_t> offsetsIn(entryCount);
    std::memcpy(offsetsIn.data(), in + 4, entryCount * 4);
    size_t posIn = headerSize;
    bool entryNew = true;
    while (posIn + 4 <= size)
    {
        const uint16_t time = (uint16_t)(in[posIn] | (in[posIn + 1] << 8));
        const uint8_t type = in[posIn + 2];
        const size_t full = 4 + in[posIn + 3];
        if (posIn + full > size)
        {
            break;
        }
        if (time == 0 && type == 0)
        {
            entryNew = true;
            st.out.resize(st.cmdOut);
            st.BoxEnd();
        }
        if (entryNew && type != 0)
        {
            for (uint32_t i = 0; i < entryCount; i++)
            {
                if (posIn == offsetsIn[i])
                {
                    st.entry = (int)i;
                    st.diffEntry = hasEntry((int)i);
                    const uint32_t o = (uint32_t)st.cmdOut;
                    std::memcpy(&st.out[4 + i * 4], &o, 4);
                    break;
                }
            }
            entryNew = false;
            st.time = -1;
        }
        if ((int)time != st.time)
        {
            st.time = time;
            st.ind = -1;
        }
        st.out.resize(st.cmdOut);
        st.out.insert(st.out.end(), in + posIn, in + posIn + full);
        bool known;
        const char *opType = OpType(type, known);
        bool advance = true;
        if (known && st.diffEntry)
        {
            advance = st.HardLine(opType);
        }
        posIn += full;
        if (advance)
        {
            st.cmdOut += FullLen(st.out, st.cmdOut);
        }
    }
    st.out.resize(st.cmdOut);
    // what follows the last whole command in the file (nothing in the game's files) is kept
    st.out.insert(st.out.end(), in + posIn, in + size);
    return st.out;
}

std::vector<uint8_t> PatchEnd(const uint8_t *in, size_t size, const EndLookup &block)
{
    std::vector<uint8_t> out;
    out.reserve(size * 2);
    size_t pos = 0;
    int lc = 0;
    auto isAt = [&](size_t p) { return p < size && in[p] == '@' && (p == 0 || (in[p - 1] & 0x80) == 0); };
    while (pos < size)
    {
        if (!isAt(pos))
        {
            const std::vector<std::string> *lines = block(lc);
            if (lines == nullptr)
            {
                // the original text lines up to the next command
                while (pos < size && !isAt(pos))
                {
                    size_t len = strnlen((const char *)in + pos, size - pos);
                    out.insert(out.end(), in + pos, in + pos + len);
                    out.push_back(0);
                    out.push_back('\n');
                    pos += len + 2;
                    lc++;
                }
                continue;
            }
            for (const std::string &l : *lines)
            {
                out.insert(out.end(), l.begin(), l.end());
                out.push_back(0);
                out.push_back('\n');
            }
            // skip the original block: to the next '@' not inside a 2-byte Shift-JIS character
            size_t next = pos;
            for (;;)
            {
                const void *at = std::memchr(in + next, '@', size - next);
                if (at == nullptr)
                {
                    next = size;
                    break;
                }
                next = (const uint8_t *)at - in;
                if (next == 0 || (in[next - 1] & 0x80) == 0)
                {
                    break;
                }
                next++;
            }
            for (; pos < next; pos++)
            {
                lc += in[pos] == '\n';
            }
        }
        else
        {
            const void *nl = std::memchr(in + pos, '\n', size - pos);
            const size_t end = nl != nullptr ? (const uint8_t *)nl - in + 1 : size;
            out.insert(out.end(), in + pos, in + end);
            pos = end;
            lc++;
        }
    }
    return out;
}
} // namespace MsgPatch
