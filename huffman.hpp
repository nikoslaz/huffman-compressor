#ifndef HUFFMAN
#define HUFFMAN

#include <string>

bool compress(const std::string& inName, const std::string& outName, bool verbose);
bool decompress(const std::string& inName, const std::string& outName, bool verbose);

#endif
