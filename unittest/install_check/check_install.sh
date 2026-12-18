#!/bin/bash
#
# Installs libcodec2 from a build directory to a temporary prefix and checks
# the result as a user of the installed library would see it:
#
#   1. each installed header compiles on its own
#   2. a consumer program builds, links and runs using pkg-config, and using
#      CMake find_package()
#   3. the HF data headers are installed if and only if HF_DATA is ON
#
# usage: check_install.sh build_dir ON|OFF

set -e
build_dir=$1
hf_data=$2
src_dir=$(cd "$(dirname "$0")" && pwd)
prefix=$(mktemp -d)
work=$(mktemp -d)
trap 'rm -rf $prefix $work' EXIT

cmake --install "$build_dir" --prefix "$prefix" > /dev/null
inc=$prefix/include/codec2
pc_dir=$(dirname "$(find "$prefix" -name codec2.pc)")
lib_dir=$(dirname "$(find "$prefix" -name 'libcodec2.so' -o -name 'libcodec2.a' | head -1)")
echo "installed headers: $(cd "$inc" && ls | tr '\n' ' ')"

# 1. each header on its own
for h in "$inc"/*.h; do
  echo "#include <codec2/$(basename "$h")>" |
    cc -fsyntax-only -Werror -I"$prefix/include" -x c - ||
    { echo "FAIL: $(basename "$h") does not compile on its own"; exit 1; }
done
echo "headers compile on their own"

# 2. consumer program, pkg-config and CMake
defs=""
[ "$hf_data" = "ON" ] && defs="-DHF_DATA"
flags=$(PKG_CONFIG_PATH=$pc_dir pkg-config --define-variable=prefix="$prefix" --cflags --libs codec2)
cc $defs "$src_dir/consumer.c" $flags -o "$work/consumer_pc"
LD_LIBRARY_PATH=$lib_dir "$work/consumer_pc"
echo "pkg-config consumer OK"

cmake -S "$src_dir" -B "$work/cmake" -DCMAKE_PREFIX_PATH="$prefix" -DHF_DATA=$hf_data > /dev/null
cmake --build "$work/cmake" > /dev/null
LD_LIBRARY_PATH=$lib_dir "$work/cmake/consumer"
echo "CMake find_package() consumer OK"

# 3. HF data headers present only with HF_DATA
for h in freedv_api.h codec2_ofdm.h codec2_modem_stats.h; do
  if [ "$hf_data" = "ON" ]; then
    [ -f "$inc/$h" ] || { echo "FAIL: $h not installed"; exit 1; }
  else
    [ ! -f "$inc/$h" ] || { echo "FAIL: $h installed without HF_DATA"; exit 1; }
  fi
done
echo "HF data headers correct for HF_DATA=$hf_data"
echo "PASS"
