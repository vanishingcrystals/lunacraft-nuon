#include "world.h"
#ifdef __nuon__
#include <string.h>
#endif

chunk_t *slots;
moon_settings world_ms;
int chunks_explored;
void (*chunk_ready_cb)(chunk_t *c, int first_time);

static chunk_t *map[64];
static page *free_pages;
static int pages_left;
static int ccx, ccz, cur_moon, centered;

/* edit log, replayed when a chunk is regenerated; shared by all moons */
#define MAX_EDITS 24576
#define EHASH 1024
typedef struct {
	short cx, cz;
	u16 pos;
	u8 y, b;
	short next;
	u8 moon, pad;
} edit;
static edit edits[MAX_EDITS];
static short ehash[EHASH];
static int nedits;
static short efree = -1;
#define MAX_SEEN 4096
static u32 seen[MAX_SEEN];

#define EH(m, x, z) ((((x) * 73 + (z) * 179 + (m) * 37)) & (EHASH - 1))

static void log_edit(int x, int y, int z, int b)
{
	int cx = x >> 5, cz = z >> 5, h = EH(cur_moon, cx, cz), i;
	u16 pos = (u16)((x & 31) | ((z & 31) << 5));
	for (i = ehash[h]; i >= 0; i = edits[i].next)
		if (edits[i].pos == pos && edits[i].y == y && edits[i].cx == cx && edits[i].cz == cz &&
			edits[i].moon == cur_moon) {
			edits[i].b = (u8)b;
			return;
		}
	if (efree >= 0) {
		i = efree;
		efree = edits[i].next;
	} else if (nedits < MAX_EDITS)
		i = nedits++;
	else
		return;
	edits[i].cx = (short)cx;
	edits[i].cz = (short)cz;
	edits[i].pos = pos;
	edits[i].y = (u8)y;
	edits[i].b = (u8)b;
	edits[i].moon = (u8)cur_moon;
	edits[i].next = ehash[h];
	ehash[h] = (short)i;
}

void world_forget_moon(int moon)
{
	int h, i;
	for (h = 0; h < EHASH; h++) {
		short *p = &ehash[h];
		while ((i = *p) >= 0) {
			if (edits[i].moon == moon) {
				*p = edits[i].next;
				edits[i].next = efree;
				efree = (short)i;
			} else
				p = &edits[i].next;
		}
	}
	for (i = 0; i < MAX_SEEN; i++)
		if (seen[i] && (int)(seen[i] >> 30) == moon)
			seen[i] = 1;
}

static int mark_seen(int cx, int cz) /* 1 the first time */
{
	u32 key = ((u32)cur_moon << 30) | (((u32)(cx + 8192) & 0x3fff) << 15) | (((u32)(cz + 8192) & 0x3fff) << 1) | 1;
	int h = (int)((key * 0x9E3779B1u) >> 20), n;
	for (n = 0; n < 64; n++, h = (h + 1) & (MAX_SEEN - 1)) {
		if (seen[h] == key)
			return 0;
		if (!seen[h]) {
			seen[h] = key;
			chunks_explored++;
			return 1;
		}
	}
	return 0;
}

chunk_t *chunk_at(int cx, int cz)
{
	chunk_t *c = map[(cx & 7) | ((cz & 7) << 3)];
	return c && c->cx == cx && c->cz == cz && c->state == 2 ? c : 0;
}

int world_loaded(int x, int z)
{
	return chunk_at(x >> 5, z >> 5) != 0;
}

int world_get(int x, int y, int z)
{
	chunk_t *c;
	if ((u32)y >= CH)
		return y < 0 ? B_ROCK : B_AIR;
	c = chunk_at(x >> 5, z >> 5);
	return c ? c->blocks[CIDX(x & 31, y, z & 31)] : B_ROCK;
}

static void scan_column(chunk_t *c, int x, int z)
{
	const u8 *p = c->blocks + CIDX(x, 0, z);
	int i = x + (z << 5), y;
	for (y = 0; y < CH - 1 && OPAQUE(p[y]); y++)
		;
	c->lo[i] = (u8)y;
	for (y = CH - 1; y > 0 && p[y] == B_AIR; y--)
		;
	c->hi[i] = (u8)y;
	for (; y >= 0 && !OPAQUE(p[y]); y--)
		;
	c->top[i] = (u8)(y + 1);
}

