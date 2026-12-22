/* Port of chunk_generation.cpp. Keep the order of the random draws.
 * Trees and veins stay in float, the rounding matters. */
#include "worldgen.h"
#include "tables.h"

void (*gen_yield)(void);
#define YIELD()          \
	do {                 \
		if (gen_yield)   \
			gen_yield(); \
	} while (0)

static mt64 rng;
static u8 *chunk;

#define INCHUNK(x, y, z) ((u32)(x) < CS && (u32)(z) < CS && (u32)(y) < CH)

static float unitf(void)
{
	u64 v = mt_next(&rng);
	float r = (float)((u32)(v >> 32) | ((u32)v != 0)) * (1.0f / 4294967296.0f);
	return r < 1.0f ? r : 0.99999994f;
}
/* double precision in the original */
static float blob_radius(void) /* 1..5 */
{
	u64 v = mt_next(&rng), t = ((u64)1 << 61) + (v >> 1); /* (1 + 4u) * 2^61, u = v / 2^64 */
	return (float)((u32)(t >> 32) | ((u32)t != 0)) * (1.0f / 536870912.0f);
}
static float blob_pitch(void) /* 0..2 pi */
{
	u64 v = mt_next(&rng), t = (v >> 32) * 3373259521u + (((u64)(u32)v * 3373259521u) >> 32);
	return (float)((u32)(t >> 32) | ((u32)t != 0)) * (1.0f / 536870912.0f);
}
static float rangef(float a, float b)
{
	return unitf() * (b - a) + a;
}
#define rint(a, b) mt_int(&rng, a, b)
#define TWO_PI 6.2831855f
static float sinf30(float a)
{
	return (float)sin30((ang)(long long)(a * 683565275.576431632)) * (1.0f / 1073741824.0f);
}
static float cosf30(float a)
{
	return (float)cos30((ang)(long long)(a * 683565275.576431632)) * (1.0f / 1073741824.0f);
}

static float sqrtf_(float v)
{
	union {
		float f;
		u32 u;
	} c;
	int e;
	u32 m;
	if (v <= 0)
		return 0;
	c.f = v;
	e = (int)(c.u >> 23) - 127;
	m = (c.u & 0x7fffff) | 0x800000;
	if (e & 1) {
		m <<= 1;
		e--;
	}
	{
		u64 n = (u64)m << 25; /* root has 25 bits: round to 24 */
		u32 r = isqrt64(n);
		c.u = (u32)((e >> 1) + 127) << 23;
		r = (r + 1) >> 1;
		c.u += r - 0x800000;
	}
	return c.f;
}

/* noise */

static u64 splitmix(u64 *x)
{
	u64 z;
	*x += 0x9E3779B97F4A7C15ULL;
	z = *x;
	z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
	z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
	return z ^ (z >> 31);
}

/* (0.5 - x^2 - y^2)^4 * grad; x, y 4.28, result 4.28 */
static int corner(int h, int x, int y)
{
	int t = (1 << 27) - MULS(x, x, 28) - MULS(y, y, 28), g;
	if (t <= 0)
		return 0;
	t = MULS(t, t, 26); /* 2.30 */
	t = MULS(t, t, 30);
	g = (h & 1 ? -x : x) + (h & 2 ? -2 * y : 2 * y);
	return MULS(t, g, 30);
}

#define G28 56727087               /* (3 - sqrt 3) / 6 in 4.28 */
static int simplex(u32 xs, u32 ys) /* skewed coordinates, 8.24 modulo 256 */
{
	int i = xs >> 24, j = ys >> 24, i1;
	int u = (int)(xs & 0xffffff) << 4, v = (int)(ys & 0xffffff) << 4;
	int t = MULS(u + v, G28, 28), x0 = u - t, y0 = v - t, n;
	i1 = x0 > y0;
	n = corner(noise_perm[i + noise_perm[j]], x0, y0);
	n += corner(noise_perm[i + i1 + noise_perm[j + 1 - i1]], x0 - (i1 << 28) + G28, y0 - ((1 - i1) << 28) + G28);
	n += corner(noise_perm[i + 1 + noise_perm[j + 1]], x0 - (1 << 28) + 2 * G28, y0 - (1 << 28) + 2 * G28);
	return n; /* times 40 gives -1..1 */
}

/* frequency/32 * (1 + F) and frequency/32 * F, 8.56 */
#include "noise_consts.h"

