#!/bin/sh
# Host harness for 0.1.65 (reused from lab10/host, h164 + bench164). Extracts the colour block of 0.1.64, 0.1.65 and lab10 and builds:
#   bench_eq    orig = 0.1.64, opt = 0.1.65          (equivalence with smooth 0/1: bench_eq equiv N M SEED)
#   bench_l10   orig = lab10 (GPU knobs live outside the block), opt = 0.1.65   (SMK=1 equiv: smooth 0/1/2 random)
#   dcheck      opt = 0.1.65: dump (for host_dither_check.py), rowtest (NEON vs scalar), time
set -e
cd "$(dirname "$0")"
R=../../../../work/shim; P=/opt/homebrew/bin/python3.14
$P -I extract2.py $R/release/hwcshim-0.1.64.cpp build_064 >/dev/null
$P -I extract2.py $R/release/hwcshim-0.1.65.cpp build_065 >/dev/null
$P -I extract2.py $R/lab10/hwcshim.cpp build_lab10 >/dev/null
F="-std=c++17 -O2 -ffp-contract=off -I. -I$R/lab10 -Wall -Wno-unused-function -Wno-unused-variable -Wno-unused-parameter -Wno-sign-compare"
O65='-DOPT_PARAMS="build_065/color_params.inc" -DOPT_CORE="build_065/color_core.inc"'
clang++ $F -DORIG_PARAMS='"build_064/color_params.inc"' -DORIG_CORE='"build_064/color_core.inc"' -DOPT_PARAMS='"build_065/color_params.inc"' -DOPT_CORE='"build_065/color_core.inc"' -o bench_eq bench164.cpp -lpthread
clang++ $F -DORIG_HAS_HDR -DORIG_PARAMS='"build_lab10/color_params.inc"' -DORIG_CORE='"build_lab10/color_core.inc"' -DOPT_PARAMS='"build_065/color_params.inc"' -DOPT_CORE='"build_065/color_core.inc"' -o bench_l10 bench164.cpp -lpthread
clang++ $F -DORIG_PARAMS='"build_064/color_params.inc"' -DORIG_CORE='"build_064/color_core.inc"' -DOPT_PARAMS='"build_065/color_params.inc"' -DOPT_CORE='"build_065/color_core.inc"' -o dcheck dcheck.cpp -lpthread
clang++ $F -DORIG_PARAMS='"build_064/color_params.inc"' -DORIG_CORE='"build_064/color_core.inc"' -DOPT_PARAMS='"build_065/color_params.inc"' -DOPT_CORE='"build_065/color_core.inc"' -o tabtool tabtool.cpp -lpthread
