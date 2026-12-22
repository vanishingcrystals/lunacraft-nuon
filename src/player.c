/* see player.cpp, moon.cpp */
#include "game.h"
#include <string.h>

player_t pl;
entity *pe = &ents[0];
int sel_on, sel_x, sel_y, sel_z, adj_x, adj_y, adj_z;
fix mine_progress;
char alert_text[40];
fix alert_time;
const rgb rgb_white = {255, 255, 255}, rgb_black = {0, 0, 0};

#define F1 65536
#define ROUND(v) (((v) + 32768) >> 16)
#define TURN(rad) ((ang)MULS(rad, 683565276, 16)) /* 16.16 radians to an angle */
#define SINR(rad) (sin30(TURN(rad)) >> 14)

void show_alert(const char *s)
{
	strncpy(alert_text, s, sizeof alert_text - 1);
	alert_time = 10 * F1;
}

void player_reset(int creative)
{
	memset(&pl, 0, sizeof pl);
	pl.health = pl.suit = 100;
	pl.control = 1;
	pl.yaw = 0u - ANGDEG(90);
	inv_default(&pl.inv, creative);
	pl.jetpack = player_max_jet();
}

int player_max_jet(void)
{
	int i = pl.inv.suit[0].item;
	return i == I_JETPACK_T1 ? 20 : i == I_JETPACK_T2 ? 40 : i == I_JETPACK_T3 ? 75 : 0;
}

static fix max_speed(void)
{
	fix v;
	switch (pl.inv.suit[1].item) {
	case I_BATTERY:
		v = FIX(4.6655);
		break;
	case I_POWER_CRYSTAL:
		v = FIX(6.4151);
		break;
	case I_ENERGY_ORB:
		v = FIX(9.334);
		break;
	default:
		v = FIX(3.5);
	}
	return pe->ice ? v * 3 / 2 : v;
}

void player_damage(int amount)
{
	/* same formula as the PC version; FIXED_DAMAGE splits the damage itself */
#ifdef FIXED_DAMAGE
	int half = amount / 2, sd;
#else
	int half = (pl.health - amount) / 2, sd;
#endif
	if (pl.dead)
		return;
	pl.pain = F1 / 2;
	sd = MIN(pl.suit, half);
	pl.suit -= sd;
	pl.health -= half + (half - sd);
	snd_play(S_HURT);
	if (pl.health <= 0) {
		pl.health = 0;
		pl.dead = 1;
		pe->dead = 1;
		pl.control = 0;
	}
	if (pl.suit < 0)
		pl.suit = 0;
}

void player_tick(void)
{
	fix ms = max_speed(), fr = pe->ice ? 4 : 10, a = fr * 8 * F1, b = fx_div(a, ms);
	pe->vel.x += FMUL(FMUL(a, pl.wish.x) - FMUL(b, pe->vel.x), TICK);
	if (ABS(pe->vel.x) < FIX(.01))
		pe->vel.x = 0;
	pe->vel.z += FMUL(FMUL(a, pl.wish.z) - FMUL(b, pe->vel.z), TICK);
	if (ABS(pe->vel.z) < FIX(.01))
		pe->vel.z = 0;
	if (pl.jumping && pe->grounded) {
		snd_play(S_JUMP);
		pe->vel.y = FIX(3.5);
		pl.jumping = 0;
		pe->grounded = 0;
	}
	if (pl.flying) {
		pe->vel.y = 6 * F1 + 4 * TICK;
		pe->grounded = 0;
	}
	if (pe->grounded) {
		if (!pl.was_grounded && pl.fall >= 2 * F1)
			snd_play(S_LAND);
		pl.fall = 0;
	} else
		pl.fall += TICK;
	pl.was_grounded = pe->grounded;
	if (pe->pos.y > (CH + 40) * F1)
		pe->pos.y = (CH + 40) * F1;
}