void generate_height_map(u8 *hm, int cx, int cz, u64 seed)
{
	static const int amp[4] = {16384, 11469, 8028, 5620}; /* 0.7^n, 2.14 */
	u64 ox = (u32)splitmix(&seed), oz = (u32)splitmix(&seed);
	long long bx = (long long)cx * CS + (long long)ox, bz = (long long)cz * CS + (long long)oz;
	int o, x, z;
	static int acc[CS * CS];

	for (x = 0; x < CS * CS; x++)
		acc[x] = 0;
	for (o = 0; o < 4; o++) {
		u64 a = noise_a[o], b = noise_b[o];
		u64 xs = (u64)bx * a + (u64)bz * b, ys = (u64)bx * b + (u64)bz * a;
		int *p = acc;
		for (x = 0; x < CS; x++, xs += a, ys += b) {
			u64 xx = xs, yy = ys;
			for (z = 0; z < CS; z++, xx += b, yy += a)
				*p++ += MULS(simplex((u32)(xx >> 32), (u32)(yy >> 32)), amp[o], 14);
			YIELD();
		}
	}
	/* (40 n / 2.533 + 1) / 2 * 36 + 48 */
	for (x = 0; x < CS * CS; x++)
		hm[x] = (u8)(66 + (MULS(acc[x], HEIGHT_SCALE, 28) >> 16));
}

/* low-pass both ways, float because of the rounding on flat ground */
static void smooth_line(u8 *p, int step, float al, float be)
{
	float f = p[0];
	int i;
	for (i = 1; i < CS; i++) {
		p += step;
		f = al * f + be * (float)*p;
		*p = (u8)(int)f;
	}
}

static void erode(u8 *hm, float al)
{
	float be = 1 - al;
	int i;
	for (i = 0; i < CS; i++)
		smooth_line(hm + i, CS, al, be);
	YIELD();
	for (i = 0; i < CS; i++)
		smooth_line(hm + i + CS * (CS - 1), -CS, al, be);
	YIELD();
	for (i = 0; i < CS; i++)
		smooth_line(hm + CS * i + CS - 1, -1, al, be);
	YIELD();
	for (i = 0; i < CS; i++)
		smooth_line(hm + CS * i, 1, al, be);
	YIELD();
}

/* structures */

static const signed char dirs[6][3] = {{0, -1, 0}, {1, 0, 0}, {0, 1, 0}, {-1, 0, 0}, {0, 0, 1}, {0, 0, -1}}; /* x z y */
static const u8 dir_map[6][4] = {{1, 3, 4, 5}, {0, 2, 4, 5}, {1, 3, 4, 5}, {0, 2, 4, 5}, {0, 1, 2, 3}, {0, 1, 2, 3}};

static void crystal(float radius, int x, int z, int y, int len, int type, int depth, int dir)
{
	int i, n;
	if (len <= 0 || radius < 0.1f || depth <= 0)
		return;
	for (i = 0; i < len; i++) {
		x += dirs[dir][0];
		z += dirs[dir][1];
		y += dirs[dir][2];
		if (INCHUNK(x, y, z) && chunk[CIDX(x, y, z)] == B_AIR)
			chunk[CIDX(x, y, z)] = (u8)type;
	}
	n = (int)radius;
	for (i = 1; i < n; i++) {
		int nd = dir_map[dir][(i + rint(0, 3)) % 4];
		crystal(radius * 0.8f, x, z, y, len - 1, type, depth - 1, nd);
	}
}

static void ball(float x, float y, float z, int lo, int hi, float r2, int block, int bulb)
{
	int i, j, k, n = hi - lo;
	int xi[12], yi[12], zi[12];
	float dx[12], dy[12], dz[12];
	for (i = 0; i < n; i++) {
		if (bulb < 0) {
			xi[i] = (int)(x + (float)(lo + i));
			yi[i] = (int)(y + (float)(lo + i));
			zi[i] = (int)(z + (float)(lo + i));
		} else {
			xi[i] = (int)x + lo + i;
			yi[i] = (int)y + lo + i;
			zi[i] = (int)z + lo + i;
		}
		dx[i] = (float)xi[i] - x;
		dx[i] *= dx[i];
		dy[i] = (float)yi[i] - y;
		dy[i] *= dy[i];
		dz[i] = (float)zi[i] - z;
		dz[i] *= dz[i];
	}
	for (i = 0; i < n; i++) {
		if ((u32)xi[i] >= CS || dx[i] > r2)
			continue;
		for (j = 0; j < n; j++) {
			float s;
			if ((u32)zi[j] >= CS)
				continue;
			s = dx[i] + dz[j];
			if (s > r2)
				continue;
			for (k = 0; k < n; k++)
				if ((u32)yi[k] < CH && s + dy[k] <= r2)
					chunk[CIDX(xi[i], yi[k], zi[j])] = (u8)(bulb > 0 && lo + k != 0 ? bulb : block);
		}
	}
}

