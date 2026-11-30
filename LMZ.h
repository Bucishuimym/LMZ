#ifndef LMZ_H
#define LMZ_H

#include <cstddef>
#include <string>

namespace lmz {
//   [0]      4 字节  魔术字 "HUF1"
//   [4]      8 字节  原始文件长度 origSize
//   [12]  1024 字节  256 个 uint32 频率表（解压端重建哈夫曼树的唯一依据）
//   [1036]   4 字节  末字节填充位数 padBits，取值 0..7
//   [1040]  ……       位流正文，按频率表生成的规范前缀码顺序拼接
// HEADER_SIZE = 4 + 8 + 256*4 + 4 = 1040
inline constexpr unsigned char MAGIC[4] = { 'H', 'U', 'F', '1' };
inline constexpr std::size_t HEADER_SIZE = 4 + 8 + 256 * 4 + 4;

bool compressFile(const std::string& srcPath, const std::string& dstPath);
bool decompressFile(const std::string& srcPath, const std::string& dstPath);

} // namespace lmz

#endif // LMZ_H
