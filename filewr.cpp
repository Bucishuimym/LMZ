#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <vector>

#include "filewr.h"

namespace {

// Windows 上文件系统路径是宽字符（UTF-16），用 _wfopen 才能正确打开
// 含中文等非 ASCII 字符的路径；其它平台直接用 fopen。
FILE* openRead(const std::filesystem::path& path)
{
#ifdef _WIN32
    return _wfopen(path.c_str(), L"rb");
#else
    return std::fopen(path.c_str(), "rb");
#endif
}

FILE* openWrite(const std::filesystem::path& path)
{
#ifdef _WIN32
    return _wfopen(path.c_str(), L"wb");
#else
    return std::fopen(path.c_str(), "wb");
#endif
}

} // namespace

bool FileWR::readFile(const std::filesystem::path& path, std::vector<std::uint8_t>& out)
{
    FILE* f = openRead(path);
    if (!f) {
        return false;
    }

    out.clear();
    std::uint8_t buf[64 * 1024];
    std::size_t n = 0;
    while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) {
        out.insert(out.end(), buf, buf + n);
    }

    const bool ok = !std::ferror(f);
    std::fclose(f);
    return ok;
}

bool FileWR::writeFile(const std::filesystem::path& path,
                       const std::vector<std::uint8_t>& data)
{
    FILE* f = openWrite(path);
    if (!f) {
        return false;
    }

    const bool ok = std::fwrite(data.data(), 1, data.size(), f) == data.size();
    std::fclose(f);
    return ok;
}
