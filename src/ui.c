#include "ui.h"
#include <nuon/joystick.h>
#include <string.h>
#include <stdio.h>

#define F1 65536
static const rgb c_line = {112, 112, 122}, c_panel = {206, 206, 206}, c_edge = {226, 226, 226}, c_btn = {176, 180, 190},
				 c_focus = {120, 160, 255}, c_red = {220, 0, 0}, c_dark = {24, 24, 34}, c_dim = {150, 150, 160};
int ui_moon;
options_t opt = {7, 7, 5, 3, 1, 0, 0};
moon_t moons[4];
int cur_moon_id;

#define HIT(b) (in.hit & (b))
static int rep;
static int repeat(u32 mask)
{
	if (in.hit & mask) {
		rep = 24;
		return 1;
	}
	if (in.held & mask) {
		if ((rep -= stat_fields) <= 0) {
			rep = 5;
			return 1;
		}
	}
	return 0;
}

static void box(int x, int y, int w, int h, rgb edge, rgb fill)
{
	gfx_rect(x, y, w, h, edge);
	gfx_sync();
	gfx_rect(x + 2, y + 2, w - 4, h - 4, fill);
}
static void centered(int cx, int y, const char *s, rgb c)
{
	gfx_text(cx - gfx_text_w(s) / 2, y, s, c, 5);
}

typedef struct {
	int x, y, w, h;
	const char *s;
	rgb text;
} button;
static void draw_buttons(const button *b, int n, int focus)
{
	int i;
	for (i = 0; i < n; i++)
		gfx_rect(b[i].x - 1, b[i].y - 1, b[i].w + 2, b[i].h + 2, i == focus ? c_focus : c_line);
	gfx_sync();
	for (i = 0; i < n; i++)
		gfx_rect(b[i].x + 1, b[i].y + 1, b[i].w - 2, b[i].h - 2, i == focus ? c_edge : c_btn);
	gfx_sync();
	for (i = 0; i < n; i++)
		centered(b[i].x + b[i].w / 2, b[i].y + (b[i].h - 6) / 2, b[i].s, b[i].text);
}
static void slider(int x, int y, int w, int v, int max, int focus)
{
	gfx_rect(x, y + 2, w, 4, c_line);
	gfx_sync();
	gfx_rect(x, y + 2, w * v / max, 4, focus ? c_focus : c_dark);
	gfx_sync();
	gfx_rect(x + (w - 6) * v / max, y - 1, 6, 10, focus ? c_focus : c_dark);
}

/* title */

enum { SCR_MAIN, SCR_SETTINGS, SCR_OPTIONS, SCR_CONTROLS, SCR_RESET };
static int screen, focus, back_focus, pic, from_pause;
static fix pic_time;
static int set_tree, set_rough, set_wild, set_creative, seed_edit, seed_pos;
static char seed_text[11];

static void go(int s, int f)
{
	screen = s;
	focus = f;
	rep = 24;
}
void ui_open_title(void)
{
	go(SCR_MAIN, ui_moon * 2);
	from_pause = 0;
	pic = rnd_int(0, TITLE_COUNT - 1);
}

static void open_settings(void)
{
	set_tree = set_rough = set_wild = 50;
	set_creative = 0;
	seed_edit = seed_pos = 0;
	memset(seed_text, ' ', 10);
	seed_text[10] = 0;
	go(SCR_SETTINGS, 0);
}

static u64 make_seed(void)
{
	/* FNV-1a, same as ui.cpp */
	u64 h = 1469598103934665603ULL;
	int i, any = 0;
	for (i = 0; i < 10; i++)
		if (seed_text[i] != ' ') {
			h ^= (u8)seed_text[i];
			h *= 1099511628211ULL;
			any = 1;
		}
	return any ? h : ((u64)rnd() << 32) | rnd();
}

