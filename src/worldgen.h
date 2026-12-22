#ifndef WORLDGEN_H
#define WORLDGEN_H
#include "fix.h"
#define CS 32  /* chunk size, as in the original */
#define CH 128 /* world height */
#define CHUNK_BYTES (CS * CS * CH)
#define CIDX(x, y, z) ((y) + ((z) << 7) + ((x) << 12)) /* the original's layout */

typedef struct {
	u64 seed;
	int tree_cover, roughness, wildlife; /* 0..100 */
	int creative;
} moon_settings;

void generate_chunk(u8 *blocks, int cx, int cz, const moon_settings *ms);
void generate_height_map(u8 *hm, int cx, int cz, u64 seed); /* exported for the tests */
extern void (*gen_yield)(void);
#endif
