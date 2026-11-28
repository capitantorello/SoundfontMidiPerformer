#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace sint {

struct ZipEntry {
    std::string name;
    std::vector<std::uint8_t> data;
};

// Archivio ZIP minimalista (DEFLATE raw tramite zlib), con nomi ASCII.
bool writeZip(const std::string& path, const std::vector<ZipEntry>& entries, std::string* error);
bool readZip(const std::string& path, std::vector<ZipEntry>& entries, std::string* error);
std::string sha256Hex(const std::uint8_t* data, std::size_t size);
std::string sha256Hex(const std::vector<std::uint8_t>& data);

}  // namespace sint
