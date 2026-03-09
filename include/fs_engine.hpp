#pragma once
// fs_engine.hpp — Thin facade over BPTree + directory state
// SmartFS v1.0 | C++17 | Zero external dependencies

#include "bptree.hpp"
#include "directory.hpp"

#include <chrono>
#include <ctime>
#include <iomanip>
#include <map>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

// ─────────────────────────────────────────────────────────────────────────── //
//  Tree order — configurable via compile-time define                          //
// ─────────────────────────────────────────────────────────────────────────── //
#ifndef SMARTFS_TREE_ORDER
#define SMARTFS_TREE_ORDER 4
#endif

using FileTree = BPTree<std::string, FileEntry, SMARTFS_TREE_ORDER>;

// ─────────────────────────────────────────────────────────────────────────── //
//  Directory — one named directory with its own B+ Tree                       //
// ─────────────────────────────────────────────────────────────────────────── //
struct Directory {
    std::string              name;
    std::unique_ptr<FileTree> tree;

    explicit Directory(std::string n)
        : name(std::move(n)), tree(std::make_unique<FileTree>()) {}

    // Non-copyable (unique_ptr), moveable
    Directory(const Directory&)            = delete;
    Directory& operator=(const Directory&) = delete;
    Directory(Directory&&)                 = default;
    Directory& operator=(Directory&&)      = default;
};

// ─────────────────────────────────────────────────────────────────────────── //
//  FSEngine — high-level operations used by both CLI and GUI                   //
// ─────────────────────────────────────────────────────────────────────────── //
class FSEngine {
public:
    FSEngine() {
        // Start with a default root directory
        mkdir("root");
        cd("root");
    }

    // ── Directory operations ───────────────────────────────────────────── //

    // Create a new directory; returns false if it already exists
    bool mkdir(const std::string& name) {
        if (_dirs.count(name)) return false;
        _dirs.emplace(name, std::make_unique<Directory>(name));
        return true;
    }

    // Switch active directory; returns false if not found
    bool cd(const std::string& name) {
        auto it = _dirs.find(name);
        if (it == _dirs.end()) return false;
        _active_dir = name;
        return true;
    }

    // Remove a directory and its tree; returns false if not found / is active
    bool rmdir(const std::string& name) {
        if (name == _active_dir) return false; // can't remove active dir
        auto it = _dirs.find(name);
        if (it == _dirs.end()) return false;
        _dirs.erase(it);
        return true;
    }

    // List all directory names
    std::vector<std::string> list_dirs() const {
        std::vector<std::string> names;
        for (auto& [k, _] : _dirs) names.push_back(k);
        return names;
    }

    const std::string& active_dir() const { return _active_dir; }

    // ── File operations (operate on active directory) ──────────────────── //

    // Insert a file entry; auto-fills metadata
    FileEntry add_file(const std::string& filename, uint64_t size_bytes = 0) {
        auto* dir = active_directory();
        if (!dir) return {};

        std::string ts      = now_iso8601();
        uint32_t    uid     = next_uid();
        std::string vpath   = "/" + _active_dir + "/" + filename;

        FileEntry entry(filename, vpath, size_bytes, ts, ts, uid);
        dir->tree->insert(filename, entry);
        return entry;
    }

    // Delete a file; returns false if not found
    bool del_file(const std::string& filename) {
        auto* dir = active_directory();
        if (!dir) return false;
        return dir->tree->remove(filename);
    }

    // Search; returns pointer into tree (valid until next insert/delete)
    FileEntry* search(const std::string& filename) {
        auto* dir = active_directory();
        if (!dir) return nullptr;
        return dir->tree->search(filename);
    }

    // List all files in active directory (sorted)
    std::vector<FileEntry> list_files() const {
        auto* dir = active_directory_const();
        if (!dir) return {};
        return dir->tree->list_all();
    }

    // Range query [lo, hi] in active directory
    std::vector<FileEntry> range(const std::string& lo, const std::string& hi) const {
        auto* dir = active_directory_const();
        if (!dir) return {};
        return dir->tree->range(lo, hi);
    }

    // Print B+ Tree structure to stream
    void show_tree(std::ostream& out) const {
        auto* dir = active_directory_const();
        if (!dir) { out << "(no active directory)\n"; return; }
        out << "B+ Tree for directory: " << _active_dir << "\n";
        dir->tree->print_tree(out);
    }

    // Raw tree access (for GUI)
    FileTree* active_tree() {
        auto* dir = active_directory();
        return dir ? dir->tree.get() : nullptr;
    }

    std::size_t file_count() const {
        auto* dir = active_directory_const();
        return dir ? dir->tree->size() : 0;
    }

    // ── Utility ────────────────────────────────────────────────────────── //

    // Format a FileEntry as a one-line summary
    static std::string entry_summary(const FileEntry& e) {
        std::ostringstream ss;
        ss << "name=" << e.name
           << " path=" << e.path
           << " uid=" << e.uid
           << " size=" << e.size_bytes;
        return ss.str();
    }

    static std::string now_iso8601() {
        auto now = std::chrono::system_clock::now();
        std::time_t t = std::chrono::system_clock::to_time_t(now);
        struct tm tm_buf;
#ifdef _WIN32
        gmtime_s(&tm_buf, &t);
#else
        gmtime_r(&t, &tm_buf);
#endif
        char buf[32];
        std::strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%SZ", &tm_buf);
        return buf;
    }

private:
    std::map<std::string, std::unique_ptr<Directory>> _dirs;
    std::string _active_dir;
    uint32_t    _uid_counter = 0;

    uint32_t next_uid() { return ++_uid_counter; }

    Directory* active_directory() {
        auto it = _dirs.find(_active_dir);
        return it == _dirs.end() ? nullptr : it->second.get();
    }

    const Directory* active_directory_const() const {
        auto it = _dirs.find(_active_dir);
        return it == _dirs.end() ? nullptr : it->second.get();
    }
};
