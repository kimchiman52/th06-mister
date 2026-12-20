#!/usr/bin/env python3
"""thpatch2pack.py: thpatch (thcrap) translation files -> our language pack, a plain text file the game reads.

    python3 -I thpatch2pack.py PATCHES_DIR GAME LANG OUT_FILE

PATCHES_DIR: a folder with thpatch's patch folders as served (lang_en/, lang_fr/, base_tsa/, ...: each with patch.js and
its files); GAME: th06 or th07; LANG: the pack's code (en, fr, ko, zh-hans, es, ...).

Game-agnostic: the same converter makes th06's and th07's packs (only the file names differ, taken from GAME).

What it does, as thcrap would at run time:
- Dependencies: the pack's patch.js "dependencies" are applied first, recursively (lang_fr -> lang_en; lang_en ->
  nmlgc/base_tsa, ...); later patches override earlier ones key by key (thcrap's json_object_merge: objects merge,
  anything else is replaced). Only folders present in PATCHES_DIR take part; a missing one is reported.
- Lax JSON (comments, trailing commas, BOM) is read here, so the game needs no JSON parser.
- Translator notes (text after U+0014, thcrap tlnote.hpp TLNOTE_INLINE) are left out and counted.

Pack format (UTF-8, one record per line; in text fields \\ \t \n are escaped as backslash-backslash, -t, -n):
    # comment
    S <id> TAB <text>                      a program string (stringdefs.js id)
    P <spell number> TAB <text>             spell card name (spells.js)
    T <track> TAB <text>                    music title (themes.js "<game>_<NN>")
    C <track> TAB <line> TAB <text>         music room comment line (musiccmt.js; "@" kept as is)
    G <stage> TAB <text>                    stage name (stages.js)
    B <file> TAB <entry> TAB <key> TAB <n>  dialogue box (msgN.dat.jdiff: entry, box key "time_idx"/"time_h1_idx"),
                                            followed by n lines "L TAB <text>" or "N" (a JSON null: no line)
    E <file> TAB <line> TAB <n>             ending block at that line of the .end file, followed by n "L TAB <text>"
    F <name>                                a replaced picture, in the folder <pack without .txt>/ beside the pack
    R <anm> TAB <i> TAB <x> TAB <y> TAB <w> TAB <h>   sprite i of that .anm as base_tsa lays it out for the replaced
                                            pictures (the game uses it with a replaced picture only)
"""
import struct
import json
import os
import re
import sys


def strip_lax(t):
    out = []
    i = 0
    n = len(t)
    ins = False
    while i < n:
        c = t[i]
        if ins:
            out.append(c)
            if c == '\\':
                out.append(t[i + 1])
                i += 2
                continue
            if c == '"':
                ins = False
            i += 1
            continue
        if c == '"':
            ins = True
            out.append(c)
            i += 1
            continue
        if t.startswith('//', i):
            j = t.find('\n', i)
            i = n if j < 0 else j
            continue
        if t.startswith('/*', i):
            j = t.find('*/', i)
            i = n if j < 0 else j + 2
            continue
        out.append(c)
        i += 1
    return re.sub(r',(\s*[}\]])', r'\1', ''.join(out))


def read_lax(path):
    with open(path, encoding='utf-8-sig') as f:
        return json.loads(strip_lax(f.read()), strict=False)


def merge(a, b):
    """thcrap json_object_merge: b over a; objects merge recursively, anything else replaced."""
    if isinstance(a, dict) and isinstance(b, dict):
        r = dict(a)
        for k, v in b.items():
            r[k] = merge(r[k], v) if k in r else v
        return r
    return b


def patch_chain(root, pid, seen=None, missing=None):
    """Patch folders in thcrap's stacking order: dependencies first (depth first, each once), the patch last."""
    if seen is None:
        seen = []
    # "repo/patch": the folder is named "patch", or "repo_patch" when the patch name alone is ambiguous
    #   (script_zh-hans/tsa is saved as script_zh-hans_tsa)
    name = pid.split('/')[-1]
    if not os.path.isdir(os.path.join(root, name)) and os.path.isdir(os.path.join(root, pid.replace('/', '_'))):
        name = pid.replace('/', '_')
    if name in seen:
        return seen
    folder = os.path.join(root, name)
    if not os.path.isdir(folder):
        if missing is not None:
            missing.append(pid)
        return seen
    pj = os.path.join(folder, 'patch.js')
    deps = read_lax(pj).get('dependencies', []) if os.path.exists(pj) else []
    for d in deps:
        patch_chain(root, d, seen, missing)
    seen.append(name)
    return seen


