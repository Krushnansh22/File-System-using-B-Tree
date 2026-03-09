// cli/repl.cpp — Read-Eval-Print loop for SmartFS
// SmartFS v1.0 | C++17 | Zero external dependencies

#include "fs_engine.hpp"

#include <iostream>
#include <sstream>
#include <string>
#include <vector>

// ─────────────────────────────────────────────────────────────────────────── //
//  ANSI colour helpers (no-op on Windows unless VT mode enabled)             //
// ─────────────────────────────────────────────────────────────────────────── //
#ifdef _WIN32
#  include <windows.h>
static bool ansi_enabled = false;
static void enable_ansi() {
    HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD mode = 0;
    if (GetConsoleMode(h, &mode)) {
        SetConsoleMode(h, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
        ansi_enabled = true;
    }
}
#else
static void enable_ansi() {}
static constexpr bool ansi_enabled = true;
#endif

static std::string colour(const char* code, const std::string& s) {
    if (!ansi_enabled) return s;
    return std::string("\033[") + code + "m" + s + "\033[0m";
}
static std::string green(const std::string& s) { return colour("32", s); }
static std::string red  (const std::string& s) { return colour("31", s); }
static std::string cyan (const std::string& s) { return colour("36", s); }
static std::string bold (const std::string& s) { return colour("1",  s); }

// ─────────────────────────────────────────────────────────────────────────── //
//  Token splitting                                                             //
// ─────────────────────────────────────────────────────────────────────────── //
static std::vector<std::string> tokenise(const std::string& line) {
    std::vector<std::string> tokens;
    std::istringstream iss(line);
    std::string tok;
    while (iss >> tok) tokens.push_back(tok);
    return tokens;
}

// ─────────────────────────────────────────────────────────────────────────── //
//  Help text                                                                   //
// ─────────────────────────────────────────────────────────────────────────── //
static void print_help() {
    std::cout
        << bold("SmartFS Commands:\n")
        << "  " << cyan("mkdir  <name>")           << "          Create a new directory\n"
        << "  " << cyan("cd     <name>")            << "          Switch to directory\n"
        << "  " << cyan("rmdir  <name>")            << "          Remove a directory (cannot remove active)\n"
        << "  " << cyan("add_file <name> [bytes]")  << "   Add a file (optional size)\n"
        << "  " << cyan("del_file <name>")          << "          Delete a file\n"
        << "  " << cyan("search   <name>")          << "          Search for a file (O(log n))\n"
        << "  " << cyan("list")                     << "                  List all files (sorted)\n"
        << "  " << cyan("range  <lo> <hi>")         << "       Range query [lo, hi]\n"
        << "  " << cyan("show_tree")                << "             Print B+ Tree structure\n"
        << "  " << cyan("dirs")                     << "                  List all directories\n"
        << "  " << cyan("save")                     << "                  Save data to disk now\n"
        << "  " << cyan("help")                     << "                  Show this help\n"
        << "  " << cyan("quit / exit")              << "            Exit SmartFS\n";
}

// ─────────────────────────────────────────────────────────────────────────── //
//  Prompt builder                                                              //
// ─────────────────────────────────────────────────────────────────────────── //
static std::string prompt(const FSEngine& eng) {
    return green("smartfs") + ":" + cyan(eng.active_dir()) + "> ";
}

// ─────────────────────────────────────────────────────────────────────────── //
//  run_repl — entry point called from main.cpp                                //
// ─────────────────────────────────────────────────────────────────────────── //
void run_repl() {
    enable_ansi();

    FSEngine eng;
    std::cout << bold("SmartFS v1.0")
              << " (B+ Tree order=" << SMARTFS_TREE_ORDER << ")\n"
              << "Type 'help' for commands.\n\n";

    std::string line;
    while (true) {
        std::cout << prompt(eng) << std::flush;
        if (!std::getline(std::cin, line)) {
            // EOF
            std::cout << "\nBye.\n";
            break;
        }

        auto tokens = tokenise(line);
        if (tokens.empty()) continue;

        const std::string& cmd = tokens[0];

        // ── quit / exit ──────────────────────────────────────────────── //
        if (cmd == "quit" || cmd == "exit") {
            std::cout << "Bye.\n";
            break;
        }

        // ── help ─────────────────────────────────────────────────────── //
        else if (cmd == "help") {
            print_help();
        }

        // ── mkdir <name> ─────────────────────────────────────────────── //
        else if (cmd == "mkdir") {
            if (tokens.size() < 2) {
                std::cerr << red("Error: mkdir requires a directory name.\n");
                continue;
            }
            if (eng.mkdir(tokens[1])) {
                std::cout << "Directory '" << tokens[1] << "' created.\n";
                eng.save();
            } else {
                std::cerr << red("Error: directory '" + tokens[1] + "' already exists.\n");
            }
        }

        // ── cd <name> ────────────────────────────────────────────────── //
        else if (cmd == "cd") {
            if (tokens.size() < 2) {
                std::cerr << red("Error: cd requires a directory name.\n");
                continue;
            }
            // Auto-create if not found (per spec assumption)
            if (!eng.cd(tokens[1])) {
                eng.mkdir(tokens[1]);
                eng.cd(tokens[1]);
                std::cout << "Directory '" << tokens[1] << "' created and selected.\n";
                eng.save();
            } else {
                std::cout << "Switched to '" << tokens[1] << "'.\n";
                eng.save();
            }
        }

        // ── rmdir <name> ─────────────────────────────────────────────── //
        else if (cmd == "rmdir") {
            if (tokens.size() < 2) {
                std::cerr << red("Error: rmdir requires a directory name.\n");
                continue;
            }
            if (eng.rmdir(tokens[1])) {
                std::cout << "Directory '" << tokens[1] << "' removed.\n";
                eng.save();
            } else {
                std::cerr << red("Error: cannot remove '" + tokens[1] +
                                 "' (not found or is active directory).\n");
            }
        }

        // ── add_file <name> [bytes] ───────────────────────────────────── //
        else if (cmd == "add_file") {
            if (tokens.size() < 2) {
                std::cerr << red("Error: add_file requires a filename.\n");
                continue;
            }
            uint64_t sz = 0;
            if (tokens.size() >= 3) {
                try { sz = std::stoull(tokens[2]); }
                catch (...) {
                    std::cerr << red("Error: invalid size '" + tokens[2] + "'.\n");
                    continue;
                }
            }
            FileEntry e = eng.add_file(tokens[1], sz);
            if (e.uid == 0) {
                std::cerr << red("Error: no active directory.\n");
            } else {
                std::cout << "Inserted: " << e.name
                          << " [uid=" << e.uid
                          << ", " << e.size_bytes << " bytes"
                          << ", created " << e.created_at << "]\n";
                eng.save();
            }
        }

        // ── del_file <name> ──────────────────────────────────────────── //
        else if (cmd == "del_file") {
            if (tokens.size() < 2) {
                std::cerr << red("Error: del_file requires a filename.\n");
                continue;
            }
            if (eng.del_file(tokens[1])) {
                std::cout << "Deleted: " << tokens[1] << "\n";
                eng.save();
            } else {
                std::cerr << red("Error: file '" + tokens[1] + "' not found.\n");
            }
        }

        // ── search <name> ─────────────────────────────────────────────── //
        else if (cmd == "search") {
            if (tokens.size() < 2) {
                std::cerr << red("Error: search requires a filename.\n");
                continue;
            }
            FileEntry* fe = eng.search(tokens[1]);
            if (fe) {
                std::cout << green("FOUND") << " "
                          << FSEngine::entry_summary(*fe) << "\n"
                          << "  created:  " << fe->created_at << "\n"
                          << "  modified: " << fe->modified_at << "\n";
            } else {
                std::cout << red("NOT FOUND") << ": " << tokens[1] << "\n";
            }
        }

        // ── list ─────────────────────────────────────────────────────── //
        else if (cmd == "list") {
            auto files = eng.list_files();
            if (files.empty()) {
                std::cout << "(directory is empty)\n";
            } else {
                for (std::size_t i = 0; i < files.size(); ++i) {
                    std::cout << "[" << (i + 1) << "] " << files[i].name
                              << "  (" << files[i].size_bytes << " bytes)\n";
                }
            }
        }

        // ── range <lo> <hi> ──────────────────────────────────────────── //
        else if (cmd == "range") {
            if (tokens.size() < 3) {
                std::cerr << red("Error: range requires two arguments: <lo> <hi>.\n");
                continue;
            }
            auto files = eng.range(tokens[1], tokens[2]);
            if (files.empty()) {
                std::cout << "(no files in range [" << tokens[1] << ", " << tokens[2] << "])\n";
            } else {
                for (std::size_t i = 0; i < files.size(); ++i) {
                    std::cout << "[" << (i + 1) << "] " << files[i].name << "\n";
                }
            }
        }

        // ── show_tree ─────────────────────────────────────────────────── //
        else if (cmd == "show_tree") {
            eng.show_tree(std::cout);
        }

        // ── dirs ─────────────────────────────────────────────────────── //
        else if (cmd == "dirs") {
            auto dirs = eng.list_dirs();
            std::cout << "Directories:\n";
            for (auto& d : dirs) {
                std::cout << "  " << (d == eng.active_dir() ? "> " : "  ") << d << "\n";
            }
        }

        // ── save ──────────────────────────────────────────────────────── //
        else if (cmd == "save") {
            if (eng.save())
                std::cout << green("Saved") << " to " << FSEngine::SAVE_FILE << "\n";
            else
                std::cerr << red("Error: could not save to disk.\n");
        }

        // ── unknown command ───────────────────────────────────────────── //
        else {
            std::cerr << red("Unknown command: '" + cmd + "'. Type 'help' for commands.\n");
        }
    }
}