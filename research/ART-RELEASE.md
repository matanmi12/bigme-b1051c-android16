# Art release preparation (CC BY 4.0) - 2026-11-28

Status: PREPARED, NOT PUBLISHED. Nothing was pushed, uploaded or flashed. Owner decision 2026-11-28: the InKognito graphics
are open; first stated as CC0, then corrected the same day to **CC BY 4.0** (attribution required). Credit line:
"InKognito (github.com/matanmi12/bigme-b1051c-android16), CC BY 4.0". The owner's personal name is not used anywhere.

## What changed in the tree
- `ART-LICENSE.md` (working-folder root, staged to the repo root): license statement, credit line, list of 42 covered files.
- `work/rom/release-src/credits/LICENSES.md`: "Brand art" section = CC BY 4.0; ROM row points to it; the boot-logo row
  no longer says that image 2 keeps a Bigme icon (see below).
- `tools/scripts/stage_public.py`: explicit `ART_FILES` allowlist (42 PNGs, copied outside the text redaction, aborts
  if a listed file is missing or matches photoshoot / pic_original / color-baseline / icons-bigme / donor / .bin / .jpg)
  plus `ART-LICENSE.md`. All earlier NEVER / RAW_LOG / SKIP rules are untouched.
- The legal text of CC BY 4.0 is linked, not copied (no network fetch was made; add `licenses/CC-BY-4.0.txt` from
  creativecommons.org if the owner wants it bundled; `licenses/CC-BY-SA-4.0.txt` is a different license).

## The Bigme low-battery corner: finding
No file we ship contains it. Checked by decoding the logo partition streams (tools/scripts/logo_tool.py):
- The shipped logo `1b580939` (all releases alpha5..v1.0, kit/logo-02.zlib sha `b9e7c485`) has image 0, 2, 38 with a
  completely flat top-right region. Image 2 is pixel-identical to `work/charger/out/lk-image2.png`, our own drawing
  (badge + battery + bolt), and `make_charger_frames.py work/bootlogo/bw/bw-step0.png` regenerates it byte-for-byte
  (lk-image2 `8e9219fb`, battery_scale `d532096c`). Decoded image 2 raw sha256 `6f764147...07cfc`.