static const signed char side[6][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 0, 1}, {0, 0, -1}, {0, 1, 0}, {0, -1, 0}};

static void update_emitter(chunk_t *c, int x, int y, int z)
{
	int b = c->blocks[CIDX(x, y, z)], i, open = 0;
	u16 pos = (u16)(x | (z << 5));
	for (i = 0; i < c->nemit; i++)
		if (c->emit[i].pos == pos && c->emit[i].y == y) {
			c->emit[i] = c->emit[--c->nemit];
			break;
		}
	if (b == B_MINILIGHT)
		open = 0x80;
	else if (b == B_LIGHT) {
		for (i = 0; i < 6; i++) {
			int nx = x + side[i][0], ny = y + side[i][1], nz = z + side[i][2], n;
			if ((u32)ny >= CH)
				continue;
			/* missing neighbours count as open */
			n = ((nx | nz) & ~31) ? B_AIR : c->blocks[CIDX(nx, ny, nz)];
			if (!OPAQUE(n))
				open |= 1 << i;
		}
	}
	if (open && c->nemit < MAX_EMIT) {
		emitter *e = &c->emit[c->nemit++];
		e->pos = pos;
		e->y = (u8)y;
		e->open = (u8)open;
	}
}

static void dirty_sections(int x0, int z0, int x1, int z1, int level)
{
	int sx, sz;
	for (sx = x0 >> 4; sx <= x1 >> 4; sx++)
		for (sz = z0 >> 4; sz <= z1 >> 4; sz++) {
			chunk_t *c = chunk_at(sx >> 1, sz >> 1);
			if (c) {
				section *s = &c->sec[(sx & 1) | ((sz & 1) << 1)];
				if (s->dirty < level)
					s->dirty = (u8)level;
			}
		}
}

void world_set(int x, int y, int z, int b)
{
	chunk_t *c = chunk_at(x >> 5, z >> 5);
	int lx = x & 31, lz = z & 31, i, old, oldtop, ne, glow;
	if (!c || y <= 0 || y >= CH)
		return;
	i = lx + (lz << 5);
	old = c->blocks[CIDX(lx, y, lz)];
	if (old == b)
		return;
	oldtop = c->top[i];
	ne = c->nemit;
	c->blocks[CIDX(lx, y, lz)] = (u8)b;
	log_edit(x, y, z, b);
	scan_column(c, lx, lz);
	glow = old == B_LIGHT || old == B_MINILIGHT || b == B_LIGHT || b == B_MINILIGHT;
	update_emitter(c, lx, y, lz);
	for (i = 0; i < 6; i++) {
		int nx = lx + side[i][0], ny = y + side[i][1], nz = lz + side[i][2];
		if (((nx | nz) & ~31) || (u32)ny >= CH)
			continue;
		if (c->blocks[CIDX(nx, ny, nz)] == B_LIGHT) {
			update_emitter(c, nx, ny, nz);
			glow = 1;
		}
	}
	dirty_sections(x - 1, z - 1, x + 1, z + 1, 2);
	if (glow || ne != c->nemit || oldtop != c->top[lx + (lz << 5)])
		dirty_sections(x - 9, z - 9, x + 9, z + 9, 1);
}

/* light */

static short ring_off[144][2];
static u8 ring_end[9]; /* offsets at distance d are ring_off[ring_end[d-1] .. ring_end[d]-1] */

static void init_rings(void)
{
	int d, x, z, n = 0;
	for (d = 1; d <= 8; d++) {
		for (x = -d; x <= d; x++)
			for (z = -d; z <= d; z++)
				if (ABS(x) + ABS(z) == d) {
					ring_off[n][0] = (short)x;
					ring_off[n][1] = (short)z;
					n++;
				}
		ring_end[d] = (u8)n;
	}
}

#define TW 34
static u8 tops[TW * TW];
static short ring_lin[144];
static struct {
	short x, y, z;
	u8 open;
} near_em[160];
static int nnear;

static int glow_level(int dx, int dy, int dz, int open)
{
	int d = ABS(dx) + ABS(dy) + ABS(dz), l;
	if (d > 9)
		return 0;
	if (open == 0x80)
		return 9 - d;
	l = 0;
	if (dx)
		l |= dx > 0 ? 1 : 2;
	if (dz)
		l |= dz > 0 ? 4 : 8;
	if (dy)
		l |= dy > 0 ? 16 : 32;
	if (l & open)
		return MIN(10 - d, 9);
	return d ? MAX(8 - d, 0) : 0;
}

