#!/usr/bin/env bash
#
# David June 2019
# Tests OFDM modem fading channel performance (default mode), using a simulated channel

results=$(mktemp)
fading_dir=$1
# Raw BER should be around 5% for this test, coded BER around 1%
ofdm_mod --in /dev/zero --ldpc 1 --testframes 60 --txbpf | ch - - --No -18 -f -10 --mpp --fading_dir $fading_dir | ofdm_demod --out /dev/null --testframes --verbose 2 --ldpc 1 2> $results
cat $results
cber=$(cat $results | sed -n "s/^Coded BER.* \([0-9..]*\) Tbits.*/\1/p")
python3 -c "import sys; sys.exit(0) if $cber<=0.05 else sys.exit(1)"
