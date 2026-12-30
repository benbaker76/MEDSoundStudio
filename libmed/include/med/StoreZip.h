// A .zip written without compression (the port's): several files as one
// browser download (stem export on the web). No zip64: 4 GB at most.
#pragma once

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace med {

class StoreZip {
public:
    // All throw OM_Error_File if the disk does not take it.
    explicit StoreZip(const std::filesystem::path& path);
    // Adds `file` as `name` (ASCII, no folders).
    void add(const std::filesystem::path& file, const std::string& name);
    // Writes the directory and closes the file.
    void finish();

private:
    struct Entry {
        std::string name;
        uint32_t crc = 0, size = 0, offset = 0;
    };
    void put16(uint32_t v);
    void put32(uint32_t v);
    void putEntry(const Entry& e);   // version .. extra field length
    void check() const;

    std::string path_;
    std::ofstream out_;
    std::vector<Entry> entries_;
    uint64_t pos_ = 0;
};

} // namespace med
