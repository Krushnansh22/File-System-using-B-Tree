# SmartFS — B+ Tree Directory Manager

> A cross-platform desktop application that simulates an OS-level file-system
> directory manager using a self-implemented B+ Tree as its sole indexing structure.
> Features a native Win32 GUI with a **graphical GDI-rendered B+ Tree visualiser**,
> persistent storage, and a full-featured REPL CLI.

---

## Features

| Feature | Detail |
|---|---|
| **B+ Tree** | Fully templated `BPTree<Key, Value, Order>`, header-only |
| **Graphical tree visualiser** | GDI double-buffered canvas — nodes as rounded rectangles, colour-coded internal vs leaf, bezier leaf-chain arrows, scrollable |
| **Dual interface** | Native Win32 GUI + full REPL CLI |
| **Persistent storage** | Auto-saves to `smartfs.dat` on every mutation and on close; auto-loads on startup |
| **Zero dependencies** | C++17 stdlib only; GUI uses Win32 + GDI (OS-bundled) |
| **12 CLI commands** | `mkdir`, `cd`, `rmdir`, `add_file`, `del_file`, `search`, `list`, `range`, `show_tree`, `dirs`, `save`, `help` |
| **26-test suite** | Unit tests + 10 k stress test |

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
├── CMakeLists.txt
├── README.md
├── include/
│   ├── bptree.hpp          # B+ Tree template — includes get_viz_data() for GUI
│   ├── directory.hpp       # FileEntry struct
│   └── fs_engine.hpp       # Facade: directories, operations, save/load
├── src/
│   ├── main.cpp            # Entry point; dispatches --cli flag or GUI
│   ├── cli/
│   │   └── repl.cpp        # REPL with 12 commands + ANSI colour
│   └── gui/
│       ├── gtk_window.cpp  # GTK3 GUI (Linux)
│       └── win32_window.cpp# Win32 GUI + GDI tree canvas (Windows)
└── tests/
    └── tree_tests.cpp      # 26 unit + stress tests
```

---

## Prerequisites

| Tool | Minimum version | Notes |
|---|---|---|
| CMake | 3.15 | |
| GCC (MinGW) | 9 / 15 | Any C++17 compiler works |
| Windows SDK | Bundled with MSYS2/MinGW | Win32 + GDI — no install needed |

CLI-only builds require only CMake + any C++17 compiler. No third-party libraries are needed on any platform.

---

## Build & Run — Windows (MSYS2 MinGW64) ✅ Verified

This is the confirmed working environment. Open the **MSYS2 MinGW64** shell (not MSYS2 MSYS, not PowerShell).

### GUI + CLI build

```bash
cd /d/Course_Projects/ADS_FS       # or wherever your project lives

# Clean any previous build
rm -rf build/

# Configure
cmake -B build -G "MSYS Makefiles" -DCMAKE_BUILD_TYPE=Release

# Build
cmake --build build

# Run GUI
./build/smartfs.exe

# Run CLI
./build/smartfs.exe --cli
```

### CLI-only build (faster, no Win32 GUI)

```bash
rm -rf build/
cmake -B build -G "MSYS Makefiles" -DCMAKE_BUILD_TYPE=Release -DSMARTFS_CLI_ONLY=ON
cmake --build build
./build/smartfs.exe --cli
```

### Direct g++ build (no CMake required)

```bash
# GUI build
g++ -std=c++17 -O2 -DSMARTFS_TREE_ORDER=4 \
    -Iinclude \
    src/main.cpp src/cli/repl.cpp src/gui/win32_window.cpp \
    -lcomctl32 -lcomdlg32 \
    -o smartfs.exe

./smartfs.exe        # GUI
./smartfs.exe --cli  # CLI

# CLI-only build
g++ -std=c++17 -O2 -DSMARTFS_CLI_ONLY -DSMARTFS_TREE_ORDER=4 \
    -Iinclude \
    src/main.cpp src/cli/repl.cpp \
    -o smartfs.exe

./smartfs.exe --cli
```

### Run Tests

```bash
g++ -std=c++17 -O2 -DSMARTFS_CLI_ONLY -DSMARTFS_TREE_ORDER=4 \
    -Iinclude tests/tree_tests.cpp -o tests.exe

./tests.exe
```

Expected output:
```
SmartFS B+ Tree Test Suite
==========================
[PASS] Empty tree search returns null
[PASS] Single insert and search
...
Results: 26 passed, 0 failed, 26 total
ALL TESTS PASSED ✓
```

Or via CMake:
```bash
rm -rf build/
cmake -B build -G "MSYS Makefiles" -DCMAKE_BUILD_TYPE=Release \
      -DSMARTFS_CLI_ONLY=ON -DSMARTFS_ENABLE_TESTS=ON
cmake --build build
./build/smartfs_tests.exe
```

---

## Build & Run — Linux

```bash
# GUI (GTK3)
sudo apt install libgtk-3-dev      # Ubuntu/Debian
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
./build/smartfs          # GTK3 GUI
./build/smartfs --cli    # CLI

