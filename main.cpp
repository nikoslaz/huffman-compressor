#include "huffman.hpp"

#include <iostream>
#include <string>

static int usage() {
    std::cerr << "Usage: huff c|d <input> <output> [-v]\n";
    return 1;
}

int main(int argc, char* argv[]) {
    if (argc != 4 && argc != 5) {
        return usage();
    }

    bool verbose = false;
    if (argc == 5) {
        if (std::string(argv[4]) != "-v") {
            return usage();
        }
        verbose = true;
    }

    std::string mode = argv[1];
    bool check = false;
    if (mode == "c") {
        check = compress(argv[2], argv[3], verbose);
    }
    else if (mode == "d") {
        check = decompress(argv[2], argv[3], verbose);
    }
    else {
        return usage();
    }

    return check ? 0 : 1;
}
