/* mobs, turrets, slugs, dropped items */
#include "game.h"
#include <string.h>

entity ents[MAX_ENT];
static int next_id = 1;

#define F1 65536
#define SECS(a, b) rnd_fix(FIX(a), FIX(b))
#define ROUND(v) (((v) + 32768) >> 16)

static vec3 vsub(vec3 a, vec3 b)
{
	a.x -= b.x;
	a.y -= b.y;
	a.z -= b.z;
	return a;
}
static vec3 heading(ang yaw, fix speed)
{
	vec3 v;
	v.x = FMUL(fx_sin(yaw), speed);
	v.y = 0;
	v.z = FMUL(fx_cos(yaw), speed);
	return v;
}

void ent_reset(void)
{
	memset(ents, 0, sizeof ents);
}

entity *ent_find(int id)
{
	int i;
	if (id)
		for (i = 0; i < MAX_ENT; i++)
			if (ents[i].type && ents[i].id == id)
				return &ents[i];
	return 0;
}
int ent_count(void)
{
	int i, n = 0;
	for (i = 0; i < MAX_ENT; i++)
		n += ents[i].type != 0;
	return n;
}

entity *ent_new(int type, fix x, fix y, fix z)
{
	static const struct {
		fix ex, ey, ez;
		short health;
	} def[] = {{0, 0, 0, 0},
			   {FIX(.4), FIX(.9), FIX(.4), 100},
			   {0, 0, 0, 1},
			   {0, 0, 0, 1},
			   {FIX(.125), FIX(.125), FIX(.125), 1},
			   {FIX(.5), FIX(.5), FIX(.5), 30},
			   {FIX(.5), FIX(.25), FIX(.5), 280},
			   {FIX(.5), FIX(1.5), FIX(.25), 30},
			   {FIX(.5), FIX(1.0), FIX(.5), 100},
			   {FIX(.5), FIX(1.64), FIX(.5), 100},
			   {FIX(.5), FIX(.5), FIX(.5), 100}};
	entity *e = 0;
	int i;
	for (i = type == E_PLAYER ? 0 : 1; i < MAX_ENT; i++)
		if (!ents[i].type) {
			e = &ents[i];
			break;
		}
	if (!e) {
		fix best = -1;
		for (i = 1; i < MAX_ENT; i++) {
			fix w = ents[i].type == E_ITEM || ents[i].type == E_SLUG ? ents[i].life + F1
					: ents[i].type != E_MINILIGHT && !world_loaded(ROUND(ents[i].pos.x), ROUND(ents[i].pos.z))
						? 200 * F1
						: -1;
			if (w > best) {
				best = w;
				e = &ents[i];
			}
		}
		if (!e)
			return 0;
	}
	memset(e, 0, sizeof *e);
	e->type = (u8)type;
	e->id = next_id++;
	e->pos.x = x;
	e->pos.y = y;
	e->pos.z = z;
	e->last = e->pos;
	e->ext.x = def[type].ex;
	e->ext.y = def[type].ey;
	e->ext.z = def[type].ez;
	e->health = def[type].health;
	e->damageable = type != E_SLUG && type != E_MINILIGHT;
	return e;
}

entity *ent_drop(int item, int amount, vec3 pos, int spread)
{
	entity *e;
	if (item == I_NONE || amount <= 0)
		return 0;
	e = ent_new(E_ITEM, pos.x, pos.y, pos.z);
	if (!e)
		return 0;
	e->item = (u8)item;
	e->amount = (short)amount;
	if (spread == 1) {
		e->vel.x = SECS(-1, 1);
		e->vel.y = SECS(.5, 1);
		e->vel.z = SECS(-1, 1);
	} else if (spread == 2) {
		e->vel.x = SECS(-2, 2);
		e->vel.y = SECS(2, 4);
		e->vel.z = SECS(-2, 2);
	}
	return e;
}

void ent_shoot(vec3 pos, vec3 vel, int source, int damage)
{
	entity *e = ent_new(E_SLUG, pos.x, pos.y, pos.z);
	if (!e)
		return;
	e->vel = vel;
	e->target = source;
	e->amount = (short)damage;
	e->flying = 1;
}

/* physics */

static int box_hits(const entity *e, vec3 c)
{
	int x0 = ROUND(c.x - e->ext.x), x1 = ROUND(c.x + e->ext.x), y0 = ROUND(c.y - e->ext.y), y1 = ROUND(c.y + e->ext.y),
		z0 = ROUND(c.z - e->ext.z), z1 = ROUND(c.z + e->ext.z), x, y, z;
	if (y1 >= CH)
		return 0;
	for (x = x0; x <= x1; x++)
		for (z = z0; z <= z1; z++)
			for (y = y0; y <= y1; y++) {
				int b = world_get(x, y, z);
				if (SOLID(b))
					return 1;
			}
	return 0;
}

