#include "huffman.hpp"

#include <fstream>
#include <iostream>
#include <queue>
#include <array>
#include <vector>
#include <cstdint>
#include <algorithm>
#include <string>
#include <iomanip>
#include <thread>
#include <cstdlib>

namespace {

// Numbers in the file are stored little-endian, whatever the byte order of the machine,
// so a .huff file written on one system can be read on any other.
template <typename T>
void writeLE(std::ostream& out, T value) {
    unsigned char bytes[sizeof(T)];
    for (std::size_t i = 0; i < sizeof(T); i++) {
        bytes[i] = static_cast<unsigned char>(value >> (8 * i));
    }
    out.write(reinterpret_cast<const char*>(bytes), sizeof bytes);
}

template <typename T>
void readLE(std::istream& in, T& value) {
    unsigned char bytes[sizeof(T)] = {};
    in.read(reinterpret_cast<char*>(bytes), sizeof bytes);
    value = 0;
    for (std::size_t i = 0; i < sizeof(T); i++) {
        value |= static_cast<T>(static_cast<T>(bytes[i]) << (8 * i));
    }
}

struct Node {
    unsigned char byte;
    unsigned long long freq;
    Node* left;
    Node* right;
    unsigned char minByte;
};

struct Compare {
    bool operator()(Node* a, Node* b) {
        if (a->freq != b->freq) {
            return a->freq > b->freq;
        }
        return a->minByte > b->minByte;
    }
};

void printCount(const std::array<unsigned long long, 256>& counts) {
    // Print counts array
    for (int i = 0; i < 256; i++) {
        if (counts[i] > 0) {
            std::cout << i << "\t";
            if (i == '\n')      std::cout << "'\\n'";
            else if (i == '\t') std::cout << "'\\t'";
            else if (i == ' ')  std::cout << "' '";
            else if (i >= 33 && i <= 126) std::cout << "'" << static_cast<char>(i) << "'";
            else                std::cout << "(byte)";
            std::cout << "\t" << counts[i] << '\n';
        }
    }
}

Node* buildTree(const std::array<unsigned long long, 256>& counts) {
    // Add to tree
    std::priority_queue<Node*, std::vector<Node*>, Compare> pq;
    for (int i = 0; i < 256; i++) {
        if (counts[i] > 0) {
            Node* leaf = new Node{static_cast<unsigned char>(i), counts[i], nullptr, nullptr, static_cast<unsigned char>(i)};
            pq.push(leaf);
        }
    }

    while (pq.size() > 1) {
        // Pop leaves
        Node* firstLeaf = pq.top();
        pq.pop();
        Node* secondLeaf = pq.top();
        pq.pop();

        // Join parent
        unsigned char minByte = std::min(firstLeaf->minByte, secondLeaf->minByte);
        Node* parent = new Node{0, firstLeaf->freq + secondLeaf->freq, firstLeaf, secondLeaf, minByte};

        pq.push(parent);
    }

    return pq.top();
}

void freeTree(Node* node) {
    if (node == nullptr) return;
    freeTree(node->left);
    freeTree(node->right);
    delete node;
}

void buildCodes(Node* node, std::vector<char>& codes, std::array<std::vector<char>, 256>& table) {
    if (node->left == nullptr && node->right == nullptr) {
        table[node->byte] = codes;
        return;
    }

    if (node != nullptr) {
        codes.push_back(0);
        buildCodes(node->left, codes, table);
        codes.pop_back();
        codes.push_back(1);
        buildCodes(node->right, codes, table);
        codes.pop_back();
    }
}

unsigned long long fileSize(const std::string& path) {
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    return static_cast<unsigned long long>(f.tellg());
}

void printCompressSummary(unsigned long long inSize, unsigned long long outSize) {
    std::cout << inSize << " -> " << outSize << " bytes";
    if (inSize > 0) {
        double saved = 100.0 * (1.0 - static_cast<double>(outSize) / static_cast<double>(inSize));
        std::cout << std::fixed << std::setprecision(1);
        if (saved >= 0) {
            std::cout << " (" << saved << "% saved)";
        }
        else {
            std::cout << " (" << -saved << "% larger)";
        }
    }
    std::cout << '\n';
}

} // namespace

