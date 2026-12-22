#!/bin/sh
# builds and runs the generator comparison; $1 = lunacraft checkout, $2 = chunks
set -e
L=$1; cd "$(dirname "$0")"; mkdir -p ref
for f in chunk_generation.cpp chunk_generation.h moon_settings.h simplex_noise.cpp simplex_noise.h helpers.cpp helpers.h rng.h block.h item.h constants.h; do cp $L/src/$f ref/; done
printf '#pragma once\n#include <glm/glm.hpp>\n#include "moon_settings.h"\n' > ref/moon.h; printf '#pragma once\n#include "block.h"\n' > ref/chunk.h
gcc -O2 -std=gnu89 -I../src -I../gen -c ../src/worldgen.c ../src/fix.c ../gen/tables.c
g++ -std=c++20 -O2 -Iref -I$L/third_party/glm -I../src -I../gen ref_gen.cpp ref/chunk_generation.cpp ref/simplex_noise.cpp ref/helpers.cpp worldgen.o fix.o tables.o -o ref_gen
./ref_gen ${2:-600}
