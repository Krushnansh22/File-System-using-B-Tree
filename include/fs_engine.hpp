#pragma once
// fs_engine.hpp — Thin facade over BPTree + directory state + persistence
// SmartFS v1.0 | C++17 | Zero external dependencies
//
// Save format (binary flat file "smartfs.dat"):
//   [uint32] magic  = 0x534D4654 ('SMFT')
//   [uint32] version = 1
//   [uint32] uid_counter
//   [uint32] active_dir_len
//   [char*]  active_dir (utf-8, no null)
//   [uint32] num_dirs
//   for each dir:
//     [uint32] dir_name_len
//     [char*]  dir_name
//     [uint32] num_files
//     for each file:
//       [uint32] name_len        [char*] name
//       [uint32] path_len        [char*] path
//       [uint64] size_bytes
//       [uint32] created_len     [char*] created_at
//       [uint32] modified_len    [char*] modified_at
//       [uint32] uid

#include "bptree.hpp"
#include "directory.hpp"

#include <chrono>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#ifndef SMARTFS_TREE_ORDER
#define SMARTFS_TREE_ORDER 4
#endif

using FileTree = BPTree<std::string, FileEntry, SMARTFS_TREE_ORDER>;

struct Directory {
    std::string               name;
    std::unique_ptr<FileTree> tree;

    explicit Directory(std::string n)
        : name(std::move(n)), tree(std::make_unique<FileTree>()) {}

    Directory(const Directory&)            = delete;
    Directory& operator=(const Directory&) = delete;
    Directory(Directory&&)                 = default;
    Directory& operator=(Directory&&)      = default;
};

class FSEngine {
public:
    static constexpr uint32_t MAGIC   = 0x534D4654u;
    static constexpr uint32_t VERSION = 1u;
    static constexpr const char* SAVE_FILE = "smartfs.dat";

    FSEngine() {
        // Try to load persisted state first
        if (!load()) {
            mkdir("root");
            cd("root");
        }
    }

    // ── Directory ops ─────────────────────────────────────────────────── //
    bool mkdir(const std::string& name) {
        if (name.empty() || _dirs.count(name)) return false;
        _dirs.emplace(name, std::make_unique<Directory>(name));
        return true;
    }

    bool cd(const std::string& name) {
        if (!_dirs.count(name)) return false;
        _active_dir = name;
        return true;
    }

    bool rmdir(const std::string& name) {
        if (name == _active_dir) return false;
        auto it = _dirs.find(name);
        if (it == _dirs.end()) return false;
        _dirs.erase(it);
        return true;
    }

    std::vector<std::string> list_dirs() const {
        std::vector<std::string> v;
        for (auto& [k, _] : _dirs) v.push_back(k);
        return v;
    }

    const std::string& active_dir() const { return _active_dir; }

    // ── File ops ──────────────────────────────────────────────────────── //
    FileEntry add_file(const std::string& filename, uint64_t size_bytes = 0) {
        auto* dir = active_directory();
        if (!dir) return {};
        std::string ts    = now_iso8601();
        uint32_t    uid   = ++_uid_counter;
        std::string vpath = "/" + _active_dir + "/" + filename;
        FileEntry entry(filename, vpath, size_bytes, ts, ts, uid);
        dir->tree->insert(filename, entry);
        return entry;
    }

    bool del_file(const std::string& filename) {
        auto* dir = active_directory();
        return dir ? dir->tree->remove(filename) : false;
    }

    FileEntry* search(const std::string& filename) {
        auto* dir = active_directory();
        return dir ? dir->tree->search(filename) : nullptr;
    }

    std::vector<FileEntry> list_files() const {
        auto* dir = active_directory_const();
        return dir ? dir->tree->list_all() : std::vector<FileEntry>{};
    }

    std::vector<FileEntry> range(const std::string& lo,
                                  const std::string& hi) const {
        auto* dir = active_directory_const();
        return dir ? dir->tree->range(lo, hi) : std::vector<FileEntry>{};
    }

    void show_tree(std::ostream& out) const {
        auto* dir = active_directory_const();
        if (!dir) { out << "(no active directory)\n"; return; }
        out << "B+ Tree for directory: " << _active_dir << "\n";
        dir->tree->print_tree(out);
    }

    FileTree* active_tree() {
        auto* dir = active_directory();
        return dir ? dir->tree.get() : nullptr;
    }

    std::size_t file_count() const {
        auto* dir = active_directory_const();
        return dir ? dir->tree->size() : 0;
    }

