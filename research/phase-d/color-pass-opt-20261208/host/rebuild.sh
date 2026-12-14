#!/bin/sh
cd /private/tmp/claude-501/s/497387657035/scratchpad/host-0164
R=~/Desktop/Bigme/work/shim/release
/opt/homebrew/bin/python3.14 -I extract2.py $R/hwcshim-0.1.63.cpp build_orig --inject >/dev/null || exit 1
/opt/homebrew/bin/python3.14 -I extract2.py $R/hwcshim-0.1.64-wip.cpp build_opt >/dev/null || exit 1
clang++ -std=c++17 -O2 -ffp-contract=off -I. -Wall -Wno-unused-function -Wno-unused-variable -Wno-unused-parameter -Wno-sign-compare -o bench164 bench164.cpp -lpthread 2>&1 | grep -E "error|warning: (unused|variable)" | head -30