static int cell_light(const u8 *t, int x, int y, int z) /* section-local x, z; sky << 4 | glow */
{
	int sky, d, i, glow = 0;
	if (y >= t[0])
		sky = 9;
	else {
		sky = 9 - (t[0] - y);
		if (sky < 0)
			sky = 0;
		for (d = 1; d <= 8 && 9 - d > sky; d++)
			for (i = ring_end[d - 1]; i < ring_end[d]; i++) {
				int h = t[ring_lin[i]] - y, l = 9 - d - (h > 0 ? h : 0);
				if (l > sky)
					sky = l;
			}
	}
	for (i = 0; i < nnear; i++) {
		int dy = y - near_em[i].y;
		if (dy < 10 && dy > -10) {
			int l = glow_level(x - near_em[i].x, dy, z - near_em[i].z, near_em[i].open);
			if (l > glow)
				glow = l;
		}
	}
	return (sky << 4) | glow;
}

/* meshing */

#define TMPQ 1200
static quad tmpq[7][TMPQ];
static int tmpn[7];
/* face mask: 0 for none, else tile | light << 8 | flags; dir is kept separately in bit 18 */
static u32 mask[SEC * CH];

static void emit_quad(int dir, int x, int y, int z, int w, int h, u32 key)
{
	int t = key & 0x10000 ? 6 : dir;
	quad *q;
	if (tmpn[t] >= TMPQ)
		return;
	q = &tmpq[t][tmpn[t]++];
	q->w0 = (u32)(x | (z << 5) | (y << 10) | ((w - 1) << 18) | ((h - 1) << 22) | (dir << 26));
	q->w1 = key & 0x3ffff;
}

/* 0 nothing, 1 see-through, 2 opaque */
static u8 vis[B_COUNT];

/* 0 none, 1 a's face, 2 b's face */
#define FACE(a, b) (vis[a] == vis[b] ? 0 : vis[a] > vis[b] ? 1 : 2)

static u32 face_key(int block, int which, int light)
{
	u32 k = block_tile[block][which] | ((u32)light << 8);
	if (vis[block] == 1)
		k |= 0x10000;
	if (block == B_LIGHT)
		k = (k & 0xff) | 0x9900 | 0x20000;
	return k | 0x80000000u;
}

/* greedy merge */
static void greedy(int axis, int plane, int nu, int v0, int v1, int stride)
{
	int u, v;
	for (u = 0; u < nu; u++) {
		u32 *row = mask + u * stride;
		for (v = v0; v < v1;) {
			u32 k = row[v], *r;
			int h, w, i, dir;
			if (!k) {
				v++;
				continue;
			}
			for (h = 1; h < 16 && v + h < v1 && row[v + h] == k; h++)
				;
			for (w = 1, r = row + stride; u + w < nu; w++, r += stride) {
				for (i = 0; i < h && r[v + i] == k; i++)
					;
				if (i < h)
					break;
				for (i = 0; i < h; i++)
					r[v + i] = 0;
			}
			for (i = 0; i < h; i++)
				row[v + i] = 0;
			dir = k & 0x40000 ? 1 : 0; /* 1: faces the negative side */
			if (axis == 0)
				emit_quad(D_PX + dir, plane, v, u, w, h, k);
			else if (axis == 1)
				emit_quad(D_PZ + dir, u, v, plane, w, h, k);
			else
				emit_quad(D_PY + dir, u, plane, v, w, h, k);
			v += h;
		}
	}
}

static void free_mesh(section *s)
{
	page *p = s->first, *n;
	for (; p; p = n) {
		n = p->next;
		p->next = free_pages;
		free_pages = p;
		pages_left++;
	}
	s->first = 0;
	s->built = 0;
	memset(s->n, 0, sizeof s->n);
}

static const u8 *col[18][18];
static u8 clo[18][18], chi[18][18];

