/* inventory, crafting, input */
#include "game.h"
#include <nuon/joystick.h>
#include <string.h>

/* items */

int item_is_disk(int i)
{
	return i >= I_DISK && i <= I_DISK18;
}
int item_is_sprite(int i)
{
	return i == I_MECHANISM || i == I_BATTERY || i == I_ENERGY_ORB || i == I_POWER_CRYSTAL || i == I_ADHESIVE ||
		   i == I_MAGNET || i == I_BIOGEL || i == I_GOLD || i == I_CAMERA || item_is_disk(i) ||
		   (i >= I_JETPACK_T1 && i <= I_JETPACK_T3) || i == I_MEDKIT || i == I_CHRONOBOOSTER || i == I_CHRONOWINDER;
}

void inv_default(inventory *v, int creative)
{
	static const u8 set[5][10] = {
		{I_DRILL_T3, I_SLUG_PISTOL_T3, I_MEDKIT, I_DISK, I_CHRONOBOOSTER, I_CHRONOWINDER, I_CAMERA, 0, 0, 0},
		{I_SNOW, I_ZIRCON_ORE, I_SULPHUR_CRYSTAL, I_SULPHUR_ORE, I_TITANIUM, I_TITANIUM_ORE, I_TOPSOIL, I_XENOSTONE,
		 I_ZIRCON_ORE, I_MINILIGHT},
		{I_MOON_WOOD, I_NEPTUNIUM, I_NOTCHIUM, I_NOTCHIUM_ORE, I_PHOSPHATE, I_POLYMER, I_QUARTZ_ORE, I_ROCK,
		 I_SHALE_GRAVEL, I_SILVER_ORE},
		{I_GLASS, I_GOLD_ORE, I_GRANITE, I_GRAPHITE, I_GRAVEL, I_LIGHT, I_MAGNETITE, I_MOLYBDENUM_ORE, I_MOON_BARK,
		 I_MOON_LEAF},
		{I_ALUMINUM, I_ALUMINUM_ORE, I_AMETHYST_ORE, I_BERYLLIUM, I_BLUE_CRYSTAL, I_BORON_CRYSTAL, I_CALCITE, I_CARBON,
		 I_CHALCHANTHITE, I_FELDSPAR}};
	int r, c;
#define PUT(s, i) ((s).item = i, (s).amount = 1)
	memset(v, 0, sizeof *v);
	if (creative) {
		for (r = 0; r < 5; r++)
			for (c = 0; c < 10; c++)
				if (set[r][c])
					PUT(v->inv[r][c], set[r][c]);
		PUT(v->suit[0], I_JETPACK_T3);
		PUT(v->suit[1], I_ENERGY_ORB);
	} else {
		PUT(v->inv[0][0], I_DRILL_T1);
		PUT(v->inv[0][2], I_SLUG_PISTOL_T1);
		PUT(v->inv[0][3], I_MEDKIT);
		PUT(v->inv[0][4], I_DISK);
		PUT(v->inv[0][9], I_CAMERA);
		PUT(v->suit[0], I_JETPACK_T1);
		PUT(v->suit[1], I_BATTERY);
	}
}

/* search order of the original: hotbar, then the rows from the top */
static stack *slot_n(inventory *v, int n)
{
	return n < 10 ? &v->inv[0][n] : &v->inv[5 - n / 10][n % 10];
}

int inv_has_space(const inventory *v, int item)
{
	int r, c;
	for (r = 0; r < 5; r++)
		for (c = 0; c < 10; c++)
			if (!v->inv[r][c].item || (v->inv[r][c].item == item && ITEM_STACKS(item)))
				return 1;
	return 0;
}

int inv_add(inventory *v, int item, int amount)
{
	int n;
	stack *s;
	if (ITEM_STACKS(item))
		for (n = 0; n < 50; n++) {
			s = slot_n(v, n);
			if (s->item == item) {
				s->amount += (short)amount;
				return 1;
			}
		}
	for (n = 0; n < 50; n++) {
		s = slot_n(v, n);
		if (!s->item) {
			s->item = (u8)item;
			s->amount = (short)amount;
			return 1;
		}
	}
	return 0;
}