static void step_dir(float *x, float *y, float *z, float vx, float vy, float vz)
{
	float len = sqrtf_(vx * vx + vz * vz + vy * vy);
	if (len == 0.0f) {
		*x += 0.5f;
		return;
	}
	*x += vx / len * 0.5f;
	*z += vz / len * 0.5f;
	*y += vy / len * 0.5f;
}

static void green_branch(float angle, int bx, int by, int bz)
{
	float x = (float)bx, z = (float)bz, y = (float)by;
	float vx = 0.5f * cosf30(angle), vz = 0.5f * sinf30(angle), vy, left, r;
	vy = 2.5f * rangef(0.8f, 1.2f);
	vy *= sinf30(rangef(-0.2f, 0.2f) + 2.0943952f);
	left = (float)rint(12, 17);
	for (;;) {
		do {
			if (left <= 0.0f)
				return;
			step_dir(&x, &y, &z, vx, vy, vz);
			left -= 0.5f;
		} while (!(y < 126.0f) || y < 2.0f);
		vy -= 0.125f;
		r = left < 0.4f ? 1.2f : 0.8f;
		ball(x, y, z, (int)(-r - 2.0f), (int)(r + 2.0f), r * r, left < 0.4f ? B_LIGHT : B_MOON_LEAF, -1);
		YIELD();
	}
}

static void spiral_branch(float angle, int bx, int by, int bz)
{
	float x = (float)bx, z = (float)bz, y = (float)by;
	float lat = 0.5f * sinf30(rangef(-0.2f, 0.2f) + 2.0943952f), left = rangef(10.0f, 25.0f), da = rangef(0.1f, 0.6f);
	while (left > 0.0f) {
		float sp, ve, r;
		left -= 0.5f;
		sp = sinf30(angle) * 0.5f;
		ve = cosf30(angle) * 0.5f;
		angle += da;
		step_dir(&x, &y, &z, ve, lat, sp);
		r = left < 0.1f ? 1.2f : 0.8f;
		ball(x, y, z, (int)(-r - 2.0f), (int)(r + 2.0f), r * r, left < 0.1f ? B_LIGHT : B_MOON_WOOD, 0);
		YIELD();
	}
}

static void color_branch(float angle, int bx, int by, int bz)
{
	static const u8 bulbs[3] = {B_SULPHUR_ORE, B_FELDSPAR, B_CHALCHANTHITE};
	int bulb = bulbs[rint(0, 2)];
	float x = (float)bx, z = (float)bz, y = (float)by, left, lat, dl, da;
	left = rangef(18.0f, 25.0f);
	lat = rangef(0.25f, 0.75f);
	lat *= sinf30(rangef(-0.2f, 0.2f) + 2.0943952f);
	dl = rangef(0.03f, 0.09f);
	da = rangef(-0.125f, 0.125f);
	for (;;) {
		float r = 0.75f;
		do {
			if (left <= 0.0f)
				return;
			angle += da;
			step_dir(&x, &y, &z, cosf30(angle) * 0.5f, lat, sinf30(angle) * 0.5f);
			left -= 0.5f;
		} while (y < 2.0f || y >= 126.0f);
		if (left <= 0.0f)
			r = rangef(1.5f, 2.25f);
		lat += dl;
		if (left > 0.0f)
			ball(x, y, z, (int)(-r - 2), (int)(r + 2), r * r, B_MOON_BARK, 0);
		else
			ball(x, y, z, (int)(-r - 2), (int)(r + 2), r * r, B_LIGHT, bulb);
		YIELD();
	}
}

