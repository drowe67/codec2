#!/usr/bin/env bash
#
# Run the FreeDV raw data transmitter and receiver for each data mode under
# valgrind, failing on any memory error or leak.
#
# For manual run outside of ctest:
#   cd codec2/unittest
#   PATH=$PATH:../build_linux/src ./check_memory_leaks.sh

set -e
samples=$(mktemp)
trap 'rm -f $samples' EXIT
vg="valgrind -q --error-exitcode=1 --leak-check=full --show-leak-kinds=all --track-origins=yes"

for mode in DATAC0 DATAC1 DATAC3 DATAC4 DATAC13 DATAC14; do
  echo "$mode tx"
  $vg freedv_data_raw_tx --testframes 2 --bursts 2 $mode /dev/zero $samples
  echo "$mode rx"
  $vg freedv_data_raw_rx --testframes $mode $samples /dev/null
done
echo "PASS"
