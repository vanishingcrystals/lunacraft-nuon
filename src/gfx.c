#include <m3dl/m3dl.h>
#include <nuon/video.h>
#include <nuon/dma.h>
#include <nuon/cache.h>
#include <stdlib.h>
#include <string.h>
#include "gfx.h"

vec3 cam_pos, cam_fwd, cam_right, cam_up;
int fog_far = 42;
rgb fog_rgb;
int stat_quads, stat_clipped, stat_fields;

/* 1 block = 64 units; M3DL near plane minimum is 8.0 */
#define USHIFT 6
#define SCRATCH 0x20100c80
#define NEARZ (8 << 16)
#define FOCAL FIX(289.7) /* 120 / tan(22.5) */

static mdDRAWCONTEXT dcx[2];
static u8 *sdram;
static int fog_a, fog_mul;

#define AL16 __attribute__((aligned(16)))
static mdBITMAP bm_block[TILE_COUNT][3] AL16, bm_ent[T_COUNT] AL16, bm_icon[ICON_COUNT] AL16, bm_crack[5] AL16,
	bm_sky[2] AL16, bm_font[FONT_PAGES] AL16, bm_title AL16, bm_suit AL16;
static mdTEXTURE tx_block[TILE_COUNT] AL16, tx_ent[T_COUNT] AL16, tx_icon[ICON_COUNT] AL16, tx_crack[5] AL16,
	tx_sky[2] AL16, tx_font[FONT_PAGES] AL16;
static mdIMAGEDATA im_title AL16, im_suit AL16;
static u16 font_clut[16] AL16;

#define SDRAM_LINEAR 0x20000000
#define CLUT(addr, n) ((u32)(addr) | (((n) >> 2) & 7) | ((((n) >> 2) >> 3) << 25))
#define T16 2
#define T16K 0x22 /* colour 0 is see-through */

static void set_tex(mdTEXTURE *t, mdBITMAP *b, int type, int levels, int w, int h)
{
	t->pixtype = type;
	t->miplevels = levels;
	t->width = w >> 2;
	t->height = h >> 2;
	t->bmnfo = b;
}

void gfx_init(void)
{
	u8 *p;
	u32 n;
	int i, k;

	if (_MemLocalScratch(0) != (void *)SCRATCH)
		kprintf("warning: scratch memory is not where terrain.s expects it\n");
	sdram = (u8 *)_MemAlloc(0x3e0000 + 0x100000, 8192, kMemSDRAM);
	n = mdSetBufGRB16B_WITHZ_YCC32B(dcx, sdram, SCR_W, SCR_H, 0, 0, SCR_W, SCR_H);
	n = (n + 1023) & ~1023;
	p = sdram + n;
	memcpy(p, asset_blocktex, 672 * TILE_COUNT);
	for (i = 0; i < TILE_COUNT; i++) {
		set_tex(&tx_block[i], bm_block[i], T16, 3, 16, 16);
		for (k = 0; k < 3; k++) {
			bm_block[i][k].bitmap = (u32)p | SDRAM_LINEAR;
			p += 512 >> (2 * k);
		}
	}
	memcpy(p, asset_enttex, 12416);
	for (i = 0; i < T_COUNT; i++) {
		set_tex(&tx_ent[i], &bm_ent[i], T16, 1, ent_info[i].w, ent_info[i].h);
		bm_ent[i].bitmap = (u32)(p + ent_info[i].off) | SDRAM_LINEAR;
	}
	p += 12416;
	memcpy(p, asset_icontex, 512 * ICON_COUNT);
	for (i = 0; i < ICON_COUNT; i++, p += 512) {
		set_tex(&tx_icon[i], &bm_icon[i], T16K, 1, 16, 16);
		bm_icon[i].bitmap = (u32)p | SDRAM_LINEAR;
	}
	memcpy(p, asset_cracktex, 2048 * 5);
	for (i = 0; i < 5; i++, p += 2048) {
		set_tex(&tx_crack[i], &bm_crack[i], T16K, 1, 32, 32);
		bm_crack[i].bitmap = (u32)p | SDRAM_LINEAR;
	}
	memcpy(p, asset_skytex, 4096);
	for (i = 0; i < 2; i++, p += 2048) {
		set_tex(&tx_sky[i], &bm_sky[i], i ? T16K : T16, 1, 32, 32);
		bm_sky[i].bitmap = (u32)p | SDRAM_LINEAR;
	}
	memcpy(p, asset_fonttex, 2048 * FONT_PAGES);
	font_clut[1] = 0xffff;
	for (i = 0; i < FONT_PAGES; i++, p += 2048) {
		set_tex(&tx_font[i], &bm_font[i], 0x21, 1, 128, 32);
		bm_font[i].bitmap = (u32)p | SDRAM_LINEAR;
		bm_font[i].clut = CLUT(font_clut, 16);
	}
	im_title.pixtype = 3;
	im_title.miplevels = 1;
	im_title.width = SCR_W >> 2;
	im_title.height = SCR_H >> 2;
	im_title.bmnfo = &bm_title;
	im_suit.pixtype = T16K;
	im_suit.miplevels = 1;
	im_suit.width = 40 >> 2;
	im_suit.height = 72 >> 2;
	im_suit.bmnfo = &bm_suit;
	bm_suit.bitmap = (u32)asset_suitpic;
	p = (u8 *)(((u32)p + 4095) & ~4095);
	sdram = p;
	_DCacheSync();

	VidSetup((mdBYTE *)dcx[1].buf[dcx[1].actbuf].sdramaddr, dcx[1].buf[dcx[1].actbuf].dmaflags, dcx[1].dispw,
			 dcx[1].disph, 2);
	mdSetFrustum((58 << 16) / 360, SCR_W, SCR_H, 1 << 16, NEARZ, 5000 << 16);
	mdSetXYScale(FOCAL << 4, FOCAL << 4);
	mdSetXYOffset((SCR_W / 2) << 4, (SCR_H / 2) << 4);
	mdSetupMPRChain(1, 2);
	{
		mdCOLOR black;
		mdSetRGBA(&black, 0, 0, 0, 0);
		mdClearDraw(dcx, &black);
		mdClearDisp(dcx, &black);
		mdDrawSync();
	}
}

