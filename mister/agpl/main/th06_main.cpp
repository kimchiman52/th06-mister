// MiSTer_TH06: Main_MiSTer's main program for th06's menu entry (the Pinedra core under the name the entry's shortcut
// gives it, "TH06"; MiSTer.ini's section for that name says main=<this program>). Main_MiSTer as it is, started the
// same way, starting the game itself at its start (launcher.sh --core, launcher_start), and things of its own, taken from the
// MBAACC port's MiSTer_MBAACC (port/mister/agpl/main/mbaacc_main.cpp):
//   the core page's lines: Button check first, Orientation, Hitbox and Language below it, then the core's own lines (Pinedra's:
//     its Video page, where "Vsync" follows the core's "VSync follows"), and "Restart" on the last line above exit,
//     which loads the core again as it was: the game starts anew;
//   the game's settings, changed in place on their lines as the core's options are (A and + step on, - back):
//     Orientation (normal, ccw or cw: turned left or right for a monitor on its side: the game's tate layout), Hitbox
//     (off or on: the player's hitbox shown while focus is held, as TH07 does), Language (Japanese, English, Korean,
//     Chinese, French or Spanish: the game's text) and Vsync (on or off), written to
//     th06-mister.cfg beside this program, which the start script (th06-mister.sh) reads as the game starts:
//     Orientation and Vsync apply at the next start (Restart); Hitbox and Language at once (the game looks at the file
//     about once a second while it runs; a text already on screen stays as it is);
//   the lines on a 15 kHz CRT: the Pinedra core's own OSD option "15 kHz lines" (its status bits [4:3]: 0 Auto,
//     1 Interlaced, 2 Progressive) is the setting. Changed on the core's Video page it is written into the file's
//     lines key (Interlaced 480i, Progressive 240p; Auto writes nothing), which the start script turns into PND_240P
//     at the next start; at this program's start the option is set from the file, so the core's item shows what the
//     game draws;
//   the frame rate from the core's own Video page: "Analog video" (bits [2:1]: 0 Auto, 1 31 kHz, 2 15 kHz; Auto is
//     15 kHz unless MiSTer.ini has forced_scandoubler) and "15 kHz refresh" (bit [5]: 60 Hz or 50 Hz) written into
//     the file's analog key (15k60, 15k50, 31k): the start script asks the analog output for 59.94 at 15k60
//     (PND_SCAN_HZ), 60 otherwise;
//   the CRT's fields pace the picture: at a 15 kHz output the core's "VSync follows" (bit [6]: 0 HDMI, 1 Analog
//     video; the SDK core's default is HDMI, and Pinedra's daemon applies the player's CRT settings only to Pinedra
//     Collection's own games) is set to Analog video, at the start and when the output becomes 15 kHz, so the core
//     takes each frame at the CRT's field, not at the HDMI output's 60.00 Hz blank (taken from MiSTer_TH07);
//   another core loaded (the OSD, the menu's own load, MiSTer_cmd): the game ends first, at once (th06_game.h
//     game_end), so the launcher takes it as the core gone and loads nothing over the new core;
//   the loop sleeps: input_poll waits up to kIdleMs for a key or a pad when nothing else is to be done, and an event
//     ends the wait at once;
//   the core's OSD settings kept: written to config/<core name>.CFG as they change (status_keep), which Main_MiSTer
//     does only at "Save settings";
//   the pad's buttons named by what they do in the game (kButtons), in "Define buttons" and the map shown at a pad;
//   a picture of the OSD for the board check: /tmp/th06-osd-dump.req made, the OSD's lines as last written are put
//     in /tmp/th06-osd.bin (the line count, then 256 bytes a line: osd.cpp's buffer) and the request removed.
// Its log: /tmp/MiSTer_TH06.log.
// Licence: GNU AGPL 3.0 (mister/agpl/LICENSE); Main_MiSTer is GPL 3.0.

#include <fcntl.h>
#include <sched.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "cfg.h"
#include "file_io.h"
#include "fpga_io.h"
#include "input.h"
#include "joymapping.h"
#include "menu.h"
#include "offload.h"
#include "osd.h"
#include "scheduler.h"
#include "user_io.h"
#include "video.h"

