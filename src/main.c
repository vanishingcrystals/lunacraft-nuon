#include "ui.h"
#include <nuon/joystick.h>
#include <stdlib.h>
#include <string.h>

/* generation and meshing run on their own stack */
extern void coro_switch(void **save, void *to);
extern void *coro_start(void *top, void (*entry)(void));
static u32 task_stack[6144] __attribute__((aligned(16)));
static void *task_sp, *main_sp;
static u32 slice_start, slice_us;
static int in_task, no_yield, mesh_busy, task_idle;

static u32 now_us(void)
{
	long s, u;
	_TimeElapsed(&s, &u);
	return (u32)s * 1000000u + (u32)u;
}

static void yield(void)
{
	if (!in_task || no_yield || now_us() - slice_start < slice_us)
		return;
	in_task = 0;
	coro_switch(&task_sp, main_sp);
}

static void task(void)
{
	for (;;) {
		int did;
		mesh_busy = 1;
		did = world_mesh_step(0);
		mesh_busy = 0;
		if (!did)
			did = world_gen_step();
		task_idle = !did;
		if (!did) {
			in_task = 0;
			coro_switch(&task_sp, main_sp);
		} else
			yield();
	}
}

static void run_task(u32 us)
{
	slice_start = now_us();
	slice_us = us;
	in_task = 1;
	coro_switch(&main_sp, task_sp);
	in_task = 0;
}
static void settle(void)
{
	if (mesh_busy) {
		no_yield = 1;
		while (mesh_busy)
			run_task(0);
		no_yield = 0;
	}
}

/* moons */

static int event_ms;

static void enter_moon(int id)
{
	moon_t *m = &moons[id];
	cur_moon_id = id;
	settle();
	ent_reset();
	if (!m->started)
		player_reset(m->ms.creative);
	else
		pl = m->p;
	pe = ent_new(E_PLAYER, 16 << 16, FIX(113.6), 16 << 16);
	if (m->started)
		pe->pos = m->pos;
	pl.control = 1;
	world_open(id, &m->ms);
	world_center((pe->pos.x + 32768) >> 16, (pe->pos.z + 32768) >> 16);
	event_ms = rnd_int(480, 720) * 1000;
}

static void leave_moon(int died)
{
	moon_t *m = &moons[cur_moon_id];
	snd_stop_loops();
	m->started = 1;
	m->chunks = chunks_explored;
	pl.flying = pl.jumping = 0;
	pl.t_drill = pl.t_punch = pl.t_charge = 0;
	m->p = pl;
	m->pos = pe->pos;
	if (died) {
		m->p.health = m->p.suit = 100;
		m->p.dead = 0;
		m->p.jetpack = player_max_jet();
		m->pos.x = m->pos.z = 16 << 16;
		m->pos.y = FIX(113.6);
	}
}

enum { ST_TITLE, ST_LOAD, ST_PLAY, ST_BAG, ST_PAUSE, ST_DEAD };