u8 *gfx_world_memory(void)
{
	return sdram;
}
void gfx_sync(void)
{
	mdDrawSync();
}

typedef struct {
	fix x, y, z, w;
} vec4;
static vec4 ax[17] AL16, ay[CH + 1] AL16, nay[17] AL16, az[17] AL16; /* camera-space axis multiples */
static vec3 ubx, uby, ubz;

void gfx_set_camera(vec3 pos, ang yaw, ang pitch)
{
	fix cy = fx_cos(yaw), sy = fx_sin(yaw), cp = fx_cos(pitch), sp = fx_sin(pitch);
	int i;
	cam_pos = pos;
	cam_fwd.x = FMUL(cy, cp);
	cam_fwd.y = sp;
	cam_fwd.z = FMUL(sy, cp);
	cam_right.x = -sy;
	cam_right.y = 0;
	cam_right.z = cy;
	cam_up.x = -FMUL(cy, sp);
	cam_up.y = cp;
	cam_up.z = -FMUL(sy, sp);
	/* M3DL looks down +z with y pointing down the screen */
	ubx.x = cam_right.x << USHIFT;
	ubx.y = -cam_up.x << USHIFT;
	ubx.z = cam_fwd.x << USHIFT;
	uby.x = 0;
	uby.y = -cam_up.y << USHIFT;
	uby.z = cam_fwd.y << USHIFT;
	ubz.x = cam_right.z << USHIFT;
	ubz.y = -cam_up.z << USHIFT;
	ubz.z = cam_fwd.z << USHIFT;
	for (i = 0; i <= 16; i++) {
		ax[i].x = i * ubx.x;
		ax[i].y = i * ubx.y;
		ax[i].z = i * ubx.z;
		az[i].x = i * ubz.x;
		az[i].y = i * ubz.y;
		az[i].z = i * ubz.z;
	}
}

/* world point relative to the eye, 16.16 blocks, to camera space in units */
static void to_cam(vec3 *o, fix x, fix y, fix z)
{
	o->x = FMUL(x, ubx.x) + FMUL(z, ubz.x);
	o->y = FMUL(x, ubx.y) + FMUL(y, uby.y) + FMUL(z, ubz.y);
	o->z = FMUL(x, ubx.z) + FMUL(y, uby.z) + FMUL(z, ubz.z);
}

static void set_fog(void)
{
	mdCOLOR c;
	mdSetRGBA(&c, fog_rgb.r, fog_rgb.g, fog_rgb.b, 0);
	mdSetFogColor(&c);
}

void gfx_begin(rgb clear)
{
	mdScrRECT r;
	mdCOLOR c;
	mdActiveDrawContext(&dcx[0]);
	set_fog();
	mdSetRGBA(&c, clear.r, clear.g, clear.b, 0);
	mdSetScrRECT(&r, 0, 0, 5000 << 16, SCR_W << 4, SCR_H << 4);
	mdDrawTile(mpTILE_FZ, &r, &c);
	mdDrawSync();
	/* 0.33 to 0.85 of the render distance */
	fog_a = (fog_far << USHIFT) * 25 / 64;
	fog_mul = (255 << 16) / ((fog_far << USHIFT) - fog_a);
	stat_quads = stat_clipped = 0;
}

int gfx_end(void)
{
	mdDrawSync();
	stat_fields = SwapDrawBufGRB(dcx);
	return stat_fields;
}

static int fog_at(fix z)
{
	int f = (((z >> 16) - fog_a) * fog_mul) >> 16;
	return f <= 0 ? 0 : f > 255 ? 255 : f;
}

/* clipping */

typedef struct {
	vec3 p;
	int u, v;
} cvert;