static int build_section(chunk_t *c, int si)
{
	int sx = (si & 1) << 4, sz = (si >> 1) << 4, wx = (c->cx << 5) + sx, wz = (c->cz << 5) + sz;
	int x, y, z, i, ymin = CH, ymax = 0;
	section *s = &c->sec[si];
	page **link, *p;

	for (x = -9; x <= 24; x += 11)
		for (z = -9; z <= 24; z += 11)
			if (!chunk_at((wx + x) >> 5, (wz + z) >> 5))
				return 0;

	for (z = 0; z < TW; z++) {
		int gz = wz + z - 9;
		for (x = 0; x < TW;) {
			int gx = wx + x - 9, n = MIN(TW - x, 32 - (gx & 31));
			memcpy(tops + z * TW + x, chunk_at(gx >> 5, gz >> 5)->top + (gx & 31) + ((gz & 31) << 5), (unsigned)n);
			x += n;
		}
	}
	for (i = 0; i < 144; i++)
		ring_lin[i] = (short)(ring_off[i][0] + ring_off[i][1] * TW);
	nnear = 0;
	for (x = -1; x <= 1; x++)
		for (z = -1; z <= 1; z++) {
			chunk_t *k = chunk_at(c->cx + x, c->cz + z);
			if (!k)
				continue;
			for (i = 0; i < k->nemit; i++) {
				int ex = (x << 5) + (k->emit[i].pos & 31) - sx, ez = (z << 5) + (k->emit[i].pos >> 5) - sz;
				if (ex < -9 || ez < -9 || ex > 24 || ez > 24 || nnear >= 160)
					continue;
				near_em[nnear].x = (short)ex;
				near_em[nnear].z = (short)ez;
				near_em[nnear].y = k->emit[i].y;
				near_em[nnear++].open = k->emit[i].open;
			}
		}
	for (x = 0; x < 18; x++)
		for (z = 0; z < 18; z++) {
			int gx = wx + x - 1, gz = wz + z - 1;
			chunk_t *k = chunk_at(gx >> 5, gz >> 5);
			gx &= 31;
			gz &= 31;
			col[x][z] = k->blocks + CIDX(gx, 0, gz);
			clo[x][z] = k->lo[gx + (gz << 5)];
			chi[x][z] = k->hi[gx + (gz << 5)];
			if (x && z && x < 17 && z < 17) {
				ymin = MIN(ymin, clo[x][z]);
				ymax = MAX(ymax, chi[x][z]);
			}
		}
	memset(tmpn, 0, sizeof tmpn);

	/* X and Z faces; a section owns its low side */
	for (i = 0; i < 2; i++) {
		int a, u;
		for (a = 0; a < SEC; a++) {
			int y0 = CH, y1 = 0;
			for (u = 0; u < SEC; u++) {
				int ax = i ? u + 1 : a, az = i ? a : u + 1, bx = i ? u + 1 : a + 1, bz = i ? a + 1 : u + 1;
				y0 = MIN(y0, MIN(clo[ax][az], clo[bx][bz]));
				y1 = MAX(y1, MAX(chi[ax][az], chi[bx][bz]) + 1);
			}
			for (u = 0; u < SEC; u++) {
				int ax = i ? u + 1 : a, az = i ? a : u + 1, bx = i ? u + 1 : a + 1, bz = i ? a + 1 : u + 1;
				const u8 *pa = col[ax][az], *pb = col[bx][bz];
				const u8 *ta = tops + (az + 8) * TW + ax + 8, *tb = tops + (bz + 8) * TW + bx + 8;
				u32 *m = mask + u * CH;
				int l0 = MIN(clo[ax][az], clo[bx][bz]), l1 = MAX(chi[ax][az], chi[bx][bz]) + 1;
				for (y = y0; y < l0; y++)
					m[y] = 0;
				for (; y < l1; y++) {
					int ba = pa[y], bb = pb[y], f;
					m[y] = 0;
					if (ba == bb || !(f = FACE(ba, bb)))
						continue;
					if (f == 1)
						m[y] = face_key(ba, 1, ba == B_LIGHT ? 0 : cell_light(tb, bx - 1, y, bz - 1));
					else
						m[y] = face_key(bb, 1, bb == B_LIGHT ? 0 : cell_light(ta, ax - 1, y, az - 1)) | 0x40000;
				}
				for (; y < y1; y++)
					m[y] = 0;
			}
			greedy(i, a, SEC, y0, y1, CH);
		}
		if (gen_yield)
			gen_yield();
	}
	/* Y faces */
	for (y = ymin ? ymin - 1 : 0; y <= ymax && y < CH - 1; y++) {
		int any = 0;
		for (x = 0; x < SEC; x++)
			for (z = 0; z < SEC; z++) {
				const u8 *q = col[x + 1][z + 1] + y;
				int ba = q[0], bb = q[1], f;
				u32 *m = &mask[x * SEC + z];
				*m = 0;
				if (ba == bb || !(f = FACE(ba, bb)))
					continue;
				any = 1;
				if (f == 1)
					*m = face_key(ba, 0, ba == B_LIGHT ? 0 : cell_light(tops + (z + 9) * TW + x + 9, x, y + 1, z));
				else
					*m =
						face_key(bb, 2, bb == B_LIGHT ? 0 : cell_light(tops + (z + 9) * TW + x + 9, x, y, z)) | 0x40000;
			}
		if (any)
			greedy(2, y + 1, SEC, 0, SEC, SEC);
	}

	free_mesh(s);
	link = &s->first;
	p = 0;
	for (i = 0; i < 7; i++) {
		int n = tmpn[i], k = 0;
		s->n[i] = (short)n;
		while (k < n) {
			int m;
			if (!p || p->n == PAGE_QUADS) {
				if (!free_pages) {
					s->n[i] = (short)k;
					for (i++; i < 7; i++)
						s->n[i] = 0;
					goto full;
				}
				p = free_pages;
				free_pages = p->next;
				pages_left--;
				p->next = 0;
				p->n = 0;
				*link = p;
				link = &p->next;
			}
			m = MIN(n - k, PAGE_QUADS - p->n);
			memcpy(p->q + p->n, tmpq[i] + k, (unsigned)m * sizeof(quad));
			p->n += m;
			k += m;
		}
	}
full:
	s->built = 1;
	s->ymin = (u8)MAX(ymin - 1, 0);
	s->ymax = (u8)MIN(ymax + 1, CH - 1);
	return 1;
}

