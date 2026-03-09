#pragma once
// directory.hpp — FileEntry data model for SmartFS
// SmartFS v1.0 | C++17 | Zero external dependencies

#include <cstdint>
#include <string>

// ─────────────────────────────────────────────────────────────────────────── //
//  FileEntry — value stored in the B+ Tree, keyed by `name`                   //
// ─────────────────────────────────────────────────────────────────────────── //
struct FileEntry {
    std::string name;           // Primary key (used as B+ Tree key)
    std::string path;           // Virtual path inside the simulated FS
    uint64_t    size_bytes = 0;
    std::string created_at;     // ISO-8601 timestamp (std::chrono generated)
    std::string modified_at;
    uint32_t    uid = 0;        // Auto-incrementing unique file ID

    // Default-constructed entry is invalid; use FSEngine::make_entry()
    FileEntry() = default;
    FileEntry(std::string n, std::string p, uint64_t sz,
              std::string crt, std::string mod, uint32_t id)
        : name(std::move(n)), path(std::move(p)), size_bytes(sz),
          created_at(std::move(crt)), modified_at(std::move(mod)), uid(id) {}
};
