#!/usr/bin/env bash
#
# Encode and decode a speech file with each Codec 2 mode.  Checks c2enc and
# c2dec succeed, the decoded file has the same number of samples as the
# input, and the decoded speech has about the same energy as the input.
#
# For manual run outside of ctest:
#   cd codec2/unittest
#   PATH=$PATH:../build_linux/src ./test_codec2_modes.sh

set -e
input=../raw/hts1a.raw
bits=$(mktemp)
output=$(mktemp)
trap 'rm -f $bits $output' EXIT

for mode in 3200 2400 1600 1400 1300 1200 700C; do
  c2enc $mode $input $bits
  c2dec $mode $bits $output
  python3 -c "
import sys, math, array
def load(fn):
    a = array.array('h')
    with open(fn, 'rb') as f: a.frombytes(f.read())
    return a
x = load('$input')
y = load('$output')
if len(y) != len(x):
    print('$mode FAIL: %d samples out, %d in' % (len(y), len(x))); sys.exit(1)
ratio_dB = 10*math.log10(sum(v*v for v in y)/sum(v*v for v in x))
ok = abs(ratio_dB) < 6
print('$mode %s energy ratio: %5.2f dB' % ('PASS' if ok else 'FAIL', ratio_dB))
sys.exit(0 if ok else 1)
"
done
