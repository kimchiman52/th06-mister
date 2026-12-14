# menu_extract.py MENU_CPP OUT_DIR: the patched menu.cpp's own code for the core page as menu_render.cpp compiles it:
# extra.inc (menu_extra and its helpers, as written) and main2.inc (case MENU_GENERIC_MAIN2's body, as written)
import sys
s = open(sys.argv[1]).read()
a = s.index('menu_extra_t menu_extra[MENU_EXTRA_MAX] = {};')
b = s.index('static uint32_t menu_timer = 0;', a)
open(sys.argv[2] + '/extra.inc', 'w').write(s[a:b].replace('static void MenuWrite(unsigned char n, const char *s, unsigned char invert, unsigned char stipple, int arrow);', ''))
a = s.index('\tcase MENU_GENERIC_MAIN2: {')
b = s.index('\tcase MENU_CORES2:', a)
open(sys.argv[2] + '/main2.inc', 'w').write(s[a:b])
# main3.inc: case MENU_GENERIC_MAIN3 as written, the core's own lines' handling (the block taken when A, +, - or an MGL
# step falls on a line that is not ours) put as "core_line_key = 1": the keys' way through our lines and the
# page switches is the real code
a = s.index('\tcase MENU_GENERIC_MAIN3:')
b = s.index('\tcase MENU_GENERIC_FILE_SELECTED:', a)
m = s[a:b]
k = m.index('else if (select || recent || minus || plus || !mgl->done)')
o = m.index('{', k)
depth, e = 0, o
while True:
    if m[e] == '{': depth += 1
    elif m[e] == '}':
        depth -= 1
        if depth == 0: break
    e += 1
open(sys.argv[2] + '/main3.inc', 'w').write(m[:o] + '{ core_line_key = 1; }' + m[e + 1:])
