// original generator against the port
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <vector>
#include <glm/glm.hpp>
#include "chunk_generation.h"
#include "moon_settings.h"
extern "C" {
#include "worldgen.h"
}
int main(int argc, char **argv)
{
	int n = argc > 1 ? atoi(argv[1]) : 60;
	long same = 0, tot = 0, exact = 0, solid = 0, hdiff = 0;
	int worst = 0;
	std::vector<BlockID> a(CHUNK_BYTES);
	std::vector<u8> b(CHUNK_BYTES);
	for (int s = 0; s < n; s++) {
		MoonSettings ms{};
		moon_settings ps{};
		ms.seed = ps.seed = 0x9E3779B97F4A7C15ull * (s / 6 + 1);
		int c = (s * 25) % 101, r = (s * 37) % 101;
		ms.tree_cover = c / 100.0f;
		ms.terrain_roughness = r / 100.0f;
		ps.tree_cover = c;
		ps.roughness = r;
		int cx = s % 6 - 3, cz = (s * 7) % 11 - 5;
		GenerateChunk(a.data(), cx, cz, ms);
		generate_chunk(b.data(), cx, cz, &ps);
		int d = 0;
		for (int i = 0; i < CHUNK_BYTES; i++) {
			d += (u8)a[i] != b[i];
			solid += b[i] != 0;
		}
		for (int i = 0; i < CS * CS; i++) {
			int y = 127, z = 127;
			while (y && !(u8)a[i * 128 + y])
				y--;
			while (z && !b[i * 128 + z])
				z--;
			hdiff += y != z;
		}
		same += CHUNK_BYTES - d;
		tot += CHUNK_BYTES;
		exact += d == 0;
		if (d > worst)
			worst = d;
		if (d && argc > 2)
			printf("seed %d chunk %d,%d cover %d rough %d: %d blocks differ\n", s / 6, cx, cz, c, r, d);
	}
	printf("%d chunks: %.4f%% of blocks identical, %ld chunks bit-exact, worst chunk %d blocks off, %.4f%% of surface "
		   "columns differ\n",
		   n, 100.0 * same / tot, exact, worst, 100.0 * hdiff / (n * 1024.0));
}
