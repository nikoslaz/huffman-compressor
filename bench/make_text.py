#!/usr/bin/env python3
"""Write English-like synthetic text: words picked from a random vocabulary with a
Zipf-like frequency distribution (a few very common words, many rare ones).

Usage: make_text.py size_in_MB [seed] > text.txt
"""
import random
import string
import sys

size = int(float(sys.argv[1]) * 1_000_000)
rng = random.Random(int(sys.argv[2]) if len(sys.argv) > 2 else 1)

letters = string.ascii_lowercase
vocab = ["".join(rng.choice(letters) for _ in range(rng.randint(2, 9))) for _ in range(5000)]
weights = [1 / (rank + 1) for rank in range(len(vocab))]

out, written = [], 0
while written < size:
    words = rng.choices(vocab, weights, k=12)
    line = " ".join(words).capitalize() + ".\n"
    out.append(line)
    written += len(line)
    if len(out) >= 10000:
        sys.stdout.write("".join(out))
        out = []
sys.stdout.write("".join(out))