int world_mesh_step(int urgent_only)
{
	int i, k, best = -1, bd = 0x7fffffff;
	for (i = 0; i < SLOTS; i++) {
		if (slots[i].state != 2)
			continue;
		for (k = 0; k < 4; k++) {
			section *s = &slots[i].sec[k];
			int dx, dz, d;
			if (!s->dirty || (urgent_only && s->dirty < 2))
				continue;
			dx = slots[i].cx * 2 + (k & 1) - ccx;
			dz = slots[i].cz * 2 + (k >> 1) - ccz;
			d = dx * dx + dz * dz + (s->dirty == 2 ? 0 : 1000);
			if (d < bd) {
				bd = d;
				best = i * 4 + k;
			}
		}
	}
	if (best < 0)
		return 0;
	/* clear first, may be set again while building */
	slots[best >> 2].sec[best & 3].dirty = 0;
	build_section(&slots[best >> 2], best & 3);
	return 1;
}

/* streaming */

void world_init(u8 *block_mem, chunk_t *slot_mem, page *pages, int npages)
{
	int i;
	slots = slot_mem;
	memset(slots, 0, sizeof(chunk_t) * SLOTS);
	for (i = 0; i < SLOTS; i++)
		slots[i].blocks = block_mem + i * CHUNK_BYTES;
	free_pages = 0;
	for (i = 0; i < npages; i++) {
		pages[i].next = free_pages;
		free_pages = &pages[i];
	}
	pages_left = npages;
	for (i = 0; i < EHASH; i++)
		ehash[i] = -1;
	for (i = 0; i < B_COUNT; i++)
		vis[i] = (u8)(OPAQUE(i) ? 2 : 1);
	vis[B_AIR] = vis[B_MINILIGHT] = 0;
	vis[B_WATER] = 2;
	init_rings();
}

void world_open(int moon, const moon_settings *ms)
{
	int i, k;
	cur_moon = moon;
	world_ms = *ms;
	for (i = 0; i < SLOTS; i++) {
		for (k = 0; k < 4; k++) {
			free_mesh(&slots[i].sec[k]);
			slots[i].sec[k].dirty = 0;
		}
		slots[i].state = 0;
	}
	memset(map, 0, sizeof map);
	centered = 0;
	chunks_explored = 0;
	for (i = 0; i < MAX_SEEN; i++)
		if (seen[i] > 1 && (int)(seen[i] >> 30) == moon)
			chunks_explored++;
}

