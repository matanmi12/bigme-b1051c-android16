# Device log 2026-12-09 11:00-12:30, blind eye tests CPU vs CPU paced vs GPU live (lab10)

Tablet: test module 0.1.61-lab10, rebooted ~08:00 (composer pid 1391, smooth back to 1 at boot; the test set smooth 2).
Run dir: `research/phase-d/gpu-roadmap-20261208/runs/20261209-110319-eye/` (eye.sh state switcher, dry-run cells, finger_*.log, blind2_*.full.log).
Tool: `eye.sh <cpu | paced [N] | gpu | check | off>`: cpu = gpu 0, clock 37; paced = cpu + `pace_ms N` (effective gap about N + 27 ms; N 7-9 gives 27-28 commits/s in an injected drag); gpu = clock node 0 (950 MHz) + gpu_var 2 + gpu_post 2 + gpu_modes 1 + gpu 2, armed and checked; off = full restore. All states smooth 2, perf 0.

## Dry run (injected 15 s drag / app switch, 1 rep)
cpu 32.9 commits/s, paced N=9 26.8, gpu var 2 at 950 MHz 28.9; app-switch commit 40.3 / 39.6 / 44.8 ms. On this fresh boot var 2 again bit-exact vs CPU tetra (variant-check + verify #1-#8 max 0) and `dither self-test passed (bit-exact on 64 rows)` with var 2 armed.

## Blind test 1 (11:55-12:10), INVALID for the fast scroll path: the owner scrolled with the PEN
Order: 1 paced, 2 gpu, 3 cpu, 4 gpu, 5 cpu, 6 paced. Finding from two perf-2 captures (finger_gpu.log, finger_cpu.log; despite the names both are PEN scrolls): 128 of 129 (gpu) and 99 of 101 (cpu) commits were Regal 0xb4, about 3 commits/s, no `full refresh (scroll end)`. Cause (einkd.c): `vendor.xrz.is_scrolling` is set only by a finger drag on pt_mt (event5); Wacom events (event4) only feed the ink path. So pen scrolling has never used the Fast scroll mode. Owner: scrolls mainly with the pen.
Owner's words (Regal path in all states): gpu: "no ghosting at all" twice, "many flickers" twice, browser once "better, no smears" and once "slow, smears"; cpu: "like 1 with less ghosting", "slightly better, fewer flickers, a little ghosting"; paced: "minimal ghosting, color not good in motion, text smeared", "browser better, very clean".

## Blind test 2 (12:20-12:29), finger, Fast mode verified per state from the kernel `update image` lines
| label | state | 0xb2 updates / all | rate in busy seconds | owner |
|---|---|---|---|---|
| A | gpu | 212 / 220 | 26.2/s | "amazing scrolling, a little ghosting" |
| B | cpu | 134 / 147 | 31.7/s | "less good, picture less nice and full of dirt, ghosting" |
| C | paced 7 | 145 / 162 | 16.9/s | "more ghosting than the two before, more dirt, relatively fast" |
| D | cpu | 277 / 294 | 25.3/s | "great scrolling, medium tolerable ghosting" |
| E | paced 7 | 265 / 275 | 20.9/s | "slightly slow, more dirt than the previous" |
| F | gpu | 174 / 181 | 21.6/s | "very fast, dirty picture, a lot of ghosting" |
Each state got only 3-12 s of actual scrolling. Reading (coordinator's): no consistent GPU-vs-CPU difference (gpu best in round 1, worst ghosting in round 2); paced was rated below cpu both times; ghosting grew with position inside each round (A<B<C, D<E<F), so order / accumulated residue dominated. A fair repeat needs a full refresh before each state and the same gesture.

## End state 12:29
`eye.sh off`: gpu 0, gpu_var 0, gpu_post 0, gpu_modes 0, pace_ms 0, perf 0, clock 37 / 385000, `gpu live: left` confirmed, stay_on 0, composer pid 1391, crash buffer 0, smooth 2 (runtime). No reboot, no install.

## Prepared, not installed
`work/einkd/lab-penscroll/` (einkd.c, einkd-penscroll sha256 51c4d452..., diff, host test 12 cases OK): pen drag > 10 px sets is_scrolling like a finger, not in Pen-mode apps (ink 1), not hover / rubber; knob `persist.b1051c.pen_scroll` (1 default, 0 = today). einkd ships in the eink-compat module (`bin/einkd`, started by service.sh); can be swapped by kill + copy + start, no reboot. Unverified without the device: event4 coordinate ranges / scale, fling after pen lift.
