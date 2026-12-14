#!/bin/sh
cd /private/tmp/claude-501/s/497387657035/scratchpad/host-0164
./bench164 equiv 300 40 100000 > fin_equiv_a.txt 2>&1
./bench164 equiv 30 250 200000 > fin_equiv_b.txt 2>&1
./bench164_sp smoothprobe 50000 > fin_smoothprobe.txt 2>&1
./bench164_sp q6test > fin_q6.txt 2>&1
./bench164_asan equiv 15 40 300000 > fin_asan.txt 2>&1
./bench164_tsan equiv 6 20 400000 > fin_tsan.txt 2>&1
./mutate.py > fin_mutate.txt 2>&1
echo done > fin_done.txt