    static std::string entry_summary(const FileEntry& e) {
        std::ostringstream ss;
        ss << "name=" << e.name << " path=" << e.path
           << " uid=" << e.uid << " size=" << e.size_bytes;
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

    // ── Persistence ───────────────────────────────────────────────────── //

    bool save() const {
        FILE* f = fopen(SAVE_FILE, "wb");
        if (!f) return false;

        auto write_u32 = [&](uint32_t v) {
            fwrite(&v, sizeof(v), 1, f);
        };
        auto write_u64 = [&](uint64_t v) {
            fwrite(&v, sizeof(v), 1, f);
        };
        auto write_str = [&](const std::string& s) {
            uint32_t len = static_cast<uint32_t>(s.size());
            fwrite(&len, sizeof(len), 1, f);
            if (len) fwrite(s.data(), 1, len, f);
        };

        write_u32(MAGIC);
        write_u32(VERSION);
        write_u32(_uid_counter);
        write_str(_active_dir);

        write_u32(static_cast<uint32_t>(_dirs.size()));
        for (auto& [dname, dir] : _dirs) {
            write_str(dname);
            auto files = dir->tree->list_all();
            write_u32(static_cast<uint32_t>(files.size()));
            for (auto& fe : files) {
                write_str(fe.name);
                write_str(fe.path);
                write_u64(fe.size_bytes);
                write_str(fe.created_at);
                write_str(fe.modified_at);
                write_u32(fe.uid);
            }
        }

        fclose(f);
        return true;
    }

    bool load() {
        FILE* f = fopen(SAVE_FILE, "rb");
        if (!f) return false;

        auto read_u32 = [&](uint32_t& v) -> bool {
            return fread(&v, sizeof(v), 1, f) == 1;
        };
        auto read_u64 = [&](uint64_t& v) -> bool {
            return fread(&v, sizeof(v), 1, f) == 1;
        };
        auto read_str = [&](std::string& s) -> bool {
            uint32_t len = 0;
            if (!read_u32(len)) return false;
            if (len > 4096) return false; // sanity
            s.resize(len);
            if (len && fread(s.data(), 1, len, f) != len) return false;
            return true;
        };

        uint32_t magic = 0, version = 0;
        if (!read_u32(magic) || magic != MAGIC) { fclose(f); return false; }
        if (!read_u32(version) || version != VERSION) { fclose(f); return false; }

        uint32_t uid_ctr = 0;
        if (!read_u32(uid_ctr)) { fclose(f); return false; }

        std::string active;
        if (!read_str(active)) { fclose(f); return false; }

        uint32_t num_dirs = 0;
        if (!read_u32(num_dirs)) { fclose(f); return false; }

        // Clear current state
        _dirs.clear();

        for (uint32_t i = 0; i < num_dirs; ++i) {
            std::string dname;
            if (!read_str(dname)) { fclose(f); return false; }

            _dirs.emplace(dname, std::make_unique<Directory>(dname));
            auto* dir = _dirs[dname].get();

            uint32_t num_files = 0;
            if (!read_u32(num_files)) { fclose(f); return false; }

            for (uint32_t j = 0; j < num_files; ++j) {
                FileEntry fe;
                uint64_t sz = 0;
                uint32_t uid = 0;
                if (!read_str(fe.name))       { fclose(f); return false; }
                if (!read_str(fe.path))       { fclose(f); return false; }
                if (!read_u64(sz))            { fclose(f); return false; }
                if (!read_str(fe.created_at)) { fclose(f); return false; }
                if (!read_str(fe.modified_at)){ fclose(f); return false; }
                if (!read_u32(uid))           { fclose(f); return false; }
                fe.size_bytes = sz;
                fe.uid        = uid;
                dir->tree->insert(fe.name, fe);
            }
        }

        fclose(f);

        _uid_counter = uid_ctr;
        // Restore active dir (fall back to first if missing)
        if (_dirs.count(active)) {
            _active_dir = active;
        } else if (!_dirs.empty()) {
            _active_dir = _dirs.begin()->first;
        } else {
            mkdir("root");
            cd("root");
        }
        return true;
    }

private:
    std::map<std::string, std::unique_ptr<Directory>> _dirs;
    std::string _active_dir;
    uint32_t    _uid_counter = 0;

    Directory* active_directory() {
        auto it = _dirs.find(_active_dir);
        return it == _dirs.end() ? nullptr : it->second.get();
    }
    const Directory* active_directory_const() const {
        auto it = _dirs.find(_active_dir);
        return it == _dirs.end() ? nullptr : it->second.get();
    }
};