static int clip_plane(const cvert *in, int n, cvert *out, int plane)
{
	int i, m = 0;
	fix d0, d1;
#define DIST(v)                           \
	(plane == 0   ? (v).p.z - NEARZ       \
	 : plane == 1 ? (v).p.z * 3 - (v).p.x \
	 : plane == 2 ? (v).p.z * 3 + (v).p.x \
	 : plane == 3 ? (v).p.z * 3 - (v).p.y \
				  : (v).p.z * 3 + (v).p.y)
	d0 = DIST(in[n - 1]);
	for (i = 0; i < n; i++) {
		const cvert *a = &in[i ? i - 1 : n - 1], *b = &in[i];
		d1 = DIST(*b);
		if ((d0 < 0) != (d1 < 0)) {
			const cvert *s = d0 < 0 ? b : a, *e = d0 < 0 ? a : b;
			fix ds = d0 < 0 ? d1 : d0, de = d0 < 0 ? d0 : d1, t = fx_div(ds >> 4, (ds >> 4) - (de >> 4));
			out[m].p.x = s->p.x + FMUL(e->p.x - s->p.x, t);
			out[m].p.y = s->p.y + FMUL(e->p.y - s->p.y, t);
			out[m].p.z = plane ? s->p.z + FMUL(e->p.z - s->p.z, t) : NEARZ;
			out[m].u = s->u + FMUL(e->u - s->u, t);
			out[m++].v = s->v + FMUL(e->v - s->v, t);
		}
		if (d1 >= 0)
			out[m++] = *b;
		d0 = d1;
	}
	return m;
}

static void draw_clipped(int type, const vec3 *v, const u32 *uv, mdCOLOR c, mdTEXTURE *t, int fog)
{
	static const u8 order[4] = {0, 1, 3, 2};
	cvert a[12], b[12];
	int n = 4, i, k;
	stat_clipped++;
	for (i = 0; i < 4; i++) {
		k = order[i];
		a[i].p = v[k];
		a[i].u = (short)(uv[k] >> 16);
		a[i].v = (short)uv[k];
	}
	n = clip_plane(a, n, b, 0);
	if (n < 3)
		return;
	n = clip_plane(b, n, a, 1);
	if (n < 3)
		return;
	n = clip_plane(a, n, b, 2);
	if (n < 3)
		return;
	n = clip_plane(b, n, a, 3);
	if (n < 3)
		return;
	n = clip_plane(a, n, b, 4);
	if (n < 3)
		return;
	for (i = 1; i + 1 < n; i++) {
		mdV3 p[3];
		mdScrV3 s[3];
		mdCOLOR cc[3];
		u32 w[3];
		for (k = 0; k < 3; k++) {
			const cvert *q = &b[k ? i + k - 1 : 0];
			p[k].x = q->p.x;
			p[k].y = q->p.y;
			p[k].z = q->p.z;
			w[k] = ((u32)q->u << 16) | (q->v & 0xffff);
			cc[k] = c;
			if (fog)
				cc[k].a = (u8)fog_at(q->p.z);
		}
		mdPers3(p, s);
		mdDrawPoly((type & ~7) | 3, s, cc, t, (mdUINT32 *)w);
	}
}

/* corner order 0 1 / 2 3 */
#define GUARD (1900 << 4)
static void draw_quad(int type, const vec3 *v, const u32 *uv, mdCOLOR c, mdTEXTURE *t, int fog)
{
	mdScrV3 s[4];
	mdCOLOR cc[4];
	int i, far = 0;

	if (v[0].z < NEARZ || v[1].z < NEARZ || v[2].z < NEARZ || v[3].z < NEARZ) {
		if (v[0].z < NEARZ && v[1].z < NEARZ && v[2].z < NEARZ && v[3].z < NEARZ)
			return;
		draw_clipped(type, v, uv, c, t, fog);
		return;
	}
	mdPers4((mdV3 *)v, s);
	if ((s[0].x < 0 && s[1].x < 0 && s[2].x < 0 && s[3].x < 0) ||
		(s[0].y < 0 && s[1].y < 0 && s[2].y < 0 && s[3].y < 0))
		return;
	if ((s[0].x >= SCR_W << 4 && s[1].x >= SCR_W << 4 && s[2].x >= SCR_W << 4 && s[3].x >= SCR_W << 4) ||
		(s[0].y >= SCR_H << 4 && s[1].y >= SCR_H << 4 && s[2].y >= SCR_H << 4 && s[3].y >= SCR_H << 4))
		return;
	for (i = 0; i < 4; i++) {
		if (s[i].x < -GUARD || s[i].x > GUARD || s[i].y < -GUARD || s[i].y > GUARD) {
			draw_clipped(type, v, uv, c, t, fog);
			return;
		}
		cc[i] = c;
		if (fog) {
			int a = fog_at(v[i].z);
			cc[i].a = (u8)a;
			far += a == 255;
		}
	}
	stat_quads++;
	if (far == 4) {
		for (i = 0; i < 4; i++)
			mdSetRGBA(&cc[i], fog_rgb.r, fog_rgb.g, fog_rgb.b, 0);
		mdDrawPoly(mpQUAD_G, s, cc, 0, 0);
		return;
	}
	mdDrawPoly(type, s, cc, t, (mdUINT32 *)uv);
}

/* light */

static mdCOLOR light_tab[6][256]; /* direction, sky << 4 | glow */
#define FULL 255