static void move_box(entity *e)
{
	vec3 v = e->vel, n = e->pos;
	fix grav = e->type == E_PLAYER ? 5 * TICK : 10 * TICK, step;

	if (!e->grounded)
		e->vel.y -= grav;
	step = FMUL(v.x, TICK);
	if (step) {
		n.x += step;
		if (box_hits(e, n)) {
			n.x = e->pos.x;
			e->vel.x = 0;
		}
	}
	step = FMUL(v.z, TICK);
	if (step) {
		n.z += step;
		if (box_hits(e, n)) {
			n.z = e->pos.z;
			e->vel.z = 0;
		}
	}
	step = FMUL(v.y, TICK);
	n.y += step ? step : -8;
	if (box_hits(e, n)) {
		if (v.y <= 0) {
			e->grounded = 1;
			n.y = ((e->pos.y - e->ext.y) & ~0xffff) + e->ext.y + 32768;
			if (box_hits(e, n))
				n.y = e->pos.y;
		} else
			n.y = e->pos.y;
		e->vel.y = 0;
		e->ice = world_get(ROUND(n.x), ROUND(n.y - e->ext.y - 6554), ROUND(n.z)) == B_WATER;
	} else {
		if (!step)
			n.y = e->pos.y;
		e->grounded = 0;
	}
	e->pos = n;
}

static void notify(entity *e, int attacker)
{
	entity *a = ent_find(attacker);
	if (e->type == E_BROWN) {
		if (!e->dead && e->action != A_CHASE) {
			e->target = attacker;
			e->action = A_CHASE;
			e->timer += F1;
			if (a) {
				vec3 d = vsub(e->pos, a->pos);
				fix l;
				d.y = 0;
				l = vlen(d);
				if (l) {
					e->mv.x = fx_div(d.x, l) * 5;
					e->mv.z = fx_div(d.z, l) * 5;
				}
			}
		}
	} else if (e->type == E_BLUE) {
		if (a == pe)
			e->action = A_CHASE;
	} else if (e->type == E_TURRET) {
		if (e->action != A_ATTACK) {
			e->target = attacker;
			e->action = A_ATTACK;
			e->timer += SECS(0, .5);
		}
	} else if (e->type == E_ASTRONAUT) {
		if (a == pe)
			e->friendly = 0;
		if (e->health > 0 && attacker != e->id) {
			e->target = attacker;
			e->action = A_ATTACK;
			e->timer = 0;
		}
	}
}

void ent_damage(entity *e, int amount)
{
	if (e == pe) {
		player_damage(amount);
		return;
	}
	e->health -= (short)amount;
	e->pain = F1 / 2;
	if (e->health <= 0) {
		e->health = 0;
		e->dead = 1;
		if (e->type == E_BROWN || e->type == E_TURRET || e->type == E_ITEM)
			e->gone = 1;
	} else
		e->vel.y += 2 * F1;
}

static void slug_tick(entity *s)
{
	fix l;
	vec3 tip = s->pos, n;
	int i;
	if (!s->flying)
		return;
	s->vel.y -= 5 * TICK;
	l = vlen(s->vel);
	if (l) {
		tip.x += fx_div(s->vel.x, l) / 5;
		tip.y += fx_div(s->vel.y, l) / 5;
		tip.z += fx_div(s->vel.z, l) / 5;
	}
	for (i = 0; i < MAX_ENT; i++) {
		entity *o = &ents[i];
		if (!o->type || !o->damageable || o->id == s->target || o->dead)
			continue;
		if (ABS(tip.x - o->pos.x) <= o->ext.x + 650 && ABS(tip.y - o->pos.y) <= o->ext.y + 650 &&
			ABS(tip.z - o->pos.z) <= o->ext.z + 650) {
			ent_damage(o, s->amount);
			notify(o, s->target);
			s->type = E_NONE;
			return;
		}
	}
	n = s->pos;
	n.x += FMUL(s->vel.x, TICK);
	n.y += FMUL(s->vel.y, TICK);
	n.z += FMUL(s->vel.z, TICK);
	s->pos = n;
	n.x += tip.x - s->pos.x + FMUL(s->vel.x, TICK);
	n.y += tip.y - s->pos.y + FMUL(s->vel.y, TICK);
	n.z += tip.z - s->pos.z + FMUL(s->vel.z, TICK);
	if (n.y < 0) {
		s->type = E_NONE;
		return;
	}
	{
		int b = world_get(ROUND(n.x), ROUND(n.y), ROUND(n.z));
		if (SOLID(b))
			s->flying = 0;
	}
}

static void item_tick(entity *e)
{
	vec3 d;
	fix l;
	d.x = pe->pos.x - e->pos.x;
	d.y = pe->pos.y + FIX(.9) - e->pos.y;
	d.z = pe->pos.z - e->pos.z;
	e->flying = 0;
	if (e->life > F1 / 2 && ABS(d.x) < 3 * F1 && ABS(d.y) < 3 * F1 && ABS(d.z) < 3 * F1 && (l = vlen(d)) < 3 * F1 &&
		!pl.dead && inv_has_space(&pl.inv, e->item)) {
		e->flying = 1;
		if (l < F1) {
			inv_add(&pl.inv, e->item, e->amount);
			snd_play(S_PICKUP);
			e->type = E_NONE;
			return;
		}
		d.y -= FIX(.3);
		l = vlen(d);
		if (l) {
			e->vel.x = fx_div(d.x, l) * 5;
			e->vel.y = fx_div(d.y, l) * 5;
			e->vel.z = fx_div(d.z, l) * 5;
		}
	} else if (e->grounded)
		e->vel.x = e->vel.z = 0;
}

