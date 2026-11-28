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

Note: the exact compiler flag line was not saved at the time, so a rebuild from the commit above may differ
byte for byte. The sources are exactly upstream's at that commit. The PFFFT library used by the moire filter is
under the FFTPACK license (`licenses/BSD-PFFFT-FFTPACK.txt` in the ROM download).