void gfx_light(int phase)
{
	/* see Chunk::UpdateVertexLighting */
	ang a = (ang)phase * 357913941u, sun = a & 0x7fffffff;
	fix swt = fx_sin(a + ANGDEG(5)), amb = swt / 2, sf, dot[6];
	int d, s, g;
	if (amb < 0)
		amb = -amb / 2;
	sf = amb + 32768;
	dot[D_PX] = dot[D_NX] = dot[D_NY] = 0;
	dot[D_PY] = fx_sin(sun);
	dot[D_PZ] = MAX(fx_cos(sun), 0);
	dot[D_NZ] = MAX(-fx_cos(sun), 0);
	for (d = 0; d < 6; d++)
		for (s = 0; s < 10; s++) {
			fix sky = s * 65536 / 9, c, scaled;
			c = FMUL(FMUL(sky, amb) + FMUL(FMUL(65536 - amb, sky), dot[d]), sf);
			scaled = c ? FMUL(c, FIX(0.68)) + FIX(0.32) : 0;
			for (g = 0; g < 10; g++) {
				fix glow = g * 65536 / 9, rg, b;
				if (swt > 0)
					rg = b = MAX(scaled, glow);
				else {
					rg = glow + FMUL(scaled, sf);
					b = glow + scaled;
				}
				rg = MIN(rg, 65536);
				b = MIN(b, 65536);
				mdSetRGBA(&light_tab[d][(s << 4) | g], (rg * FULL) >> 16, (rg * FULL) >> 16, (b * FULL) >> 16, 0);
			}
		}
}

/* terrain */

#define V3ADD(o, a, b) ((o).x = (a).x + (b).x, (o).y = (a).y + (b).y, (o).z = (a).z + (b).z)

/* layout is repeated in terrain.s */
typedef struct {
	vec4 org;
	int fog_a, fog_mul, lim, sense;
	int shift, mask;
	const vec4 *e1, *e2;
	const mdCOLOR *light;
	int ymin, upright;
	mdCOLOR fog;
	const vec4 *ax, *ay, *az;
	mdTEXTURE *tex;
	vec3 cam[4];
	mdScrV3 scr[4];
	mdCOLOR col[4];
	u32 uv[4];
	int drawn;
	u32 w1;
	int gtype, type;
} terrain_job;
#define trun (*(terrain_job *)SCRATCH)
extern void terrain_run(const quad *q, int n);

/* near plane / guard band cases from terrain.s */
void terrain_slow(mdCOLOR c)
{
	draw_clipped(mpQUAD_PCTGD, trun.cam, trun.uv, c, &tx_block[trun.w1 & 255], 1);
}

static void draw_opaque(const quad *q, int n, const vec3 *org, const section *s, int wx, int wz, int dir, int skip_test)
{
	trun.org.x = org->x;
	trun.org.y = org->y;
	trun.org.z = org->z;
	trun.light = light_tab[dir];
	trun.ymin = s->ymin;
	trun.upright = dir < D_PY ? -1 : 0;
	trun.e1 = dir < D_PZ ? az : ax;
	trun.e2 = dir < D_PY ? nay : az;
	/* backface test on the cell coordinate */
	switch (dir >> 1) {
	case 0:
		trun.shift = 0;
		trun.mask = 31;
		trun.lim = ((cam_pos.x + 32768) >> 16) - wx;
		break;
	case 1:
		trun.shift = 5;
		trun.mask = 31;
		trun.lim = ((cam_pos.z + 32768) >> 16) - wz;
		break;
	default:
		trun.shift = 10;
		trun.mask = 255;
		trun.lim = (cam_pos.y + 32768) >> 16;
		break;
	}
	trun.lim++;
	trun.sense = dir & 1 ? 0 : -1;
	if (skip_test) {
		trun.mask = trun.lim = trun.sense = 0;
	}
	terrain_run(q, n);
}

static void draw_clear(const quad *q, int n, const vec3 *org, const section *s, int wx, int wz)
{
	for (; n > 0; n--, q++) {
		u32 w0 = q->w0, w1 = q->w1;
		int x = w0 & 31, z = (w0 >> 5) & 31, y = (w0 >> 10) & 255, w = ((w0 >> 18) & 15) + 1, h = ((w0 >> 22) & 15) + 1,
			dir = (w0 >> 26) & 7, ty;
		fix d;
		vec3 v[4], b;
		u32 uv[4];
		mdCOLOR c;

		d = dir < D_PZ   ? cam_pos.x - ((wx + x) << 16)
			: dir < D_PY ? cam_pos.z - ((wz + z) << 16)
						 : cam_pos.y - (y << 16);
		d += 32768;
		if (dir & 1 ? d >= 0 : d <= 0)
			continue;
		ty = y - s->ymin;
		b.x = org->x + ax[x].x + ay[ty].x + az[z].x;
		b.y = org->y + ax[x].y + ay[ty].y + az[z].y;
		b.z = org->z + ax[x].z + ay[ty].z + az[z].z;
		if (dir < D_PY) {
			const vec4 *e = dir < D_PZ ? &az[w] : &ax[w];
			v[2] = b;
			V3ADD(v[3], b, *e);
			V3ADD(v[0], b, ay[h]);
			V3ADD(v[1], v[3], ay[h]);
		} else {
			v[0] = b;
			V3ADD(v[1], b, ax[w]);
			V3ADD(v[2], b, az[h]);
			V3ADD(v[3], v[1], az[h]);
		}
		uv[0] = 0;
		uv[1] = (u32)w << 26;
		uv[2] = (u32)h << 10;
		uv[3] = uv[1] | uv[2];
		if (w1 & 0x20000)
			mdSetRGBA(&c, FULL, FULL, FULL, 0);
		else
			c = light_tab[dir][(w1 >> 8) & 255];
		if (v[0].z < (fog_a << 16) + (4 << 22)) {
			c.a = (u8)(255 - tile_alpha[w1 & 255]);
			draw_quad(mpQUAD_PCTGA, v, uv, c, &tx_block[w1 & 255], 0);
			continue;
		}
		draw_quad(mpQUAD_PCTGD, v, uv, c, &tx_block[w1 & 255], 1);
	}
}

