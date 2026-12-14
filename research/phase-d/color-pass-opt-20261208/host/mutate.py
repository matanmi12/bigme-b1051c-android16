#!/opt/homebrew/bin/python3.14 -I
import subprocess, os, sys, shutil
os.chdir('/private/tmp/claude-501/s/497387657035/scratchpad/host-0164')
muts = [
 ("L.carry = e * 7;", "L.carry = e * 6;"),
 ("L.p0 = L.p1 + e * 5;", "L.p0 = L.p1 + e * 4;"),
 ("if (t > 0) L.nxt[t - 1] = L.p0 + e * 3;", "if (t > 1) L.nxt[t - 1] = L.p0 + e * 3;"),
 ("L[r].store = !j->reuse || g_crowseq[y + r] == j->cseq;", "L[r].store = !j->reuse || g_crowseq[y + r] >= j->cseq;"),
 ("g_crowtet[y] != want)) {\n                    uint64_t t0", "g_crowtet[y] != 7)) {\n                    uint64_t t0"),
 ("(j->soft && g_crowtet[y] != want)) {\n            conv_lookup((const uint32_t*)(g_craw", "(j->soft && g_crowtet[y] != want && y > 3)) {\n            conv_lookup((const uint32_t*)(g_craw"),
 ("const int t0 = 2 * (R - 1), tend", "const int t0 = 2 * (R - 1) + 1, tend"),
 ("if (soft && (g_ct_snap || text > 0)) memset", "if (soft && (g_ct_snap)) memset"),
 ("vsraq_n_u16(t, t, 8), 8);", "vsraq_n_u16(t, t, 7), 8);"),
 ("if (vmaxvq_u8(x) != 0) {", "if (vmaxvq_u8(x) > 1) {"),
 ("if (!j->reuse || g_crowseq[y + r] > j->synced)", "if (!j->reuse || g_crowseq[y + r] >= j->synced)"),
 ("if (y < j->fs_top || y >= j->fs_bot) memcpy", "if (y < j->fs_top || y > j->fs_bot) memcpy"),
 ("if (j->soft) { g_crowseq[y] = g_cseq; (*conv)++; }                 // restamp only (soft force)", "if (j->soft) { (*conv)++; }"),
 ("L[r].down = y + r < j->y1 - 1;", "L[r].down = y + r < j->y1;"),
 ("memset(err, 0, sizeof err);\n    int c0 = 0;", "int c0 = 0;"),
 ("const uint16x8_t t = vmlaq_n_u16(k128, vmovl_u8(d.val[c]), 63);", "const uint16x8_t t = vmlaq_n_u16(k128, vmovl_u8(d.val[c]), 64);"),
 ("if (vminvq_u32(vandq_u32(vceqq_u32(a, vprev), vceqq_u32(b, vprev))) == 0xffffffffu) { vst1q_u32(out + i, vpo); vst1q_u32(out + i + 4, vpo); continue; }\n        const uint8x8x4_t", "if (vminvq_u32(vceqq_u32(a, vprev)) == 0xffffffffu) { vst1q_u32(out + i, vpo); vst1q_u32(out + i + 4, vpo); continue; }\n        const uint8x8x4_t"),
]
only = [int(a) for a in sys.argv[1:]]
base = open('build_opt/color_core.inc').read()
for i, (old, new) in enumerate(muts, 1):
    if only and i not in only: continue
    if base.count(old) < 1: print(f"mut {i}: PATTERN NOT FOUND: {old[:60]!r}"); continue
    d = f"mut_{i}"; shutil.rmtree(d, ignore_errors=True); os.mkdir(d)
    shutil.copy('build_opt/color_params.inc', d)
    open(d + '/color_core.inc', 'w').write(base.replace(old, new, 1))
    r = subprocess.run(["clang++", "-std=c++17", "-O2", "-ffp-contract=off", "-I.", "-w", f'-DOPT_PARAMS="{d}/color_params.inc"', f'-DOPT_CORE="{d}/color_core.inc"', "-o", d + "/bench", "bench164.cpp", "-lpthread"], capture_output=True, text=True)
    if r.returncode: print(f"mut {i}: compile fail {r.stderr[:200]}"); continue
    r = subprocess.run([d + "/bench", "equiv", "30", "30", "1"], capture_output=True, text=True)
    out = (r.stderr + r.stdout).strip().split("\n")
    first = [l for l in out if "MISMATCH" in l or "equiv OK" in l or "FAIL" in l][:1]
    print(f"mut {i} [{old[:48]!r}]: {first}")
    shutil.rmtree(d, ignore_errors=True)
