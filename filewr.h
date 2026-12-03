#ifndef FILEWR_H
#define FILEWR_H

#include <cstdint>
#include <filesystem>
#include <vector>

class FileWR
{
public:
    FileWR() = default;
    ~FileWR() = default;
    static bool readFile(const std::filesystem::path& PATH, std::vector<uint8_t>& out);
    static bool writeFile(const std::filesystem::path& PATH, const std::vector<uint8_t>& data);
};

#endif // FILEWR_H