int inv_recipe(const inventory *v)
{
	int r, i, j, have = 0, first = -1;
	for (i = 0; i < 9; i++)
		if (v->asm_in[i].item) {
			have++;
			if (first < 0)
				first = i;
		}
	if (!have)
		return -1;
	for (r = 0; r < RECIPE_COUNT; r++) {
		const recipe_t *q = &recipes[r];
		int need = 0, ok = 1;
		for (i = 0; i < q->n; i++)
			need += q->in[i].item != I_NONE;
		if (need != have)
			continue;
		if (q->ordered) {
			int o = q->n == 9 ? 0 : first;
			for (j = 0; j < q->n && o + j < 9; j++) {
				const stack *s = &v->asm_in[o + j];
				if (s->item != q->in[j].item || (s->item && s->amount < q->in[j].amount)) {
					ok = 0;
					break;
				}
			}
		} else
			for (j = 0; j < q->n && ok; j++) {
				for (i = 0; i < 9; i++)
					if (v->asm_in[i].item == q->in[j].item && v->asm_in[i].amount >= q->in[j].amount)
						break;
				if (i == 9)
					ok = 0;
			}
		if (ok)
			return r;
	}
	return -1;
}

void inv_refresh_output(inventory *v)
{
	int r = inv_recipe(v);
	v->asm_out.item = r < 0 ? I_NONE : recipes[r].out.item;
	v->asm_out.amount = r < 0 ? 0 : recipes[r].out.amount;
}

int inv_craft(inventory *v, int to_hand)
{
	int r = inv_recipe(v), i, j;
	const recipe_t *q;
	if (r < 0)
		return 0;
	q = &recipes[r];
	if (to_hand ? v->held.item && (v->held.item != q->out.item || !ITEM_STACKS(q->out.item))
				: !inv_has_space(v, q->out.item))
		return 0;
	if (q->ordered) {
		for (i = 0; q->n < 9 && i < 9 && !v->asm_in[i].item; i++)
			;
		for (j = 0; j < q->n && i < 9; j++, i++)
			if (v->asm_in[i].item)
				v->asm_in[i].amount -= q->in[j].amount;
	} else
		for (i = 0; i < 9; i++)
			for (j = 0; j < q->n; j++)
				if (v->asm_in[i].item == q->in[j].item) {
					v->asm_in[i].amount -= q->in[j].amount;
					break;
				}
	for (i = 0; i < 9; i++)
		if (v->asm_in[i].amount <= 0) {
			v->asm_in[i].item = I_NONE;
			v->asm_in[i].amount = 0;
		}
	if (to_hand) {
		v->held.item = q->out.item;
		v->held.amount += q->out.amount;
	} else
		inv_add(v, q->out.item, q->out.amount);
	inv_refresh_output(v);
	snd_play(S_CRAFT);
	return 1;
}

void inv_click(inventory *v, stack *s, int right, int creative)
{
	stack t;
	if (s == &v->asm_out) {
		inv_craft(v, 1);
		return;
	}
	if (!v->held.item) {
		if (!s->item)
			return;
		if (!right) {
			v->held = *s;
			s->item = I_NONE;
			s->amount = 0;
		} else {
			int n = MAX(s->amount / 2, 1);
			v->held.item = s->item;
			v->held.amount = (short)n;
			s->amount -= (short)n;
			if (s->amount <= 0) {
				s->item = I_NONE;
				s->amount = 0;
			}
		}
	} else if (!s->item || (s->item == v->held.item && ITEM_STACKS(s->item))) {
		int fresh = !s->item, n = right ? 1 : v->held.amount;
		s->item = v->held.item;
		s->amount += (short)n;
		if (!right || !creative)
			v->held.amount -= (short)n;
		if (v->held.amount <= 0) {
			v->held.item = I_NONE;
			v->held.amount = 0;
		}
		if (s == &v->scan && fresh)
			snd_play(S_DING);
	} else {
		t = *s;
		*s = v->held;
		v->held = t;
		if (s == &v->scan)
			snd_play(S_DING);
	}
	inv_refresh_output(v);
}