static void hold_drill(fix dt)
{
	int drill = pl.inv.inv[0][pl.inv.sel].item;
	if (!ITEM_DRILL(drill)) {
		snd_loop(S_DRILL, 0);
		snd_loop(S_DRILL3, 0);
		pl.t_drill = 0;
		pl.arm_shake = pl.bit_ext = pl.bit_rot = 0;
		return;
	}
	if (pl.control && in.mine) {
		fix s;
		snd_loop(drill == I_DRILL_T3 ? S_DRILL3 : S_DRILL, 1);
		pl.t_drill += dt;
		s = SINR(40 * pl.t_drill);
		pl.arm_shake = FMUL(FIX(.005), FMUL(s, s));
		pl.arm_ext = MIN(pl.arm_ext + FMUL(FIX(.3), dt), FIX(.2));
		pl.bit_speed = MIN(4 * pl.t_drill, 40 * F1);
		pl.bit_rot += FMUL(pl.bit_speed, dt);
		pl.bit_ext = MIN(pl.bit_ext + pl.t_drill / 5000, FIX(.2));
	} else {
		snd_loop(S_DRILL, 0);
		snd_loop(S_DRILL3, 0);
		pl.t_drill = 0;
		pl.arm_shake = 0;
		pl.arm_ext = MAX(pl.arm_ext - dt / 5, 0);
		pl.bit_ext = MAX(pl.bit_ext - dt / 5, 0);
	}
}

static void punch(fix dt, int active)
{
	fix s;
	if (active || pl.t_punch) {
		pl.t_punch += dt;
		s = SINR(7 * pl.t_punch);
		pl.arm_ext = FMUL(FIX(.2), FMUL(s, s));
		if (!active && pl.arm_ext < FIX(.02)) {
			pl.arm_ext = 0;
			pl.t_punch = 0;
		}
	}
}

static void pistol(fix dt)
{
	int it = pl.inv.inv[0][pl.inv.sel].item, k = it == I_SLUG_PISTOL_T2 ? 2 : it == I_SLUG_PISTOL_T3 ? 4 : 1;
	if (!ITEM_PISTOL(it)) {
		pl.t_charge = 0;
		pl.gun_base = pl.gun_slide = 0;
		return;
	}
	if (pl.control && in.mine) {
		fix c;
		pl.t_charge = MIN(pl.t_charge + k * dt, 100 * F1);
		pl.gun_base = FMUL(FIX(.01), SINR(50 * (pl.t_charge / k)));
		c = fx_sqrt(MIN(10 * pl.t_charge, 40 * F1) / 2 + F1);
		pl.gun_slide = FMUL(FIX(.4), F1 - fx_div(F1, c));
	} else if (pl.t_charge) {
		fix sp = MIN(10 * pl.t_charge, 40 * F1) + F1;
		vec3 p = cam_pos, v;
		p.x += cam_fwd.x;
		p.y += cam_fwd.y;
		p.z += cam_fwd.z;
		v.x = FMUL(cam_fwd.x, sp);
		v.y = FMUL(cam_fwd.y, sp);
		v.z = FMUL(cam_fwd.z, sp);
		ent_shoot(p, v, pe->id, (k == 4 ? 4 : k == 2 ? 2 : 0) * 8 + 20);
		snd_play(S_LASERGUN);
		pl.t_charge = 0;
		pl.gun_base = pl.gun_slide = 0;
	}
}

