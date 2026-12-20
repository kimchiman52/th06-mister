// menu_render.cpp: the OSD core page and its Video page as the patched Main_MiSTer draws them, on the PC.
// Compiles the patched menu.cpp's own code (menu_extract.py: menu_extra's helpers and case MENU_GENERIC_MAIN2, as written)
// with stubs for the rest of Main; the core's lines are the Pinedra core's CONF_STR (its source pinedra.txt, read
// here from pinedra-confstr.txt: the lines that are not blank or #, as mkconfstr.py joins them); the core's options all at value 0, the
// daemon's mask bit 0 clear (a game that is not Pinedra Collection's, as our ports are).
// Usage: menu_render CONFSTR_TXT GAME (th06, th07 or nookery): the menu_extra lines as GAME's main program sets them.
// The expected lines are in menu_check.sh, written by hand from the conf string and sb's order (2026-12-13).
// Licence: GNU AGPL 3.0 (mister/agpl/LICENSE).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>
#include "menu.h"

enum { MENU_NONE1, MENU_COMMON1, MENU_MISC1, MENU_EXTRA1, MENU_GENERIC_MAIN1 = 98, MENU_GENERIC_MAIN2, MENU_GENERIC_MAIN3,
	MENU_SAVE_CHECK };
static const char *state_name(int m)
{
	switch (m) { case MENU_NONE1: return "closed"; case MENU_COMMON1: return "next page (System)"; case MENU_MISC1: return "previous page (Misc)";
	case MENU_EXTRA1: return "our page"; case MENU_GENERIC_MAIN1: return "drawn again"; case MENU_GENERIC_MAIN3: return "no change"; }
	return "?";
}
#define STD_EXIT "            exit"
#define STD_BACK "            back"
#define OSD_ARROW_LEFT 1
#define OSD_ARROW_RIGHT 2

static std::vector<std::string> conf;
static char lines[32][64];
static int inv[32];
static void MenuWrite(unsigned char n, const char *s = "", unsigned char invert = 0, unsigned char stipple = 0, int arrow = 0)
{
	(void)stipple; (void)arrow;
	snprintf(lines[n], 64, "%s", s);
	inv[n] = invert;
}
static int OsdGetSize() { return 16; }
static char osd_title[64];
static void OsdSetTitle(const char *t, int = 0) { snprintf(osd_title, 64, "%s", t); }
static const char *OsdCoreNameGet() { return "Pinedra"; }
static uint32_t spi_uio_cmd16(int, int) { return 0; }   // the OSD mask: bit 0 clear
static int UIO_GET_OSDMASK;
static void user_io_read_confstr() {}
static char *user_io_get_confstr(int i) { return i < (int)conf.size() ? (char *)conf[i].c_str() : nullptr; }
static const char *user_io_get_core_name(int = 0) { return "CORE"; }
static uint32_t user_io_hd_mask(const char *p) { return p[0] >= '0' && p[0] <= '9' ? p[0] - '0' : 0; }
static uint32_t user_io_status_get(const char *, int = 0) { return 0; }
static int substrcpy(char *d, const char *s, char idx)
{
	char p = 0; char *b = d;
	while (*s) { if (p == idx && *s != ',') *d++ = *s; if (*s == ',') { if (p == idx) break; p++; } s++; }
	*d = 0;
	return (int)(d - b);
}
struct sw_t { int dip_num; };
static sw_t *arcade_sw() { static sw_t s{}; return &s; }
static bool mra_pending_target(const char *) { return false; }
struct mgl_item { int index, type, submenu; };
struct mgl_struct { int done = 1, current = 0, state = 0; mgl_item item[1]; };
static mgl_struct mgl_s, *mgl = &mgl_s;
static int is_x86() { return 0; }
static int is_pcat286() { return 0; }
static int is_pcxt() { return 0; }
static int is_pce() { return 0; }
static int is_arcade() { return 0; }
static int pcecd_using_cd() { return 0; }
static const char *x86_get_image_name(int) { return nullptr; }
static const char *get_image_name(int) { return nullptr; }
static const char *pc88_slot_label(int, const char *s) { return s; }
static int FileLoadConfig(const char *, char *, int) { return 0; }
static const char *GetNameFromPath(const char *s) { return s; }
static const char *GetExt(const char *s) { return s; }
static int game_docs_manual_available() { return 0; }
static int cheats_available() { return 0; }
static int get_arc(const char *) { return 0; }
struct { char custom_aspect_ratio[2][16]; } cfg;

static uint32_t menusub, menusub_last, menusub_parent, menustate, parentstate;
static uint64_t menumask;
static int firstmenu, adjvisible, flat, page, dip_submenu, manual_submenu, helptext_idx;
static uint32_t hdmask;
static char title[32], s[256], helptext_custom[1024];
static char *p;
static const char *HELPTEXT_SPACER = " ";
static const char *helptexts[] = { "", "", "" };
enum { HELPTEXT_NONE, HELPTEXT_CUSTOM, HELPTEXT_MAIN };

#include "extra.inc"

static void draw()
{
	switch (menustate)
	{
#include "main2.inc"
	}
}

// the keys of one turn of the OSD's loop, as menu.cpp's HandleUI has them
static int saved_menustate, core_line_key;

static void keys(bool menu, bool back, bool select, bool minus, bool plus, bool left, bool right, bool recent)
{
	switch (menustate)
	{
#include "main3.inc"
	}
}

