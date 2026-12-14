# GPU shadow, round 4 test plan (module 0.1.61-gpushadow4)

Build: work/module/test/b1051c-eink-compat-v0.1.61-gpushadow4.zip. Probe: work/gpu-probe/out/gpu_probe (new options -p -r -u).
Nothing here was run by its author. Set every knob at run time as root, never at boot. Always end with `gpu 0` and restore the values noted at the start.
Common: `perf 2`, `gpu_cmp 10` (more compares), scroll a long page (KOReader or Settings list) for 40 s per phase; one phase = one logcat capture (`logcat -c` first, grep `hwcshim`).

## New knobs (all vendor.debug.hwc.shim.*)
| knob | default | meaning |
|---|---|---|
| gpu_when | 1 | 1 = GPU job right after the CPU colour pass, before the ioctl (GPU time delays the commit); 0 = after the ioctl (round 3 behaviour) |
| gpu_reps | 1 | 1..8 draws back to back in one job; each repetition timed |
| gpu_sync | 0 | 0 = glFlush+glFinish; 1 = eglCreateSyncKHR(FENCE) + glFlush + eglClientWaitSyncKHR (100 ms); falls back to glFinish, logged once |
| gpu_inval | 1 | glInvalidateFramebuffer on the output before each draw (no tile load of the old frame); 0 = round 3 behaviour |
| gpu_rebind | 0 | 1 = glEGLImageTargetTexture2DOES on the input every frame (stale-texture test) |
| gpu_prio | 0 | read at GPU init only (set before the first `gpu 1` after a composer start; a change needs a composer restart, i.e. reboot): 1 = EGL_IMG_context_priority HIGH (SurfaceFlinger's context is HIGH, ours is MEDIUM), 2 = LOW |

## A. Mismatch phases (var 0 only; each decides one thing)
1. `gpu_var 0 gpu_when 1`: the default and the main test. Expect differ=0 if the cause is the 10 ms gap (round 3 placement).
2. `gpu_var 0 gpu_when 0`: reproduces round 3. If 1 is clean and 2 is not: the buffer changes between the CPU read and the GPU read (SF re-renders into it).
3. `gpu_var 0 gpu_when 1 gpu_rebind 1`: only if phase 1 still shows mismatches classified as "GPU matches neither" (decides stale texture).
4. Repeat 1 while the screen is static, then with a fast scroll, to see whether mismatches track SF frame rate.

Reading the compare output (4 lines per compare; the last only on a mismatch):
```
gpu cmp: var=0 ref=cpu-nearest (must be exact) compared=4612800 px differ=N maxdiff=M rows_differ=R of 1860 first_row=A last_row=B runs=K [a-b,c-d,..up to 4] first=(x,y) cpu=.. gpu=..
gpu cmp id: cpu: ring_seq=S ino=I ring_idx=X newest_seq=Q fallback_all_busy=0|1 fence_unfinished=0|1 | gpu: slot=n slot_ino=I slot_import_seq=S2 job_ino=I job_seq=S2 handle=P handle_ino_ok=0|1 imported_now=0|1 | when=W pass_end->gpu_submit=U us pass_end->gpu_done=U us
gpu cmp fp (client target, 48 sample rows): during CPU pass: same|CHANGED n/48 sample rows (y a..b, T us apart) | CPU pass end -> before GPU job: .. | during GPU job: .. | CPU pass end -> after GPU job: ..
gpu cmp why: classification of m sampled differing rows (of total): gpu==now a, cpu(g_cproc)==now only b, neither c => <verdict>
```
Decision table:
- `ino` equal, `handle_ino_ok=1`, fp "CHANGED" in any window, verdict "GPU matches the CURRENT buffer content" -> SF wrote into the client target after the CPU read (content race). `ring_idx>0` there = the picker chose an older ring entry that SF had already re-dequeued (see below).
- fp "during CPU pass: CHANGED" -> the CPU pass itself read a buffer under rendering (production tearing issue): check `fallback_all_busy` / `fence_unfinished`.
- fp same everywhere + verdict "GPU matches neither" -> GPU side read stale/other data: run phase 3 (rebind), then look at EGLImage handling.
- `ino != job_ino` or `handle_ino_ok=0` -> identity bug on our side.
- `pass_end->gpu_submit` should be near 0 with gpu_when 1 (the gap the race needs).

## B. Slowdown phases (var 0, then repeat the winner pair for 1 and 2; gpu_cmp 0 to keep CPU compare out of the timing)
Log: per frame (perf>=2)
```
perf1-gpu var=V when=W sync=S[(fell back to glFinish)] reps=N gpu_wrap_us= gpu_draw_us= gpu_lut_us= handoff_us= setup_us= call_us= wait_us= wake_us= rep_us=a/b/c cpu=c0/c1 gpu=ok slot=n
```
handoff = commit thread submit -> GPU thread running; setup = state setup before the first draw (wrap and LUT apart); call = glDrawArrays return; wait = flush -> finish done (rep 1); wake = GPU thread done -> commit thread running; rep_us = draw+finish per repetition; cpu = CPU the GPU thread started/ended on.
Every 60 frames `gpu summary2 ... (mean/p50/max us): handoff .. setup .. call .. wait .. wake .. | draw+finish rep1 .. rep2+ mean=.. | GPU thread ended on: cpuN:count ...`.

5. `gpu_reps 1` baseline, `gpu_sync 0`, `gpu_inval 1` and again `gpu_inval 0` (is the old-frame tile load the cost? compare rep1 draw+finish).
6. `gpu_reps 4`: rep2..4 much faster than rep1 -> ramp-up (DVFS / power gate / cold cache); all equal and slow -> contention or the workload on this buffer.
7. `gpu_sync 1`: wait_us much smaller than glFinish wait -> glFinish itself was the cost; equal -> GPU really takes that long.
8. `gpu_when 0` vs `1` with reps 1: sparse load right after the CPU burst vs after the ioctl (CPU/GPU DVFS state differs).
9. Probe on the tablet (no composer): `gpu_probe -v B -n 60 -p 168` (sparse, one frame per 168 ms; first 10 frames printed one by one), `-p 168 -r 3` (rep 1/2/3), `-p 0` (back to back, previous result 4.1 ms), `-u 0xa00` and `-u 0x1a00`-style extra input usage (framebuffer bit; may be refused by the allocator, the tool says so). If `-p 168` rep 1 is ~12 ms and rep 2 ~4 ms: sparse-load ramp-up is the cause, reproduced without the composer.
10. Optional, restart needed: `gpu_prio 1`, reboot, phase 5 again (does a HIGH priority context stop SF's jobs from delaying ours?).

## Sysfs / procfs to sample during each phase (CANDIDATES, discover read-only on the device first: `ls` under each, nothing was verified here)
Sample every 50 ms in a root shell loop to a file, timestamped; join with logcat by time.
- GPU clock: `/sys/class/devfreq/*mali*/cur_freq`, `.../min_freq`, `.../max_freq`, `.../available_frequencies`, `.../trans_stat`, `.../load` (some kernels), `.../governor`; `/sys/class/devfreq/*gpu*/`.
- MediaTek GED: `/sys/kernel/ged/hal/current_freqency` (sic), `/sys/kernel/ged/hal/gpu_utilization`, `/sys/kernel/ged/hal/total_gpu_freq_level_count`, `/sys/kernel/ged/hal/custom_boost_gpu_freq`, `/sys/kernel/ged/hal/custom_upbound_gpu_freq`; `/sys/module/ged/parameters/*` (e.g. gpu_dvfs_enable, ged_force_mdp_enable).
- `/proc/gpufreq/gpufreq_opp_freq`, `/proc/gpufreq/gpufreq_var_dump`, `/proc/gpufreq/gpufreq_power_dump`, `/proc/gpufreqv2/*` (mt6877 may use v1 or v2).
- Mali kbase: `/sys/kernel/debug/mali0/*` (debugfs; e.g. `ctx`, `gpu_memory`, `mem_pool_*`), `/sys/devices/platform/*mali*/{utilization,power_policy,core_mask,js_*,dvfs_period,gpu_power_state,mem_pool_size}`; `/proc/mali/*`.
- CPU side of the GPU thread: `/sys/devices/system/cpu/cpu*/cpufreq/scaling_cur_freq`, `/proc/<composer pid>/task/<tid of hwcshim-gpu>/stat` (field 39 = last CPU), `/proc/interrupts` lines for the GPU.
- Power gating evidence: `/sys/kernel/debug/clk/clk_summary` (GPU clocks enable_count), `/sys/kernel/debug/pm_genpd/pm_genpd_summary` (mfg domains on/off).

### Optional, reversible: pin the GPU clock for ONE phase (only after discovering the nodes read-only; skip if unsure)
Purpose: if pinned-max timing equals the probe's back-to-back timing, DVFS ramp-up is the cause. Record the old value of every node first, write the test value, run exactly one phase, write the old value back in the same shell (use a trap), and verify by reading it again. Candidates: `/sys/class/devfreq/*mali*/min_freq` (set equal to max_freq), `/sys/kernel/ged/hal/custom_boost_gpu_freq`, `/sys/kernel/ged/hal/custom_upbound_gpu_freq`, a `power_policy` node set to always-on. A reboot restores all of them if a restore is missed. Do not leave the GPU pinned: battery and heat.
