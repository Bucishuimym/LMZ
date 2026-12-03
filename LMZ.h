#ifndef LMZ_H
#define LMZ_H

#include <array>
#include <cstddef>
#include <filesystem>
#include <string>
#include <unordered_map>

#include "HuffmanTree.h"

namespace lmz {

// 压缩/解压后的分析结果：频率表 + 每个字节的哈夫曼编码。
// 纯值类型，可安全交给界面展示，不持有任何树指针。
struct HuffmanInfo {
    std::array<huftre::Count, 256> freq{};               // 各字节出现次数
    std::unordered_map<huftre::Byte, std::string> codes; // 字节 -> 哈夫曼码
};

// 文件头布局（小端）：
//   [0]      4 字节  魔术字 "HUF1"
//   [4]      8 字节  原始文件长度 origSize
//   [12]  1024 字节  256 个 uint32 频率表（解压端重建哈夫曼树的唯一依据）
//   [1036]   4 字节  末字节填充位数 padBits，取值 0..7
//   [1040]  ……       位流正文，按频率表生成的哈夫曼码顺序拼接
// HEADER_SIZE = 4 + 8 + 256*4 + 4 = 1040
inline constexpr unsigned char MAGIC[4] = { 'H', 'U', 'F', '1' };
inline constexpr std::size_t HEADER_SIZE = 4 + 8 + 256 * 4 + 4;

// err  可选：失败时接收具体原因；为 nullptr 时改由 stderr 输出。
// info 可选：成功时接收频率表与哈夫曼编码，供界面展示。
bool compressFile(const std::filesystem::path& srcPath,
                  const std::filesystem::path& dstPath,
                  std::string* err = nullptr,
                  HuffmanInfo* info = nullptr);
bool decompressFile(const std::filesystem::path& srcPath,
                    const std::filesystem::path& dstPath,
                    std::string* err = nullptr,
                    HuffmanInfo* info = nullptr);

} // namespace lmz

#endif // LMZ_H