static void start_moon(void)
{
	static const u8 pick[6][3] = {{230, 2, 34}, {1, 230, 34}, {34, 230, 2}, {34, 1, 230}, {2, 34, 230}, {230, 34, 1}};
	moon_t *m = &moons[ui_moon];
	int k = rnd_int(0, 5), i, r = rnd_int(0, 65535), v[3];
	memset(m, 0, sizeof *m);
	for (i = 0; i < 3; i++)
		v[i] = pick[k][i] == 1 ? 230 - (r * 195 >> 16) : pick[k][i] == 2 ? 34 + (r * 195 >> 16) : pick[k][i];
	m->fog.r = (u8)v[0];
	m->fog.g = (u8)v[1];
	m->fog.b = (u8)v[2];
	m->used = 1;
	m->time_ms = 42000;
	m->ms.seed = make_seed();
	m->ms.tree_cover = set_tree;
	m->ms.roughness = set_rough;
	m->ms.wildlife = set_wild;
	m->ms.creative = set_creative;
}

static int scr_main(void)
{
	static char label[4][32];
	button b[10];
	int i;
	if (repeat(JOY_UP | JOY_C_UP))
		focus = focus < 2 ? 8 : focus >= 8 ? 6 : focus - 2;
	if (repeat(JOY_DOWN | JOY_C_DOWN))
		focus = focus >= 8 ? 0 : focus >= 6 ? 8 : focus + 2;
	if (repeat(JOY_LEFT | JOY_RIGHT | JOY_C_LEFT | JOY_C_RIGHT))
		focus ^= 1;
	for (i = 0; i < 4; i++) {
		if (moons[i].used)
			sprintf(label[i], "Moon %c - %d chunks", 'A' + i, moons[i].chunks);
		else
			sprintf(label[i], "Moon %c - Unexplored", 'A' + i);
		b[i * 2].x = 48;
		b[i * 2].y = 74 + i * 26;
		b[i * 2].w = 168;
		b[i * 2].h = 20;
		b[i * 2].s = label[i];
		b[i * 2].text = rgb_black;
		b[i * 2 + 1].x = 224;
		b[i * 2 + 1].y = 76 + i * 26;
		b[i * 2 + 1].w = 44;
		b[i * 2 + 1].h = 16;
		b[i * 2 + 1].s = "Reset";
		b[i * 2 + 1].text = moons[i].used ? c_red : c_line;
	}
	b[8].x = 48;
	b[8].y = 182;
	b[8].w = 106;
	b[8].h = 20;
	b[8].s = "Options";
	b[8].text = rgb_black;
	b[9].x = 162;
	b[9].y = 182;
	b[9].w = 106;
	b[9].h = 20;
	b[9].s = "Controls";
	b[9].text = rgb_black;
	draw_buttons(b, 10, focus);
	if (HIT(JOY_A | JOY_START)) {
		snd_play(S_LOWBEEP);
		if (focus == 8) {
			back_focus = 8;
			go(SCR_OPTIONS, 0);
		} else if (focus == 9) {
			back_focus = 9;
			go(SCR_CONTROLS, 0);
		} else {
			ui_moon = focus >> 1;
			if (focus & 1) {
				if (moons[ui_moon].used)
					go(SCR_RESET, 1);
			} else if (moons[ui_moon].used)
				return ACT_LAUNCH;
			else
				open_settings();
		}
	}
	return ACT_NONE;
}

