#include <array>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <string>
#include <unordered_map>
#include <vector>

#include "LMZ.h"
#include "HuffmanTree.h"
#include "bitwriteandreadr.h"
#include "filewr.h"

using namespace huftre;
using namespace std;

namespace lmz {
namespace {

void reportError(std::string* err, const std::string& msg)
{
    if (err) {
        *err = msg;
    } else {
        std::cerr << msg << "\n";
    }
}

void writeU32(std::vector<Byte>& v, std::uint32_t x)
{
    v.push_back(static_cast<Byte>(x & 0xFF));
    v.push_back(static_cast<Byte>((x >> 8) & 0xFF));
    v.push_back(static_cast<Byte>((x >> 16) & 0xFF));
    v.push_back(static_cast<Byte>((x >> 24) & 0xFF));
}

void writeU64(std::vector<Byte>& v, Count x)
{
    for (int i = 0; i < 8; ++i) {
        v.push_back(static_cast<Byte>((x >> (8 * i)) & 0xFF));
    }
}

std::uint32_t readU32(const std::vector<Byte>& v, std::size_t& pos)
{
    std::uint32_t x = 0;
    for (int i = 0; i < 4; ++i) {
        x |= static_cast<std::uint32_t>(v[pos++]) << (8 * i);
    }
    return x;
}

Count readU64(const std::vector<Byte>& v, std::size_t& pos)
{
    Count x = 0;
    for (int i = 0; i < 8; ++i) {
        x |= Count(v[pos++]) << (8 * i);
    }
    return x;
}

// padBits 要先留位置、编码完才知道值，所以回填，不整体搬一次正文
void patchU32(std::vector<Byte>& v, std::size_t at, std::uint32_t x)
{
    for (int i = 0; i < 4; ++i) {
        v[at + static_cast<std::size_t>(i)] = static_cast<Byte>((x >> (8 * i)) & 0xFF);
    }
}

// 建树之后任何一条出错路径都要把树释放掉
struct TreeGuard
{
    Node<Byte>* p;
    explicit TreeGuard(Node<Byte>* _p) : p(_p) {}
    ~TreeGuard() { huftre::freeTree(p); }
    TreeGuard(const TreeGuard&) = delete;
    TreeGuard& operator=(const TreeGuard&) = delete;
};

} // namespace

bool compressFile(const std::filesystem::path& inPath,
                  const std::filesystem::path& outPath,
                  std::string* err,
                  HuffmanInfo* info)
{
    std::vector<Byte> data;
    if (!FileWR::readFile(inPath, data)) {
        reportError(err, "read error: " + inPath.u8string());
        return false;
    }

    if (data.size() > 0xFFFFFFFFULL) {
        reportError(err, "input file too large (over 4 GiB)");
        return false;
    }

    std::array<Count, 256> freq{};
    for (Byte pir : data) {
        freq[pir]++;
    }

    std::vector<Byte> out;
    out.reserve(HEADER_SIZE + data.size() / 2 + 16);
    out.insert(out.end(), MAGIC, MAGIC + 4);
    writeU64(out, static_cast<Count>(data.size()));
    for (int i = 0; i < 256; ++i) {
        writeU32(out, static_cast<std::uint32_t>(freq[i]));
    }
    const std::size_t padAt = out.size();   // == HEADER_SIZE - 4
    writeU32(out, 0);                       // 填充位数的占位
    if (out.size() != HEADER_SIZE) {
        reportError(err, "internal error: header size mismatch");
        return false;
    }

    if (data.empty()) {
        if (info) {
            info->freq = freq;
            info->codes.clear();
        }
        if (!FileWR::writeFile(outPath, out)) {
            reportError(err, "write error: " + outPath.u8string());
            return false;
        }
        return true;
    }

    Node<Byte>* root = huftre::buildTree(freq);
    if (!root) {
        reportError(err, "no data to build Huffman tree");
        return false;
    }
    TreeGuard guard(root);

    std::unordered_map<Byte, std::string> codes;
    huftre::generateCodes(root, "", codes);

    if (info) {
        info->freq = freq;
        info->codes = codes;
    }

    Count bits = 0;
    {
        BitWriter bw(out);
        for (Byte pir : data) {
            auto it = codes.find(pir);
            if (it == codes.end()) {
                reportError(err, "symbol not in code table: "
                                + std::to_string(static_cast<int>(pir)));
                return false;
            }
            for (char bitChar : it->second) {
                bw.writeBit(bitChar == '1' ? 1 : 0);
            }
            bits += it->second.size();
        }
        bw.flush();
    }

    const Count payloadBytes = static_cast<Count>(out.size() - HEADER_SIZE);
    if (payloadBytes * 8 < bits) {
        reportError(err, "internal error: payload shorter than code length");
        return false;
    }
    const Count pad = payloadBytes * 8 - bits;
    if (pad > 7) {
        reportError(err, "internal error: bad padding " + std::to_string(pad));
        return false;
    }
    patchU32(out, padAt, static_cast<std::uint32_t>(pad));

    if (!FileWR::writeFile(outPath, out)) {
        reportError(err, "write error: " + outPath.u8string());
        return false;
    }
    return true;
}

bool decompressFile(const std::filesystem::path& inPath,
                    const std::filesystem::path& outPath,
                    std::string* err,
                    HuffmanInfo* info)
{
    std::vector<Byte> in;
    if (!FileWR::readFile(inPath, in)) {
        reportError(err, "read error: " + inPath.u8string());
        return false;
    }

    if (in.size() < HEADER_SIZE) {
        reportError(err, "not a LMZ archive: file too short");
        return false;
    }
    if (std::memcmp(in.data(), MAGIC, 4) != 0) {
        reportError(err, "not a LMZ archive: bad magic");
        return false;
    }

    std::size_t pos = 4;
    const Count origSize = readU64(in, pos);

    std::array<Count, 256> freq{};
    for (int i = 0; i < 256; ++i) {
        freq[i] = readU32(in, pos);
    }

    const std::uint32_t pad = readU32(in, pos);
    if (pad > 7) {
        reportError(err, "bad padding field: " + std::to_string(pad));
        return false;
    }

    if (origSize == 0) {
        if (info) {
            info->freq = freq;
            info->codes.clear();
        }
        std::vector<Byte> empty;
        if (!FileWR::writeFile(outPath, empty)) {
            reportError(err, "write error: " + outPath.u8string());
            return false;
        }
        return true;
    }

    if (origSize > 0xFFFFFFFFULL) {
        reportError(err, "archive claims too big a file: " + std::to_string(origSize));
        return false;
    }

    const Count payloadBits = Count(in.size() - HEADER_SIZE) * 8;
    if (payloadBits < pad) {
        reportError(err, "truncated payload");
        return false;
    }
    const Count bitsAvail = payloadBits - pad;

    Node<Byte>* root = huftre::buildTree(freq);
    if (!root) {
        reportError(err, "archive has empty code table");
        return false;
    }
    TreeGuard guard(root);

    if (info) {
        info->freq = freq;
        info->codes.clear();
        huftre::generateCodes(root, "", info->codes);
    }

    std::vector<Byte> out;
    out.reserve(static_cast<std::size_t>(origSize));

    // 只有一种符号时树是单叶子，一律按该符号铺满
    if (root->isLeaf) {
        if (bitsAvail < origSize) {
            reportError(err, "truncated bitstream");
            return false;
        }
        out.assign(static_cast<std::size_t>(origSize), root->data);
        if (!FileWR::writeFile(outPath, out)) {
            reportError(err, "write error: " + outPath.u8string());
            return false;
        }
        return true;
    }

    BitReader br(in, HEADER_SIZE);          // 位流从正文首字节开始
    const Node<Byte>* cur = root;
    Count used = 0;
    while (out.size() < origSize) {
        if (used >= bitsAvail) {
            reportError(err, "truncated bitstream");
            return false;
        }
        int bit = 0;
        if (!br.readerBit(bit)) {
            reportError(err, "truncated bitstream");
            return false;
        }
        ++used;

        cur = bit ? cur->right : cur->left;
        if (!cur) {
            reportError(err, "corrupt bitstream");
            return false;
        }
        if (cur->isLeaf) {
            out.push_back(cur->data);
            cur = root;
        }
    }

    if (!FileWR::writeFile(outPath, out)) {
        reportError(err, "write error: " + outPath.u8string());
        return false;
    }
    return true;
}

} // namespace lmz