// Thread count: HUFF_THREADS overrides the hardware default (used by tests and benchmarks)
static unsigned int getNumThreads() {
    if (const char* env = std::getenv("HUFF_THREADS")) {
        unsigned long n = std::strtoul(env, nullptr, 10);
        if (n >= 1) return static_cast<unsigned int>(n);
    }
    return std::max(1u, std::thread::hardware_concurrency());
}

void countRange(const std::vector<char>& data, std::size_t begin, std::size_t end, std::array<unsigned long long, 256>& out) {
    for (std::size_t i = begin; i < end; i++){
        out[(unsigned char)data[i]]++;
    }
}

void encodeChunk(std::size_t i, const std::string& inName,
    unsigned long long originalSize, uint32_t chunkSize,
    const std::array<std::vector<char>, 256>& table,
    std::vector<char>& out) {

    unsigned long long remaining = originalSize - i * chunkSize;
    unsigned long long length = std::min<unsigned long long>(chunkSize, remaining);
    std::vector<char> buf(length);
    std::ifstream in(inName, std::ios::binary);
    in.seekg(i * chunkSize);
    in.read(buf.data(), length);

    unsigned char buffer = 0;  // reset for every chunk
    std::size_t bitCount = 0;  // reset for every chunk

    for (unsigned long long j = 0; j < length; j++) {
        unsigned char byte = buf[j];
        for (char bit : table[byte]) {
            buffer = (buffer << 1) | bit;
            bitCount++;
            if (bitCount == 8) {
                out.push_back(static_cast<char>(buffer));
                bitCount = 0;
            }
        }
    }
    if (bitCount > 0) {
        buffer = buffer << (8 - bitCount);
        out.push_back(static_cast<char>(buffer));
    }                  
    
}

bool decodeChunk(const Node* root, const std::vector<char>& chunk,
                 unsigned long long length, std::vector<char>& out) {
    out.reserve(length);
    const Node* node = root;
    unsigned long long produced = 0;
    for (std::size_t j = 0; j < chunk.size() && produced < length; j++) {
        unsigned char byte = static_cast<unsigned char>(chunk[j]);
        for (std::size_t k = 0; k < 8 && produced < length; k++) {
            int bit = (byte >> (7 - k)) & 1;
            node = bit ? node->right : node->left;
            if (node->left == nullptr && node->right == nullptr) {
                out.push_back(static_cast<char>(node->byte));
                node = root;
                produced++;
            }
        }
    }
    return produced == length;
}

