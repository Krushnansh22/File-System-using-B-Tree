cmake_minimum_required(VERSION 3.15)
project(SmartFS VERSION 1.0 LANGUAGES CXX)

# ─────────────────────────────────────────────────────────────────────────── #
#  C++17 requirement                                                            #
# ─────────────────────────────────────────────────────────────────────────── #
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# ─────────────────────────────────────────────────────────────────────────── #
#  User-configurable options                                                    #
# ─────────────────────────────────────────────────────────────────────────── #
option(SMARTFS_CLI_ONLY     "Build CLI REPL only (no GUI)"          OFF)
option(SMARTFS_ENABLE_TESTS "Build test binary alongside main"       OFF)
set(SMARTFS_TREE_ORDER "4" CACHE STRING "B+ Tree order (min children per internal node)")

message(STATUS "SmartFS v1.0")
message(STATUS "  CLI_ONLY     = ${SMARTFS_CLI_ONLY}")
message(STATUS "  TREE_ORDER   = ${SMARTFS_TREE_ORDER}")
message(STATUS "  ENABLE_TESTS = ${SMARTFS_ENABLE_TESTS}")

# ─────────────────────────────────────────────────────────────────────────── #
#  Compiler warnings                                                            #
# ─────────────────────────────────────────────────────────────────────────── #
if(MSVC)
    add_compile_options(/W4 /WX- /permissive-)
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# ─────────────────────────────────────────────────────────────────────────── #
#  Common compile definitions                                                   #
# ─────────────────────────────────────────────────────────────────────────── #
set(SMARTFS_DEFS
    SMARTFS_TREE_ORDER=${SMARTFS_TREE_ORDER}
)
if(SMARTFS_CLI_ONLY)
    list(APPEND SMARTFS_DEFS SMARTFS_CLI_ONLY)
endif()

# ─────────────────────────────────────────────────────────────────────────── #
#  Include directories                                                          #
# ─────────────────────────────────────────────────────────────────────────── #
set(SMARTFS_INCLUDE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/include)

# ─────────────────────────────────────────────────────────────────────────── #
#  Source files                                                                 #
# ─────────────────────────────────────────────────────────────────────────── #
set(SMARTFS_SOURCES
    src/main.cpp
    src/cli/repl.cpp
)

if(NOT SMARTFS_CLI_ONLY)
    if(WIN32)
        list(APPEND SMARTFS_SOURCES src/gui/win32_window.cpp)
    elseif(UNIX AND NOT APPLE)
        list(APPEND SMARTFS_SOURCES src/gui/gtk_window.cpp)
    endif()
    # macOS: users can add src/gui/cocoa_window.mm here and set LANGUAGES CXX OBJCXX
endif()

# ─────────────────────────────────────────────────────────────────────────── #
#  Main executable                                                              #
# ─────────────────────────────────────────────────────────────────────────── #
add_executable(smartfs ${SMARTFS_SOURCES})

target_include_directories(smartfs PRIVATE ${SMARTFS_INCLUDE_DIR})
target_compile_definitions(smartfs PRIVATE ${SMARTFS_DEFS})

# ── Platform-specific GUI linkage ──────────────────────────────────────── #
if(NOT SMARTFS_CLI_ONLY)
    if(WIN32)
        target_link_libraries(smartfs PRIVATE comctl32 comdlg32)
        # Windows subsystem: GUI builds should suppress console
        # But we keep CONSOLE subsystem so --cli works cleanly without a separate binary
        # set_target_properties(smartfs PROPERTIES WIN32_EXECUTABLE TRUE)
    elseif(UNIX AND NOT APPLE)
        find_package(PkgConfig REQUIRED)
        pkg_check_modules(GTK3 REQUIRED gtk+-3.0)
        target_include_directories(smartfs PRIVATE ${GTK3_INCLUDE_DIRS})
        target_link_libraries(smartfs PRIVATE ${GTK3_LIBRARIES})
        target_compile_options(smartfs PRIVATE ${GTK3_CFLAGS_OTHER})
    endif()
endif()

# Debug build: enable assertions + extra checks
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
    if(NOT MSVC)
        target_compile_options(smartfs PRIVATE -fsanitize=address,undefined)
        target_link_options(smartfs PRIVATE -fsanitize=address,undefined)
    endif()
endif()

# ─────────────────────────────────────────────────────────────────────────── #
#  Test binary                                                                  #
# ─────────────────────────────────────────────────────────────────────────── #
if(SMARTFS_ENABLE_TESTS)
    add_executable(smartfs_tests tests/tree_tests.cpp)
    target_include_directories(smartfs_tests PRIVATE ${SMARTFS_INCLUDE_DIR})
    target_compile_definitions(smartfs_tests PRIVATE
        ${SMARTFS_DEFS}
        SMARTFS_CLI_ONLY   # tests never need GUI
    )
    if(CMAKE_BUILD_TYPE STREQUAL "Debug" AND NOT MSVC)
        target_compile_options(smartfs_tests PRIVATE -fsanitize=address,undefined)
        target_link_options(smartfs_tests PRIVATE -fsanitize=address,undefined)
    endif()

    # Optional: register with CTest
    enable_testing()
    add_test(NAME SmartFS_Tests COMMAND smartfs_tests)
endif()

# ─────────────────────────────────────────────────────────────────────────── #
#  Installation (optional)                                                      #
# ─────────────────────────────────────────────────────────────────────────── #
install(TARGETS smartfs DESTINATION bin)