static void vein(float x, float y, float z, float radius, float pitch, int length, int block, int depth)
{
	float angle;
	if (radius < 0.1f || depth <= 0)
		return;
	angle = rangef(0.0f, 2.0f * 3.1415926f);
	while (radius >= 0.1f && depth > 0) {
		float lp = pitch;
		while (length > 0) {
			float step = radius * 0.5f;
			lp += rangef(-0.05f, 0.05f);
			angle += rangef(-0.05f, 0.05f);
			x += cosf30(angle) * step;
			z += sinf30(angle) * step;
			y += sinf30(lp) * step;
			length -= MAX(1, (int)radius);
			if (y < 2.0f || y >= 126.0f)
				continue;
			if (unitf() < 0.035f)
				vein(x, y, z, radius * 0.8f, lp, (int)((float)length * 0.45f), block, depth - 1);
			if (radius <= 1.0f) {
				int xi = (int)x, zi = (int)z, yi = (int)y;
				if (INCHUNK(xi, yi, zi) && chunk[CIDX(xi, yi, zi)] != B_AIR)
					chunk[CIDX(xi, yi, zi)] = (u8)block;
			} else {
				float r = radius + unitf();
				int ri = (int)r, r2 = (int)(r * r), i, j, k, xi[14], zi[14], yi[8];
				for (i = -ri; i <= ri; i++) {
					xi[i + ri] = (int)(x + (float)i);
					zi[i + ri] = (int)(z + (float)i);
				}
				for (i = 0; i <= ri; i++)
					yi[i] = (int)(y + (float)i);
				for (i = -ri; i <= ri; i++) {
					if ((u32)xi[i + ri] >= CS)
						continue;
					for (j = -ri; j <= ri; j++) {
						int s = i * i + j * j;
						if (s > r2 || (u32)zi[j + ri] >= CS)
							continue;
						for (k = 0; k <= ri && s + k * k <= r2; k++) {
							u8 *p;
							if ((u32)yi[k] >= CH)
								continue;
							p = &chunk[CIDX(xi[i + ri], yi[k], zi[j + ri])];
							if (*p != B_AIR)
								*p = (u8)block;
						}
					}
				}
			}
			YIELD();
		}
		radius *= 0.8f;
		length = (int)((float)length * 0.45f);
		depth--;
	}
}

static void shaft(int radius, int mx, int mz, int my, int length, int depth, int dir)
{
	int dx = dirs[dir][0], dz = dirs[dir][1], dy = dirs[dir][2], len, i, h, v;
	if (length <= 0 || radius <= 0 || depth <= 0)
		return;
	len = dir <= 3 ? length : 2 * length;
	for (i = 0; i < len; i++) {
		for (h = -radius - 1; h <= radius + 1; h++)
			for (v = -radius - 1; v <= radius + 1; v++) {
				int x = mx, z = mz, y = my, he, ve;
				u8 *p;
				if (dy) {
					x += h;
					z += v;
				} else if (dx) {
					y += v;
					z += h;
				} else {
					y += v;
					x += h;
				}
				if (!INCHUNK(x, y, z))
					continue;
				he = ABS(h) == radius + 1;
				ve = ABS(v) == radius + 1;
				p = &chunk[CIDX(x, y, z)];
				if (!he && !ve)
					*p = B_AIR;
				else if (((!h && ve) || (!v && he)) && *p != B_AIR)
					*p = unitf() > 0.01f ? B_POLYMER : B_LIGHT;
			}
		mx += dx;
		mz += dz;
		my += dy;
		YIELD();
	}
	if (INCHUNK(mx, my, mz))
		chunk[CIDX(mx, my, mz)] = unitf() > 0.01f ? B_POLYMER : B_LIGHT;
	for (i = 0; i < radius; i++) {
		int o = radius + 1, nd = dir_map[dir][(i + rint(0, 3)) % 4];
		shaft(radius - 1, mx - o * dx, mz - o * dz, my - o * dy, len - 1, depth - 1, nd);
	}
}

/* cover * (r1*r2 - bias) * scale */
static void trees(const u8 *hm, float cover, float bias, float scale, void (*branch)(float, int, int, int), int sink)
{
	float a = unitf(), b = unitf();
	int n = (int)(cover * (a * b - bias) * scale), i, j;
	n = (int)((float)n * (1.0f / 16.0f));
	for (i = 0; i < n; i++) {
		int x = rint(4, 27), z = rint(4, 27), y = hm[z + CS * x];
		if (chunk[CIDX(x, y, z)] == B_TOPSOIL) {
			int nb = rint(2, 4);
			float an = rangef(0.0f, TWO_PI);
			for (j = 0; j < nb; j++) {
				an += TWO_PI / (float)nb;
				branch(an, x, y - sink, z);
			}
		}
	}
}

