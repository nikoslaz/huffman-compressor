#!/bin/bash
cd "$(dirname "$0")"
H=./build/huff
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT

if [[ ! -x $H ]]; then
  echo "missing $H - build first (cd build && cmake .. && make)"
  exit 1
fi

CHUNK=$((1 << 20))   # must match chunkSize in huffman.cpp

# ---- small edge cases
printf ""        > $T/empty.txt                 # empty file
printf "a"       > $T/one_byte.txt              # 1 byte
printf "aaaa"    > $T/same_byte.txt             # one distinct byte
printf "ab"      > $T/two_bytes.txt             # two distinct bytes
printf "hello\n" > $T/hello.txt                 # small text
head -c 100000 /dev/urandom > $T/random.bin     # incompressible data
head -c 200000 /dev/zero    > $T/zeros.bin      # very compressible
for i in $(seq 0 255); do printf "\\$(printf '%03o' $i)"; done > $T/all_bytes.bin   # every byte value
cp huffman.cpp $T/source_code.cpp

# ---- chunk boundary cases (multi-threaded encoding)
head -c $((CHUNK - 1)) /dev/urandom > $T/chunk_minus1.bin     # just under one chunk
head -c $CHUNK         /dev/urandom > $T/chunk_exact.bin      # exactly one chunk
head -c $((CHUNK + 1)) /dev/urandom > $T/chunk_plus1.bin      # one byte into a 2nd chunk
head -c $((2 * CHUNK)) /dev/urandom > $T/two_chunks.bin       # exactly two chunks
head -c $((3 * CHUNK + 12345)) /dev/urandom > $T/three_chunks_random.bin
head -c $((5 * CHUNK)) /dev/zero    > $T/five_chunks_zeros.bin

# ~7 MiB of skewed text: many chunks, more chunks than threads
for i in $(seq 1 200); do cat huffman.cpp; done | head -c $((7 * CHUNK + 777)) > $T/big_text.txt

pass=0; fail=0
for f in $T/*; do
  name=$(basename $f)
  [[ $name == *.huff || $name == *.out ]] && continue
  $H c $f $T/$name.huff > /dev/null 2>&1; rc1=$?
  $H d $T/$name.huff $T/$name.out > /dev/null 2>&1; rc2=$?
  if [[ $rc1 -eq 0 && $rc2 -eq 0 ]] && cmp -s $f $T/$name.out; then
    res="OK  "; pass=$((pass + 1))
  else
    res="FAIL"; fail=$((fail + 1))
  fi
  printf "%s %-24s %9d -> %9d bytes\n" "$res" "$name" $(wc -c < $f) $(wc -c < $T/$name.huff)
done

# ---- determinism: compressing twice must give identical bytes
$H c $T/big_text.txt $T/d1.huff > /dev/null 2>&1
$H c $T/big_text.txt $T/d2.huff > /dev/null 2>&1
if cmp -s $T/d1.huff $T/d2.huff; then
  echo "OK   deterministic output"; pass=$((pass + 1))
else
  echo "FAIL deterministic output"; fail=$((fail + 1))
fi

echo "--- error cases (must not crash, expect rc=1; rc>=128 means crash):"
$H c nope.txt $T/x.huff;   echo "missing input rc=$?"
$H d nope.huff $T/x.out;   echo "missing .huff rc=$?"
$H d huffman.cpp $T/x.out; echo "not a .huff rc=$?"
head -c 20 $T/big_text.huff 2>/dev/null > /dev/null
$H c $T/big_text.txt $T/trunc.huff > /dev/null 2>&1
head -c 1000 $T/trunc.huff > $T/trunc_cut.huff
$H d $T/trunc_cut.huff $T/x.out; echo "truncated .huff rc=$?"
$H;                        echo "no arguments rc=$?"
$H x a b;                  echo "bad mode rc=$?"

echo "--- $pass passed, $fail failed"
[[ $fail -eq 0 ]]