def esc(s):
    return s.replace('\\', '\\\\').replace('\t', '\\t').replace('\n', '\\n')


TLNOTE = '\u0014'


class Pack:
    def __init__(self, root, game, chain):
        self.root, self.game, self.chain = root, game, chain
        self.tlnotes = 0

    def game_file(self, name):
        """The merged JSON of <patch>/<game>/<name> over the chain (None if no patch has it)."""
        r = None
        for p in self.chain:
            f = os.path.join(self.root, p, self.game, name)
            if os.path.exists(f):
                d = read_lax(f)
                r = d if r is None else merge(r, d)
        return r

    def top_file(self, name):
        r = None
        for p in self.chain:
            f = os.path.join(self.root, p, name)
            if os.path.exists(f):
                d = read_lax(f)
                r = d if r is None else merge(r, d)
        return r

    def game_files(self, pattern):
        names = set()
        for p in self.chain:
            d = os.path.join(self.root, p, self.game)
            if os.path.isdir(d):
                names |= {n for n in os.listdir(d) if re.fullmatch(pattern, n)}
        return sorted(names)

    def text(self, s):
        if s is None:
            return None
        if TLNOTE in s:
            self.tlnotes += 1
            s = s[:s.index(TLNOTE)]
        return s


def numkey(k):
    return int(k) if re.fullmatch(r'-?\d+', k) else None


def png_core(data):
    """A PNG with only the chunks that make the picture (IHDR, PLTE, tRNS, IDAT, IEND): some of thpatch's carry a broken
    colour-profile chunk (a wrong checksum) that image readers refuse; profiles and text are not used by the game."""
    if data[:8] != b'\x89PNG\r\n\x1a\n':
        return data
    out, o = [data[:8]], 8
    while o + 8 <= len(data):
        n, t = struct.unpack('>I4s', data[o:o + 8])
        if t in (b'IHDR', b'PLTE', b'tRNS', b'IDAT', b'IEND'):
            out.append(data[o:o + 12 + n])
        o += 12 + n
    return b''.join(out)