void player_think(fix dt)
{
	stack *sl = &pl.inv.inv[0][pl.inv.sel];
	fix cy = fx_cos(pl.yaw), sy = fx_sin(pl.yaw), l, shake, q;
	int regen;

	pl.pain = MAX(pl.pain - dt, 0);
	pl.wish.x = pl.wish.y = pl.wish.z = 0;
	if (pl.control) {
		int sens = 40 + opt.sense * 14;
		pl.yaw += (ang)MULS(ANGDEG(1), in.look_x * sens * (dt >> 7), 16);
		q = (int)pl.pitch + MULS(ANGDEG(1), in.look_y * (opt.invert ? 1 : -1) * (sens * 3 / 4) * (dt >> 7), 16);
		pl.pitch = (ang)CLAMP(q, -(int)ANGDEG(89.8), (int)ANGDEG(89.8));
		pl.wish.x = FMUL(cy, in.move_z << 9) - FMUL(sy, in.move_x << 9);
		pl.wish.z = FMUL(sy, in.move_z << 9) + FMUL(cy, in.move_x << 9);
		l = vlen(pl.wish);
		if (l > F1) {
			pl.wish.x = fx_div(pl.wish.x, l);
			pl.wish.z = fx_div(pl.wish.z, l);
		}
		if (in.jump_hit && pe->grounded)
			pl.jumping = 1;

		if (in.use_hit && sl->item == I_MEDKIT && pl.health < 100) {
			pl.health = MIN(pl.health + 25 + rnd_int(0, 9), 100);
			sl->item = I_NONE;
			sl->amount = 0;
			snd_play(S_MEDKIT);
		}
		if (in.jump && pl.jetpack > 0) {
			pl.t_fly += dt;
			if (pl.t_fly > F1 / 2)
				pl.flying = 1;
		} else {
			pl.t_fly = 0;
			pl.flying = 0;
		}
	} else {
		pl.t_fly = 0;
		pl.flying = 0;
		pl.jumping = 0;
	}
	snd_loop(S_JETPACK, pl.flying);

	hold_drill(dt);
	punch(dt, pl.control && ((in.mine && !ITEM_DRILL(sl->item) && !ITEM_PISTOL(sl->item)) ||
							 (in.use && ITEM_BLOCK(sl->item) && sl->item)));
	pistol(dt);

	if (!pl.dead) {
		pl.t_health += dt;
		if (pl.suit > 0 && pl.t_health > 5 * F1) {
			pl.health = MIN(pl.health + 1, 100);
			pl.t_health = 0;
		}
		regen = pl.inv.suit[1].item;
		pl.t_suit += dt;
		if (pl.t_suit > (regen == I_BATTERY         ? FIX(3.3)
						 : regen == I_POWER_CRYSTAL ? FIX(1.35)
						 : regen == I_ENERGY_ORB    ? FIX(.65)
													: 0x7fffffff)) {
			pl.suit = MIN(pl.suit + 1, 100);
			pl.t_suit = 0;
		}
	}
	if (!world_ms.creative) {
		pl.t_jet += dt;
		while (pl.flying && pl.t_jet > FIX(.055)) {
			pl.jetpack = MAX(pl.jetpack - 1, 0);
			pl.t_jet -= FIX(.055);
		}
		if (!pl.flying && pl.t_jet > F1) {
			pl.jetpack++;
			pl.t_jet = 0;
		}
	}
	pl.jetpack = CLAMP(pl.jetpack, 0, player_max_jet());

	if ((pl.wish.x || pl.wish.z) && pe->grounded) {
		pl.bob += FMUL(FIX(9.5), dt);
		pl.arm_bob = FMUL(FIX(.01), SINR(pl.bob));
		if (pl.bob > 411775)
			pl.bob -= 411775;
	}
	pl.fly_anim = pl.flying ? pl.fly_anim + dt : 0;
	{
		vec3 c = pe->pos;
		fix al = MIN(ABS((int)pl.pitch) / 16384, F1);
		shake = pl.flying ? FMUL(F1 / 2 - al / 4, SINR(80 * pl.fly_anim)) : 0;
		c.y += FIX(.9) + FMUL(FIX(.04), SINR(pl.bob));
		gfx_set_camera(c, pl.yaw, pl.pitch + (ang)MULS(ANGDEG(1), shake, 16));
	}
}

/* selection, mining, building */