static void friction(entity *e)
{
	fix k = e->ice ? FIX(.99) : FIX(.95);
	if (e->action != A_NONE || !e->grounded)
		return;
	e->vel.x = FMUL(e->vel.x, k);
	if (ABS(e->vel.x) < FIX(.05))
		e->vel.x = 0;
	e->vel.z = FMUL(e->vel.z, k);
	if (ABS(e->vel.z) < FIX(.05))
		e->vel.z = 0;
}

void ent_tick(void)
{
	int i;
	for (i = 0; i < MAX_ENT; i++) {
		entity *e = &ents[i];
		if (!e->type || e->type == E_MINILIGHT)
			continue;
		if (e->type == E_SLUG) {
			slug_tick(e);
			continue;
		}
		if (e != pe && !world_loaded(ROUND(e->pos.x), ROUND(e->pos.z)))
			continue;
		switch (e->type) {
		case E_PLAYER:
			player_tick();
			break;
		case E_ITEM:
			item_tick(e);
			break;
		case E_GREEN:
		case E_BROWN:
			friction(e);
			break;
		}
		if (!e->type)
			continue;
		if (e->type == E_ITEM && e->grounded && !e->flying && !e->vel.y) {
			int b = world_get(ROUND(e->pos.x), ROUND(e->pos.y - e->ext.y - 6554), ROUND(e->pos.z));
			if (!SOLID(b))
				e->grounded = 0;
			continue;
		}
		move_box(e);
	}
}

/* behaviour */

static entity *nearest_mob(entity *me, fix max)
{
	entity *best = 0;
	fix bd = max;
	int i;
	for (i = 1; i < MAX_ENT; i++) {
		entity *o = &ents[i];
		fix d;
		if (o == me || !(o->type >= E_GREEN && o->type <= E_ASTRONAUT))
			continue;
		if (ABS(o->pos.x - me->pos.x) > bd || ABS(o->pos.z - me->pos.z) > bd)
			continue;
		d = vlen(vsub(o->pos, me->pos));
		if (d < bd) {
			bd = d;
			best = o;
		}
	}
	return best;
}

static void turn_to(entity *e, entity *t, fix dt)
{
	int d = (int)(fx_atan2(t->pos.x - e->pos.x, t->pos.z - e->pos.z) - e->yaw), m = MULS(ANGDEG(100), dt, 15);
	e->yaw += (ang)CLAMP(d, -m, m);
}

static void hop(entity *e, fix lo, fix hi, fix speed)
{
	e->action = A_MOVE;
	e->timer += SECS(1, 4);
	e->vel.y += rnd_fix(lo, hi);
	e->mv = heading(e->yaw, speed);
	snd_play_at(S_ALIENJUMP, e->pos);
}

static void rotate_some(entity *e, int chance_left, fix hi)
{
	e->action = chance_left ? A_LEFT : A_RIGHT;
	e->timer += rnd_fix(0, hi);
}

static void green_think(entity *e, fix dt)
{
	if (e->dead) {
		e->vel.x = e->vel.z = 0;
		e->roll = MIN(e->roll + 50 * dt, 90 * F1);
		if (!e->dropped) {
			ent_drop(I_BIOGEL, rnd_int(1, 3), e->pos, 2);
			e->dropped = 1;
		}
		return;
	}
	if (e->timer <= 0) {
		e->mv.x = e->mv.z = 0;
		if (e->action == A_NONE) {
			fix c = rnd_unit();
			if (!e->grounded)
				e->timer += F1;
			else if (c < FIX(.3))
				hop(e, 4 * F1, 10 * F1, 5 * F1);
			else if (c < FIX(.7))
				rotate_some(e, c < FIX(.5), F1 / 2);
			else if (c < FIX(.9))
				hop(e, 4 * F1, 10 * F1, F1 / 2);
		} else {
			e->action = A_NONE;
			e->timer += SECS(2, 6);
		}
	}
	if (e->action == A_LEFT)
		e->yaw -= (ang)MULS(ANGDEG(175), dt, 16);
	else if (e->action == A_RIGHT)
		e->yaw += (ang)MULS(ANGDEG(175), dt, 16);
	else if (e->action == A_MOVE) {
		e->vel.x = e->mv.x;
		e->vel.z = e->mv.z;
	}
}

static void brown_think(entity *e, fix dt)
{
	entity *t;
	if (e->timer <= 0) {
		if (e->action == A_NONE) {
			fix c = rnd_unit();
			e->mv.x = e->mv.z = 0;
			if (!e->grounded)
				e->timer += F1;
			else if (c < FIX(.3))
				hop(e, 4 * F1, 8 * F1, 6 * F1);
			else if (c < FIX(.7))
				rotate_some(e, c < FIX(.5), F1 / 2);
			else if (c < FIX(.9)) {
				if (!world_ms.creative && vlen(vsub(pe->pos, e->pos)) < 15 * F1) {
					e->target = pe->id;
					e->action = A_CHASE;
					e->timer += SECS(0, .5);
				} else
					hop(e, 4 * F1, 8 * F1, FIX(.6));
			}
		} else if (e->action == A_CHASE) {
			fix d;
			e->mv.x = e->mv.z = 0;
			t = ent_find(e->target);
			if (!t || t->dead || (d = vlen(vsub(t->pos, e->pos))) > 50 * F1) {
				e->action = A_NONE;
				e->timer += F1;
				return;
			}
			if (d < 5 * F1) {
				snd_play_at(S_BLOCKBREAK, e->pos);
				ent_damage(t, 25);
				e->type = E_NONE;
				explode(e->pos);
				return;
			}
			e->mv = heading(e->yaw, 10 * F1);
			e->timer += SECS(1, 1.5);
		} else {
			e->action = A_NONE;
			e->timer += SECS(2, 6);
		}
	}
	if (e->action == A_LEFT)
		e->yaw -= (ang)MULS(ANGDEG(150), dt, 16);
	else if (e->action == A_RIGHT)
		e->yaw += (ang)MULS(ANGDEG(150), dt, 16);
	else if (e->action == A_MOVE || e->action == A_CHASE) {
		e->vel.x = e->mv.x;
		e->vel.z = e->mv.z;
	}
	if (e->action == A_CHASE) {
		if ((t = ent_find(e->target)))
			turn_to(e, t, dt);
		else {
			e->action = A_NONE;
			e->timer += F1;
		}
	}
}

