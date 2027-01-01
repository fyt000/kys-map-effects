#pragma once

#include <kys/map_effects/error.hpp>
#include <expected>
#include <filesystem>
#include <fstream>

namespace kys::map_effects::detail
{
inline bool exists(const std::string& path)
{
    std::error_code ec;
    const bool found = std::filesystem::exists(path, ec);
    if (ec) throw Error(ErrorCode::ReadFailed, path + " (" + ec.message() + ")");
    return found;
}

// Do the ordinary read first. Only query the filesystem separately when
// opening fails, to distinguish a missing optional file from an I/O error.
inline std::expected<std::string, ErrorCode> readFile(const std::string& path, size_t limit)
{
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file)
    {
        std::error_code ec;
        const bool found = std::filesystem::exists(path, ec);
        return std::unexpected(found || ec ? ErrorCode::ReadFailed : ErrorCode::NotFound);
    }
    const auto size = file.tellg();
    if (size < 0 || size_t(size) > limit) return std::unexpected(ErrorCode::ReadFailed);
    std::string bytes(size_t(size), '\0');
    if (!file.seekg(0).read(bytes.data(), size)) return std::unexpected(ErrorCode::ReadFailed);
    return bytes;
}
}
