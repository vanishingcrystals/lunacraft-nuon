/* streaming and mesh sizes */
#include "world.h"
#include <math.h>
#include <time.h>
static u8 *mem;
static chunk_t *sl;
static page *pg;
int main(void)
{
	int s;
	long tq = 0, ts = 0, worst = 0;
	double tv[4] = {0}, wv[4] = {0};
	int nv = 0;
	moon_settings ms = {0, 50, 50, 50, 0};
	mem = malloc(SLOTS * CHUNK_BYTES);
	sl = malloc(SLOTS * sizeof(chunk_t));
	pg = malloc(4000 * sizeof(page));
	world_init(mem, sl, pg, 4000);
	for (s = 0; s < 12; s++) {
		int i, k, a, d;
		ms.seed = 0x9E3779B97F4A7C15ull * (s + 1);
		world_open(s & 3, &ms);
		world_center(16, 16);
		while (world_gen_step())
			;
		while (world_mesh_step(0))
			;
		for (i = 0; i < SLOTS; i++)
			for (k = 0; k < 4; k++)
				if (sl[i].sec[k].built) {
					int n = 0;
					for (a = 0; a < 7; a++)
						n += sl[i].sec[k].n[a];
					tq += n;
					ts++;
					if (n > worst)
						worst = n;
				}
		for (a = 0; a < 8; a++) {
			double an = a * M_PI / 4, fx = cos(an), fz = sin(an), cx = 16.5, cz = 16.5,
				   cy = sl[0].blocks ? chunk_at(0, 0)->hi[16 + 16 * 32] + 2.3 : 0;
			int cnt[4] = {0};
			for (i = 0; i < SLOTS; i++)
				for (k = 0; k < 4; k++) {
					section *se = &sl[i].sec[k];
					page *p;
					for (p = se->first; p; p = p->next) {
						int j;
						for (j = 0; j < p->n; j++) {
							quad q = p->q[j];
							int dir = (q.w0 >> 26) & 7, w = ((q.w0 >> 18) & 15) + 1, h = ((q.w0 >> 22) & 15) + 1;
							double x = sl[i].cx * 32 + (k & 1) * 16 + (q.w0 & 31),
								   z = sl[i].cz * 32 + (k >> 1) * 16 + ((q.w0 >> 5) & 31), y = (q.w0 >> 10) & 255, dd,
								   side;
							if (dir == 0 && cx <= x)
								continue;
							if (dir == 1 && cx >= x)
								continue;
							if (dir == 2 && cz <= z)
								continue;
							if (dir == 3 && cz >= z)
								continue;
							if (dir == 4 && cy <= y)
								continue;
							if (dir == 5 && cy >= y)
								continue;
							x += (dir < 2 ? 0 : w / 2.0) - cx;
							z += (dir < 2 ? w / 2.0 : dir < 4 ? 0 : h / 2.0) - cz;
							dd = x * fx + z * fz;
							side = fabs(-x * fz + z * fx);
							if (dd < 0 || side > dd * 0.75 + 8)
								continue;
							for (d = 0; d < 4; d++)
								if (dd < 24 + d * 8)
									cnt[d]++;
						}
					}
				}
			for (d = 0; d < 4; d++) {
				tv[d] += cnt[d];
				if (cnt[d] > wv[d])
					wv[d] = cnt[d];
			}
			nv++;
		}
	}
	printf("%ld sections, %.0f quads each on average, worst %ld\n", ts, (double)tq / ts, worst);
	for (s = 0; s < 4; s++)
		printf("view distance %d: %.0f quads in view on average, worst %.0f\n", 24 + s * 8, tv[s] / nv, wv[s]);
	return 0;
}
