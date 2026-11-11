# Huffman Compressor

A command-line file compressor and decompressor written in C++17, using
[Huffman coding](https://en.wikipedia.org/wiki/Huffman_coding). It works on any
file (text, source code, binaries), restores it byte for byte, and has no
dependencies besides the standard library.

```
$ ./huff c python_source.txt py.huff
49649948 -> 29653768 bytes (40.3% saved)

$ ./huff d py.huff py_restored.txt
restored 49649948 bytes
```

## Build

You need a C++17 compiler and CMake 3.16 or newer (macOS or Linux).

```bash
mkdir build && cd build
cmake ..
make
```

The build is optimized (`Release`) by default.

## Usage

```
./huff c <input> <output> [-v]    compress
./huff d <input> <output> [-v]    decompress
```

- `-v` prints details: byte counts, the code of every byte, and the total number of bits.
- The exit code is `0` on success and `1` on any error (missing file, not a valid
  `.huff` file, truncated file, wrong arguments).

## How it works

Normally every byte takes 8 bits. Huffman coding gives **short codes to common
bytes and long codes to rare bytes**, so the file gets smaller.

1. **Count** how many times each of the 256 byte values appears.
2. **Build a binary tree.** Repeatedly take the two nodes with the smallest
   counts and join them under a new parent whose count is their sum, until one
   node (the root) is left.
3. **Read the codes** from the tree: going left adds a `0`, going right adds a
   `1`. The path to a leaf is that byte's code.
4. **Write** the header, then the codes of all the bytes, packed 8 bits at a time.
5. **Decompress** by rebuilding the same tree from the header and walking it bit
   by bit: at a leaf, write the byte and start again from the root.

Example for `aaaabbc` (counts `a=4, b=2, c=1`):

```
        [7]
       /   \
    a(4)   [3]          a = 0
           /  \         c = 10
        c(1)  b(2)      b = 11
```

`aaaabbc` becomes `0000 11 11 10` = 10 bits instead of 56.

### File format

| Part | Size | Content |
|---|---|---|
| Magic number | 4 bytes | `HUF1` (the `1` is the format version) |
| Original size | 8 bytes | number of bytes in the original file |
| Distinct bytes | 2 bytes | how many different byte values are used |
| Table | 9 bytes each | the byte value (1 byte) and its count (8 bytes) |
| Data | rest | the codes, packed into bytes; the last byte is padded with zeros |

The decoder uses the original size to ignore the padding. A file that is empty
or has only one distinct byte needs no data section: the header says everything.

## Results

Measured on a Linux ARM64 virtual machine (4 cores, g++ 11.4, `-O3`), best of 3 runs.
Every file was decompressed and compared with the original (`cmp`): all identical.
`gzip -6` is shown only for context.

| File | Original | Huffman | Saved | gzip -6 saved |
|---|---:|---:|---:|---:|
| English-like text (synthetic, 100 MB) | 104,958,273 | 60,348,337 | **42.5%** | 64.8% |
| Python source code (50 MB) | 49,649,948 | 29,653,768 | **40.3%** | 78.0% |
| GNU GPL v3 text | 35,147 | 20,950 | **40.4%** | 65.5% |
| Executable file | 129,832 | 101,809 | **21.6%** | 53.5% |
| Random data (1 MB) | 1,000,000 | 1,002,318 | -0.2% | 0.0% |
| 10 MB of zeros | 10,000,000 | 23 | **99.9998%** | 99.9% |
| Empty file | 0 | 14 | n/a | n/a |
| 1 byte | 1 | 23 | -2200% | -2000% |

Speed on the two large files:

| File | Compress | Decompress |
|---|---:|---:|
| English-like text (100 MB) | 0.47 s (223 MB/s) | 0.57 s (183 MB/s) |
| Python source code (50 MB) | 0.31 s (159 MB/s) | 0.39 s (127 MB/s) |

How to read these numbers:

- Text and source code shrink to about 60% of the original size. Random data
  can't be compressed, so it grows by the size of the header.
- Very small files grow, because the header (14 bytes + 9 per distinct byte,
  up to 2,318 bytes) is bigger than the data.
- `gzip` compresses much better because Huffman coding alone only uses how
  often each byte appears; it does not find repeated phrases. `gzip` combines
  Huffman coding with LZ77 matching.

To reproduce: `time ./build/huff c file out.huff`, `time ./build/huff d out.huff back`,
and `cmp file back`. The synthetic text is 100 MB of words picked at random from
5,000 random words with a Zipf-like frequency distribution.

## Design notes

- **Deterministic tree.** When two nodes have the same count, the node holding
  the smaller byte value goes first. Without this, the order would depend on the
  standard library's `priority_queue`, and a file compressed on one system might
  decode wrongly on another.
- **Edge cases:** empty files, files with a single distinct byte, truncated
  files, and files that aren't `.huff` files are handled and reported with a
  clear error.
- **Block I/O.** The input is read in 64 KB blocks and the output is buffered.
  This made compression about 3 times faster than reading byte by byte.
- **No memory leaks.** The tree is freed after use. The tests were also run with
  AddressSanitizer and UndefinedBehaviorSanitizer.
- **Clear structure.** `huffman.hpp` only exposes `compress` and `decompress`;
  everything else is private to `huffman.cpp`.

## Tests

```bash
./test.sh
```

Compresses and decompresses a set of files (empty, 1 byte, one distinct byte,
two distinct bytes, small text, random data, zeros, all 256 byte values, a source
file) and checks that each one is restored exactly. It also checks that error
cases don't crash.

## Limitations

- **Header size.** The header stores a full count for every byte used. A
  canonical Huffman code, storing only the code lengths, would be much smaller.
- **Two passes.** The input is read twice (count, then encode), so it must be a
  regular file. Reading from a pipe is not supported.
- **Bit-by-bit decoding.** A table-driven decoder would be faster.
- **Single-threaded**, and tested up to about 100 MB.
- **Byte order.** Numbers in the header are written in the machine's native byte
  order (little-endian on x86-64 and ARM), so files from a big-endian machine
  would not be readable.

## Project layout

```
main.cpp        command-line handling
huffman.hpp     public interface: compress / decompress
huffman.cpp     tree, codes, bit packing, file format
CMakeLists.txt  build configuration
test.sh         round-trip and error tests
```