static int patch_x, patch_z;
void world_center(int x, int z)
{
	int i, k;
	ccx = (x >> 4);
	ccz = (z >> 4);
	/* 4 blocks of hysteresis */
	if (!centered || x < (patch_x << 5) - 4 || x >= (patch_x << 5) + 36)
		patch_x = x >> 5;
	if (!centered || z < (patch_z << 5) - 4 || z >= (patch_z << 5) + 36)
		patch_z = z >> 5;
	centered = 1;
	for (i = 0; i < SLOTS; i++) {
		chunk_t *c = &slots[i];
		if (c->state != 2 || (ABS(c->cx - patch_x) <= LOAD_R && ABS(c->cz - patch_z) <= LOAD_R))
			continue;
		for (k = 0; k < 4; k++) {
			free_mesh(&c->sec[k]);
			c->sec[k].dirty = 0;
		}
		if (map[(c->cx & 7) | ((c->cz & 7) << 3)] == c)
			map[(c->cx & 7) | ((c->cz & 7) << 3)] = 0;
		c->state = 0;
	}
}

int world_progress(void)
{
	int i, n = 0, k, m = 0;
	for (i = 0; i < SLOTS; i++) {
		if (slots[i].state != 2)
			continue;
		n++;
		if (ABS(slots[i].cx - patch_x) <= 1 && ABS(slots[i].cz - patch_z) <= 1)
			for (k = 0; k < 4; k++)
				m += slots[i].sec[k].built;
	}
	return (n * 60) / SLOTS + (m * 40) / 36;
}

int world_gen_step(void)
{
	int dx, dz, best = 99, bx = 0, bz = 0, i, x, z, first;
	chunk_t *c = 0;
	if (!centered)
		return 0;
	for (dx = -LOAD_R; dx <= LOAD_R; dx++)
		for (dz = -LOAD_R; dz <= LOAD_R; dz++) {
			int d = dx * dx + dz * dz;
			if (d < best && !chunk_at(patch_x + dx, patch_z + dz)) {
				best = d;
				bx = patch_x + dx;
				bz = patch_z + dz;
			}
		}
	if (best == 99)
		return 0;
	for (i = 0; i < SLOTS; i++)
		if (!slots[i].state) {
			c = &slots[i];
			break;
		}
	if (!c)
		return 0;
	c->cx = bx;
	c->cz = bz;
	c->state = 1;
	c->nemit = 0;
	generate_chunk(c->blocks, bx, bz, &world_ms);
	for (i = ehash[EH(cur_moon, bx, bz)]; i >= 0; i = edits[i].next)
		if (edits[i].cx == bx && edits[i].cz == bz && edits[i].moon == cur_moon)
			c->blocks[(edits[i].y) + ((edits[i].pos >> 5) << 7) + ((edits[i].pos & 31) << 12)] = edits[i].b;
	for (x = 0; x < CS; x++) {
		for (z = 0; z < CS; z++) {
			const u8 *p = c->blocks + CIDX(x, 0, z);
			int y, h;
			scan_column(c, x, z);
			for (y = 1, h = c->hi[x + (z << 5)]; y <= h; y++)
				if (p[y] == B_LIGHT || p[y] == B_MINILIGHT)
					update_emitter(c, x, y, z);
		}
		if (gen_yield)
			gen_yield();
	}
	if (ABS(bx - patch_x) > LOAD_R || ABS(bz - patch_z) > LOAD_R) {
		c->state = 0;
		return 1;
	}
	first = mark_seen(bx, bz);
	map[(bx & 7) | ((bz & 7) << 3)] = c;
	for (i = 0; i < 4; i++) {
		c->sec[i].dirty = 1;
		c->sec[i].first = 0;
		c->sec[i].built = 0;
		memset(c->sec[i].n, 0, sizeof c->sec[i].n);
	}
	c->state = 2;
	for (dx = -1; dx <= 1; dx++)
		for (dz = -1; dz <= 1; dz++) {
			chunk_t *k = chunk_at(bx + dx, bz + dz);
			if (k)
				for (i = 0; i < 4; i++)
					if (!k->sec[i].built && !k->sec[i].dirty)
						k->sec[i].dirty = 1;
		}
	if (chunk_ready_cb)
		chunk_ready_cb(c, first);
	return 1;
}