static void walker_think(entity *e, fix dt)
{
	if (e->dead) {
		e->action = A_NONE;
		e->vel.x = e->vel.z = 0;
		if (e->type == E_BLUE && e->steal_item) {
			ent_drop(e->steal_item, e->steal_amount, e->pos, 2);
			e->steal_item = 0;
		}
		e->roll = MIN(90 * e->dead_for, 90 * F1);
		if (e->dead_for > F1)
			e->roll = 90 * F1;
		return;
	}
	if (e->timer <= 0) {
		if (e->action == A_NONE) {
			fix c = rnd_unit();
			if (c < FIX(.3)) {
				e->action = A_MOVE;
				e->timer += SECS(5, 10);
				e->mv = heading(e->yaw, F1);
				if (e->type == E_BLUE && !world_ms.creative && !e->steal_item && !pl.dead &&
					vlen(vsub(pe->pos, e->pos)) < (e->level * 12 + 25) * F1)
					e->action = A_CHASE;
			} else if (c < FIX(.7))
				rotate_some(e, c < FIX(.5), 3 * F1);
			else if (c < FIX(.9)) {
				e->action = A_MOVE;
				e->timer += SECS(1, 6);
				e->mv = heading(e->yaw, F1);
				e->vel.y += 4 * F1;
			} else
				e->timer += SECS(0, 3);
		} else {
			e->action = A_NONE;
			e->timer += SECS(2, 13);
			e->walk = 0;
			e->vel.x = e->vel.z = 0;
		}
	}
	if (e->action == A_LEFT)
		e->yaw -= (ang)MULS(ANGDEG(25), dt, 16);
	else if (e->action == A_RIGHT)
		e->yaw += (ang)MULS(ANGDEG(25), dt, 16);
	else if (e->action == A_MOVE) {
		e->walk += dt;
		e->vel.x = e->mv.x;
		e->vel.z = e->mv.z;
	} else if (e->action == A_CHASE) {
		vec3 d = vsub(pe->pos, e->pos);
		fix l;
		d.y = 0;
		l = vlen(d);
		if (l < FIX(.8)) {
			stack *s = &pl.inv.inv[0][rnd_int(0, 9)];
			ang a = rnd();
			fix r = SECS(48, 60);
			e->steal_item = s->item;
			e->steal_amount = s->amount;
			s->item = I_NONE;
			s->amount = 0;
			e->action = A_NONE;
			e->pos.x += FMUL(r, fx_cos(a));
			e->pos.z += FMUL(r, fx_sin(a));
			e->pos.y += 40 * F1;
			show_alert("An item was stolen!");
			snd_play(S_TELEPORT);
			return;
		}
		e->vel.x = 4 * fx_div(d.x, l);
		e->vel.z = 4 * fx_div(d.z, l);
		e->yaw = fx_atan2(d.x, d.z);
		e->walk += dt;
	}
}

static void shoot_at(entity *e, entity *t, fix speed)
{
	vec3 d = vsub(t->pos, e->pos), v;
	fix l = vlen(d), sp = l ? fx_div(d.y, l) : 0, cp = fx_sqrt(F1 - FMUL(sp, sp));
	v = heading(e->yaw, FMUL(speed, cp));
	v.y = FMUL(speed, sp) + 2 * F1;
	ent_shoot(e->pos, v, e->id, e->level * 8 + 20);
	snd_play_at(S_LASERGUN, e->pos);
}