static int visible(int wx, int wz, const section *s)
{
	fix hy = ((s->ymax - s->ymin + 1) << 15), cx = (wx << 16) + (8 << 16) - 32768 - cam_pos.x,
		cz = (wz << 16) + (8 << 16) - 32768 - cam_pos.z;
	fix cy = (s->ymin << 16) - 32768 + hy - cam_pos.y, r, d, e;
	d = FMUL(cx, cam_fwd.x) + FMUL(cy, cam_fwd.y) + FMUL(cz, cam_fwd.z);
	r = 8 * (ABS(cam_fwd.x) + ABS(cam_fwd.z)) + FMUL(hy, ABS(cam_fwd.y));
	if (d < -r || d - r > (fog_far + 6) << 16)
		return 0;
#define PLANE(nx, ny, nz)                            \
	d = FMUL(cx, nx) + FMUL(cy, ny) + FMUL(cz, nz);  \
	e = 8 * (ABS(nx) + ABS(nz)) + FMUL(hy, ABS(ny)); \
	if (d < -e)                                      \
		return 0;
	{
		static const fix sh = FIX(0.4833), ch = FIX(0.8755), sv = FIX(0.3827), cv = FIX(0.9239);
		fix fx = FMUL(cam_fwd.x, sh), fy = FMUL(cam_fwd.y, sh), fz = FMUL(cam_fwd.z, sh), rx = FMUL(cam_right.x, ch),
			rz = FMUL(cam_right.z, ch), a, b, c;
		a = fx - rx;
		c = fz - rz;
		PLANE(a, fy, c)
		a = fx + rx;
		c = fz + rz;
		PLANE(a, fy, c)
		fx = FMUL(cam_fwd.x, sv);
		fy = FMUL(cam_fwd.y, sv);
		fz = FMUL(cam_fwd.z, sv);
		rx = FMUL(cam_up.x, cv);
		r = FMUL(cam_up.y, cv);
		rz = FMUL(cam_up.z, cv);
		a = fx - rx;
		b = fy - r;
		c = fz - rz;
		PLANE(a, b, c)
		a = fx + rx;
		b = fy + r;
		c = fz + rz;
		PLANE(a, b, c)
	}
	return 1;
}

void gfx_world(void)
{
	static struct {
		chunk_t *c;
		short k;
		short pad;
		vec3 org;
	} vis[SLOTS * 4];
	int i, k, nv = 0, pass;
	for (i = 0; i <= CH; i++) {
		ay[i].x = 0;
		ay[i].y = i * uby.y;
		ay[i].z = i * uby.z;
	}
	for (i = 0; i <= 16; i++) {
		nay[i].x = 0;
		nay[i].y = -ay[i].y;
		nay[i].z = -ay[i].z;
	}
	trun.ax = ax;
	trun.ay = ay;
	trun.az = az;
	trun.tex = tx_block;
	trun.fog_a = fog_a;
	trun.fog_mul = fog_mul;
	mdSetRGBA(&trun.fog, fog_rgb.r, fog_rgb.g, fog_rgb.b, 0);
	trun.type = mpQUAD_PCTGD;
	trun.gtype = mpQUAD_G;
	trun.drawn = 0;
	for (i = 0; i < SLOTS; i++) {
		chunk_t *c = &slots[i];
		if (c->state != 2)
			continue;
		for (k = 0; k < 4; k++) {
			section *s = &c->sec[k];
			int wx = (c->cx << 5) + ((k & 1) << 4), wz = (c->cz << 5) + ((k >> 1) << 4);
			if (!s->first || !visible(wx, wz, s))
				continue;
			vis[nv].c = c;
			vis[nv].k = (short)k;
			to_cam(&vis[nv].org, (wx << 16) - 32768 - cam_pos.x, (s->ymin << 16) - 32768 - cam_pos.y,
				   (wz << 16) - 32768 - cam_pos.z);
			nv++;
		}
	}
	for (pass = 0; pass < 2; pass++) {
		int any = 0;
		for (i = 0; i < nv; i++) {
			section *s = &vis[i].c->sec[vis[i].k];
			int wx = (vis[i].c->cx << 5) + ((vis[i].k & 1) << 4), wz = (vis[i].c->cz << 5) + ((vis[i].k >> 1) << 4), d,
				idx = 0;
			page *p = s->first;
			for (d = 0; d < 7; d++) {
				int n = s->n[d], skip = 0;
				fix lo, hi, at;
				if (!n)
					continue;
				if (d < 6) {
					if (d < D_PZ) {
						at = cam_pos.x;
						lo = (wx << 16) - 32768;
						hi = lo + (16 << 16);
					} else if (d < D_PY) {
						at = cam_pos.z;
						lo = (wz << 16) - 32768;
						hi = lo + (16 << 16);
					} else {
						at = cam_pos.y;
						lo = (s->ymin << 16) - 32768;
						hi = (s->ymax << 16) + 32768;
					}
					if (d & 1)
						skip = at >= hi ? -1 : at < lo;
					else
						skip = at <= lo ? -1 : at > hi;
				}
				if ((d == 6) != pass)
					skip = -1;
				while (n > 0) {
					int m = MIN(n, p->n - idx);
					if (skip >= 0) {
						if (d < 6)
							draw_opaque(p->q + idx, m, &vis[i].org, s, wx, wz, d, skip);
						else {
							if (!any) {
								mdDrawSync();
								any = 1;
							}
							draw_clear(p->q + idx, m, &vis[i].org, s, wx, wz);
						}
					}
					n -= m;
					idx += m;
					if (idx >= p->n) {
						p = p->next;
						idx = 0;
						if (!p)
							break;
					}
				}
				if (!p)
					break;
			}
		}
	}
	stat_quads += trun.drawn;
}

