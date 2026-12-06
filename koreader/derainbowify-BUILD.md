# derainbowify Android libraries: what we built

InKognito ships `derainbowify.koplugin` in the KOReader plugins folder (GPL-3.0, author Euphoriyy).
The Lua files are unmodified. The two Android arm64 libraries are built by us, not taken from the upstream release zip.

- Upstream source (complete and corresponding): https://github.com/Euphoriyy/derainbowify.koplugin/tree/f2892a219da65bd765d34ae2140a5dd706dfc42b
  (commit `f2892a219da65bd765d34ae2140a5dd706dfc42b`, directory `ffi/`). We did not change the C sources.
- Built 2026-10-19 with Android NDK r26d (clang 17.0.2, recorded inside the libraries), target
  `aarch64-linux-android21`, compiling the `ffi/` C sources directly as shared objects (upstream's Makefile was not run).
  The libraries that were built have these names and sha256:

| File | sha256 |
|---|---|
| `libs/color_detect-android-arm64.so` | `0579336f48bb593999ac024c7b6c660d93602e7c7aace674292eea47a5aaefc0` |
| `libs/moire_filter-android-arm64.so` | `6805a9f8263e64286583cedf888eb0b7614e7ff3ef2052b3ed7faacb66fb1d14` |

## Reproducing the build (2026-11-28)

Script: `build-derainbowify.sh` (next to this file). It checks out upstream commit
`f2892a219da65bd765d34ae2140a5dd706dfc42b`, then compiles with NDK r26d (`26.3.11579264`, clang 17.0.2 as in the shipped
files) using `aarch64-linux-android21-clang` and upstream's own flags from `ffi/*/Makefile` (PLATFORM=android-arm64):
`-O3 -fPIC -shared -Wall -fvisibility=hidden -std=gnu99 -D_GNU_SOURCE -D_DEFAULT_SOURCE -static-libgcc -funwind-tables
-fstack-protector -no-canonical-prefixes`, link `-Wl,--export-dynamic` (moire_filter also `-lm`). The Makefile's
`-Wl,-rpath,'$ORIGIN'` is NOT in the shipped files (no RUNPATH), so it is omitted. Output goes to `derainbowify-build/`.
ABI: arm64 only (aarch64, API 21).

| File | sha256 of rebuild | vs shipped |
|---|---|---|
| `color_detect-android-arm64.so` | `0579336f48bb593999ac024c7b6c660d93602e7c7aace674292eea47a5aaefc0` | byte-identical |
| `moire_filter-android-arm64.so` | `4ba0061e8ef83d35a493ca66ec77f317c53a080e4b64c4c5649e00fb144e3d20` | not identical (same size 39104, same sections, dynamic and static symbols); only the order of string literals in `.rodata` differs |

The shipped moire_filter embeds the assert file name of `pffft.c` as 99 slashes plus
`derainbowify/src/ffi/moire_filter_pffft/pffft.c` (the original build ran from a `/derainbowify/src` tree); the script
pins `__FILE__` to that string. Neither library has a build-id.

The PFFFT library used by the moire filter is
under the FFTPACK license (`licenses/BSD-PFFFT-FFTPACK.txt` in the ROM download).