#include "th06_game.h"

const char *version = "$VER:" VDATE;

namespace {

constexpr int kIdleMs = 8;                      // as gibletto's MiSTer main programs poll
constexpr const char *kLog = "/tmp/MiSTer_TH06.log";
constexpr off_t kLogMax = 256 * 1024;
constexpr int kEndWaitMs = 1000;                // the game's end on SIGUSR2 is immediate; SIGKILL after this

// The Pinedra core's twelve buttons (A B X Y L R Select Start L2 R2 L3 R3) named by what the game does with them (its
// default controller mapping: A shot, B bomb, L focus, R skip, Start pause; the game's own Key Config page can move
// them). "-": a button the game does not use, which Main leaves out of "Define buttons".
const char *const kButtons = "Shot,Bomb,-,-,Focus,Skip,-,Pause,-,-,-,-";

FILE *g_log = stderr;
char g_dir[4096];
char g_cfg[4200], g_game[4200];

uint64_t now_ms()
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (uint64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

void mlog(const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	fprintf(g_log, "TH06 %llu: ", (unsigned long long)now_ms());
	vfprintf(g_log, fmt, ap);
	fprintf(g_log, "\n");
	va_end(ap);
}

// ---- the settings file ----------------------------------------------------------------------------------------

const char *g_lines_opt;                        // the core's "15 kHz lines" status bits ("[4:3]"), or null
uint32_t g_lines_set = ~0u;                     // the value we last gave them
const char *g_analog_opt, *g_refresh_opt;       // the core's "Analog video" ("[2:1]") and "15 kHz refresh" ("[5]")
const char *g_analog_seen = "";                 // the analog value as last written or read
const char *g_vsync_opt;                        // the core's "VSync follows" ("[6]"), or null

void cfg_read(char *text, size_t cap)
{
	FILE *f = fopen(g_cfg, "r");
	size_t n = 0;
	if (f)
	{
		n = fread(text, 1, cap - 1, f);
		fclose(f);
	}
	text[n] = 0;
}

int cfg_is(const char *key, const char *val)
{
	char text[8192], v[32];
	cfg_read(text, sizeof text);
	return cfg_get(text, key, v, sizeof v) && !strcmp(v, val);
}

void settings_save(const char *key, const char *val)
{
	char text[8192], out[8400], tmp[4300];
	cfg_read(text, sizeof text);
	if (cfg_set(text, key, val, out, sizeof out) < 0)
	{
		mlog("settings: %s = %s not saved: the file is big", key, val);
		return;
	}
	snprintf(tmp, sizeof tmp, "%s.new", g_cfg);
	FILE *f = fopen(tmp, "w");
	int ok = f && fputs(out, f) >= 0;
	if (f) ok = fflush(f) == 0 && fsync(fileno(f)) == 0 && ok, ok = fclose(f) == 0 && ok;
	ok = ok && rename(tmp, g_cfg) == 0;
	int err = errno;
	if (!ok) unlink(tmp);
	mlog("settings: %s = %s%s%s", key, val, ok ? "" : " not saved: ", ok ? "" : strerror(err));
}

// ---- the lines ------------------------------------------------------------------------------------------------

// the screen key's values, in the order the line steps through them, and what the line shows
// the line "Orientation": normal, ccw (turned left), cw (turned right); the file keeps its values (screen = left / right)
const char *const kScreens[][2] = { { "normal", "normal" }, { "left", "ccw" }, { "right", "cw" } };

int screen_now()
{
	for (int i = 1; i < 3; i++)
		if (cfg_is("screen", kScreens[i][0])) return i;
	return 0;
}

const char *screen_value() { return kScreens[screen_now()][1]; }

int screen_act(int, int key)
{
	int i = screen_now();
	i = key == MENU_KEY_LEFT ? (i + 2) % 3 : (i + 1) % 3;
	settings_save("screen", kScreens[i][0]);
	return MENU_EXTRA_DRAW;
}

// the line "Hitbox": the focus hitbox marker (off or on; the file's hitbox key, TH06_HITBOX in the start script; the
// running game takes a change up within a second, src/Player.cpp HitboxMarkerOn)
const char *hitbox_value() { return cfg_is("hitbox", "on") ? "on" : "off"; }

int hitbox_act(int, int)
{
	settings_save("hitbox", cfg_is("hitbox", "on") ? "off" : "on");
	return MENU_EXTRA_DRAW;
}

// the line "Language": the game's text in Japanese (the game as it is) or a translation (thpatch's, the zip's lang/
// folder); the file's language key. The running game takes a change up within a second, each kind of text at its next
// load (src/Lang.cpp Poll): names at the next draw, dialogue at the next stage, the music room at its next opening
const char *const kLanguages[][2] = { { "japanese", "Japanese" }, { "english", "English" }, { "korean", "Korean" },
	{ "chinese", "Chinese" }, { "french", "French" }, { "spanish", "Spanish" } };
const int kLanguageCount = sizeof kLanguages / sizeof kLanguages[0];

int language_now()
{
	for (int i = 1; i < kLanguageCount; i++)
		if (cfg_is("language", kLanguages[i][0])) return i;
	return 0;
}

const char *language_value() { return kLanguages[language_now()][1]; }

int language_act(int, int key)
{
	int i = language_now();
	i = key == MENU_KEY_LEFT ? (i + kLanguageCount - 1) % kLanguageCount : (i + 1) % kLanguageCount;
	settings_save("language", kLanguages[i][0]);
	return MENU_EXTRA_DRAW;
}

const char *vsync_value() { return cfg_is("vsync", "on") ? "on" : "off"; }

int vsync_act(int, int)
{
	settings_save("vsync", cfg_is("vsync", "on") ? "off" : "on");
	return MENU_EXTRA_DRAW;
}

// the button check page: while open input.cpp only counts the pads' buttons (input_btncheck_active), and the lines
// are drawn again when they change
uint32_t g_btn_drawn[2];

int btncheck_rows(char (*line)[64], int max, uint32_t *pick)
{
	input_get_joy_mask_raw(g_btn_drawn, 1);
	*pick = 0;
	return max < BTNCHECK_LINES ? max : btncheck_render(g_btn_drawn[0], kButtons, line);
}

int btncheck_act(int row, int key)
{
	if (row < 0 && key == MENU_KEY_OPEN) input_btncheck_active = 1;
	if (row < 0 && key == MENU_KEY_BACK) input_btncheck_active = 0;
	return MENU_EXTRA_STAY;
}

int btncheck_changed()
{
	uint32_t m[2];
	input_get_joy_mask_raw(m, 1);
	return m[0] != g_btn_drawn[0];
}

// the Restart line: the core loaded again as it was (its rbf and MGL, Main's own arguments), as a load from the menu
// does: the game ends first (core_change), Main starts again, and the launcher starts the game at the core's load
const char *g_core_rbf, *g_core_xml;

int restart_act(int row, int key)
{
	if (row >= 0 || key != MENU_KEY_OPEN) return MENU_EXTRA_STAY;
	mlog("restart: the core loaded again (%s, %s)", g_core_rbf, g_core_xml ? g_core_xml : "no MGL");
	fflush(g_log);
	fpga_load_rbf(g_core_rbf, nullptr, g_core_xml);
	return MENU_EXTRA_CLOSE;   // only when the load failed (it shows why): the OSD closes
}

// ---- the core's options ---------------------------------------------------------------------------------------

// the core's "15 kHz lines" option from the file's lines: Interlaced (1) for 480i, Progressive (2) for 240p
void lines_apply(int lines240, const char *why)
{
	if (!g_lines_opt) return;
	g_lines_set = lines240 ? 2 : 1;
	user_io_status_set(g_lines_opt, g_lines_set);
	mlog("lines: the core's 15 kHz lines set to %s (%s)", lines240 ? "Progressive" : "Interlaced", why);
}

// the analog output as the core drives it (the core's top: 31 kHz for "31 kHz", and for Auto with MiSTer.ini's
// forced_scandoubler; at 15 kHz, 50 Hz with "15 kHz refresh" set)
const char *analog_now()
{
	uint32_t v = user_io_status_get(g_analog_opt);
	if (v == 1 || (v != 2 && cfg.forced_scandoubler)) return "31k";
	return user_io_status_get(g_refresh_opt) ? "15k50" : "15k60";
}

// at a 15 kHz output the core's vertical sync follows the analog video (the CRT): see the top
void vsync_follow(const char *a, const char *why)
{
	if (!g_vsync_opt || strncmp(a, "15k", 3) || user_io_status_get(g_vsync_opt) == 1) return;
	user_io_status_set(g_vsync_opt, 1);
	mlog("vsync: the core's VSync follows set to Analog video (a %s output, %s)", a, why);
}

void analog_watch(const char *why)
{
	if (!g_analog_opt || !g_refresh_opt) return;
	const char *a = analog_now();
	if (!strcmp(a, g_analog_seen)) return;
	g_analog_seen = a;
	vsync_follow(a, why);
	int same = cfg_is("analog", a);
	mlog("analog: the core's analog output %s (%s)%s", a, why, same ? ", the file's already" : "");
	if (!same) settings_save("analog", a);
}

// Main_MiSTer writes the core's option bits into config/<core name>.CFG only at "Save settings"; here they are
// written once they have stood changed for half a second. Bit 0 (the core's reset) is left out.
uint8_t g_kept[16], g_seen[16];

void status_read(uint8_t *s)
{
	char opt[16];
	for (int i = 0; i < 16; i++)
	{
		snprintf(opt, sizeof opt, "[%d:%d]", 8 * i + 7, 8 * i);
		s[i] = (uint8_t)user_io_status_get(opt);
	}
	s[0] &= 0xFE;
}

void status_keep()
{
	uint8_t now[16];
	status_read(now);
	int moved = memcmp(now, g_seen, sizeof now) != 0;
	memcpy(g_seen, now, sizeof now);
	if (moved || !memcmp(now, g_kept, sizeof now)) return;
	const char *name = user_io_create_config_name(1);
	if (!name[0]) return;
	int ok = user_io_status_save(name);
	if (ok) memcpy(g_kept, now, sizeof now);
	mlog("core settings: written to config/%s%s", name, ok ? "" : " (failed)");
}

void osd_dump()
{
	if (access("/tmp/th06-osd-dump.req", F_OK)) return;
	FILE *f = fopen("/tmp/th06-osd.bin.new", "wb");
	unsigned char n = (unsigned char)OsdGetSize();
	int ok = f && fwrite(&n, 1, 1, f) == 1 && fwrite(OsdBuffer(), 256, n, f) == n;
	if (f) ok = fclose(f) == 0 && ok;
	ok = ok && rename("/tmp/th06-osd.bin.new", "/tmp/th06-osd.bin") == 0;
	unlink("/tmp/th06-osd-dump.req");
	mlog("osd: picture %s", ok ? "written" : "not written");
}

// each turn of the OSD's loop (scheduler_ui_hook), every 500 ms: the core's options kept and watched
uint64_t g_next;
void poll()
{
	uint64_t now = now_ms();
	if (input_btncheck_active && !user_io_osd_is_visible()) input_btncheck_active = 0;   // the OSD closed on the page
	if (now < g_next) return;
	g_next = now + 100;
	osd_dump();
	static uint64_t slow;
	if (now < slow) return;
	slow = now + 500;
	status_keep();
	analog_watch("its own page");
	if (!g_lines_opt) return;
	uint32_t v = user_io_status_get(g_lines_opt);
	if (v == g_lines_set) return;
	mlog("lines: the core's 15 kHz lines now %s (its own page)", v == 1 ? "Interlaced" : v == 2 ? "Progressive" : "Auto");
	g_lines_set = v;
	if (v == 1 || v == 2) settings_save("lines", v == 2 ? "240p" : "480i");
}

void core_change()
{
	int ms = 0, n = game_end(g_game, kEndWaitMs, &ms);
	if (n) mlog("another core: the game ended (%d process%s, %d ms)", n, n > 1 ? "es" : "", ms);
	fflush(g_log);
}

// the game: launcher.sh beside this program, started here at each start (MiSTer runs this program for the core's
// name: the core was just loaded), so nothing of the port runs at boot or between games. It starts the game in the
// background (launcher.sh --core: once for this load, waiting for the game of a load before) and logs to
// /tmp/pnd-launcher-*.log. The child gets both CPUs (this program keeps to CPU1), the signals as a new program has
// them and no descriptor of ours but /dev/null
void launcher_start()
{
	char sh[sizeof g_dir + 16];
	snprintf(sh, sizeof sh, "%s/launcher.sh", g_dir);
	if (access(sh, R_OK) != 0)
	{
		mlog("launcher: no %s, the game is not started", sh);
		return;
	}
	fflush(stdout);
	fflush(stderr);
	pid_t p = fork();
	if (p == 0)
	{
		cpu_set_t all;
		CPU_ZERO(&all);
		CPU_SET(0, &all);
		CPU_SET(1, &all);
		sched_setaffinity(0, sizeof(all), &all);
		sigset_t none;
		sigemptyset(&none);
		sigprocmask(SIG_SETMASK, &none, nullptr);
		for (int s = 1; s < NSIG; s++) signal(s, SIG_DFL);
		setsid();
		int n = open("/dev/null", O_RDWR);
		if (n >= 0)
		{
			dup2(n, 0);
			dup2(n, 1);
			dup2(n, 2);
		}
		for (int fd = 3; fd < 1024; fd++) close(fd);
		execl("/bin/bash", "bash", sh, "--core", (char *)nullptr);
		_exit(127);
	}
	if (p < 0)
	{
		mlog("launcher: fork failed, the game is not started");
		return;
	}
	int st = 0;
	waitpid(p, &st, 0);   // launcher.sh --core puts the game's launcher in the background and ends at once
	mlog("launcher: %s --core started (ended with %d)", sh, WIFEXITED(st) ? WEXITSTATUS(st) : -1);
}

}  // namespace

int main(int argc, char *argv[])
{
	cpu_set_t set;
	CPU_ZERO(&set);
	CPU_SET(1, &set);
	sched_setaffinity(0, sizeof(set), &set);

	// appended: Main_MiSTer starts itself again after each core it loads; begun anew once it passes kLogMax
	struct stat lst;
	int trunc = stat(kLog, &lst) == 0 && lst.st_size > kLogMax ? O_TRUNC : 0;
	int log = open(kLog, O_WRONLY | O_CREAT | O_APPEND | trunc | O_CLOEXEC, 0644);
	if (log >= 0)
	{
		dup2(log, 1);
		dup2(log, 2);
		close(log);
		setvbuf(stdout, nullptr, _IOLBF, 0);
		int mine = fcntl(1, F_DUPFD_CLOEXEC, 3);
		FILE *f = mine >= 0 ? fdopen(mine, "a") : nullptr;
		if (f)
		{
			setvbuf(f, nullptr, _IOLBF, 0);
			g_log = f;
		}
	}

	offload_start();
	fpga_io_init();
	DISKLED_OFF;

	printf("MiSTer_TH06: Main_MiSTer %s with th06's settings and end\n", version + 5);
	if (argc > 1) printf("Core path: %s\n", argv[1]);
	if (argc > 2) printf("XML path: %s\n", argv[2]);

	ssize_t k = readlink("/proc/self/exe", g_dir, sizeof g_dir - 1);
	g_dir[k > 0 ? k : 0] = 0;
	if (char *slash = strrchr(g_dir, '/')) *slash = 0;
	// at the SD card's top (Pinedra Collection's package: MiSTer_TH06 there, the game in games/th06): that folder
	{
		char own[sizeof g_dir + 16], sub[sizeof g_dir + 32];
		snprintf(own, sizeof own, "%s/launcher.sh", g_dir);
		snprintf(sub, sizeof sub, "%s/games/th06/launcher.sh", g_dir);
		if (access(own, R_OK) != 0 && access(sub, R_OK) == 0 && strlen(g_dir) + 11 < sizeof g_dir)
			strcat(g_dir, "/games/th06");
	}
	snprintf(g_cfg, sizeof g_cfg, "%s/th06-mister.cfg", g_dir);
	snprintf(g_game, sizeof g_game, "%s/th06", g_dir);

	if (!is_fpga_ready(1))
	{
		printf("\nGPI[31]==1. FPGA is uninitialized or incompatible core loaded.\n");
		printf("Quitting. Bye bye...\n");
		exit(0);
	}

	// set before user_io_init, which may load another core (MiSTer.ini's main= for another name)
	fpga_core_change_hook = core_change;
	set_ovr_buttons((char *)kButtons, 0);

	FindStorage();
	user_io_init((argc > 1) ? argv[1] : "", (argc > 2) ? argv[2] : NULL);
	launcher_start();
	mlog("core %s; the game %s; settings %s", user_io_get_core_name(), g_game, g_cfg);
	for (int i = 0; i < 64; i++)
	{
		const char *c = user_io_get_confstr(i);
		if (!c) continue;
		if (strstr(c, "O[4:3],15 kHz lines,Auto,Interlaced,Progressive")) g_lines_opt = "[4:3]";
		if (strstr(c, "O[2:1],Analog video,Auto,31 kHz")) g_analog_opt = "[2:1]";
		if (strstr(c, "O[5],15 kHz refresh,60 Hz,50 Hz")) g_refresh_opt = "[5]";
		if (strstr(c, "O[6],VSync follows,HDMI,Analog video")) g_vsync_opt = "[6]";
	}
	mlog("core options: lines %s, analog %s, refresh %s, vsync follows %s", g_lines_opt ? g_lines_opt : "-",
		g_analog_opt ? g_analog_opt : "-", g_refresh_opt ? g_refresh_opt : "-", g_vsync_opt ? g_vsync_opt : "-");
	if (access(g_cfg, F_OK) == 0) lines_apply(cfg_is("lines", "240p"), "the file, at the start");
	analog_watch("at the start");

	// the core page: Button check first, Orientation, Hitbox and Language below it, Vsync on the core's Video page after its
	// VSync follows, Restart at the bottom
	menu_extra[0].label = " Button check              \x16";
	menu_extra[0].title = "Button Check";
	menu_extra[0].rows = btncheck_rows;
	menu_extra[0].act = btncheck_act;
	menu_extra[0].changed = btncheck_changed;
	menu_extra[0].place = MENU_PLACE_TOP;
	menu_extra[1].label = "Orientation";
	menu_extra[1].value = screen_value;
	menu_extra[1].act = screen_act;
	menu_extra[1].place = MENU_PLACE_TOP;
	menu_extra[2].label = "Hitbox";
	menu_extra[2].value = hitbox_value;
	menu_extra[2].act = hitbox_act;
	menu_extra[2].place = MENU_PLACE_TOP;
	menu_extra[5].label = "Language";
	menu_extra[5].value = language_value;
	menu_extra[5].act = language_act;
	menu_extra[5].place = MENU_PLACE_TOP;
	menu_extra[3].label = "Vsync";
	menu_extra[3].value = vsync_value;
	menu_extra[3].act = vsync_act;
	menu_extra[3].in = "Video";
	menu_extra[3].after = "VSync follows";
	g_core_rbf = argc > 1 && argv[1][0] ? argv[1] : nullptr;
	g_core_xml = argc > 2 && argv[2][0] ? argv[2] : nullptr;
	if (g_core_rbf)
	{
		menu_extra[4].label = " Restart";
		menu_extra[4].act = restart_act;
		menu_extra[4].place = MENU_PLACE_BOTTOM;
	}
	status_read(g_kept);
	memcpy(g_seen, g_kept, sizeof g_seen);
	scheduler_ui_hook = poll;
	input_idle_wait_ms = kIdleMs;

	scheduler_init();
	scheduler_run();
	return 0;
}
