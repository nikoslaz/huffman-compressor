#!/bin/bash
# Usage: ./bench.sh [size_in_MiB] [runs]
cd "$(dirname "$0")"
H=./build/huff
SIZE_MIB=${1:-300}
RUNS=${2:-3}
THREADS="1 2 4 8"
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT

[[ -x $H ]] || { echo "missing $H - build first"; exit 1; }

# Build a text-like input: huffman.cpp repeated until it reaches the target size
IN=$T/input.bin
for i in $(seq 1 2000); do cat huffman.cpp; done > $T/block.txt
: > $IN
target=$((SIZE_MIB * 1024 * 1024))
while [[ $(wc -c < $IN) -lt $target ]]; do cat $T/block.txt >> $IN; done
head -c $target $IN > $T/input.trim && mv $T/input.trim $IN
echo "input: $(wc -c < $IN) bytes, $RUNS runs per setting (best of runs), cores: $(sysctl -n hw.ncpu 2>/dev/null || nproc)"

now() { python3 -c 'import time; print(time.time())'; }

# best (minimum) wall time over RUNS of a command; prints seconds
best() {
  local b=999999 s e d
  for r in $(seq 1 $RUNS); do
    s=$(now); "$@" > /dev/null 2>&1; e=$(now)
    d=$(python3 -c "print(round($e - $s, 3))")
    b=$(python3 -c "print(min($b, $d))")
  done
  echo $b
}

# warm the file cache
cat $IN > /dev/null

printf "\n%-8s %12s %10s %12s %10s\n" threads compress_s speedup decompress_s speedup
base_c=""; base_d=""
for n in $THREADS; do
  export HUFF_THREADS=$n
  c=$(best $H c $IN $T/out.huff)
  d=$(best $H d $T/out.huff $T/out.bin)
  [[ -z $base_c ]] && base_c=$c && base_d=$d
  sc=$(python3 -c "print(round($base_c / $c, 2))")
  sd=$(python3 -c "print(round($base_d / $d, 2))")
  printf "%-8s %12s %9sx %12s %9sx\n" $n $c $sc $d $sd
  cmp -s $IN $T/out.bin || echo "  WARNING: round-trip mismatch with $n threads"
done
echo
echo "compressed: $(wc -c < $T/out.huff) bytes"