void generate_chunk(u8 *blocks, int cx, int cz, const moon_settings *ms)
{
	static u8 hm[CS * CS];
	static const u8 minerals[7] = {B_SHALE_GRAVEL, B_MAGNETITE,    B_ALUMINUM_ORE, B_TITANIUM_ORE,
								   B_GOLD_ORE,     B_NOTCHIUM_ORE, B_BLUE_CRYSTAL};
	static const short weights[7] = {160, 120, 100, 90, 60, 40, 10};
	float rough = (float)ms->roughness / 100.0f, cover = (float)ms->tree_cover / 100.0f;
	int i, j, x, z, y, n;
	u8 *p;

	chunk = blocks;
	mt_seed(&rng, ms->seed ^ ((u64)(long long)cx * 73856093ull) ^ ((u64)(long long)cz * 19349663ull));
	YIELD();
	generate_height_map(hm, cx, cz, ms->seed);
	erode(hm, 0.6f + rough * (0.02f - 0.6f));

	if (unitf() < 0.18f) {
		int r = rint(8, 15), px, pz;
		float ro = (float)r, ri = ro * 0.75f;
		px = rint(r, CS - 1 - r);
		pz = rint(r, CS - 1 - r);
		for (x = px - r; x <= px + r; x++) {
			for (z = pz - r; z <= pz + r; z++) {
				int d2 = (x - px) * (x - px) + (z - pz) * (z - pz);
				float d, t, h;
				if (d2 > r * r)
					continue;
				d = sqrtf_((float)d2);
				if (d < ri) {
					t = d / ri;
					t *= t;
				} else
					t = 1.0f - (d - ri) / (ro - ri);
				h = (float)hm[z + CS * x] + (ro * t) / 4.0f;
				hm[z + CS * x] = (u8)(int)(h < 126.0f ? h : 126.0f);
			}
			YIELD();
		}
	}

	/* rock, 5 gravel, 3 dirt, topsoil (sand and ice below 64) */
	p = blocks;
	for (x = 0; x < CS; x++) {
		for (z = 0; z < CS; z++, p += CH) {
			int h = hm[z + CS * x];
			for (y = 0; y < h - 8; y++)
				p[y] = B_ROCK;
			for (; y < h - 3; y++)
				p[y] = B_GRAVEL;
			for (; y < h; y++)
				p[y] = B_DIRT;
			for (; y < CH; y++) {
				if (y < 64)
					p[y] = y < h + 3 ? B_SAND : B_WATER;
				else
					p[y] = y == h ? B_TOPSOIL : B_AIR;
			}
		}
		YIELD();
	}

	n = (int)((float)rint(0, 200) * 0.0625f);
	for (i = 0; i < n; i++) {
		int b, len;
		float pi, ra;
		x = rint(4, 27);
		z = rint(4, 27);
		y = rint(5, hm[z + CS * x] - 6);
		b = unitf() <= 0.5f ? B_GRAVEL : B_DIRT;
		len = rint(5, 26);
		pi = blob_pitch();
		ra = blob_radius(); /* right to left, like GCC */
		vein((float)x, (float)y, (float)z, ra, pi, len, b, 3);
	}

	/* index 0 is never picked, same as the original */
	{
		float a = unitf(), b = unitf();
		n = (int)(a * b * 900.0f + 100.0f);
		n = (int)((float)n * 0.0625f);
	}
	for (i = 0; i < n; i++) {
		int cut = rint(0, 579), rem = 580, k = 0, cnt;
		float pi;
		for (j = 0; j < 7 && rem >= cut; j++) {
			rem -= weights[j];
			k++;
		}
		k = MIN(k, 6);
		cnt = (int)((float)weights[k] * 0.125f * unitf() + 3.0f);
		x = rint(4, 27);
		z = rint(4, 27);
		y = rint(5, hm[z + CS * x] + 5);
		pi = rangef(0.0f, TWO_PI);
		vein((float)x, (float)y, (float)z, 0.5f, pi, cnt, minerals[k], 3);
	}

	trees(hm, cover, 0.1f, 140.0f, green_branch, 1);
	trees(hm, cover, 0.2f, 100.0f, spiral_branch, 0);
	trees(hm, cover, 0.4f, 80.0f, color_branch, 0);

	if (unitf() < 0.05f) {
		static const u8 types[3] = {B_SULPHUR_CRYSTAL, B_BORON_CRYSTAL, B_BLUE_CRYSTAL}, cw[3] = {65, 30, 5};
		int r = rint(0, 99), rem = 100, k = 0, len;
		float w;
		while (rem > r) {
			rem -= cw[k];
			if (rem > r)
				k++;
		}
		x = rint(4, 27);
		z = rint(4, 27);
		y = hm[z + CS * x];
		w = rangef(2.0f, 4.0f);
		len = rint(2, 4);
		crystal(w, x, z, y, len, types[k], (int)w, 4);
	}

	if (unitf() < 0.025f)
		shaft(3, CS / 2, CS / 2, hm[CS / 2 + CS * (CS / 2)] + 1, 15, 3, 5);
}
