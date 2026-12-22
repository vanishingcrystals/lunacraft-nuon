#ifndef WORLD_H
#define WORLD_H
#include "worldgen.h"
#include "tables.h"

#define SLOTS 25 /* 5 x 5 chunks stay in memory */
#define LOAD_R 2
#define SEC 16 /* a chunk is meshed as 2 x 2 columns of 16 x 16 */
#define MAX_EMIT 400

#define OPAQUE(b) ((b) > B_GLASS && (b) != B_MINILIGHT) /* see-through ids come first */
#define SOLID(b) ((b) != B_AIR && (b) != B_MINILIGHT)

/* A merged face. w0: x 0-4, z 5-9, y 10-17, w-1 18-21, h-1 22-25, dir 26-28.
 * w1: tile 0-7, block light 8-11, sky light 12-15, see-through 16, glowing 17. */
typedef struct {
	u32 w0, w1;
} quad;
#define PAGE_QUADS 62
typedef struct page {
	struct page *next;
	int n;
	quad q[PAGE_QUADS];
} page;

enum { D_PX, D_NX, D_PZ, D_NZ, D_PY, D_NY };

typedef struct {
	page *first; /* opaque quads by direction, then see-through ones */
	short n[7];
	u8 dirty; /* 1: rebuild when idle, 2: rebuild now (the player changed it) */
	u8 built;
	u8 ymin, ymax;
} section;

typedef struct {
	u16 pos;
	u8 y, open;
} emitter; /* pos: x | z << 5; open: free sides, or 0x80 for a minilight */

typedef struct {
	int cx, cz;
	int state; /* 0 free, 1 generating, 2 ready */
	u8 *blocks;
	u8 lo[CS * CS];  /* lowest cell that is not opaque */
	u8 hi[CS * CS];  /* highest cell that is not air */
	u8 top[CS * CS]; /* first cell above the highest opaque block: sky light 9 from here up */
	int nemit;
	emitter emit[MAX_EMIT];
	section sec[4]; /* x | z << 1 */
} chunk_t;

extern chunk_t *slots;
extern moon_settings world_ms;
extern int chunks_explored;

void world_init(u8 *block_mem, chunk_t *slot_mem, page *pages, int npages);
void world_open(int moon, const moon_settings *ms);
int world_progress(void);           /* 0..100 while the first chunks load */
void world_center(int x, int z);    /* keeps the 5 x 5 patch around the player */
chunk_t *chunk_at(int cx, int cz);  /* ready chunks only */
int world_get(int x, int y, int z); /* B_AIR outside, B_ROCK in chunks not there yet */
int world_loaded(int x, int z);
void world_set(int x, int y, int z, int b);
int world_gen_step(void);             /* generates the next missing chunk (runs in the background task) */
int world_mesh_step(int urgent_only); /* rebuilds one section; 0 when there is nothing to do */
void world_forget_moon(int moon);
extern void (*chunk_ready_cb)(chunk_t *c, int first_time);
#endif
