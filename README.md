# lunacraft-nuon

Port of [Lunacraft](https://github.com/sepulous/lunacraft) to the VM Labs NUON. Runs in [Nuance](https://github.com/andkrau/NuanceResurrection). Not tested on a real player yet.

Written in C and NUON assembly on top of M3DL and NISE, all fixed point. Terrain generation follows the PC version's, so the same seed and settings give practically the same moon (a few blocks at the ends of tree branches and ore veins can differ).

## Running

Open `lunacraft.cof` in Nuance. `nuon.run` is the same program signed for a disc.

## Controls

| NUON | | Nuance default | nuance-controls.txt |
|---|---|---|---|
| C buttons | move | 3 W E R | WASD |
| D-pad / stick | look | arrows | arrows |
| A | mine / shoot | D | E |
| R | place / use | T | Q |
| B | jump, hold for jetpack | F | Space |
| L | next slot | Q | F |
| L + C left/right | previous/next slot | | F + A/D |
| L + C down | drop | | F + S |
| NUON | inventory | S | Tab |
| START | pause | A | Enter |

Inventory: A takes or places a stack, B takes half or places one, L crafts to the bag.

For WASD, replace `[Controller1Mappings]` in `nuance.cfg` with the contents of `nuance-controls.txt`.

## Building

Needs the [NUON SDK](https://github.com/cubanismo/nuon-sdk) (Linux) and Python 3.

    . /path/to/nuon-sdk/env.sh
    make
    make dist

`make dist` writes a stripped `lunacraft.cof` and a signed `nuon.run` to `dist/`.

`gen/` holds the converted assets and tables. To rebuild them from a Lunacraft checkout (needs numpy, Pillow and ffmpeg):

    python3 tools/gen_tables.py /path/to/lunacraft gen
    python3 tools/convert_assets.py /path/to/lunacraft gen

`sh test/build_ref.sh /path/to/lunacraft 600` compares the generator with the original one.

## Known issues

- Moons are only kept in memory. They are gone when the emulator closes.
- View distance is 26 to 44 blocks. Lower it in Options if the game is slow.
- Edits are limited to 24576 blocks across all four moons.
- Small gaps can show between merged faces.
- Ice is opaque.
- The damage formula is the PC version's, which makes it very hard to die. Build with `-DFIXED_DAMAGE` to change that.

## License

MIT, see `LICENSE`. Lunacraft's code and assets are by Blake Abernathy. The original iOS game was made by Charlie Deck.