static int scr_settings(void)
{
	static const char *names[4] = {"Tree Cover:", "Roughness:", "Wildlife Level:", "Seed:"};
	int *vals[3], i, d;
	button b[4];
	char seed[24];
	vals[0] = &set_tree;
	vals[1] = &set_rough;
	vals[2] = &set_wild;
	if (seed_edit) {
		static const char chars[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789";
		const char *p = strchr(chars, seed_text[seed_pos]);
		int k = p ? p - chars : 0;
		d = repeat(JOY_DOWN) ? 1 : repeat(JOY_UP) ? 62 : 0;
		if (d)
			seed_text[seed_pos] = chars[(k + d) % 63];
		if (HIT(JOY_RIGHT))
			seed_pos = (seed_pos + 1) % 10;
		if (HIT(JOY_LEFT))
			seed_pos = (seed_pos + 9) % 10;
		if (HIT(JOY_A | JOY_B | JOY_START))
			seed_edit = 0;
	} else {
		if (repeat(JOY_UP | JOY_C_UP))
			focus = (focus + 7) % 8;
		if (repeat(JOY_DOWN | JOY_C_DOWN))
			focus = (focus + 1) % 8;
		d = repeat(JOY_RIGHT | JOY_C_RIGHT) ? 5 : repeat(JOY_LEFT | JOY_C_LEFT) ? -5 : 0;
		if (focus < 3)
			*vals[focus] = CLAMP(*vals[focus] + d, 0, 100);
		else if (d && (focus == 4 || focus == 5))
			focus = 9 - focus;
		else if (d && focus >= 6)
			focus = 13 - focus;
		if (HIT(JOY_B)) {
			go(SCR_MAIN, ui_moon * 2);
			return ACT_NONE;
		}
		if (HIT(JOY_A | JOY_START)) {
			snd_play(S_LOWBEEP);
			if (HIT(JOY_START) || focus == 6) {
				start_moon();
				return ACT_LAUNCH;
			}
			if (focus == 3)
				seed_edit = 1;
			else if (focus == 4)
				set_creative = 1;
			else if (focus == 5)
				set_creative = 0;
			else if (focus == 7) {
				go(SCR_MAIN, ui_moon * 2);
				return ACT_NONE;
			}
		}
	}
	box(24, 24, 272, 192, c_edge, c_panel);
	gfx_sync();
	for (i = 0; i < 3; i++)
		slider(164, 66 + i * 16, 116, *vals[i], 100, focus == i);
	gfx_rect(162, 112, 120, 13, focus == 3 ? c_focus : c_line);
	gfx_sync();
	gfx_rect(163, 113, 118, 11, rgb_white);
	if (seed_edit) {
		gfx_sync();
		gfx_rect(166 + seed_pos * 11, 123, 9, 1, c_red);
	}
	b[0].x = 60;
	b[0].y = 134;
	b[0].w = 96;
	b[0].h = 18;
	b[0].s = "Creative";
	b[0].text = set_creative ? rgb_black : c_dim;
	b[1].x = 164;
	b[1].y = 134;
	b[1].w = 96;
	b[1].h = 18;
	b[1].s = "Explore";
	b[1].text = set_creative ? c_dim : rgb_black;
	b[2].x = 112;
	b[2].y = 180;
	b[2].w = 96;
	b[2].h = 22;
	b[2].s = "Launch!";
	b[2].text = rgb_black;
	b[3].x = 40;
	b[3].y = 182;
	b[3].w = 56;
	b[3].h = 18;
	b[3].s = "Back";
	b[3].text = rgb_black;
	draw_buttons(b, 4, focus - 4);
	gfx_text2(160 - gfx_text_w("Moon Settings"), 34, "Moon Settings", rgb_black, 5);
	for (i = 0; i < 4; i++)
		gfx_text(158 - gfx_text_w(names[i]), 67 + i * 16, names[i], rgb_black, 5);
	seed[1] = 0;
	for (i = 0, d = 0; i < 10; i++) {
		seed[0] = seed_text[i];
		d |= seed[0] != ' ';
		gfx_text(167 + i * 11, 115, seed, rgb_black, 5);
	}
	if (!d && !seed_edit)
		gfx_text(167, 115, "random", c_dim, 5);
	centered(160, 160, set_creative ? "Create without limits, safely" : "Survive on an alien moon", rgb_black);
	return ACT_NONE;
}

static void leave_sub(void)
{
	go(SCR_MAIN, back_focus);
}

static int scr_options(void)
{
	static const char *names[8] = {
		"SFX Vol:", "Music Vol:", "Ctrl Sense:", "View Dist:", "Show GUI:", "Debug Info:", "Invert Look:", "Back"};
	int i, d, *v[7];
	button b;
	static const int max[7] = {10, 10, 10, 3, 1, 1, 1};
	v[0] = &opt.sfx;
	v[1] = &opt.music;
	v[2] = &opt.sense;
	v[3] = &opt.view;
	v[4] = &opt.gui;
	v[5] = &opt.debug;
	v[6] = &opt.invert;
	if (repeat(JOY_UP | JOY_C_UP))
		focus = (focus + 7) % 8;
	if (repeat(JOY_DOWN | JOY_C_DOWN))
		focus = (focus + 1) % 8;
	d = repeat(JOY_RIGHT | JOY_C_RIGHT) ? 1 : repeat(JOY_LEFT | JOY_C_LEFT) ? -1 : 0;
	if (HIT(JOY_A) && focus >= 4 && focus < 7)
		*v[focus] ^= 1;
	if (focus < 7 && d) {
		*v[focus] = CLAMP(*v[focus] + d, 0, max[focus]);
		snd_volume(opt.sfx, opt.music);
		if (focus == 0)
			snd_play(S_DING);
	}
	box(40, 16, 240, 208, c_edge, c_panel);
	gfx_sync();
	for (i = 0; i < 4; i++)
		slider(150, 54 + i * 18, 110, *v[i], max[i], focus == i);
	b.x = 120;
	b.y = 192;
	b.w = 80;
	b.h = 20;
	b.s = "Back";
	b.text = rgb_black;
	draw_buttons(&b, 1, focus == 7 ? 0 : -1);
	gfx_text2(160 - gfx_text_w("Options"), 26, "Options", rgb_black, 5);
	for (i = 0; i < 7; i++) {
		gfx_text(142 - gfx_text_w(names[i]), 55 + i * 18, names[i], focus == i ? c_focus : rgb_black, 5);
		if (i >= 4)
			gfx_text(150, 55 + i * 18, *v[i] ? "Yes" : "No", rgb_black, 5);
	}
	if (HIT(JOY_B) || (HIT(JOY_A | JOY_START) && focus == 7))
		leave_sub();
	return ACT_NONE;
}

static int scr_controls(void)
{
	static const char *t[10][2] = {{"C buttons", "Walk and strafe"},
								   {"D-pad / Stick", "Look around"},
								   {"A", "Mine, punch, shoot"},
								   {"R", "Place block, use item"},
								   {"B", "Jump, hold to fly"},
								   {"L", "Next hotbar slot"},
								   {"L + C left, right", "Pick hotbar slot"},
								   {"L + C down", "Drop an item"},
								   {"NUON", "Inventory"},
								   {"Start", "Pause"}};
	int i;
	box(20, 16, 280, 208, c_edge, c_panel);
	gfx_sync();
	gfx_text2(160 - gfx_text_w("Controls"), 26, "Controls", rgb_black, 5);
	for (i = 0; i < 10; i++) {
		gfx_text(34, 54 + i * 14, t[i][0], c_red, 5);
		gfx_text(146, 54 + i * 14, t[i][1], rgb_black, 5);
	}
	centered(160, 204, "Press A", c_dim);
	if (HIT(JOY_A | JOY_B | JOY_START))
		leave_sub();
	return ACT_NONE;
}

static int scr_reset(void)
{
	button b[2];
	char s[24];
	if (HIT(JOY_LEFT | JOY_RIGHT | JOY_C_LEFT | JOY_C_RIGHT))
		focus ^= 1;
	box(60, 80, 200, 80, c_edge, c_panel);
	gfx_sync();
	b[0].x = 80;
	b[0].y = 128;
	b[0].w = 70;
	b[0].h = 18;
	b[0].s = "Reset";
	b[0].text = c_red;
	b[1].x = 170;
	b[1].y = 128;
	b[1].w = 70;
	b[1].h = 18;
	b[1].s = "Cancel";
	b[1].text = rgb_black;
	draw_buttons(b, 2, focus);
	sprintf(s, "Erase moon %c?", 'A' + ui_moon);
	centered(160, 98, s, rgb_black);
	if (HIT(JOY_A | JOY_START)) {
		if (!focus) {
			moons[ui_moon].used = 0;
			world_forget_moon(ui_moon);
			snd_play(S_BLOCKBREAK);
		}
		go(SCR_MAIN, ui_moon * 2);
	} else if (HIT(JOY_B))
		go(SCR_MAIN, ui_moon * 2);
	return ACT_NONE;
}

int ui_title(fix dt)
{
	pic_time += dt;
	if (pic_time > 12 * F1) {
		pic_time = 0;
		pic = (pic + 1) % TITLE_COUNT;
	}
	gfx_begin(rgb_black);
	gfx_title(pic);
	switch (screen) {
	case SCR_SETTINGS:
		return scr_settings();
	case SCR_OPTIONS:
		return scr_options();
	case SCR_CONTROLS:
		return scr_controls();
	case SCR_RESET:
		return scr_reset();
	}
	return scr_main();
}

void ui_loading(int percent)
{
	gfx_begin(rgb_black);
	gfx_title(pic);
	box(60, 92, 200, 56, c_edge, c_panel);
	gfx_sync();
	gfx_rect(76, 122, 168, 10, c_line);
	gfx_sync();
	gfx_rect(76, 122, 168 * percent / 100, 10, c_focus);
	centered(160, 104, "Loading moon...", rgb_black);
}

/* HUD */

#define HX 60
#define HY 196
static void amount(const stack *s, int x, int y, int z)
{
	char t[8];
	if (s->amount < 2)
		return;
	sprintf(t, "%d", s->amount);
	gfx_text(x + 18 - gfx_text_w(t), y + 10, t, rgb_white, z);
}

static void bar(int x, int y, int w, int v)
{
	rgb c;
	c.r = (u8)(v > 50 ? (100 - v) * 5 : 250);
	c.g = (u8)(v > 50 ? 220 : v * 4);
	c.b = 30;
	gfx_rect(x, y, w, 5, c_dark);
	gfx_sync();
	gfx_rect(x, y, w * v / 100, 5, c);
}

void ui_hud(int bag)
{
	int i, m = player_max_jet();
	char s[64];
	gfx_sync();
	if (opt.gui) {
		if (pl.control) {
			gfx_rect(156, 120, 9, 1, rgb_white);
			gfx_rect(160, 116, 1, 9, rgb_white);
		}
		gfx_rect(HX, HY, 201, 1, c_line);
		gfx_rect(HX, HY + 20, 201, 9, c_line);
		for (i = 0; i <= 10; i++)
			gfx_rect(HX + i * 20, HY, 1, 20, c_line);
		if (m) {
			gfx_rect(HX + 207, HY, 6, 29, c_dark);
		}
		gfx_sync();
		bar(HX + 50, HY + 22, 40, pl.suit);
		bar(HX + 157, HY + 22, 40, pl.health);
		if (m) {
			int h = 27 * pl.jetpack / m;
			rgb c = {90, 170, 255};
			gfx_rect(HX + 208, HY + 28 - h, 4, h, c);
		}
		i = HX + pl.inv.sel * 20;
		gfx_rect(i, HY, 21, 1, rgb_white);
		gfx_rect(i, HY + 20, 21, 1, rgb_white);
		gfx_rect(i, HY, 1, 21, rgb_white);
		gfx_rect(i + 20, HY, 1, 21, rgb_white);
		gfx_sync();
		for (i = 0; i < 10; i++) {
			const stack *k = &pl.inv.inv[0][i];
			if (k->item && !bag) {
				gfx_icon(k->item, HX + 3 + i * 20, HY + 2, 16, 4);
				amount(k, HX + i * 20 + 2, HY + 1, 7);
			}
		}
		if (bag)
			return;
		gfx_text(HX + 4, HY + 21, "Suit:", rgb_white, 5);
		gfx_text(HX + 106, HY + 21, "Health:", rgb_white, 5);
	}
	if (bag)
		return;
	if (alert_time > 0)
		centered(160, 30, alert_text, rgb_white);
	if (opt.debug) {
		sprintf(s, "FPS %d  quads %d+%d\nXYZ %d %d %d", stat_fields ? 60 / stat_fields : 60, stat_quads, stat_clipped,
				cam_pos.x >> 16, cam_pos.y >> 16, cam_pos.z >> 16);
		gfx_text(14, 14, s, rgb_white, 5);
	}
}

/* pause and death */

static int sub; /* 0 pause list, else an SCR_ page over the game */
void ui_open_pause(void)
{
	focus = 0;
	sub = 0;
	rep = 24;
}

int ui_pause(void)
{
	button b[4];
	static const char *t[4] = {"Resume", "Options", "Controls", "Save & Quit"};
	int i;
	gfx_sync();
	if (sub) {
		from_pause = 1;
		screen = sub;
		if (sub == SCR_OPTIONS)
			scr_options();
		else
			scr_controls();
		if (screen != sub)
			sub = 0;
		return ACT_NONE;
	}
	if (repeat(JOY_UP | JOY_C_UP))
		focus = (focus + 3) & 3;
	if (repeat(JOY_DOWN | JOY_C_DOWN))
		focus = (focus + 1) & 3;
	for (i = 0; i < 4; i++) {
		b[i].x = 105;
		b[i].y = 62 + i * 28;
		b[i].w = 110;
		b[i].h = 20;
		b[i].s = t[i];
		b[i].text = rgb_black;
	}
	draw_buttons(b, 4, focus);
	if (HIT(JOY_START | JOY_B))
		return ACT_RESUME;
	if (HIT(JOY_A)) {
		snd_play(S_LOWBEEP);
		if (focus == 0)
			return ACT_RESUME;
		if (focus == 3)
			return ACT_QUIT;
		back_focus = focus;
		sub = focus == 1 ? SCR_OPTIONS : SCR_CONTROLS;
		focus = 0;
	}
	return ACT_NONE;
}

int ui_death(void)
{
	button b;
	gfx_sync();
	box(70, 84, 180, 72, c_edge, c_panel);
	gfx_sync();
	b.x = 130;
	b.y = 124;
	b.w = 60;
	b.h = 18;
	b.s = "ok";
	b.text = rgb_black;
	draw_buttons(&b, 1, 0);
	centered(160, 100, "You have died.", rgb_black);
	return HIT(JOY_A | JOY_START) ? ACT_QUIT : ACT_NONE;
}

/* inventory */

#define NSLOT 65
static short sx[NSLOT], sy[NSLOT];
static int cur;

static stack *slot(int i)
{
	inventory *v = &pl.inv;
	if (i < 50)
		return &v->inv[i / 10][i % 10];
	if (i < 53)
		return &v->suit[i - 50];
	if (i == 53)
		return &v->scan;
	if (i < 63)
		return &v->asm_in[i - 54];
	return &v->asm_out;
}

void ui_open_inventory(void)
{
	int i;
	for (i = 0; i < 50; i++) {
		sx[i] = (short)(HX + i % 10 * 20);
		sy[i] = (short)(HY - i / 10 * 20);
	}
	sx[50] = sx[51] = sx[52] = 156;
	sy[50] = 74;
	sy[51] = 46;
	sy[52] = 20; /* jetpack, battery, helmet */
	sx[53] = 14;
	sy[53] = 24;
	for (i = 0; i < 9; i++) {
		sx[54 + i] = (short)(204 + i % 3 * 20);
		sy[54 + i] = (short)(24 + i / 3 * 20);
	}
	sx[63] = 280;
	sy[63] = 64;
	cur = pl.inv.sel;
	rep = 24;
	snd_play(S_LOWBEEP);
}

static void move_cursor(int dx, int dy)
{
	int i, best = -1, bd = 1 << 30;
	for (i = 0; i < 64; i++) {
		int x = sx[i] - sx[cur], y = sy[i] - sy[cur], along = x * dx + y * dy, off = ABS(x * dy) + ABS(y * dx), d;
		if (i == cur || along <= 4)
			continue;
		d = along + off * 3;
		if (d < bd) {
			bd = d;
			best = i;
		}
	}
	if (best >= 0)
		cur = best;
}

static void frame(int x, int y, int w, int h, rgb c)
{
	gfx_rect(x, y, w, 1, c);
	gfx_rect(x, y + h - 1, w, 1, c);
	gfx_rect(x, y, 1, h, c);
	gfx_rect(x + w - 1, y, 1, h, c);
}

int ui_inventory(void)
{
	inventory *v = &pl.inv;
	int i;
	char t[96];
	const scan_t *sc;
	if (repeat(JOY_LEFT | JOY_C_LEFT))
		move_cursor(-1, 0);
	else if (repeat(JOY_RIGHT | JOY_C_RIGHT))
		move_cursor(1, 0);
	else if (repeat(JOY_UP | JOY_C_UP))
		move_cursor(0, -1);
	else if (repeat(JOY_DOWN | JOY_C_DOWN))
		move_cursor(0, 1);
	if (HIT(JOY_A))
		inv_click(v, slot(cur), 0, world_ms.creative);
	else if (HIT(JOY_B | JOY_R))
		inv_click(v, slot(cur), 1, world_ms.creative);
	else if (HIT(JOY_L))
		inv_craft(v, 0);
	pl.jetpack = MIN(pl.jetpack, player_max_jet());

	gfx_sync();
	gfx_shade(0, 0, SCR_W, SCR_H, rgb_black, 80, 1);
	gfx_sync();
	for (i = 0; i <= 5; i++)
		gfx_rect(HX, HY - 80 + i * 20, 201, 1, c_line);
	for (i = 0; i <= 10; i++)
		gfx_rect(HX + i * 20, HY - 80, 1, 100, c_line);
	for (i = 0; i <= 3; i++) {
		gfx_rect(204, 24 + i * 20, 61, 1, c_line);
		gfx_rect(204 + i * 20, 24, 1, 61, c_line);
	}
	frame(280, 64, 21, 21, c_line);
	gfx_rect(266, 73, 12, 3, c_line);
	frame(14, 24, 21, 21, c_line);
	gfx_rect(36, 33, 6, 3, c_line);
	frame(43, 24, 108, 82, c_line);
	gfx_suit(156, 22, 2);
	gfx_sync();
	for (i = 50; i < 53; i++)
		frame(sx[i], sy[i], 21, 21, c_line);
	gfx_sync();
	frame(sx[cur] - 1, sy[cur] - 1, 23, 23, rgb_white);
	gfx_sync();
	for (i = 0; i < 64; i++) {
		const stack *k = slot(i);
		if (k->item) {
			gfx_icon(k->item, sx[i] + 3, sy[i] + 3, 16, 4);
			amount(k, sx[i] + 2, sy[i] + 2, 7);
		}
	}
	gfx_text(72, 14, "Scanner", rgb_white, 5);
	gfx_text(206, 14, "Assembler", rgb_white, 5);
	if (!v->scan.item)
		strcpy(t, "INSERT ITEM\nTO RECEIVE\nSCANNING\nINFORMATION.");
	else {
		sc = &scanner[v->scan.item];
		if (item_is_disk(v->scan.item))
			strcpy(t, sc->comp);
		else
			sprintf(t, "Type:\n%s\nComposition:\n%s\nValue: %s", sc->type + (sc->type[0] == '\n'), sc->comp, sc->value);
	}
	gfx_text(47, 29, t, rgb_white, 5);
	if (v->held.item) {
		gfx_sync();
		gfx_icon(v->held.item, sx[cur] + 9, sy[cur] - 5, 16, 9);
		amount(&v->held, sx[cur] + 9, sy[cur] - 4, 12);
	}
	centered(160, 220, "A take  B half  L craft", c_dim);
	return HIT(JOY_NUON | JOY_START) ? ACT_BACK : ACT_NONE;
}