static void astronaut_think(entity *e, fix dt)
{
	entity *t;
	if (e->dead) {
		e->walk = 0;
		e->vel.x = e->vel.z = 0;
		e->roll = MIN(e->roll + 50 * dt, 90 * F1);
		if (!e->dropped) {
			ent_drop(I_DISK + rnd_int(0, 18), 1, e->pos, 2);
			e->dropped = 1;
		}
		return;
	}
	if (e->timer <= 0) {
		if (e->action == A_NONE) {
			fix c, reach = (e->level * 15 + 30) * F1 / 2;
			int i;
			e->mv.x = e->mv.z = 0;
			for (i = 1; i < MAX_ENT; i++)
				if (ents[i].type == E_ITEM && ents[i].item == I_GOLD && vlen(vsub(ents[i].pos, e->pos)) < FIX(7.5)) {
					ents[i].type = E_NONE;
					e->friendly = 1;
					break;
				}
			c = rnd_unit();
			if (c < FIX(.33)) {
				e->action = A_MOVE;
				e->timer += SECS(1, 4);
				e->mv = heading(e->yaw, 10 * F1);
				t = nearest_mob(e, reach);
				if (t && rnd_unit() < (e->friendly ? FIX(.85) : FIX(.5)) &&
					!(t->type == E_ASTRONAUT && (!e->friendly || t->friendly))) {
					e->target = t->id;
					e->action = A_ATTACK;
				}
			} else if (c < FIX(.7))
				rotate_some(e, c < FIX(.5), F1);
			else if (c < FIX(.9)) {
				e->action = A_MOVE;
				e->timer += SECS(1, 4);
				e->vel.y += SECS(4, 10);
				e->mv = heading(e->yaw, F1);
			}
		} else if (e->action == A_ATTACK) {
			fix d, sp;
			ang a = e->yaw;
			t = ent_find(e->target);
			if (!t || t->dead || (d = vlen(vsub(t->pos, e->pos))) > 50 * F1) {
				e->action = A_NONE;
				e->timer += F1;
				e->mv.x = e->mv.z = 0;
				return;
			}
			if (rnd_unit() < FIX(.1))
				e->vel.y += SECS(2, 8) + e->level * F1 / 2;
			sp = (e->level + 10) * F1;
			if (d <= 15 * F1)
				a += 0x80000000u + (ang)MULS(ANGDEG(45), rnd_fix(-F1, F1), 16);
			e->mv = heading(a, sp);
			shoot_at(e, t, rnd_fix(20 * F1, (20 + e->level * 6) * F1));
			e->timer += 3 * F1 / (e->level + 1) + SECS(0, .8);
		} else {
			e->action = A_NONE;
			e->timer += SECS(2, 6);
		}
	}
	if (e->action == A_LEFT) {
		e->yaw -= (ang)MULS(ANGDEG(100), dt, 16);
		e->walk += dt / 2;
	} else if (e->action == A_RIGHT) {
		e->yaw += (ang)MULS(ANGDEG(100), dt, 16);
		e->walk += dt / 2;
	} else if (e->action == A_MOVE) {
		vec3 d = vsub(e->pos, e->last);
		d.y = 0;
		if (e->walk > F1 / 10 && vlen(d) < FMUL(vlen(e->mv), dt) / 2) {
			e->action = rnd() & 1 ? A_LEFT : A_RIGHT;
			e->mv.x = -e->mv.x * 3 / 10;
			e->mv.z = -e->mv.z * 3 / 10;
		}
		e->walk += 2 * dt;
	} else if (e->action == A_ATTACK) {
		e->walk += 2 * dt;
		if ((t = ent_find(e->target)))
			turn_to(e, t, dt);
		else {
			e->action = A_NONE;
			e->timer += F1;
		}
	} else {
		e->mv.x = e->mv.z = 0;
		e->walk = FMUL(e->walk, FIX(.98));
	}
	e->vel.x = e->mv.x;
	e->vel.z = e->mv.z;
	e->last = e->pos;
}

static void turret_think(entity *e, fix dt)
{
	entity *t;
	if (e->timer <= 0) {
		if (e->action == A_NONE) {
			fix c = rnd_unit();
			if (!e->grounded)
				e->timer += F1;
			else if (c < FIX(.3)) {
				t = nearest_mob(e, (e->level + 1) * 15 * F1);
				if (t) {
					e->target = t->id;
					e->timer += SECS(0, .5);
					e->action = A_ATTACK;
				} else
					e->timer += SECS(1, 4);
			} else if (c < FIX(.7))
				rotate_some(e, c < FIX(.5), F1 / 2);
			else if (c < FIX(.9))
				e->timer += SECS(1, 4);
		} else if (e->action == A_ATTACK) {
			t = ent_find(e->target);
			if (!t || t->dead || vlen(vsub(t->pos, e->pos)) > 50 * F1) {
				e->action = A_NONE;
				e->timer += F1;
				return;
			}
			shoot_at(e, t, rnd_fix(10 * F1, (10 + e->level * 3) * F1));
			e->timer += fx_div(3 * F1, e->level * FIX(.3) + F1) + SECS(0, .8);
		} else {
			e->action = A_NONE;
			e->timer += SECS(2, 6);
		}
	}
	if (e->action == A_LEFT)
		e->yaw -= (ang)MULS(ANGDEG(100), dt, 16);
	else if (e->action == A_RIGHT)
		e->yaw += (ang)MULS(ANGDEG(100), dt, 16);
	else if (e->action == A_ATTACK) {
		if ((t = ent_find(e->target)))
			turn_to(e, t, dt);
		else {
			e->action = A_NONE;
			e->timer += F1;
		}
	}
}