/* models */

void m_identity(mat34 *m)
{
	memset(m, 0, sizeof *m);
	m->m[0][0] = m->m[1][1] = m->m[2][2] = 65536;
}
void m_translate(mat34 *m, fix x, fix y, fix z)
{
	m->t.x += FMUL(m->m[0][0], x) + FMUL(m->m[0][1], y) + FMUL(m->m[0][2], z);
	m->t.y += FMUL(m->m[1][0], x) + FMUL(m->m[1][1], y) + FMUL(m->m[1][2], z);
	m->t.z += FMUL(m->m[2][0], x) + FMUL(m->m[2][1], y) + FMUL(m->m[2][2], z);
}
void m_rotate(mat34 *m, int axis, ang a)
{
	int i, p = (axis + 1) % 3, q = (axis + 2) % 3;
	fix c = fx_cos(a), s = fx_sin(a);
	for (i = 0; i < 3; i++) {
		fix u = m->m[i][p], v = m->m[i][q];
		m->m[i][p] = FMUL(u, c) + FMUL(v, s);
		m->m[i][q] = FMUL(v, c) - FMUL(u, s);
	}
}
void m_scale(mat34 *m, fix x, fix y, fix z)
{
	int i;
	for (i = 0; i < 3; i++) {
		m->m[i][0] = FMUL(m->m[i][0], x);
		m->m[i][1] = FMUL(m->m[i][1], y);
		m->m[i][2] = FMUL(m->m[i][2], z);
	}
}

static void model_view(mat34 *o, const mat34 *m, int space)
{
	int i;
	if (space == SPACE_VIEW) {
		for (i = 0; i < 3; i++) {
			o->m[0][i] = m->m[0][i] << USHIFT;
			o->m[1][i] = -m->m[1][i] << USHIFT;
			o->m[2][i] = -m->m[2][i] << USHIFT;
		}
		o->t.x = m->t.x << USHIFT;
		o->t.y = -m->t.y << USHIFT;
		o->t.z = -m->t.z << USHIFT;
		return;
	}
	for (i = 0; i < 3; i++) {
		vec3 t;
		to_cam(&t, m->m[0][i], m->m[1][i], m->m[2][i]);
		o->m[0][i] = t.x;
		o->m[1][i] = t.y;
		o->m[2][i] = t.z;
	}
	to_cam(&o->t, m->t.x - cam_pos.x, m->t.y - cam_pos.y, m->t.z - cam_pos.z);
}

/* keyed + perspective-correct types hang M3DL, use affine */
static void model_quads(const mvert *mv, int nq, const mat34 *o, mdTEXTURE *t, rgb tint, int fog, int clear)
{
	mdCOLOR c;
	mdSetRGBA(&c, tint.r, tint.g, tint.b, clear);
	for (; nq > 0; nq--, mv += 4) {
		static const u8 ord[4] = {0, 1, 3, 2};
		vec3 v[4];
		u32 uv[4];
		int i;
		for (i = 0; i < 4; i++) {
			const mvert *p = &mv[ord[i]];
			v[i].x = o->t.x + MULS(p->x, o->m[0][0], 8) + MULS(p->y, o->m[0][1], 8) + MULS(p->z, o->m[0][2], 8);
			v[i].y = o->t.y + MULS(p->x, o->m[1][0], 8) + MULS(p->y, o->m[1][1], 8) + MULS(p->z, o->m[1][2], 8);
			v[i].z = o->t.z + MULS(p->x, o->m[2][0], 8) + MULS(p->y, o->m[2][1], 8) + MULS(p->z, o->m[2][2], 8);
			uv[i] = ((u32)p->u << 16) | (u16)p->v;
		}
		draw_quad(t->pixtype & 0x20 ? (clear ? mpQUAD_TGA : mpQUAD_TG)
				  : fog             ? mpQUAD_PCTGD
									: mpQUAD_PCTG,
				  v, uv, c, t, fog);
	}
}

