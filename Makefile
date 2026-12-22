# Lunacraft for NUON. Needs the NUON SDK (https://github.com/cubanismo/nuon-sdk):
#   . /path/to/nuon-sdk/env.sh && make
CC = mgcc
AS = llama -fcoff -nologo -c
CFLAGS = -O2 -mreopt -Wall -Igen -Isrc
M3DL = $(VMLABS)/lib/libm3dl.a
FOGFIX = build/mprinltb.o build/mprxtrcl.o
LIBS = $(FOGFIX) -lm3dl -lnise -lmutil
GEN = tables asset_tables
SRC = main game player entity ui sound gfx world worldgen fix mulsf3
OBJ = $(SRC:%=build/%.o) $(GEN:%=build/%.o) build/assets.o build/coro.o build/terrain.o
HDR = $(wildcard src/*.h gen/*.h)

all: lunacraft.cof

dist: lunacraft.cof
	mkdir -p dist && cp lunacraft.cof dist/full.cof && cd dist && vmstrip -F full.cof && mv strip.out lunacraft.cof && rm full.cof
	cd dist && cp lunacraft.cof nuon.run && vmmakeapp nuon.run && mv nuon.run.app nuon.run && rm -f nuon.run.b*

lunacraft.cof: $(OBJ) $(FOGFIX)
	$(CC) -o $@ $(OBJ) $(LIBS)

build/%.o: src/%.c $(HDR) | build
	$(CC) $(CFLAGS) -c $< -o $@
build/%.o: gen/%.c $(HDR) | build
	$(CC) $(CFLAGS) -c $< -o $@
$(FOGFIX): tools/patch_m3dl.py | build
	python3 tools/patch_m3dl.py $(M3DL) build
build/%.o: src/%.s | build
	$(AS) -o $@ $<
build/assets.o: gen/assets.s $(wildcard gen/*.bin) | build
	cd gen && $(AS) -o ../build/assets.o assets.s
build:
	mkdir -p build
clean:
	rm -rf build dist *.cof
.PHONY: all clean dist