# CLI only (no GTK needed)
cmake -B build -DCMAKE_BUILD_TYPE=Release -DSMARTFS_CLI_ONLY=ON
cmake --build build -j$(nproc)
./build/smartfs --cli
```

---

## CMake Options Reference

| Option | Default | Effect |
|---|---|---|
| `-DSMARTFS_CLI_ONLY=ON` | OFF | Strip GUI — CLI REPL only; no Win32/GTK dependency |
| `-DSMARTFS_TREE_ORDER=N` | 4 | Set B+ Tree order at compile time (min 2) |
| `-DSMARTFS_ENABLE_TESTS=ON` | OFF | Also build the `smartfs_tests` binary |
| `-DCMAKE_BUILD_TYPE=Debug` | Release | Enable assertions; Debug info |

---

## Persistent Storage

SmartFS automatically saves and loads state from **`smartfs.dat`** in the working directory.

| Event | Action |
|---|---|
| App startup | Loads `smartfs.dat` if it exists; otherwise initialises with a fresh `root` directory |
| Any mutation (GUI or CLI) | Auto-saves immediately |
| Window close / quit | Auto-saves |
| GUI "Save" button | Force-saves with confirmation |
| CLI `save` command | Force-saves with confirmation |

The save file is a compact binary format (magic header `SMFT` + version + all directories and file entries). It is **not portable across endianness** but is forward-compatible with version checks.

To reset all data, delete `smartfs.dat`:
```bash
rm smartfs.dat
```

---

## GUI Overview

### Layout

```
┌──────────────────────────────────────────────────────────────────┐
│  [Create Dir] [Add File] [Del File] [Search] [Range] [Tree View] │  ← Toolbar
│  [Remove Dir] [Save]                                             │
├────────────┬──────────────────┬───────────────────────────────────┤
│ Directories│ Files            │ Metadata / Search Results         │  ← Top panels
│ (listbox)  │ (listbox)        │ (read-only edit)                  │
├────────────┴──────────────────┴───────────────────────────────────┤
│                                                                   │
│           B+ Tree Graphical Visualiser                            │  ← Canvas
│           (scrollable, double-buffered GDI)                      │
│                                                                   │
├───────────────────────────────────────────────────────────────────┤
│  Status bar                                                       │
└───────────────────────────────────────────────────────────────────┘
```

### Tree Visualiser

The canvas renders the B+ Tree of the **active directory** using GDI:

| Element | Appearance |
|---|---|
| Internal nodes | Blue rounded rectangles — keys separated by dividers |
| Leaf nodes | Green rounded rectangles — file names separated by dividers |
| Parent → child edges | Grey arrows pointing downward |
| Leaf → leaf links | Orange bezier arrows (the B+ linked list) |
| Level labels | `Root`, `L1`, `L2` … `Leaf` on the left margin |
| Empty tree | Centred placeholder message |

**Navigation:** scroll with the mouse wheel (vertical), Shift + wheel (horizontal), or the scrollbars.

The visualiser updates automatically after every insert, delete, or directory switch.

### Mouse / Keyboard Actions

| Action | Effect |
|---|---|
| Single-click a file | Shows full metadata in the right panel |
| Double-click a directory | Switches active directory (cd) |
| Mouse wheel | Scroll tree vertically |
| Shift + mouse wheel | Scroll tree horizontally |
| Tab | Cycle keyboard focus between controls |

---

## CLI Reference

```
SmartFS v1.0 (B+ Tree order=4)
Type 'help' for commands.

smartfs:root> mkdir Documents        # Create a directory
smartfs:root> cd Documents           # Switch active directory (auto-creates if missing)
smartfs:Documents> add_file report.pdf      # Add file (0-byte)
smartfs:Documents> add_file data.csv 4096  # Add file with size in bytes
smartfs:Documents> search report.pdf       # O(log n) lookup — prints metadata
smartfs:Documents> list                    # Sorted listing of all files
smartfs:Documents> range a m               # All files with names in [a, m]
smartfs:Documents> show_tree               # ASCII B+ Tree dump
smartfs:Documents> dirs                    # List all directories
smartfs:Documents> rmdir OldDir            # Remove a directory (cannot remove active)
smartfs:Documents> save                    # Manually force-save to smartfs.dat
smartfs:Documents> help                    # Full command reference
smartfs:Documents> quit                    # Exit (also auto-saves)
```

---

## Design Decisions

| # | Decision | Rationale |
|---|---|---|
| 1 | `add_file name [bytes]` — size defaults to 0 | Spec says optional |
| 2 | `cd` to non-existent dir auto-creates it | Consistent with shell behaviour |
| 3 | Timestamps in ISO-8601 UTC | Unambiguous, sortable |
| 4 | Active directory cannot be deleted | Prevents invalid state |
| 5 | Duplicate insert updates value in-place | No silent size inflation |
| 6 | Copy-up for leaf splits, push-up for internal splits | Standard B+ Tree semantics |
| 7 | GDI canvas uses double-buffering | Eliminates flicker on resize and scroll |
| 8 | `get_viz_data()` returns a plain `VizTree` struct | Decouples rendering from tree internals; GUI never touches private node pointers |
| 9 | Binary flat-file persistence | Zero dependencies; fast; trivially inspectable with a hex editor |

---

## License

MIT — see [LICENSE](LICENSE)