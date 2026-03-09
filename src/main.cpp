// main.cpp — Entry point for SmartFS
// SmartFS v1.0 | C++17 | Cross-platform
//
// Launch modes:
//   ./smartfs          → GUI (if built with GUI support)
//   ./smartfs --cli    → CLI REPL (always available)
//cmake -B build -G "MSYS Makefiles" -DCMAKE_BUILD_TYPE=Release -DSMARTFS_CLI_ONLY=ON
// cmake --build build
// ./build/smartfs.exe --cli
// ─────────────────────────────────────────────────────────────────────────── //

#include "fs_engine.hpp"

#include <iostream>
#include <string>
#include <vector>

// Forward declarations — implementations in separate TUs
void run_repl();

#ifndef SMARTFS_CLI_ONLY
#  ifdef _WIN32
void run_gui(FSEngine& engine);
#  elif defined(__linux__)
void run_gui(FSEngine& engine);
#  endif
#endif

// ─────────────────────────────────────────────────────────────────────────── //
//  parse_args                                                                  //
// ─────────────────────────────────────────────────────────────────────────── //
struct Args {
    bool cli_mode  = false;
    bool show_help = false;
};

static Args parse_args(int argc, char** argv) {
    Args a;
    for (int i = 1; i < argc; ++i) {
        std::string arg(argv[i]);
        if (arg == "--cli" || arg == "-c")    a.cli_mode  = true;
        if (arg == "--help" || arg == "-h")   a.show_help = true;
    }
    return a;
}

static void print_usage() {
    std::cout
        << "SmartFS v1.0 — B+ Tree Directory Manager\n\n"
        << "Usage:\n"
        << "  smartfs            Launch GUI (default)\n"
        << "  smartfs --cli      Launch CLI REPL\n"
        << "  smartfs --help     Show this message\n\n"
        << "Build options (CMake):\n"
        << "  -DSMARTFS_CLI_ONLY=ON      Strip GUI; CLI only\n"
        << "  -DSMARTFS_TREE_ORDER=<N>   Set B+ Tree order (default 4)\n"
        << "  -DSMARTFS_ENABLE_TESTS=ON  Build test binary\n";
}

// ─────────────────────────────────────────────────────────────────────────── //
//  main                                                                        //
// ─────────────────────────────────────────────────────────────────────────── //
int main(int argc, char** argv) {
    Args args = parse_args(argc, argv);

    if (args.show_help) {
        print_usage();
        return 0;
    }

#ifdef SMARTFS_CLI_ONLY
    // CLI-only build: always run REPL regardless of flag
    (void)args;
    run_repl();
    return 0;
#else
    if (args.cli_mode) {
        run_repl();
        return 0;
    }

    // GUI mode
#  if defined(_WIN32) || defined(__linux__)
    FSEngine engine;
    run_gui(engine);
    return 0;
#  else
    // macOS or unsupported platform: fall through to CLI
    std::cerr << "GUI not available on this platform. Launching CLI...\n";
    run_repl();
    return 0;
#  endif

#endif // SMARTFS_CLI_ONLY
}