def convert(root, game, lang, out):
    missing = []
    chain = patch_chain(root, 'lang_' + lang, missing=missing)
    if 'lang_' + lang not in chain:
        sys.exit('no folder lang_%s in %s' % (lang, root))
    pk = Pack(root, game, chain)
    rec = ['# %s language pack "%s", made by thpatch2pack.py from thpatch: %s' % (game, lang, ' < '.join(chain))]
    if missing:
        rec.append('# dependencies not found (nothing taken from them): %s' % ', '.join(missing))

    strings = pk.top_file('stringdefs.js') or {}
    for k in sorted(strings):
        if k.startswith(game + ' ') or k.startswith(game + '_') or k == 'Music Room Numbered Title':
            v = strings[k]
            if isinstance(v, str) and '_log_' not in k and '_error_' not in k:
                rec.append('S %s\t%s' % (esc(k), esc(pk.text(v))))

    spells = pk.game_file('spells.js') or {}
    for k in sorted(spells, key=lambda k: (numkey(k) is None, numkey(k) or 0, k)):
        if numkey(k) is not None and isinstance(spells[k], str):
            rec.append('P %d\t%s' % (numkey(k), esc(pk.text(spells[k]))))

    themes = pk.top_file('themes.js') or {}
    for k in sorted(themes):
        m = re.fullmatch(game + r'_(\d+)', k)
        if m and isinstance(themes[k], str):
            rec.append('T %d\t%s' % (int(m.group(1)), esc(pk.text(themes[k]))))

    cmt = pk.game_file('musiccmt.js') or {}
    for k in sorted(cmt, key=lambda k: numkey(k) or 0):
        if numkey(k) is not None and isinstance(cmt[k], list):
            for i, line in enumerate(cmt[k]):
                if isinstance(line, str):
                    rec.append('C %d\t%d\t%s' % (numkey(k), i, esc(pk.text(line))))

    stages = pk.game_file('stages.js') or {}
    for k in sorted(stages, key=lambda k: numkey(k) or 0):
        if numkey(k) is not None and isinstance(stages[k], str):
            rec.append('G %d\t%s' % (numkey(k), esc(pk.text(stages[k]))))

    for name in pk.game_files(r'msg\d+\.dat\.jdiff'):
        d = pk.game_file(name)
        file = name[:-len('.jdiff')]
        for ek in sorted(d, key=lambda k: numkey(k) or 0):
            if numkey(ek) is None or not isinstance(d[ek], dict):
                continue
            for bk, box in d[ek].items():
                lines = box.get('lines') if isinstance(box, dict) else box
                if not isinstance(lines, list):
                    continue
                rec.append('B %s\t%d\t%s\t%d' % (file, numkey(ek), esc(bk), len(lines)))
                for line in lines:
                    t = pk.text(line) if isinstance(line, str) else None
                    rec.append('N' if t is None else 'L\t' + esc(t))

    for name in pk.game_files(r'.*\.end\.jdiff'):
        d = pk.game_file(name)
        file = name[:-len('.jdiff')]
        for k in sorted(d, key=lambda k: (numkey(k) is None, numkey(k) or 0)):
            if numkey(k) is None or not isinstance(d[k], dict) or not isinstance(d[k].get('lines'), list):
                continue
            lines = [pk.text(x) for x in d[k]['lines'] if isinstance(x, str)]
            rec.append('E %s\t%d\t%d' % (file, numkey(k), len(lines)))
            rec.extend('L\t' + esc(x) for x in lines)

    # pictures: the language's replaced images (a later patch's file wins), copied beside the pack into <out without
    # .txt>/ (the game takes one only when its size is the texture's own; one it cannot read leaves the original);
    # thcrap's own picture titles (ti_*) have no original and are left out; "F <name>" records list them. The sprite rectangles of base_tsa's
    # replacement ANM files (the same files with some sprites made wider for the translated pictures): "R" records,
    # used by the game with a replaced picture only. text.anm / music01.anm / music02.anm are the game's text sprites,
    # which the translation draws itself: left out.
    imgdir = os.path.splitext(out)[0]
    imgs = {}
    for p in chain:
        d = os.path.join(root, p, game)
        if os.path.isdir(d):
            for n in os.listdir(d):
                if re.fullmatch(r'[0-9a-z_]+\.(png|jpg)', n) and not n.startswith('ti_'):
                    imgs[n] = os.path.join(d, n)
    if os.path.isdir(imgdir):
        for n in os.listdir(imgdir):
            os.remove(os.path.join(imgdir, n))
    os.makedirs(imgdir, exist_ok=True)
    for n, src in sorted(imgs.items()):
        with open(src, 'rb') as fi:
            data = fi.read()
        if n.endswith('.png'):
            data = png_core(data)
        with open(os.path.join(imgdir, n), 'wb') as fo:
            fo.write(data)
        rec.append('F %s' % n)
    tsa = os.path.join(root, 'base_tsa', game)
    if imgs and os.path.isdir(tsa):
        for n in sorted(os.listdir(tsa)):
            if not n.endswith('.anm') or n in ('text.anm', 'music01.anm', 'music02.anm'):
                continue
            d = open(os.path.join(tsa, n), 'rb').read()
            ns = struct.unpack_from('<i', d, 0)[0]
            for i, so in enumerate(struct.unpack_from('<%dI' % ns, d, 64)):
                x, y, w, h = struct.unpack_from('<ffff', d, so + 4)
                rec.append('R %s\t%d\t%g\t%g\t%g\t%g' % (n, i, x, y, w, h))

    rec.append('# translator notes left out: %d' % pk.tlnotes)
    with open(out, 'w', encoding='utf-8', newline='\n') as f:
        f.write('\n'.join(rec) + '\n')
    return pk.tlnotes, chain, missing


if __name__ == '__main__':
    if len(sys.argv) != 5:
        sys.exit(__doc__)
    notes, chain, missing = convert(*sys.argv[1:])
    print('%s %s: %s; tlnotes %d%s' % (sys.argv[2], sys.argv[3], ' < '.join(chain), notes,
                                       ('; missing ' + ', '.join(missing)) if missing else ''))
