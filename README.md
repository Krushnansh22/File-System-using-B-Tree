# SmartFS — B+ Tree Directory Manager

> A cross-platform desktop application that simulates an OS-level file-system
> directory manager using a self-implemented B+ Tree as its sole indexing structure.

---

## Features

| Feature | Detail |
|---|---|
| **B+ Tree** | Fully templated `BPTree<Key, Value, Order>`, header-only, ~600 LOC |
| **Dual interface** | Native-OS GUI (GTK3 on Linux, Win32 on Windows) + REPL CLI |
| **Zero dependencies** | C++17 stdlib only; GUI uses OS-bundled APIs |
| **11 commands** | `mkdir`, `cd`, `rmdir`, `add_file`, `del_file`, `search`, `list`, `range`, `show_tree`, `dirs`, `help` |
| **Test suite** | 20+ tests, including 10 k / 100 k stress tests |

---

## Algorithmic Complexity

| Operation | Complexity | Notes |
|---|---|---|
| **Search** | O(log n) | Tree-height traversal |
| **Insert** | O(log n) | Includes split propagation |
| **Delete** | O(log n) | Includes merge / borrow pass |
| **Range Query** | O(log n + k) | k = results returned |
| **Full Listing** | O(n) | Single leaf-chain traversal |

With Order = 4, the tree height never exceeds log₄(n). For 100,000 files, height ≤ 9.

---

## Project Structure

```
smartfs/
├── CMakeLists.txt          # Single-step cross-platform build
├── include/
│   ├── bptree.hpp          # B+ Tree template (header-only)
│   ├── directory.hpp       # FileEntry struct
│   └── fs_engine.hpp       # Facade: directories + operations
├── src/
│   ├── main.cpp            # Entry point; dispatches GUI or CLI
│   ├── cli/
│   │   └── repl.cpp        # REPL with all 11 commands
│   └── gui/
│       ├── gtk_window.cpp  # GTK3 GUI (Linux)
│       └── win32_window.cpp# Win32 GUI (Windows)
└── tests/
    └── tree_tests.cpp      # 20+ unit + stress tests
```

---

## Prerequisites

| Tool | Version | Purpose |
|---|---|---|
| CMake | 3.15+ | Build system |
| GCC / Clang / MSVC | GCC 9+ / Clang 10+ / MSVC 19.29+ | C++17 compiler |
| `libgtk-3-dev` | 3.24+ | GUI on Linux |
| Windows SDK | Bundled | GUI on Windows |
| Xcode CLI Tools | Latest | CLI on macOS |

CLI-only builds require only CMake + any C++17 compiler.

---

## Build & Run

### Linux (GUI)

```bash
# Install GTK3 (Ubuntu/Debian)
sudo apt install libgtk-3-dev

git clone https://github.com/your-org/smartfs.git
cd smartfs
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)

./build/smartfs          # launches GTK3 GUI
./build/smartfs --cli    # launches CLI REPL
```

### Linux / macOS (CLI only — no GTK needed)

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release -DSMARTFS_CLI_ONLY=ON
cmake --build build -j$(nproc)
./build/smartfs --cli
```
```bash
rm -rf build/
cmake -B build -G "MSYS Makefiles" -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/smartfs.exe        # GUI
./build/smartfs.exe --cli  # CLI
```

### Windows (Developer Command Prompt)

```cmd
cmake -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
.\build\Release\smartfs.exe           :: GUI
.\build\Release\smartfs.exe --cli     :: CLI
```

### Run Tests

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release -DSMARTFS_ENABLE_TESTS=ON
cmake --build build -j$(nproc) --target smartfs_tests
./build/smartfs_tests
```

Expected output:
```
SmartFS B+ Tree Test Suite
==========================
...
ALL TESTS PASSED ✓
```

---

## CMake Options

| Option | Default | Effect |
|---|---|---|
| `-DSMARTFS_CLI_ONLY=ON` | OFF | Strip GUI; CLI REPL only |
| `-DSMARTFS_TREE_ORDER=6` | 4 | Change B+ Tree order at compile time |
| `-DSMARTFS_ENABLE_TESTS=ON` | OFF | Build `smartfs_tests` binary |
| `-DCMAKE_BUILD_TYPE=Debug` | Release | Enable assertions + UBSan/ASan |

---

## CLI Reference

```
SmartFS v1.0 (B+ Tree order=4)
> mkdir Documents        # Create directory
> cd Documents           # Switch directory
> add_file report.pdf    # Add file (0-byte default)
> add_file data.csv 4096 # Add file with size
> search report.pdf      # O(log n) lookup
> list                   # Sorted file listing
> range a m              # Files in [a, m]
> show_tree              # Print B+ Tree structure
> dirs                   # List all directories
> rmdir OldDir           # Remove directory
> help                   # Command reference
> quit                   # Exit
```

---

## Design Decisions & Assumptions

1. **`add_file` accepts optional size** — `add_file name [size_bytes]`; defaults to 0 bytes.
2. **`cd` to non-existent directory auto-creates it** — consistent with shell behaviour.
3. **Timestamps** use `std::chrono` + `strftime` in ISO-8601 UTC format.
4. **macOS GUI** — GTK3 (via Homebrew `brew install gtk+3`) is used on macOS; native Cocoa integration is an extension item. macOS users can always build with `-DSMARTFS_CLI_ONLY=ON`.
5. **Tree visualization** — rendered as ASCII text in a monospace text widget (scrollable). No separate canvas widget is used, keeping zero-dependency philosophy.
6. **Active directory cannot be deleted** — `rmdir` returns false and prints an error.
7. **Duplicate insert** — updates the existing value in-place (no size increase).
8. **B+ Tree split** — middle key is promoted upward; copy-up semantics for leaf splits, push-up for internal splits.

---

## Non-Functional Targets

| Requirement | Target | Notes |
|---|---|---|
| 10,000 inserts | < 50 ms | Verified in stress test |
| 100,000 entries | No degradation | Verified in stress test |
| Binary size (CLI) | < 300 KB stripped | Release build |
| Startup time | < 200 ms | No IO on startup |
| Warnings | Zero at -Wall -Wextra | All platforms |

---

## License

MIT — see [LICENSE](LICENSE)