bool compress (const std::string& inName, const std::string& outName, bool verbose) {
    std::array<std::vector<char>, 256> table;
    std::vector<char> codes;
    std::array<unsigned long long, 256> counts {};
    const uint32_t chunkSize = 1 << 20;
    std::vector<std::thread> threads;
    unsigned int numThreads = getNumThreads();
    std::vector<std::array<unsigned long long, 256>> partial(numThreads);

    // Open file for reading
    std::ifstream istrm(inName, std::ios::binary);
    if (!istrm.is_open()) {
        std::cerr << "failed to open " << inName << '\n';
        return false;
    }

    // Counting pass: every thread reads and counts its own chunks (no barrier between chunks)
    unsigned long long sizeFile = fileSize(inName);
    std::size_t countChunks = (sizeFile + chunkSize - 1) / chunkSize;
    unsigned int countWorkers = std::min<std::size_t>(numThreads, countChunks);
    threads.reserve(numThreads);
    for (unsigned int t = 0; t < countWorkers; t++) {
        threads.emplace_back([&, t] {
            std::ifstream f(inName, std::ios::binary);
            std::vector<char> buf(chunkSize);
            for (std::size_t i = t; i < countChunks; i += countWorkers) {
                unsigned long long len = std::min<unsigned long long>(chunkSize, sizeFile - i * chunkSize);
                f.seekg(i * chunkSize);
                f.read(buf.data(), len);
                countRange(buf, 0, len, partial[t]);
            }
        });
    }
    for (auto& th : threads) {
        th.join();
    }
    threads.clear();

    for (unsigned int t = 0; t < numThreads; t++) {
        for (unsigned long long byte = 0; byte < 256; byte++) {
            counts[byte] += partial[t][byte];
        }
    }

    // Print counts
    if (verbose) {
        printCount(counts);
    }

    // Header values (computed from counts, so they work for an empty file too)
    unsigned long long originalSize = 0;
    uint16_t usedBytes = 0;
    for (int i = 0; i < 256; i++) {
        if (counts[i] > 0) {
            usedBytes++;
            originalSize += counts[i];
        }
    }

    // Open file for writing
    std::ofstream ostrm(outName, std::ios::binary);
    if (!ostrm.is_open()) {
        std::cerr << "failed to open " << outName << '\n';
        return false;
    }

    // Write header
    ostrm.write("HUF2", 4);
    writeLE<uint64_t>(ostrm, originalSize);
    writeLE<uint32_t>(ostrm, chunkSize);
    writeLE<uint16_t>(ostrm, usedBytes);
    for (int i = 0; i < 256; i++) {
        if (counts[i] > 0) {
            writeLE<uint8_t>(ostrm, static_cast<uint8_t>(i));
            writeLE<uint64_t>(ostrm, counts[i]);
        }
    }

    // Empty file or only one distinct byte: the header already says everything
    if (usedBytes <= 1) {
        ostrm.close();
        printCompressSummary(originalSize, fileSize(outName));
        return true;
    }

    // Build the tree and the codes
    Node* root = buildTree(counts);
    buildCodes(root, codes, table);

    if (verbose) {
        // Print root
        std::cout << "Root: " << root->freq << '\n';

        // Print tree
        for (int i = 0; i < 256; i++) {
            if (!table[i].empty()) {
                std::cout << i << "\t";
                for (char bit : table[i]) {
                    std::cout << static_cast<int>(bit);
                }
                std::cout << '\n';
            }
        }

        // Count total bits
        unsigned long long sum = 0;
        for (int i = 0; i < 256; i++) {
            if (!table[i].empty()) {
                sum += counts[i] * table[i].size();
            }
        }
        std::cout << "Total bits:  " << sum << std::endl;
    }

    // Encode the chunks in parallel (each thread opens its own input stream)
    std::size_t numChunks = (originalSize + chunkSize - 1) / chunkSize;
    std::vector<std::vector<char>> encoded(numChunks);

    unsigned int workers = std::min<std::size_t>(numThreads, numChunks);
    for (unsigned int t = 0; t < workers; t++) {
        threads.emplace_back([&, t] {
            for (std::size_t i = t; i < numChunks; i += workers) {
                encodeChunk(i, inName, originalSize, chunkSize, table, encoded[i]);
            }
        });
    }
    for (auto& th : threads) {
        th.join();
    }
    threads.clear();

    for (std::size_t i = 0; i < numChunks; i++) {
        writeLE<uint32_t>(ostrm, static_cast<uint32_t>(encoded[i].size()));
    }
    for (std::size_t i = 0; i < numChunks; i++) {
        ostrm.write(encoded[i].data(), encoded[i].size());
    }
    ostrm.close();

    printCompressSummary(originalSize, fileSize(outName));

    freeTree(root);

    return true;
}

