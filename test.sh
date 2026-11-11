#!/bin/bash
cd "$(dirname "$0")"
H=./build/huff
T=$(mktemp -d)

# test files
printf ""      > $T/empty.txt                          # empty file
printf "a"     > $T/one_byte.txt                       # 1 byte
printf "aaaa"  > $T/same_byte.txt                      # one distinct byte
printf "ab"    > $T/two_bytes.txt                      # two distinct bytes
printf "hello\n" > $T/hello.txt                        # small text
head -c 100000 /dev/urandom > $T/random.bin            # incompressible data
head -c 200000 /dev/zero    > $T/zeros.bin             # very compressible
for i in $(seq 0 255); do printf "\\$(printf '%03o' $i)"; done > $T/all_bytes.bin   # every byte value
cp huffman.cpp $T/source_code.cpp

for f in $T/*; do
  name=$(basename $f)
  [[ $name == *.huff || $name == *.out ]] && continue
  $H c $f $T/$name.huff > /dev/null 2>&1
  $H d $T/$name.huff $T/$name.out > /dev/null 2>&1
  if cmp -s $f $T/$name.out; then res="OK  "; else res="FAIL"; fi
  printf "%s %-16s %8d -> %8d bytes\n" "$res" "$name" $(wc -c < $f) $(wc -c < $T/$name.huff)
done

echo "--- error cases (must not crash):"
$H c nope.txt $T/x.huff;  echo "missing input rc=$?"
$H d nope.huff $T/x.out;  echo "missing .huff rc=$?"
$H d huffman.cpp $T/x.out; echo "not a .huff rc=$?"
$H;                        echo "no arguments rc=$?"
$H x a b;                  echo "bad mode rc=$?"
rm -rf $T