void ent_think(fix dt)
{
	int i;
	for (i = 1; i < MAX_ENT; i++) {
		entity *e = &ents[i];
		if (!e->type || e->type == E_MINILIGHT)
			continue;
		if (e->type == E_ITEM || e->type == E_SLUG) {
			if (!e->flying)
				e->life += dt;
			if (e->type == E_ITEM && e->grounded)
				e->bob += dt;
			else
				e->bob = 0;
			if (e->life > (e->type == E_ITEM ? 120 : 15) * F1)
				e->type = E_NONE;
			continue;
		}
		if (!world_loaded(ROUND(e->pos.x), ROUND(e->pos.z)))
			continue;
		e->pain = MAX(e->pain - dt, 0);
		if (e->dead) {
			e->dead_for += dt;
			if (e->gone || e->dead_for > 4 * F1) {
				e->type = E_NONE;
				continue;
			}
		} else
			e->timer -= dt;
		switch (e->type) {
		case E_GREEN:
			green_think(e, dt);
			break;
		case E_BROWN:
			brown_think(e, dt);
			break;
		case E_BLUE:
		case E_GIRAFFE:
			walker_think(e, dt);
			break;
		case E_ASTRONAUT:
			astronaut_think(e, dt);
			break;
		case E_TURRET:
			turret_think(e, dt);
			break;
		}
	}
}

static int surface(chunk_t *c, int x, int z)
{
	int y = 65;
	while (y < CH - 1 && c->blocks[CIDX(x, y, z)] != B_AIR)
		y++;
	return y;
}

void ent_wildlife(chunk_t *c, int first_time)
{
	static mt64 r;
	static const struct {
		u8 type, lo, hi, extra;
	} kinds[4] = {{E_BROWN, 1, 2, 0}, {E_GIRAFFE, 1, 5, 1}, {E_GREEN, 2, 4, 0}, {E_ASTRONAUT, 1, 3, 1}};
	u32 w = (u32)world_ms.wildlife, chance[4];
	int k, j;
	if (!first_time)
		return;
	mt_seed(&r, world_ms.seed ^ ((u64)(long long)c->cx * 73856093ull) ^ ((u64)(long long)c->cz * 19349663ull));
	chance[0] = w * 1006633u;                                    /* level * 3/8 / 16 */
	chance[1] = chance[2] = chance[3] = w * 536871u + 13421773u; /* (level * 0.2 + 0.05) / 16 */
	for (k = 0; k < 4; k++) {
		int bx, bz, n;
		if (mt_frac(&r) >= chance[k])
			continue;
		bx = mt_int(&r, 0, 22);
		bz = mt_int(&r, 0, 22);
		n = mt_int(&r, kinds[k].lo, kinds[k].hi) + kinds[k].extra;
		for (j = 0; j < n; j++) {
			int x = bx + mt_int(&r, 0, 9), z = bz + mt_int(&r, 0, 9);
			entity *e =
				ent_new(kinds[k].type, ((c->cx << 5) + x) << 16,
						(surface(c, x, z) + (kinds[k].type == E_ASTRONAUT ? 2 : 1)) << 16, ((c->cz << 5) + z) << 16);
			if (e) {
				e->yaw = rnd();
				if (e->type == E_GREEN)
					e->health = (short)rnd_int(18, 42);
			}
		}
	}
}

static void wave(int type, int level, int count, fix dist)
{
	ang a = rnd();
	int bx, bz, i;
	if (count <= 0 || ent_count() >= 61)
		return;
	bx = ROUND(pe->pos.x + FMUL(2 * dist, fx_cos(a)));
	bz = ROUND(pe->pos.z + FMUL(2 * dist, fx_sin(a)));
	for (i = 0; i < count; i++) {
		int x = bx + rnd_int(-5, 5), z = bz + rnd_int(-5, 5);
		chunk_t *c = chunk_at(x >> 5, z >> 5);
		entity *e;
		if (!c)
			return;
		e = ent_new(type, x << 16, (surface(c, x & 31, z & 31) + 2) << 16, z << 16);
		if (!e)
			return;
		e->level = (u8)level;
		e->yaw = rnd();
		if (type == E_GREEN)
			e->health = (short)rnd_int(18, 42);
	}
}

void ent_event(void)
{
	fix alpha = SECS(1, 5), mob = alpha / 10;
	int lim = (alpha >> 16) - 1;
	if (rnd_unit() < mob + F1 / 2)
		wave(E_ASTRONAUT, rnd_int(0, lim), rnd_int(2, 4), SECS(5, 25));
	if (rnd_unit() < mob)
		wave(E_BLUE, rnd_int(0, lim), 1, SECS(2, 12));
	if (rnd_unit() < mob / 2)
		wave(E_BROWN, 0, rnd_int(0, 2), SECS(5, 15));
	if (rnd_unit() < mob / 2)
		wave(E_GREEN, 0, rnd_int(0, 5), SECS(5, 15));
}

entity *ent_minilight_at(int x, int y, int z)
{
	int i;
	for (i = 1; i < MAX_ENT; i++)
		if (ents[i].type == E_MINILIGHT && ROUND(ents[i].pos.x) == x && ROUND(ents[i].pos.y) == y &&
			ROUND(ents[i].pos.z) == z)
			return &ents[i];
	return 0;
}
void ent_minilight_removed(int x, int y, int z)
{
	entity *e = ent_minilight_at(x, y, z);
	if (e)
		e->type = E_NONE;
}

static rgb tinted(int r, int g, int b, fix pain, fix lum)
{
	rgb c;
	int keep = 65536 - pain;
	c.r = (u8)((r * lum) >> 16);
	c.g = (u8)((FMUL(g * lum >> 8, keep)) >> 8);
	c.b = (u8)((FMUL(b * lum >> 8, keep)) >> 8);
	return c;
}