bool decompress (const std::string& inName, const std::string& outName, bool verbose) {
    std::array<unsigned long long, 256> counts {};
    std::vector<std::thread> threads;
    unsigned int numThreads = getNumThreads();
    
    std::ifstream in (inName, std::ifstream::binary);
    if (!in.is_open()) {
        std::cerr << "failed to open " << inName << '\n';
        return false;
    }

    char magic[4];
    in.read(magic, 4);
    if (!in || std::string(magic, 4) != "HUF2") {
        std::cerr << inName << " is not a valid .huff file\n";
        return false;
    }

    // Read header
    unsigned long long originalSize = 0;
    uint16_t usedBytes = 0;
    uint32_t chunkSize = 0;
    readLE(in, originalSize);
    readLE(in, chunkSize);
    readLE(in, usedBytes);
    if (!in || usedBytes > 256) {
        std::cerr << inName << " is not a valid .huff file\n";
        return false; 
    }

    for (size_t i = 0; i < usedBytes; i++) {
        uint8_t b = 0;
        readLE(in, b);

        unsigned long long count = 0;
        readLE(in, count);

        counts[b] = count;
    }
    if (!in) {
        std::cerr << inName << " is not a valid .huff file\n";
        return false;
    }

    // The counts in the table must add up to the original size
    unsigned long long countSum = 0;
    for (int i = 0; i < 256; i++) {
        countSum += counts[i];
    }
    if (countSum != originalSize) {
        std::cerr << inName << " is not a valid .huff file\n";
        return false;
    }

    if (verbose) {
        std::cout << originalSize << " " << usedBytes << '\n';
        for (int i = 0; i < 256; i++) {
            if (counts[i] > 0) {
                std::cout << i << "\t" << counts[i] << '\n';
            }
        }
    }

    std::ofstream ostrm(outName, std::ios::binary);
    if (!ostrm.is_open()) {
        std::cerr << "failed to open " << outName << '\n';
        return false;
    }

    // Empty file: nothing to write
    if (originalSize == 0) {
        std::cout << "restored 0 bytes\n";
        return true;
    }

    // A non-empty file must use at least one byte value
    if (usedBytes == 0) {
        std::cerr << inName << " is not a valid .huff file\n";
        return false;
    }

    // Only one distinct byte: write it originalSize times
    if (usedBytes == 1) {
        for (int i = 0; i < 256; i++) {
            if (counts[i] > 0) {
                char b = static_cast<char>(i);
                for (unsigned long long n = 0; n < originalSize; n++) {
                    ostrm.write(&b, 1);
                }
            }
        }
        std::cout << "restored " << originalSize << " bytes\n";
        return true;
    }

    if (chunkSize == 0) {
        std::cerr << inName << " is not a valid .huff file\n";
        return false;
    }

    // Read the index: the compressed size of every chunk
    unsigned long long inputSize = fileSize(inName);
    unsigned long long numChunks = (originalSize + chunkSize - 1) / chunkSize;
    if (numChunks > inputSize / sizeof(uint32_t)) {
        std::cerr << inName << " is truncated or corrupted\n";
        return false;
    }
    std::vector<uint32_t> sizes(numChunks);
    for (auto& size : sizes) {
        readLE(in, size);
    }
    if (!in) {
        std::cerr << inName << " is truncated or corrupted\n";
        return false;
    }

    // Where each chunk's compressed bytes start in the input file
    unsigned long long pos = static_cast<unsigned long long>(in.tellg());
    std::vector<unsigned long long> offsets(numChunks);
    for (unsigned long long i = 0; i < numChunks; i++) {
        offsets[i] = pos;
        pos += sizes[i];
    }
    if (pos > inputSize) {
        std::cerr << inName << " is truncated or corrupted\n";
        return false;
    }

    Node* root = buildTree(counts);
    ostrm.close();  // threads reopen the output and write their own chunks in place

    unsigned int workers = std::min<unsigned long long>(numThreads, numChunks);
    std::vector<char> ok(workers, 1);   // one flag per thread (char, not bool: no shared bits)
    for (unsigned int t = 0; t < workers; t++) {
        threads.emplace_back([&, t] {
            std::ifstream fin(inName, std::ios::binary);
            std::fstream fout(outName, std::ios::in | std::ios::out | std::ios::binary);
            if (!fin || !fout) { ok[t] = 0; return; }
            std::vector<char> comp;
            std::vector<char> decoded;
            for (unsigned long long i = t; i < numChunks; i += workers) {
                unsigned long long remaining = originalSize - i * chunkSize;
                unsigned long long length = std::min<unsigned long long>(chunkSize, remaining);
                comp.resize(sizes[i]);
                fin.seekg(offsets[i]);
                fin.read(comp.data(), sizes[i]);
                decoded.clear();
                if (!fin || !decodeChunk(root, comp, length, decoded)) { ok[t] = 0; return; }
                fout.seekp(i * chunkSize);
                fout.write(decoded.data(), decoded.size());
                if (!fout) { ok[t] = 0; return; }
            }
        });
    }
    for (auto& th : threads) {
        th.join();
    }
    threads.clear();
    freeTree(root);

    for (unsigned int t = 0; t < workers; t++) {
        if (!ok[t]) {
            std::cerr << inName << " is truncated or corrupted\n";
            return false;
        }
    }
    unsigned long long total = originalSize;

    std::cout << "restored " << total << " bytes\n";
    return true;
}