int main(void)
{
	chunk_t *slot_mem;
	page *pages;
	int state = ST_TITLE, fields = 1, i, cam_flash = 0;

	gfx_init();
	snd_init();
	snd_volume(opt.sfx, opt.music);
	slot_mem = (chunk_t *)malloc(SLOTS * sizeof(chunk_t));
	pages = (page *)malloc(1800 * sizeof(page));
	if (!slot_mem || !pages) {
		kprintf("out of memory\n");
		return 1;
	}
	world_init(gfx_world_memory(), slot_mem, pages, 1800);
	chunk_ready_cb = ent_wildlife;
	gen_yield = yield;
	task_sp = coro_start(task_stack + 6144, task);
	gfx_light(1);
	rnd_state ^= now_us() | 1;
	ui_open_title();
	snd_music(0);
	kprintf("Lunacraft ready\n");

	for (;;) {
		fix dt = MIN(fields, 10) * TICK;
		int act;
		input_poll(state != ST_PLAY, dt);
		rnd_state += in.held * 7919 + 1;
		snd_update();

		if (state == ST_TITLE) {
			act = ui_title(dt);
			if (act == ACT_LAUNCH) {
				enter_moon(ui_moon);
				state = ST_LOAD;
			}
			fields = gfx_end();
			continue;
		}
		if (state == ST_LOAD) {
			int p = world_progress();
			ui_loading(p);
			run_task(120000);
			fields = gfx_end();
			if (p >= 100) {
				if (!moons[cur_moon_id].started) {
					chunk_t *c = chunk_at(0, 0);
					int y = 0;
					for (i = 0; i < 4; i++)
						y = MAX(y, c->hi[15 + (i & 1) + ((15 + (i >> 1)) << 5)]);
					pe->pos.y = (y << 16) + FIX(3.5);
				}
				state = ST_PLAY;
			}
			continue;
		}

		/* simulation */
		pl.control = state == ST_PLAY && !pl.dead;
		if (state != ST_PAUSE) {
			player_think(dt);
			rules_think(dt);
			for (i = MIN(fields, 10); i > 0; i--)
				ent_tick();
			ent_think(dt);
			moon_think(dt);
			event_ms -= dt * 1000 >> 16;
			if (event_ms <= 0) {
				event_ms = rnd_int(480, 720) * 1000;
				snd_music(rnd_int(1, 4));
				if (rnd() & 1)
					ent_event();
			}
			if (pl.dead && state != ST_DEAD) {
				state = ST_DEAD;
				snd_stop_loops();
			}
		}
		if (state == ST_PLAY && in.use_hit && pl.inv.inv[0][pl.inv.sel].item == I_CAMERA) {
			cam_flash = 8;
			snd_play(S_REWARD);
		}

		/* streaming */
		if (!mesh_busy)
			world_center((pe->pos.x + 32768) >> 16, (pe->pos.z + 32768) >> 16);
		{
			int urgent = 0, k, n;
			for (i = 0; i < SLOTS; i++)
				if (slots[i].state == 2)
					for (k = 0; k < 4; k++)
						urgent |= slots[i].sec[k].dirty == 2;
			if (urgent) {
				settle();
				no_yield = 1;
				for (n = 0; n < 4 && world_mesh_step(1); n++)
					;
				no_yield = 0;
			} else
				run_task(task_idle ? 4000 : 9000);
		}

		fog_far = 26 + opt.view * 6;
		fog_rgb = fog_color();
		gfx_begin(fog_rgb);
		gfx_sky(sky_angle());
		gfx_world();
		ent_draw();
		if (sel_on && pl.control) {
			int st = (mine_progress * 5) >> 16;
			gfx_cracks(sel_x, sel_y, sel_z, CLAMP(st, 0, 4));
		}
		if (cam_flash)
			cam_flash--;
		else {
			if (state != ST_BAG)
				player_draw();
			ui_hud(state == ST_BAG);
		}

		/* overlays */
		if (state == ST_PLAY) {
			if (in.hit & JOY_START) {
				state = ST_PAUSE;
				ui_open_pause();
				snd_stop_loops();
			} else if (in.hit & JOY_NUON) {
				state = ST_BAG;
				ui_open_inventory();
			}
		} else if (state == ST_BAG) {
			if (ui_inventory() == ACT_BACK)
				state = ST_PLAY;
		} else if (state == ST_PAUSE) {
			act = ui_pause();
			if (act == ACT_RESUME)
				state = ST_PLAY;
			else if (act == ACT_QUIT) {
				leave_moon(0);
				ui_open_title();
				state = ST_TITLE;
			}
		} else if (state == ST_DEAD && ui_death() == ACT_QUIT) {
			leave_moon(1);
			ui_open_title();
			state = ST_TITLE;
		}
		fields = gfx_end();
	}
}
