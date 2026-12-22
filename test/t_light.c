/* light of the meshed faces against a flood fill */
#include "world.h"
#define N 96
static u8 sky[N][CH][N], blk[N][CH][N];
static int qu[N * CH * N * 4];
int main(void)
{
	int s, x, y, z, i;
	long cmp = 0, bs = 0, bb = 0;
	u8 *mem = malloc(SLOTS * CHUNK_BYTES);
	chunk_t *sl = malloc(SLOTS * sizeof(chunk_t));
	page *pg = malloc(3000 * sizeof(page));
	moon_settings ms = {0, 90, 50, 50, 0};
	world_init(mem, sl, pg, 3000);
	for (s = 0; s < 6; s++) {
		int h = 0, t = 0;
		ms.seed = 777 + s * 1234567ull;
		world_open(0, &ms);
		world_center(16, 16);
		while (world_gen_step()) {
		}
		for (i = 0; i < 300; i++)
			world_set(rnd_int(-30, 60), rnd_int(40, 80), rnd_int(-30, 60), i & 1 ? B_LIGHT : B_AIR);
		memset(sky, 0, sizeof sky);
		memset(blk, 0, sizeof blk);
#define PUSH(X, Y, Z) qu[t++] = ((X) * N + (Z)) * CH + (Y)
		for (x = 0; x < N; x++)
			for (z = 0; z < N; z++) {
				int l = 9;
				for (y = CH - 1; y >= 0; y--) {
					int b = world_get(x - 32, y, z - 32);
					if (OPAQUE(b))
						l = 0;
					if (l) {
						sky[x][y][z] = 9;
						PUSH(x, y, z);
					}
					if (b == B_LIGHT) {
						static const int d[6][3] = {{1, 0, 0},  {-1, 0, 0}, {0, 1, 0},
													{0, -1, 0}, {0, 0, 1},  {0, 0, -1}};
						for (i = 0; i < 6; i++) {
							int X = x + d[i][0], Y = y + d[i][1], Z = z + d[i][2];
							if (X < 0 || Z < 0 || Y < 0 || X >= N || Z >= N || Y >= CH)
								continue;
							if (!OPAQUE(world_get(X - 32, Y, Z - 32))) {
								blk[X][Y][Z] = 9;
								PUSH(X, Y, Z);
							}
						}
					}
				}
			}
		while (h < t) {
			int v = qu[h++], Y = v % CH, Z = v / CH % N, X = v / CH / N, a = sky[X][Y][Z], b = blk[X][Y][Z];
			static const int d[6][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
			a = a ? a - 1 : 0;
			b = b ? b - 1 : 0;
			for (i = 0; i < 6; i++) {
				int nx = X + d[i][0], ny = Y + d[i][1], nz = Z + d[i][2], p = 0;
				if (nx < 0 || nz < 0 || ny < 0 || nx >= N || nz >= N || ny >= CH)
					continue;
				if (i != 2 && a > sky[nx][ny][nz]) {
					sky[nx][ny][nz] = a;
					p = 1;
				}
				if (b > blk[nx][ny][nz]) {
					blk[nx][ny][nz] = b;
					p = 1;
				}
				if (p && t < N * CH * N * 4)
					PUSH(nx, ny, nz);
			}
		}
		while (world_mesh_step(0)) {
		}
		{
			int k;
			page *p;
			chunk_t *c = chunk_at(0, 0);
			for (k = 0; k < 4; k++)
				for (p = c->sec[k].first; p; p = p->next)
					for (i = 0; i < p->n; i++) {
						quad q = p->q[i];
						int dir = (q.w0 >> 26) & 7, w, hh, W = (q.w0 >> 18 & 15) + 1, H = (q.w0 >> 22 & 15) + 1;
						if (q.w1 & 0x20000)
							continue;
						for (w = 0; w < W; w++)
							for (hh = 0; hh < H; hh++) {
								int X = (k & 1) * 16 + (q.w0 & 31), Z = (k >> 1) * 16 + (q.w0 >> 5 & 31),
									Y = q.w0 >> 10 & 255, a, b;
								if (dir < 2) {
									Z += w;
									Y += hh;
									X -= dir;
								} else if (dir < 4) {
									X += w;
									Y += hh;
									Z -= dir - 2;
								} else {
									X += w;
									Z += hh;
									Y -= dir - 4;
								}
								a = sky[X + 32][Y][Z + 32];
								b = blk[X + 32][Y][Z + 32];
								cmp++;
								bs += a != (int)(q.w1 >> 12 & 15);
								bb += b != (int)(q.w1 >> 8 & 15);
							}
					}
		}
	}
	printf("%ld faces: sky light differs on %ld, glow on %ld\n", cmp, bs, bb);
	return 0;
}
