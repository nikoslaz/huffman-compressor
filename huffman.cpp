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

namespace {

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

bool compress (const std::string& inName, const std::string& outName, bool verbose) {
    std::array<std::vector<char>, 256> table;
    std::vector<char> codes;
    std::array<unsigned long long, 256> counts {};
    const uint32_t chunkSize = 4;

    // Open file for reading
    std::ifstream istrm(inName, std::ios::binary);
    if (!istrm.is_open()) {
        std::cerr << "failed to open " << inName << '\n';
        return false;
    }

    std::vector<char> block(1 << 16);
    while (istrm.read(block.data(), block.size()) || istrm.gcount() > 0) {
        std::streamsize n = istrm.gcount();
        for (std::streamsize i = 0; i < n; i++) {
            counts[static_cast<unsigned char>(block[i])]++;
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
    ostrm.write(reinterpret_cast<const char*>(&originalSize), sizeof originalSize);
    ostrm.write(reinterpret_cast<const char*>(&chunkSize), sizeof chunkSize);
    ostrm.write(reinterpret_cast<const char*>(&usedBytes), sizeof usedBytes);
    for (int i = 0; i < 256; i++) {
        if (counts[i] > 0) {
            unsigned char b = i;
            ostrm.write(reinterpret_cast<const char*>(&b), sizeof b);
            ostrm.write(reinterpret_cast<const char*>(&counts[i]), sizeof counts[i]);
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

    // Read the input again and write the bits
    istrm.clear();
    istrm.seekg(0);


    std::size_t numChunks = (originalSize + chunkSize - 1) / chunkSize;
    std::vector<char> data(originalSize);
    istrm.read(data.data(), originalSize);
    std::vector<std::vector<char>> encoded(numChunks);

    for (unsigned long long i = 0; i < numChunks; i ++) {
        unsigned long long remaining = originalSize - i * chunkSize;
        unsigned long long length = std::min<unsigned long long>(chunkSize, remaining);

        unsigned char buffer = 0;  // reset for every chunk
        std::size_t bitCount = 0;  // reset for every chunk

        for (unsigned long long j = 0; j < length; j++) {
            unsigned char byte = data[i * chunkSize + j];
            for (char bit : table[byte]) {
                buffer = (buffer << 1) | bit;
                bitCount++;
                if (bitCount == 8) {
                    encoded[i].push_back(static_cast<char>(buffer));
                    bitCount = 0;
                }
            }
        }
        if (bitCount > 0) {
            buffer = buffer << (8 - bitCount);
            encoded[i].push_back(static_cast<char>(buffer));
        }
    }
    for (std::size_t i = 0; i < numChunks; i++) {
        uint32_t size = encoded[i].size();
        ostrm.write(reinterpret_cast<const char*>(&size), sizeof size);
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
    in.read(reinterpret_cast<char*>(&originalSize), sizeof originalSize);
    in.read(reinterpret_cast<char*>(&chunkSize), sizeof chunkSize);
    in.read(reinterpret_cast<char*>(&usedBytes), sizeof usedBytes);
    if (!in || usedBytes > 256) {
        std::cerr << inName << " is not a valid .huff file\n";
        return false; 
    }

    for (size_t i = 0; i < usedBytes; i++) {
        unsigned char b;
        in.read(reinterpret_cast<char*>(&b), sizeof b);

        unsigned long long count = 0;
        in.read(reinterpret_cast<char*>(&count), sizeof count);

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
    in.read(reinterpret_cast<char*>(sizes.data()), numChunks * sizeof(uint32_t));
    if (!in) {
        std::cerr << inName << " is truncated or corrupted\n";
        return false;
    }

    Node* root = buildTree(counts);
    std::vector<char> chunk;
    std::vector<char> outBuf;
    outBuf.reserve(1 << 16);
    unsigned long long total = 0;

    for (unsigned long long i = 0; i < numChunks; i++) {
        unsigned long long remaining = originalSize - i * chunkSize;
        unsigned long long length = std::min<unsigned long long>(chunkSize, remaining);

        // Read the compressed bytes of this chunk
        if (sizes[i] > inputSize) {
            std::cerr << inName << " is truncated or corrupted\n";
            freeTree(root);
            return false;
        }
        chunk.resize(sizes[i]);
        in.read(chunk.data(), sizes[i]);
        if (!in) {
            std::cerr << inName << " is truncated or corrupted\n";
            freeTree(root);
            return false;
        }

        // Decode it: every chunk starts at the root and stops after "length" bytes
        Node* node = root;
        unsigned long long produced = 0;
        for (std::size_t j = 0; j < chunk.size() && produced < length; j++) {
            unsigned char byte = static_cast<unsigned char>(chunk[j]);
            for (std::size_t k = 0; k < 8 && produced < length; k++) {
                int bit = (byte >> (7 - k)) & 1;
                if (bit == 1) {
                    node = node->right;
                }
                else {
                    node = node->left;
                }
                if (node->left == nullptr && node->right == nullptr) {
                    outBuf.push_back(static_cast<char>(node->byte));
                    if (outBuf.size() == (1 << 16)) {
                        ostrm.write(outBuf.data(), outBuf.size());
                        outBuf.clear();
                    }
                    node = root;
                    produced++;
                }
            }
        }
        if (produced != length) {
            std::cerr << inName << " is truncated or corrupted\n";
            freeTree(root);
            return false;
        }
        total += produced;
    }
    ostrm.write(outBuf.data(), outBuf.size());
    freeTree(root);

    std::cout << "restored " << total << " bytes\n";
    return true;
}