static void select_block(void)
{
	vec3 o = cam_pos;
	fix d[3], t[3], dl[3], dist = 0;
	int v[3], lv[3], st[3], i;
	d[0] = cam_fwd.x;
	d[1] = cam_fwd.y;
	d[2] = cam_fwd.z;
	for (i = 0; i < 3; i++) {
		fix p = i == 0 ? o.x : i == 1 ? o.y : o.z, a = ABS(d[i]);
		lv[i] = v[i] = ROUND(p);
		st[i] = d[i] > 0 ? 1 : -1;
		dl[i] = a < 64 ? 0x3fffffff : fx_div(F1, a);
		t[i] = a < 64 ? 0x3fffffff : fx_div(st[i] > 0 ? (v[i] << 16) + 32768 - p : p - (v[i] << 16) + 32768, a);
	}
	sel_on = 0;
	while (dist < 9 * F1) {
		int b;
		if ((u32)v[1] >= CH)
			break;
		b = world_loaded(v[0], v[2]) ? world_get(v[0], v[1], v[2]) : B_AIR;
		if (b != B_AIR) {
			if (v[0] != sel_x || v[1] != sel_y || v[2] != sel_z)
				mine_progress = 0;
			sel_x = v[0];
			sel_y = v[1];
			sel_z = v[2];
			adj_x = lv[0];
			adj_y = lv[1];
			adj_z = lv[2];
			sel_on = 1;
			return;
		}
		i = t[0] < t[1] && t[0] < t[2] ? 0 : t[1] < t[2] ? 1 : 2;
		memcpy(lv, v, sizeof v);
		v[i] += st[i];
		dist = t[i];
		t[i] += dl[i];
	}
}

static vec3 at(int x, int y, int z)
{
	vec3 v;
	v.x = x << 16;
	v.y = y << 16;
	v.z = z << 16;
	return v;
}

static void drop_minilight(int x, int y, int z)
{
	world_set(x, y, z, B_AIR);
	ent_minilight_removed(x, y, z);
	ent_drop(I_MINILIGHT, 1, at(x, y, z), 1);
}

static void break_block(void)
{
	static const signed char n6[6][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 0, 1}, {0, 0, -1}, {0, 1, 0}, {0, -1, 0}};
	int b = world_get(sel_x, sel_y, sel_z), i;
	world_set(sel_x, sel_y, sel_z, B_AIR);
	if (b == B_MINILIGHT)
		ent_minilight_removed(sel_x, sel_y, sel_z);
	if (b != B_BEACON)
		ent_drop(block_item[b == B_TOPSOIL ? B_DIRT : b], 1, at(sel_x, sel_y, sel_z), 1);
	for (i = 0; i < 6; i++) {
		int x = sel_x + n6[i][0], y = sel_y + n6[i][1], z = sel_z + n6[i][2];
		entity *e;
		if (world_get(x, y, z) != B_MINILIGHT)
			continue;
		e = ent_minilight_at(x, y, z);
		if (!e || (e->nx == n6[i][0] && e->ny == n6[i][1] && e->nz == n6[i][2]))
			drop_minilight(x, y, z);
	}
	snd_play_at(S_BLOCKBREAK, at(sel_x, sel_y, sel_z));
	mine_progress = 0;
}

static void use_one(stack *s)
{
	if (world_ms.creative)
		return;
	if (--s->amount < 1) {
		s->item = I_NONE;
		s->amount = 0;
	}
}