static void around(mat34 *m, fix x, fix y, fix z, int axis, ang a)
{
	m_translate(m, x, y, z);
	m_rotate(m, axis, a);
	m_translate(m, -x, -y, -z);
}
#define DEG(f) ((ang)(MULS(f, 11930465, 16)))

static void part(int model, const mat34 *root, fix x, fix y, fix z, fix px, fix py, fix pz, int axis, fix roll, fix hy,
				 ang swing, fix sx, fix sy, fix sz, rgb c)
{
	mat34 m = *root;
	m_translate(&m, x, y, z);
	if (roll)
		around(&m, px, py, pz, axis, DEG(roll));
	if (swing) {
		if (hy)
			around(&m, 0, hy, 0, 0, swing);
		else
			m_rotate(&m, 0, swing);
	}
	m_scale(&m, sx, sy, sz);
	gfx_model(model, &m, SPACE_WORLD, c);
}

static void draw_astronaut(entity *e, const mat34 *base, fix lum)
{
	static const u8 cols[5][3] = {{255, 255, 255}, {217, 255, 217}, {217, 217, 255}, {255, 217, 217}, {255, 255, 153}};
	const u8 *k = cols[MIN(e->level, 4)];
	rgb c = e->friendly ? tinted(k[0] / 2, 255, k[2] / 2, e->pain, lum) : tinted(k[0], k[1], k[2], e->pain, lum);
	ang sw = (ang)MULS(ANGDEG(12), sin30(MULS(e->walk, 683565276, 16)), 30);
	fix r = e->roll;
	mat34 m = *base;
	m_scale(&m, FIX(.82), FIX(.82), FIX(.82));
#define P(q) FIX(q)
	part(M_ASTRONAUT_LIMB, &m, P(-.35), P(-1.25), 0, P(.6), P(-.35), P(-.5), 2, r, P(.75), 0u - sw, P(.325), P(.75),
		 P(.325), c);
	part(M_ASTRONAUT_LIMB, &m, P(.35), P(-1.25), 0, P(-.1), P(-.35), P(-.5), 2, r, P(.75), sw, P(.325), P(.75), P(.325),
		 c);
	part(M_ASTRONAUT_LIMB, &m, P(.75), P(.4), 0, P(-.5), P(-2.0), P(-.5), 2, r, 0, 0, P(.175), P(.625), P(.175), c);
	part(M_ASTRONAUT_LIMB, &m, P(-.75), P(.9), P(.625), P(1.05), P(-2.5), P(-.5), 2, r, 0, 0u - ANGDEG(90), P(.175),
		 P(.625), P(.175), c);
	part(M_ASTRONAUT_PISTOL, &m, P(-.75), P(1.2), P(1.3), P(1.05), P(-2.8), P(-.5), 2, r, 0, 0, P(.2), P(.2), P(.45),
		 c);
	part(M_ASTRONAUT_BODY, &m, 0, P(.2), 0, P(.25), P(-1.8), P(-.5), 2, r, 0, 0, P(.6), P(.75), P(.6), c);
	part(M_ASTRONAUT_HEAD, &m, 0, P(1.45), 0, P(.25), P(-3.05), P(-.5), 2, r, 0, 0, P(.5), P(.5), P(.5), c);
	part(M_ASTRONAUT_BACKPACK, &m, 0, P(.7), P(-.975), P(.25), P(-2.3), P(-.5), 2, r, 0, 0, P(.6), P(.65), P(.375), c);
}

static void swing(entity *e, fix amp, fix speed)
{
	if (e->action == A_MOVE || e->action == A_CHASE)
		e->spread = MULS(amp, sin30(MULS(FMUL(e->walk, speed), 683565276, 16)), 30);
	else
		e->spread = ABS(e->spread) > FIX(1) ? FMUL(e->spread, FIX(.97)) : 0;
}

static void draw_giraffe(entity *e, const mat34 *m, rgb c)
{
	fix r = e->roll;
	ang s;
	swing(e, 12 * F1, 3 * F1);
	s = DEG(e->spread);
	part(M_GIRAFFE_LEG, m, P(-.25), P(1.1), P(.5), P(.25), P(-1.8), P(-.5), 2, r, 0, 0u - s, P(.125), P(1.1), P(.125),
		 c);
	part(M_GIRAFFE_LEG, m, P(.25), P(1.1), P(.5), P(-.25), P(-1.6), P(-.5), 2, r, 0, s, P(.125), P(1.1), P(.125), c);
	part(M_GIRAFFE_LEG, m, P(-.25), P(1.0), P(-.5), P(.25), P(-1.8), P(.5), 2, r, 0, s, P(.125), P(1.0), P(.125), c);
	part(M_GIRAFFE_LEG, m, P(.25), P(1.0), P(-.5), P(-.25), P(-1.6), P(.5), 2, r, 0, 0u - s, P(.125), P(1.0), P(.125),
		 c);
	part(M_GIRAFFE_BODY, m, 0, P(1.3), 0, 0, P(-1.8), 0, 2, r, 0, 0u - ANGDEG(15), P(.5), P(.375), P(.575), c);
	part(M_GIRAFFE_NECK, m, 0, P(2.1), P(.75), 0, P(-2.6), 0, 2, r, 0, ANGDEG(15) + DEG(e->spread / 6), P(.125), P(1.0),
		 P(.125), c);
}