void gfx_model(int model, const mat34 *m, int space, rgb tint)
{
	mat34 o;
	model_view(&o, m, space);
	if (o.t.z < -(3 << 22) || (space == SPACE_WORLD && o.t.z > (fog_far + 4) << 22))
		return;
	model_quads(models[model].v, models[model].nquads, &o, &tx_ent[models[model].tex], tint, space == SPACE_WORLD, 0);
}

static const mvert cube[6][4] = {
	{{-256, -256, 256, 0, 1024}, {256, -256, 256, 1024, 1024}, {256, 256, 256, 1024, 0}, {-256, 256, 256, 0, 0}},
	{{256, -256, -256, 0, 1024}, {-256, -256, -256, 1024, 1024}, {-256, 256, -256, 1024, 0}, {256, 256, -256, 0, 0}},
	{{-256, -256, -256, 0, 1024}, {-256, -256, 256, 1024, 1024}, {-256, 256, 256, 1024, 0}, {-256, 256, -256, 0, 0}},
	{{256, -256, 256, 0, 1024}, {256, -256, -256, 1024, 1024}, {256, 256, -256, 1024, 0}, {256, 256, 256, 0, 0}},
	{{-256, 256, 256, 0, 1024}, {256, 256, 256, 1024, 1024}, {256, 256, -256, 1024, 0}, {-256, 256, -256, 0, 0}},
	{{-256, -256, -256, 0, 1024}, {256, -256, -256, 1024, 1024}, {256, -256, 256, 1024, 0}, {-256, -256, 256, 0, 0}},
};

void gfx_block(int block, const mat34 *m, int space, rgb tint)
{
	mat34 o;
	int i;
	model_view(&o, m, space);
	if (o.t.z < 0 || (space == SPACE_WORLD && o.t.z > (fog_far + 2) << 22))
		return;
	for (i = 0; i < 6; i++)
		model_quads(cube[i], 1, &o,
					&tx_block[block_tile[block][i == 4   ? 0
												: i == 5 ? 2
														 : 1]],
					tint, space == SPACE_WORLD, 0);
}

void gfx_item_card(int item, const mat34 *m, int space, rgb tint)
{
	static const mvert card[4] = {
		{-256, 0, 0, 0, 1023}, {256, 0, 0, 1023, 1023}, {256, 512, 0, 1023, 0}, {-256, 512, 0, 0, 0}};
	mat34 o;
	if (item_icon[item] < 0)
		return;
	model_view(&o, m, space);
	if (o.t.z < 0)
		return;
	model_quads(card, 1, &o, &tx_icon[item_icon[item]], tint, 0, 0);
}

void gfx_cracks(int x, int y, int z, int stage)
{
	mat34 m, o;
	rgb white;
	int i;
	white.r = white.g = white.b = FULL;
	m_identity(&m);
	m.t.x = x << 16;
	m.t.y = y << 16;
	m.t.z = z << 16;
	m_scale(&m, FIX(0.508), FIX(0.508), FIX(0.508));
	model_view(&o, &m, SPACE_WORLD);
	for (i = 0; i < 6; i++)
		model_quads(cube[i], 1, &o, &tx_crack[stage], white, 0, 110);
}

/* sky */

static void sky_card(vec3 dir, vec3 e1, vec3 e2, fix half, int tex, int type, int lum)
{
	vec3 v[4];
	u32 uv[4];
	mdCOLOR c;
	int i;
	for (i = 0; i < 4; i++) {
		fix s = i & 1 ? half : -half, t = i & 2 ? half : -half;
		vec3 p;
		p.x = dir.x + FMUL(e1.x, s) + FMUL(e2.x, t);
		p.y = dir.y + FMUL(e1.y, s) + FMUL(e2.y, t);
		p.z = dir.z + FMUL(e1.z, s) + FMUL(e2.z, t);
		to_cam(&v[i], p.x * 60, p.y * 60, p.z * 60);
		uv[i] = ((i & 1 ? 1020u : 4u) << 16) | (i & 2 ? 1020 : 4);
	}
	mdSetRGBA(&c, lum, lum, lum, 0);
	draw_quad(type, v, uv, c, &tx_sky[tex], 0);
}

void gfx_sky(ang sun)
{
	fix s = fx_sin(sun), c = fx_cos(sun);
	vec3 d, e1, e2;
	int i;
	mdScrRECT r;
	mdCOLOR w;

	mdSetRGBA(&w, 255, 255, 255, 0);
	for (i = 0; i < STAR_COUNT; i++) {
		fix x = star_dirs[i][0] * 4, y0 = star_dirs[i][1] * 4, z0 = star_dirs[i][2] * 4, y = FMUL(y0, c) + FMUL(z0, s),
			z = FMUL(z0, c) - FMUL(y0, s);
		mdV3 p;
		mdScrV3 q;
		if (FMUL(x, cam_fwd.x) + FMUL(y, cam_fwd.y) + FMUL(z, cam_fwd.z) < FIX(0.75))
			continue;
		to_cam((vec3 *)&p, x * 60, y * 60, z * 60);
		mdPers(&p, &q);
		if (q.x < 0 || q.y < 0 || q.x >= (SCR_W - 1) << 4 || q.y >= (SCR_H - 1) << 4)
			continue;
		mdSetScrRECT(&r, q.x & ~15, q.y & ~15, 4900 << 16, 1 << 4, 1 << 4);
		mdDrawTile(mpTILE_FZ, &r, &w);
	}
	d.x = 0;
	d.y = s;
	d.z = c;
	e1.x = 65536;
	e1.y = e1.z = 0;
	e2.x = 0;
	e2.y = -c;
	e2.z = s;
	mdSetTransparencyMode(TRANSMODE_ADDITIVE, 1 << 30);
	if (FMUL(d.y, cam_fwd.y) + FMUL(d.z, cam_fwd.z) > 0)
		sky_card(d, e1, e2, FIX(0.4), 0, mpQUAD_PCTGA, 255);
	mdDrawSync();
	mdSetTransparencyMode(TRANSMODE_NORMAL, 0);
	d.y = -d.y;
	d.z = -d.z;
	e2.y = -e2.y;
	e2.z = -e2.z;
	if (FMUL(d.y, cam_fwd.y) + FMUL(d.z, cam_fwd.z) > 0)
		sky_card(d, e1, e2, FIX(0.2), 1, mpQUAD_TG, 255);
	mdDrawSync();
}