static void place_block(void)
{
	stack *s = &pl.inv.inv[0][pl.inv.sel];
	int it = s->item, b;
	entity *e;
	if (adj_y >= CH - 1 || !it)
		return;
	if (ABS((adj_x << 16) - pe->pos.x) <= FIX(.9) && ABS((adj_z << 16) - pe->pos.z) <= FIX(.9) &&
		ABS((adj_y << 16) - pe->pos.y) <= FIX(1.4))
		return;
	if (it >= I_TURRET_T1 && it <= I_TURRET_T3) {
		e = ent_new(E_TURRET, adj_x << 16, adj_y << 16, adj_z << 16);
		if (e) {
			e->level = (u8)((it - I_TURRET_T1) * 2);
			e->yaw = pl.yaw;
			use_one(s);
		}
		return;
	}
	if (!ITEM_BLOCK(it) || !(b = item_block[it]))
		return;
	use_one(s);
	world_set(adj_x, adj_y, adj_z, b);
	if (b == B_MINILIGHT) {
		e = ent_new(E_MINILIGHT, adj_x << 16, adj_y << 16, adj_z << 16);
		if (e) {
			e->nx = (signed char)(adj_x - sel_x);
			e->ny = (signed char)(adj_y - sel_y);
			e->nz = (signed char)(adj_z - sel_z);
		}
	}
	if (b == B_BEACON) {
		e = ent_new(E_ASTRONAUT, adj_x << 16, (adj_y + 20) << 16, adj_z << 16);
		if (e) {
			e->level = (u8)rnd_int(0, 4);
			e->friendly = 1;
		}
		snd_play(S_MEDKIT);
	}
	snd_play_at(S_BLOCKPLACE, at(adj_x, adj_y, adj_z));
}

void rules_think(fix dt)
{
	int it = pl.inv.inv[0][pl.inv.sel].item;
	select_block();
	if (sel_on && pl.control && in.mine && !ITEM_PISTOL(it) && sel_y > 0)
		mine_progress += FMUL(it == I_DRILL_T1   ? FIX(.7)
							  : it == I_DRILL_T2 ? F1
							  : it == I_DRILL_T3 ? F1 * 3 / 2
												 : FIX(.08),
							  dt);
	else
		mine_progress = 0;
	if (!sel_on)
		return;
	if (mine_progress >= F1)
		break_block();
	else if (pl.control && in.use_hit)
		place_block();
}

void explode(vec3 pos)
{
	int cx = ROUND(pos.x), cy = ROUND(pos.y) - 2, cz = ROUND(pos.z), x, y, z, last = B_AIR, n = 0;
	for (x = -3; x <= 3; x++)
		for (z = -3; z <= 3; z++)
			for (y = -3; y <= 3; y++) {
				int wx = cx + x, wy = cy + y, wz = cz + z, b, d;
				if (wy <= 0 || wy >= CH || (x * x + y * y + z * z > 6 && rnd_int(1, 10) > 6))
					continue;
				b = world_get(wx, wy, wz);
				if (b == B_AIR || !world_loaded(wx, wz))
					continue;
				d = b == B_TOPSOIL ? B_DIRT : rnd_int(1, 5) == 1 ? alchemy[b] : b;
				if (b == B_MINILIGHT)
					ent_minilight_removed(wx, wy, wz);
				world_set(wx, wy, wz, B_AIR);
				if (d == last)
					n++;
				else {
					if (last)
						ent_drop(block_item[last], n, at(wx, wy, wz), 1);
					last = d;
					n = 1;
				}
			}
	if (last)
		ent_drop(block_item[last], n, at(cx, cy + 2, cz), 1);
}

#define CYCLE_MS 450000
ang sky_angle(void)
{
	moon_t *m = &moons[cur_moon_id];
	return (ang)(((u64)(u32)m->time_ms << 32) / CYCLE_MS);
}
int light_phase(void)
{
	return (int)(((u64)sky_angle() * 12) >> 32);
}