static void draw_blue(entity *e, const mat34 *m, rgb c)
{
	fix r = e->roll;
	ang s;
	swing(e, FIX(22.5), e->action == A_CHASE ? 6 * F1 : 3 * F1);
	s = DEG(e->spread);
	part(M_BLUE_MOB_LEG, m, P(-.25), P(-.5), 0, P(.25), P(-1.0), P(.25), 0, r, 0, s, P(.25), P(.5), P(.25), c);
	part(M_BLUE_MOB_LEG, m, P(.25), P(-.5), 0, P(-.25), P(-1.0), P(.25), 0, r, 0, 0u - s, P(.25), P(.5), P(.25), c);
	part(M_BLUE_MOB_BODY, m, 0, P(.5), 0, 0, P(-2.0), P(.25), 0, r, 0, 0, P(.5), P(1.0), P(.25), c);
}

static void draw_slug(entity *e, mat34 *m)
{
	fix l = vlen(e->vel);
	if (l) {
		m_rotate(m, 1, fx_atan2(e->vel.x, e->vel.z));
		m_rotate(m, 0, 0u - fx_atan2(e->vel.y, fx_sqrt(MAX(FMUL(e->vel.x, e->vel.x) + FMUL(e->vel.z, e->vel.z), 0))));
	}
	m_scale(m, FIX(.05), FIX(.05), FIX(.05));
	gfx_model(M_SLUG_BOX, m, SPACE_WORLD, rgb_white);
}

static void draw_item(entity *e, mat34 *m)
{
	fix b = FIX(.1) + MULS(FIX(.08), sin30(MULS(2 * e->bob, 683565276, 16)), 30),
		s = item_is_sprite(e->item) ? FIX(.2) : FIX(.15);
	m->t.y += b;
	if (!ITEM_BLOCK(e->item) || e->item == I_MINILIGHT || (e->item >= I_TURRET_T1 && e->item <= I_TURRET_T3)) {
		m_rotate(m, 1, fx_atan2(pe->pos.x - e->pos.x, pe->pos.z - e->pos.z));
		m_translate(m, 0, -s, 0);
		m_scale(m, s, s, s);
		gfx_item_card(e->item, m, SPACE_WORLD, rgb_white);
	} else {
		m_rotate(m, 1, (ang)MULS(ANGDEG(36), e->bob, 16));
		m_scale(m, s, s, s);
		gfx_block(item_block[e->item], m, SPACE_WORLD, rgb_white);
	}
}

static void draw_minilight(entity *e, mat34 *m)
{
	fix o = F1 / 2 - F1 / 64, w = F1 / 6, t = F1 / 64;
	m->t.x -= e->nx * o;
	m->t.y -= e->ny * o;
	m->t.z -= e->nz * o;
	m_scale(m, e->nx ? t : w, e->ny ? t : w, e->nz ? t : w);
	gfx_block(B_LIGHT, m, SPACE_WORLD, rgb_white);
}

void ent_draw(void)
{
	int i;
	fix s = fx_sin((ang)light_phase() * 357913941u + ANGDEG(5)), lum = CLAMP(s, FIX(.8), F1);
	for (i = 1; i < MAX_ENT; i++) {
		entity *e = &ents[i];
		mat34 m;
		rgb c;
		vec3 d;
		if (!e->type)
			continue;
		d = vsub(e->pos, cam_pos);
		if (ABS(d.x) > (fog_far + 3) << 16 || ABS(d.z) > (fog_far + 3) << 16)
			continue;
		if (FMUL(d.x, cam_fwd.x) + FMUL(d.y, cam_fwd.y) + FMUL(d.z, cam_fwd.z) < -3 * F1)
			continue;
		m_identity(&m);
		m.t = e->pos;
		c = tinted(255, 255, 255, e->pain, lum);
		switch (e->type) {
		case E_SLUG:
			draw_slug(e, &m);
			continue;
		case E_ITEM:
			draw_item(e, &m);
			continue;
		case E_MINILIGHT:
			draw_minilight(e, &m);
			continue;
		}
		m_rotate(&m, 1, e->yaw);
		switch (e->type) {
		case E_GREEN:
			if (e->roll)
				m_rotate(&m, 2, DEG(e->roll));
			m_scale(&m, F1 / 2, F1 / 2, F1 / 2);
			gfx_model(M_GREEN_MOB_BOX, &m, SPACE_WORLD, c);
			break;
		case E_BROWN:
			m_scale(&m, F1 / 2, F1 / 4, F1 / 2);
			gfx_model(M_BROWN_MOB_BOX, &m, SPACE_WORLD, c);
			break;
		case E_TURRET:
			c = e->level == 0   ? c
				: e->level == 2 ? tinted(217, 217, 255, e->pain, lum)
								: tinted(255, 255, 153, e->pain, lum);
			m_scale(&m, F1 / 2, F1 / 2, F1 / 2);
			gfx_model(M_TURRET_BOX, &m, SPACE_WORLD, c);
			break;
		case E_BLUE:
			draw_blue(e, &m, c);
			break;
		case E_GIRAFFE:
			draw_giraffe(e, &m, c);
			break;
		case E_ASTRONAUT:
			draw_astronaut(e, &m, lum);
			break;
		}
	}
}