/* controller
 *
 *  C buttons   walk and strafe (WASD)          D-pad / stick   look (mouse)
 *  A           mine, punch, shoot (left)       R               place, use (right)
 *  B           jump, hold for jetpack (space)  L               next hotbar slot
 *  L + C left/right  previous/next slot        L + C down      drop one (Q)
 *  NUON        inventory (E)                   START           pause (Esc)
 */
input_t in;

static int ramp(int cur, int dir, fix dt)
{
	int step = (dt * 320) >> 16, target = dir * 128;
	if (!dir)
		return 0;
	if ((cur > 0) != (dir > 0) || !cur)
		cur = dir * 40;
	return dir > 0 ? MIN(cur + step, target) : MAX(cur - step, target);
}

void input_poll(int menu, fix dt)
{
	static u32 prev;
	static int lx, ly, l_used, l_time;
	u32 b = Buttons(_Controller[1]);
	int sx = JoyXAxis(_Controller[1]), sy = JoyYAxis(_Controller[1]), chord;
	inventory *v = &pl.inv;

	in.held = b;
	in.hit = b & ~prev;
	chord = (b & JOY_L) != 0;
	in.mine = (b & JOY_A) != 0;
	in.mine_hit = (in.hit & JOY_A) != 0;
	in.use = (b & JOY_R) != 0;
	in.use_hit = (in.hit & JOY_R) != 0;
	in.jump = (b & JOY_B) != 0;
	in.jump_hit = (in.hit & JOY_B) != 0;
	in.move_x = in.move_z = 0;
	if (!chord) {
		in.move_x = (b & JOY_C_RIGHT ? 127 : 0) - (b & JOY_C_LEFT ? 127 : 0);
		in.move_z = (b & JOY_C_UP ? 127 : 0) - (b & JOY_C_DOWN ? 127 : 0);
	}
	lx = ramp(lx, (b & JOY_RIGHT ? 1 : 0) - (b & JOY_LEFT ? 1 : 0), dt);
	ly = ramp(ly, (b & JOY_DOWN ? 1 : 0) - (b & JOY_UP ? 1 : 0), dt);
	in.look_x = lx;
	in.look_y = ly;
	if (ABS(sx) > 14)
		in.look_x = CLAMP(sx, -127, 127);
	if (ABS(sy) > 14)
		in.look_y = CLAMP(-sy, -127, 127);
	if (!menu && pl.control) {
		if (in.hit & JOY_L) {
			l_used = 0;
			l_time = 0;
		}
		if (chord) {
			l_time += dt;
			if (in.hit & JOY_C_RIGHT) {
				v->sel = (v->sel + 1) % 10;
				l_used = 1;
			}
			if (in.hit & JOY_C_LEFT) {
				v->sel = (v->sel + 9) % 10;
				l_used = 1;
			}
			if (in.hit & JOY_C_DOWN) {
				stack *s = &v->inv[0][v->sel];
				l_used = 1;
				if (s->item) {
					vec3 p = cam_pos;
					entity *e;
					p.x += cam_fwd.x;
					p.y += cam_fwd.y;
					p.z += cam_fwd.z;
					e = ent_drop(s->item, 1, p, 0);
					if (e) {
						e->vel.x = 4 * cam_fwd.x;
						e->vel.y = 4 * cam_fwd.y;
						e->vel.z = 4 * cam_fwd.z;
					}
					if (!world_ms.creative && --s->amount < 1) {
						s->item = I_NONE;
						s->amount = 0;
					}
				}
			}
		} else if ((prev & JOY_L) && !l_used && l_time < 32768)
			v->sel = (v->sel + 1) % 10;
	}
	prev = b;
}