- The Bigme icon survives only in OLD candidate partitions (full 15 MiB `.bin`, which also hold Bigme's other stock images):
  `work/bootlogo/bw/logo-candidate-bw.bin` (24ac4106, 1891 px), `work/bootlogo/logo-candidate-cream.bin` (264aba89) and
  `work/design/neutral/logo-candidate-cream-neutral.bin` (6db7050a), made with `logo_tool.py --battery-from-2`. They are
  `.bin`, never staged, never published. The stale sentence in LICENSES.md (written before the own battery of WRITE 11,
  574cd488) was the only public trace; it is corrected.
- Therefore no redraw and no regeneration was needed, and no `*.bigme-superseded` file was created. Hint for later: keep
  `--battery-from-2` out of any build (it is the only code path that pastes Bigme pixels); `make_charger_frames.py` is the
  path for image 2.
- Scan of every 1860x2480 PNG for a non-flat top-right corner: only mock-up / test cards (excluded, below).

## Approved and staged (42 files, sha256 of the files as of this date)
Ship in the ROM: shutdown-*, badge-*, nav PNGs, both wallpapers (payload.json defaults), the bootanimation frames
(inside module `b1051c-bootanim` rom1 zips, from bw-cream / bw-dark), LK images 0/2/38 (kit/logo, from bw-cream/bw-step0 and
lk-image2). Source-only: bw/ (white; base of LK image 2 and charging), bw-cream/dark step PNGs, inkognito-1860x2480-*,
owner-back-home-recents.png (the owner's spray sketch the nav buttons were adapted from), battery_scale.png.
Checked: no Bigme UI, stock icon, photo of a person or personal data seen on a contact sheet of all candidates; PNG metadata
holds nothing but `Frames` (battery_scale) and a trivial EXIF block (owner-back-home-recents: size only, no GPS/author).
Fonts drawn into images: Rubik / Lilita One (OFL, fine).

```
743e2804fc1a75743cfa9af9557cc90a7d544b8e8fd47cc7aca1863675392f97  work/bootlogo/bw/bw-step0.png
724272ed54c02c0f70d029ce71670335f7d5c5f429aa2b4ee20ed9e59686f231  work/bootlogo/bw/bw-step1.png
018c2e2798ec4dd99c31f625fdf0017d2372168569cd13ab48ec6b98ae06c456  work/bootlogo/bw/bw-step2.png
428d62c15df6a3bde7f9ad2e211c7050cfa663e0f088fc89e3678e287301d60f  work/bootlogo/bw/bw-step3.png
7b29c874f626138d19122758bf1e61f43e5bfc17373416dbd665bd4390101440  work/bootlogo/bw/bw-step4.png
d2076eea0b83ffe168cb31bd6eba68c785a838e86d6e4f790da84d3a993fbf71  work/bootlogo/bw-cream/bw-step0.png
ea5912c8e2d9ca25d069446011e0304da9941e8de36d8d6f5f9a14ec40a28b02  work/bootlogo/bw-cream/bw-step1.png
2626783e68602acfc05cf4969f7697621fb3b394be3a57cdad15e864cd2a0822  work/bootlogo/bw-cream/bw-step2.png
f01b6b845ac839ea079b46afadc88c636642979ff91e1e4f24ecb531ad6bf794  work/bootlogo/bw-cream/bw-step3.png
6a1269d816bf9298ca0050921c7f346da7a15a967c987eafe220545872796517  work/bootlogo/bw-cream/bw-step4.png
e8a8c4bc9fff8418fb16adc9189b0b83f195749d37e2de5f270ac4ccb5046c96  work/bootlogo/bw-dark/bw-step0.png
51e3feaf1dc2088bcc0549089006cc3244c4a258321faea0c72f3ee967ca9d4f  work/bootlogo/bw-dark/bw-step1.png
d3e54639cc552e5b039c93d0f6343483120fa53aba767a65fb9a73772f9e0a9a  work/bootlogo/bw-dark/bw-step2.png
95fecb8a21e564debdfe50139a37b6610eecfd8a41c4ce235929184cb799f1eb  work/bootlogo/bw-dark/bw-step3.png
4d905719e4a1344959f6d5e8ea695626ae3aa772915bfa8089c152f382d06c48  work/bootlogo/bw-dark/bw-step4.png
2f5c9cc0f72112f644db9db5fc5c0b590fd6e8ffdedfc1266e584bb68cc2d7d9  work/bootlogo/inkognito-1860x2480-cream.png
16c222ac66fb4f7474354d160afa3e5b7ba2a29a0754afa46a64a70e8cb70837  work/bootlogo/inkognito-1860x2480-white.png
d2076eea0b83ffe168cb31bd6eba68c785a838e86d6e4f790da84d3a993fbf71  work/app/einkctl/assets/shutdown-bw-0.png
ea5912c8e2d9ca25d069446011e0304da9941e8de36d8d6f5f9a14ec40a28b02  work/app/einkctl/assets/shutdown-bw-1.png
2626783e68602acfc05cf4969f7697621fb3b394be3a57cdad15e864cd2a0822  work/app/einkctl/assets/shutdown-bw-2.png
f01b6b845ac839ea079b46afadc88c636642979ff91e1e4f24ecb531ad6bf794  work/app/einkctl/assets/shutdown-bw-3.png
6a1269d816bf9298ca0050921c7f346da7a15a967c987eafe220545872796517  work/app/einkctl/assets/shutdown-bw-4.png
e8a8c4bc9fff8418fb16adc9189b0b83f195749d37e2de5f270ac4ccb5046c96  work/app/einkctl/assets/shutdown-bw-dark-0.png
51e3feaf1dc2088bcc0549089006cc3244c4a258321faea0c72f3ee967ca9d4f  work/app/einkctl/assets/shutdown-bw-dark-1.png
d3e54639cc552e5b039c93d0f6343483120fa53aba767a65fb9a73772f9e0a9a  work/app/einkctl/assets/shutdown-bw-dark-2.png
95fecb8a21e564debdfe50139a37b6610eecfd8a41c4ce235929184cb799f1eb  work/app/einkctl/assets/shutdown-bw-dark-3.png
4d905719e4a1344959f6d5e8ea695626ae3aa772915bfa8089c152f382d06c48  work/app/einkctl/assets/shutdown-bw-dark-4.png
f8d03bfe7fc07d7e393106702ea6a6fcd9d23a7815a40408469cfba73bfbf767  work/app/einkctl/assets/shutdown-cream.png
482a41c82d9a9204b8396e932e0879b4f29de5788e0eb9b90bde0bddf9e10044  work/app/einkctl/assets/nav/refresh.png
2f5c9cc0f72112f644db9db5fc5c0b590fd6e8ffdedfc1266e584bb68cc2d7d9  work/app/sleep/assets/badge-cream.png
4d905719e4a1344959f6d5e8ea695626ae3aa772915bfa8089c152f382d06c48  work/app/sleep/assets/badge-dark.png
f4e49ab48439280d4fbff51a6e9aef75a698b8998d31d5ec1cf6021d5940ea65  work/app/navoverlay/res/drawable-nodpi/ic_sysbar_back.png
ed9006a007958d16b6e05d266aa943627b3665908e9c943aee7f60abd04a2a58  work/app/navoverlay/res/drawable-nodpi/ic_sysbar_home.png
3f1d5b20f6c9d73b49aa7a534512b99c26f69e5612598904281b065cd1ff267f  work/app/navoverlay/res/drawable-nodpi/ic_sysbar_recent.png
561400dd719595f8e49d6cccb23f4e9003fe4e107429f74d67cf908591b9010f  work/app/navoverlay/res/drawable-nodpi/ic_taskbar_all_apps_search_button.png
561400dd719595f8e49d6cccb23f4e9003fe4e107429f74d67cf908591b9010f  work/app/navoverlay/res/drawable-nodpi/ic_transient_taskbar_all_apps_search_button.png
561400dd719595f8e49d6cccb23f4e9003fe4e107429f74d67cf908591b9010f  work/app/navoverlay/res/drawable-sw720dp-nodpi/ic_transient_taskbar_all_apps_search_button.png
1eee73f2fb69b2f8c4a70fd8adb943f9b943247e606af16fdea6e452a54f1c2b  work/design/controls/spray/owner-back-home-recents.png
4d8d487b9fc9dd1bcddc420f574321d978c7f8af2ae347b7b0e012c791a97412  work/design/cat-test/wallpaper-D-cream.png
84a2ad266876d2f7c9d193343da0b1704464ad7a7407482dac46e169ecd89903  work/design/dark-test/dark-D.png
8e9219fbbffd52e974ff00e42f856b54ce7ee1487826c8ae2bb320cd9bd6446b  work/charger/out/lk-image2.png
d532096c6f094d9160b05ab60d11731ca5ced11a04027154f32769643050782a  work/charger/out/battery_scale.png
```

## Stays private, and why
- `pic_photoshoot.jpg`, `pic_original.png`, `work/design/color-baseline/` (personal photo): personal.
- `work/icons-bigme/`, the dev icon pack and icons module: Bigme stock icons + third-party logos + the owner's app list.
- All `*.bin` / `*.img` logo partitions and candidates: contain Bigme's stock images (incl. the old icon corner).
- Mock-up and test cards (`*-card.png`, `compare-*.png`, `palette-test*`, `controls-*`, `spray-*`, `dark-fur-card`, cat-test
  A/B/C, dark A/B/C, wallpaper-D / -white, bw-prototype, neutral/*): not shipped, working material; not reviewed one by one for
  Bigme UI, so left out. Add later after a look if wanted.
- Owner's untouched sources at the top of the folder (`boot logo.jpeg`, `dark_bg.jpeg`, `wallpaper1.jpeg`,
  `inkognito_os_ui_preview.html`, `bigme features.docx`): not in any staged tree; `bigme features.docx` is Bigme-related.
- The review pages with Bigme art, `donor-raw/`, keys: unchanged NEVER rules.
- AI disclosure (owner info 2026-11-28; which pieces is not recorded): "Some of this artwork was created with the help of AI image tools (ChatGPT and Claude, used under paid plans whose terms assign output rights to the user) and then selected, edited and composed by the InKognito project. The CC BY 4.0 license applies to the extent the project holds rights in the material." It is in ART-LICENSE.md and the LICENSES.md Brand art section. No further legal claim is made.

## Publish steps for later (owner approval needed for each)
1. Owner approves publishing the art. 2. `python3 -I tools/scripts/stage_public.py ~/Desktop/Bigme /tmp/stage` (DST must not
exist); `pii_scan.py` the staging; confirm 42 PNGs + 5 OFL fonts, no other images. 3. Sync into the clone with the usual
anchored rsync excludes (git fetch + fast-forward first, keep `.github/` Buy Me a Coffee files); hand-edit README with a
"Artwork: CC BY 4.0, see ART-LICENSE.md" line. 4. Commit with the noreply identity, scan every commit tree, review the staged
diff list (whole-tree staging brings unrelated private changes). 5. Push only on the owner's word. 6. The next ROM build then
ships the corrected LICENSES.md (release dirs of earlier builds are left as published).
