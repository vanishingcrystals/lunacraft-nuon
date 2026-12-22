/* chunk checksums, compare PC and NUON output */
#include "worldgen.h"
#ifdef NUON
#include <nuon/bios.h>
#define PR kprintf
#else
#include <stdio.h>
#define PR printf
#endif
static u8 b[CHUNK_BYTES];
int main(void)
{
	int i, k;
	for (i = 0; i < 24; i++) {
		moon_settings ms;
		u32 h = 2166136261u;
		ms.seed = 0x9E3779B97F4A7C15ull * (i / 4 + 1);
		ms.tree_cover = 40 + i * 2;
		ms.roughness = (i * 37) % 101;
		ms.wildlife = 50;
		ms.creative = 0;
		generate_chunk(b, i % 5 - 2, i % 7 - 3, &ms);
		for (k = 0; k < CHUNK_BYTES; k++)
			h = (h ^ b[k]) * 16777619u;
		PR("chunk %d %x\n", i, h);
	}
	PR("end\n");
#ifdef NUON
	for (;;)
		;
#endif
	return 0;
}