static const char *v_orient() { return "normal"; }
static const char *v_vsync() { return "off"; }
static const char *v_hitbox() { return "off"; }
static const char *v_language() { return "Japanese"; }
static const char *v_volume() { return "100%"; }
static const char *v_dpad() { return "control pad"; }
static std::string acted;
static int act(int row, int key)
{
	static const char *name[] = { "SELECT", "LEFT", "RIGHT", "OPEN", "BACK" };
	acted = std::to_string(row) + " " + name[key];
	return MENU_EXTRA_DRAW;
}

// one key (A, +, -, left or right) on the choice sub of the page drawn: what our line's act got, where the OSD went
static void press(const char *k, uint32_t sub)
{
	int pg = page;
	acted = "none";
	core_line_key = 0;
	menusub = sub;
	menustate = MENU_GENERIC_MAIN3;
	keys(false, false, !strcmp(k, "A"), !strcmp(k, "-"), !strcmp(k, "+"), !strcmp(k, "left"), !strcmp(k, "right"), false);
	printf("key %-5s on choice %u: act %s; %s%s%s\n", k, sub, acted.c_str(), core_line_key ? "the core's line" : state_name(menustate),
		page != pg ? ", page left" : "", page != pg ? (std::string(" to choice ") + std::to_string(menusub)).c_str() : "");
	page = pg;
}
static int rows(char (*)[64], int, uint32_t *) { return 0; }

static void show(const char *what)
{
	printf("== %s (%s)\n", what, osd_title);
	for (int i = 0; i < OsdGetSize(); i++) printf("|%s|%s\n", lines[i], inv[i] ? " <" : "");
}

int main(int argc, char **argv)
{
	FILE *f = fopen(argv[1], "r");
	char l[1024];
	std::string all;
	while (fgets(l, sizeof l, f))
	{
		l[strcspn(l, "\n")] = 0;
		if (!l[0] || l[0] == '#') continue;
		all += l;
	}
	size_t a = 0;
	for (size_t b; (b = all.find(';', a)) != std::string::npos; a = b + 1) conf.push_back(all.substr(a, b - a));
	conf.push_back(all.substr(a));
	std::string g = argv[2];
	int n = 0;
	if (g == "nookery")
	{
		menu_extra[n].label = "Volume"; menu_extra[n].value = v_volume; menu_extra[n].act = act; menu_extra[n++].place = MENU_PLACE_TOP;
		menu_extra[n].label = "D-pad"; menu_extra[n].value = v_dpad; menu_extra[n].act = act; menu_extra[n++].place = MENU_PLACE_TOP;
	}
	menu_extra[n].label = " Button check              \x16"; menu_extra[n].title = "Button Check"; menu_extra[n].rows = rows;
	menu_extra[n].act = act; menu_extra[n++].place = MENU_PLACE_TOP;
	if (g != "nookery")
	{
		menu_extra[n].label = "Orientation"; menu_extra[n].value = v_orient; menu_extra[n].act = act; menu_extra[n++].place = MENU_PLACE_TOP;
		if (g == "th06")
		{
			menu_extra[n].label = "Hitbox"; menu_extra[n].value = v_hitbox; menu_extra[n].act = act; menu_extra[n++].place = MENU_PLACE_TOP;
			menu_extra[n].label = "Language"; menu_extra[n].value = v_language; menu_extra[n].act = act; menu_extra[n++].place = MENU_PLACE_TOP;
		}
		menu_extra[n].label = "Vsync"; menu_extra[n].value = v_vsync; menu_extra[n].act = act; menu_extra[n].in = "Video";
		menu_extra[n++].after = "VSync follows";
	}
	menu_extra[n].label = " Restart"; menu_extra[n].act = act; menu_extra[n++].place = MENU_PLACE_BOTTOM;

	menustate = MENU_GENERIC_MAIN2;
	draw();
	show("core page");
	// the core page's choice on Video, as the drawn choices count it, and the core's own count of it (extra_core_sub)
	int video = -1;
	for (uint32_t c = 0; c < 16 && video < 0; c++) if (extra_at(c) < 0 && c < menusub_last) { /* first core choice */ video = c; }
	printf("core page: choices %u, first core choice %d -> core's own %u\n", menusub_last, video, extra_core_sub(video));
	// the Video page, as MENU_GENERIC_MAIN3 opens it (page 1, its title)
	page = 1;
	snprintf(title, sizeof title, "Video");
	menusub = 0;
	menustate = MENU_GENERIC_MAIN2;
	draw();
	show("Video page");
	for (uint32_t c = 0; c < menusub_last; c++)
		printf("video choice %u: %s\n", c, extra_at(c) >= 0 ? menu_extra[extra_at(c)].label : (std::string("core's ") + std::to_string(extra_core_sub(c))).c_str());
	// the keys on our settings: the first on the core page, then (th06 / th07) Vsync on the Video page; and on a core
	// line below it for comparison
	const char *k[] = { "A", "+", "-", "left", "right" };
	uint32_t ours = g == "nookery" ? 0 : 1, core = g == "nookery" ? 3 : g == "th06" ? 4 : 2;
	page = 0;
	menustate = MENU_GENERIC_MAIN2;
	draw();
	for (const char *x : k) press(x, ours);
	for (const char *x : k) press(x, core);
	page = 1;
	menusub_parent = core;
	menustate = MENU_GENERIC_MAIN2;
	draw();
	for (const char *x : k) press(x, g == "nookery" ? 4 : 5);
	return 0;
}