/* 2D */

/* 1/z wraps below 4.0 */
#define LAYER(z) ((63 - 2 * (z)) << 13)

void gfx_rect(int x, int y, int w, int h, rgb c)
{
	mdScrRECT r;
	mdCOLOR k;
	if (w <= 0 || h <= 0)
		return;
	mdSetRGBA(&k, c.r, c.g, c.b, 0);
	mdSetScrRECT(&r, x << 4, y << 4, LAYER(0), w << 4, h << 4);
	mdDrawTile(mpTILE_FZ, &r, &k);
}

void gfx_shade(int x, int y, int w, int h, rgb c, int alpha, int z)
{
	mdScrV3 v[4];
	mdCOLOR k[4];
	int i;
	for (i = 0; i < 4; i++) {
		mdSetScrVector(&v[i], (x + (i & 1 ? w : 0)) << 4, (y + (i & 2 ? h : 0)) << 4, LAYER(z));
		mdSetRGBA(&k[i], c.r, c.g, c.b, alpha);
	}
	mdDrawPoly(alpha ? mpQUAD_GA : mpQUAD_G, v, k, 0, 0);
}

static void sprite(mdTEXTURE *t, int x, int y, int w, int h, int u, int v, int du, int dv, rgb c, int z)
{
	mdScrRECT r;
	mdCOLOR k;
	mdUINT32 uv[2];
	mdSetRGBA(&k, (c.r + 1) >> 1, (c.g + 1) >> 1, (c.b + 1) >> 1, 0); /* sprites: 128 = full */
	mdSetScrRECT(&r, x << 4, y << 4, LAYER(z), w << 4, h << 4);
	uv[0] = ((u32)u << 16) | (v & 0xffff);
	uv[1] = ((u32)du << 16) | (dv & 0xffff);
	mdDrawSprite(mpSPRT_F, &r, &k, t, uv);
}

void gfx_icon(int item, int x, int y, int size, int z)
{
	static const rgb w = {FULL, FULL, FULL};
	if (item_icon[item] >= 0)
		sprite(&tx_icon[item_icon[item]], x, y, size, size, 0, 0, 1024, 1024, w, z);
}

static int text(int x, int y, const char *s, rgb c, int z, int k)
{
	int x0 = x, left = x;
	for (; *s; s++) {
		const glyph_t *g;
		if (*s == '\n') {
			x = left;
			y += 11 * k;
			continue;
		}
		if (*s < 32 || *s > 126)
			continue;
		g = &font_glyphs[*s - 32];
		if (g->w && z >= 0)
			sprite(&tx_font[g->page], x, y, g->w * k, 8 * k, g->x * 8, g->y * 32, g->w * 8, 256, c, z);
		x += (g->adv) * k;
	}
	return x - x0;
}
int gfx_text(int x, int y, const char *s, rgb c, int z)
{
	return text(x, y, s, c, z, 1);
}
int gfx_text2(int x, int y, const char *s, rgb c, int z)
{
	return text(x, y, s, c, z, 2);
}
int gfx_text_w(const char *s)
{
	static const rgb c = {0, 0, 0};
	return text(0, 0, s, c, -1, 1);
}

static void image(mdIMAGEDATA *im, int x, int y, int w, int h, int z)
{
	mdScrRECT r;
	mdCOLOR k;
	mdUINT32 uv[2];
	mdSetRGBA(&k, FULL, FULL, FULL, 0);
	mdSetScrRECT(&r, x << 4, y << 4, z, w << 4, h << 4);
	uv[0] = 0;
	uv[1] = (1024u << 16) | 1024;
	mdDrawImage(mpIMG, &r, &k, im, uv);
}
void gfx_title(int n)
{
	u8 *p = asset_titles + n * TITLE_BYTES;
	mdDrawSync();
	bm_title.bitmap = (u32)(p + 512);
	bm_title.clut = CLUT(p, 256);
	_DCacheSync();
	image(&im_title, 0, 0, SCR_W, SCR_H, 4000 << 16);
	mdDrawSync();
}
void gfx_suit(int x, int y, int z)
{
	image(&im_suit, x, y, 40, 72, LAYER(z));
}