void moon_think(fix dt)
{
	moon_t *m = &moons[cur_moon_id];
	static int shown = -1;
	int it = pl.inv.inv[0][pl.inv.sel].item,
		k = it == I_CHRONOBOOSTER  ? 10
			: it == I_CHRONOWINDER ? -3
			: light_phase() <= 6   ? 1
								   : 2,
		p;
	m->time_frac += dt * k;
	{
		int ms = (m->time_frac * 125) >> 13;
		m->time_frac -= (ms << 13) / 125;
		m->time_ms += ms;
	}
	while (m->time_ms < 0)
		m->time_ms += CYCLE_MS;
	while (m->time_ms >= CYCLE_MS)
		m->time_ms -= CYCLE_MS;
	p = light_phase();
	if (p != shown) {
		shown = p;
		gfx_light(p);
	}
	if (alert_time > 0)
		alert_time -= dt;
}

rgb fog_color(void)
{
	fix s = fx_sin(sky_angle());
	rgb c = moons[cur_moon_id].fog;
	if (s < 0)
		s = 0;
	c.r = (u8)((c.r * s) >> 16);
	c.g = (u8)((c.g * s) >> 16);
	c.b = (u8)((c.b * s) >> 16);
	return c;
}

void player_draw(void)
{
	int it = pl.inv.inv[0][pl.inv.sel].item, keep = 65536 - pl.pain;
	mat34 m;
	rgb c;
/* 4:3 */
#define VT(X, Y, Z)                            \
	m_identity(&m);                            \
	m_scale(&m, FIX(.33), FIX(.42), FIX(.42)); \
	m_translate(&m, X, Y, Z)
	c.r = 255;
	c.g = c.b = (u8)((255 * keep) >> 16);
	VT(FIX(.48) + pl.arm_shake, FIX(-.35) + pl.arm_bob, FIX(-.35) - pl.arm_ext);
	m_scale(&m, FIX(-.45), FIX(.45), FIX(-.45));
	gfx_model(M_PLAYER_ARM, &m, SPACE_VIEW, c);
	if (!it)
		return;
	if (ITEM_PISTOL(it)) {
		VT(FIX(.46), FIX(-.15) + pl.arm_bob, FIX(-1.2) + pl.gun_base);
		m_scale(&m, FIX(.08), FIX(.08), FIX(-.08));
		gfx_model(M_PLAYER_PISTOL_BASE, &m, SPACE_VIEW, c);
		VT(FIX(.44), FIX(-.06) + pl.arm_bob, FIX(-1.35) + pl.gun_base + pl.gun_slide);
		m_scale(&m, FIX(.03), FIX(.02), FIX(-.02));
		gfx_model(M_PLAYER_PISTOL_SLIDE, &m, SPACE_VIEW, c);
	} else if (ITEM_DRILL(it)) {
		VT(FIX(.5) + pl.arm_shake, FIX(-.35) + pl.arm_bob, -F1 - pl.arm_ext);
		m_scale(&m, FIX(.15), FIX(.15), FIX(-.15));
		gfx_model(M_PLAYER_DRILL_BASE, &m, SPACE_VIEW, c);
		VT(FIX(.5) + pl.arm_shake, FIX(-.35) + pl.arm_bob, FIX(-1.5) - pl.arm_ext - pl.bit_ext);
		m_rotate(&m, 2, TURN(pl.bit_rot));
		m_scale(&m, FIX(.05), FIX(.05), FIX(-.05));
		gfx_model(M_PLAYER_DRILL_BIT, &m, SPACE_VIEW, c);
	} else if (item_is_sprite(it) || it == I_MINILIGHT || (it >= I_TURRET_T1 && it <= I_TURRET_T3)) {
		VT(FIX(.362), FIX(-.335) + pl.arm_bob, FIX(-.95) - pl.arm_ext);
		m_scale(&m, FIX(.14), FIX(.14), FIX(-.14));
		gfx_item_card(it, &m, SPACE_VIEW, c);
	} else {
		VT(FIX(.38), FIX(-.25) + pl.arm_bob, -F1 - pl.arm_ext);
		m_scale(&m, FIX(.14), FIX(.14), FIX(-.14));
		gfx_block(item_block[it], &m, SPACE_VIEW, c);
	}
}
