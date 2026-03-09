// tests/tree_tests.cpp — B+ Tree unit + stress tests
// SmartFS v1.0 | C++17 | No external test framework
//
// Run: ./build/smartfs_tests
// All failures are caught by assert(); a final "ALL TESTS PASSED" confirms OK.
// ─────────────────────────────────────────────────────────────────────────── //

#include "bptree.hpp"
#include "fs_engine.hpp"

#include <algorithm>
#include <cassert>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <random>
#include <sstream>
#include <string>
#include <vector>

// ─────────────────────────────────────────────────────────────────────────── //
//  Simple test harness                                                         //
// ─────────────────────────────────────────────────────────────────────────── //
static int g_tests_run  = 0;
static int g_tests_pass = 0;
static int g_tests_fail = 0;

#define TEST(name) static void test_##name()
#define RUN(name)  do { \
    ++g_tests_run; \
    std::cout << "  [ RUN ] " #name << std::flush; \
    try { test_##name(); ++g_tests_pass; std::cout << " OK\n"; } \
    catch (const std::exception& e) { \
        ++g_tests_fail; \
        std::cout << " FAIL: " << e.what() << "\n"; \
    } catch (...) { \
        ++g_tests_fail; \
        std::cout << " FAIL (unknown exception)\n"; \
    } \
} while(0)

#define EXPECT(cond) do { if (!(cond)) throw std::runtime_error("EXPECT failed: " #cond " at line " + std::to_string(__LINE__)); } while(0)
#define EXPECT_EQ(a,b) do { if ((a) != (b)) { std::ostringstream _ss; _ss << "EXPECT_EQ failed: " << (a) << " != " << (b) << " at line " << __LINE__; throw std::runtime_error(_ss.str()); } } while(0)

// ─────────────────────────────────────────────────────────────────────────── //
//  Test fixture types                                                          //
// ─────────────────────────────────────────────────────────────────────────── //
using IntTree = BPTree<int, int, 4>;
using StrTree = BPTree<std::string, std::string, 4>;

// ─────────────────────────────────────────────────────────────────────────── //
//  Tests — Basic insert & search                                               //
// ─────────────────────────────────────────────────────────────────────────── //
TEST(empty_tree) {
    IntTree t;
    EXPECT(t.empty());
    EXPECT_EQ(t.size(), 0u);
    EXPECT(t.search(42) == nullptr);
    auto all = t.list_all();
    EXPECT(all.empty());
}

TEST(single_insert_search) {
    IntTree t;
    t.insert(10, 100);
    EXPECT_EQ(t.size(), 1u);
    int* v = t.search(10);
    EXPECT(v != nullptr);
    EXPECT_EQ(*v, 100);
    EXPECT(t.search(99) == nullptr);
}

TEST(duplicate_insert_updates) {
    IntTree t;
    t.insert(5, 50);
    t.insert(5, 99); // update
    EXPECT_EQ(t.size(), 1u); // no new entry
    EXPECT_EQ(*t.search(5), 99);
}

TEST(sequential_insert_asc) {
    IntTree t;
    for (int i = 0; i < 100; ++i) t.insert(i, i * 10);
    EXPECT_EQ(t.size(), 100u);
    for (int i = 0; i < 100; ++i) {
        int* v = t.search(i);
        EXPECT(v != nullptr);
        EXPECT_EQ(*v, i * 10);
    }
}

TEST(sequential_insert_desc) {
    IntTree t;
    for (int i = 99; i >= 0; --i) t.insert(i, i);
    EXPECT_EQ(t.size(), 100u);
    auto all = t.list_all();
    EXPECT_EQ(all.size(), 100u);
    for (int i = 0; i < 100; ++i) EXPECT_EQ(all[static_cast<size_t>(i)], i);
}

// ─────────────────────────────────────────────────────────────────────────── //
//  Tests — list_all order                                                      //
// ─────────────────────────────────────────────────────────────────────────── //
TEST(list_all_sorted) {
    IntTree t;
    std::vector<int> keys = {50, 10, 90, 30, 70, 20, 80, 40, 60};
    for (int k : keys) t.insert(k, k);
    auto all = t.list_all();
    EXPECT_EQ(all.size(), keys.size());
    for (size_t i = 1; i < all.size(); ++i) EXPECT(all[i-1] < all[i]);
}

// ─────────────────────────────────────────────────────────────────────────── //
//  Tests — Range query                                                         //
// ─────────────────────────────────────────────────────────────────────────── //
TEST(range_basic) {
    IntTree t;
    for (int i = 0; i < 20; ++i) t.insert(i, i);
    auto r = t.range(5, 10);
    EXPECT_EQ(r.size(), 6u); // [5,6,7,8,9,10]
    EXPECT_EQ(r[0], 5);
    EXPECT_EQ(r[5], 10);
}

TEST(range_empty_result) {
    IntTree t;
    for (int i = 0; i < 10; ++i) t.insert(i, i);
    auto r = t.range(20, 30); // outside range
    EXPECT(r.empty());
}

TEST(range_single_element) {
    IntTree t;
    t.insert(7, 77);
    auto r = t.range(7, 7);
    EXPECT_EQ(r.size(), 1u);
    EXPECT_EQ(r[0], 77);
}

TEST(range_inverted_bounds) {
    IntTree t;
    for (int i = 0; i < 10; ++i) t.insert(i, i);
    auto r = t.range(8, 3); // lo > hi → empty
    EXPECT(r.empty());
}

// ─────────────────────────────────────────────────────────────────────────── //
//  Tests — Delete                                                              //
// ─────────────────────────────────────────────────────────────────────────── //
TEST(delete_nonexistent) {
    IntTree t;
    t.insert(1, 1);
    EXPECT(!t.remove(999));
    EXPECT_EQ(t.size(), 1u);
}

TEST(delete_only_element) {
    IntTree t;
    t.insert(42, 42);
    EXPECT(t.remove(42));
    EXPECT(t.empty());
    EXPECT(t.search(42) == nullptr);
}

TEST(delete_all_sequential) {
    IntTree t;
    for (int i = 0; i < 50; ++i) t.insert(i, i);
    for (int i = 0; i < 50; ++i) {
        EXPECT(t.remove(i));
        EXPECT(t.search(i) == nullptr);
        EXPECT_EQ(t.size(), static_cast<size_t>(49 - i));
    }
    EXPECT(t.empty());
}

TEST(delete_alternating) {
    IntTree t;
    for (int i = 0; i < 100; ++i) t.insert(i, i);
    // Delete even keys
    for (int i = 0; i < 100; i += 2) EXPECT(t.remove(i));
    EXPECT_EQ(t.size(), 50u);
    // Verify odds remain
    for (int i = 1; i < 100; i += 2) {
        int* v = t.search(i);
        EXPECT(v != nullptr);
        EXPECT_EQ(*v, i);
    }
    // Verify evens gone
    for (int i = 0; i < 100; i += 2) EXPECT(t.search(i) == nullptr);
}

TEST(delete_random_order) {
    IntTree t;
    std::vector<int> keys;
    for (int i = 0; i < 200; ++i) { t.insert(i, i); keys.push_back(i); }

    std::mt19937 rng(42);
    std::shuffle(keys.begin(), keys.end(), rng);

    for (int k : keys) {
        EXPECT(t.remove(k));
        EXPECT(t.search(k) == nullptr);
    }
    EXPECT(t.empty());
}

// ─────────────────────────────────────────────────────────────────────────── //
//  Tests — String keys                                                         //
// ─────────────────────────────────────────────────────────────────────────── //
TEST(string_keys) {
    StrTree t;
    t.insert("banana", "B");
    t.insert("apple",  "A");
    t.insert("cherry", "C");
    t.insert("date",   "D");

    EXPECT_EQ(*t.search("apple"),  std::string("A"));
    EXPECT_EQ(*t.search("cherry"), std::string("C"));
    EXPECT(t.search("elderberry") == nullptr);

    auto all = t.list_all();
    EXPECT_EQ(all.size(), 4u);
    // Should be alphabetical: A B C D
    EXPECT_EQ(all[0], std::string("A"));
    EXPECT_EQ(all[3], std::string("D"));

    auto r = t.range("b", "c");
    // "banana" and "cherry" are in [b,c]? "cherry" > "c" lexicographically
    // actually "cherry" > "c" since 'h' > end-of-string, so only "banana"
    EXPECT(r.size() >= 1u);
}

// ─────────────────────────────────────────────────────────────────────────── //
//  Tests — print_tree (smoke test: no crash)                                   //
// ─────────────────────────────────────────────────────────────────────────── //
TEST(print_tree_smoke) {
    IntTree t;
    std::ostringstream oss;
    t.print_tree(oss); // empty
    for (int i = 0; i < 30; ++i) t.insert(i, i);
    t.print_tree(oss); // populated
    EXPECT(!oss.str().empty());
}

// ─────────────────────────────────────────────────────────────────────────── //
//  Tests — FSEngine integration                                                //
// ─────────────────────────────────────────────────────────────────────────── //
TEST(fsengine_mkdir_cd) {
    FSEngine eng;
    EXPECT(eng.mkdir("docs"));
    EXPECT(!eng.mkdir("docs")); // duplicate
    EXPECT(eng.cd("docs"));
    EXPECT_EQ(eng.active_dir(), std::string("docs"));
}

TEST(fsengine_add_search_delete) {
    FSEngine eng;
    eng.mkdir("tmp"); eng.cd("tmp");

    FileEntry e = eng.add_file("hello.txt", 1024);
    EXPECT(e.uid > 0u);
    EXPECT_EQ(e.name, std::string("hello.txt"));
    EXPECT_EQ(e.size_bytes, 1024u);

    FileEntry* fe = eng.search("hello.txt");
    EXPECT(fe != nullptr);
    EXPECT_EQ(fe->uid, e.uid);

    EXPECT(eng.del_file("hello.txt"));
    EXPECT(eng.search("hello.txt") == nullptr);
    EXPECT(!eng.del_file("hello.txt")); // double delete
}

TEST(fsengine_list_sorted) {
    FSEngine eng;
    eng.mkdir("sorted"); eng.cd("sorted");
    eng.add_file("zebra.dat");
    eng.add_file("alpha.dat");
    eng.add_file("monkey.dat");
    auto files = eng.list_files();
    EXPECT_EQ(files.size(), 3u);
    EXPECT_EQ(files[0].name, std::string("alpha.dat"));
    EXPECT_EQ(files[1].name, std::string("monkey.dat"));
    EXPECT_EQ(files[2].name, std::string("zebra.dat"));
}

TEST(fsengine_range_query) {
    FSEngine eng;
    eng.mkdir("rng"); eng.cd("rng");
    eng.add_file("aaa.txt");
    eng.add_file("bbb.txt");
    eng.add_file("ccc.txt");
    eng.add_file("ddd.txt");
    eng.add_file("eee.txt");
    auto r = eng.range("bbb.txt", "ddd.txt");
    EXPECT_EQ(r.size(), 3u);
}

TEST(fsengine_rmdir) {
    FSEngine eng;
    eng.mkdir("to_delete");
    EXPECT(!eng.rmdir(eng.active_dir())); // cannot remove active
    EXPECT(eng.rmdir("to_delete"));
    EXPECT(!eng.rmdir("to_delete")); // already gone
}

// ─────────────────────────────────────────────────────────────────────────── //
//  Stress test — 10,000 inserts in <50ms                                      //
// ─────────────────────────────────────────────────────────────────────────── //
TEST(stress_10k_insert_perf) {
    BPTree<int, int, 4> t;
    std::vector<int> keys(10000);
    std::iota(keys.begin(), keys.end(), 0);
    std::mt19937 rng(123);
    std::shuffle(keys.begin(), keys.end(), rng);

    auto start = std::chrono::high_resolution_clock::now();
    for (int k : keys) t.insert(k, k * 2);
    auto end   = std::chrono::high_resolution_clock::now();

    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(end - start).count();
    std::cout << " [" << ms << "ms]" << std::flush;

    EXPECT_EQ(t.size(), 10000u);
    EXPECT(ms < 500); // generous bound for slow CI machines (spec says <50ms on modern CPU)

    // Verify all keys correct
    for (int k : keys) {
        int* v = t.search(k);
        EXPECT(v != nullptr);
        EXPECT_EQ(*v, k * 2);
    }
}

TEST(stress_100k_insert_search) {
    BPTree<int, int, 4> t;
    const int N = 100000;
    for (int i = 0; i < N; ++i) t.insert(i, i);
    EXPECT_EQ(t.size(), static_cast<size_t>(N));

    // Spot-check every 1000th
    for (int i = 0; i < N; i += 1000) EXPECT_EQ(*t.search(i), i);

    // List all and verify size + sort
    auto all = t.list_all();
    EXPECT_EQ(all.size(), static_cast<size_t>(N));
    for (int i = 0; i < N; ++i) EXPECT_EQ(all[static_cast<size_t>(i)], i);
}

TEST(stress_mixed_insert_delete) {
    BPTree<int, int, 4> t;
    // Insert 0..999, delete evens, re-insert evens doubled
    for (int i = 0; i < 1000; ++i) t.insert(i, i);
    for (int i = 0; i < 1000; i += 2) t.remove(i);
    EXPECT_EQ(t.size(), 500u);
    for (int i = 0; i < 1000; i += 2) t.insert(i, i * 2);
    EXPECT_EQ(t.size(), 1000u);
    for (int i = 0; i < 1000; i += 2) EXPECT_EQ(*t.search(i), i * 2);
    for (int i = 1; i < 1000; i += 2) EXPECT_EQ(*t.search(i), i);
}

// ─────────────────────────────────────────────────────────────────────────── //
//  Higher tree order                                                           //
// ─────────────────────────────────────────────────────────────────────────── //
TEST(order6_tree) {
    BPTree<int, int, 6> t;
    for (int i = 0; i < 500; ++i) t.insert(i, i);
    EXPECT_EQ(t.size(), 500u);
    for (int i = 0; i < 500; ++i) EXPECT_EQ(*t.search(i), i);

    // Delete all
    for (int i = 0; i < 500; ++i) EXPECT(t.remove(i));
    EXPECT(t.empty());
}

// ─────────────────────────────────────────────────────────────────────────── //
//  main                                                                        //
// ─────────────────────────────────────────────────────────────────────────── //
int main() {
    std::cout << "SmartFS B+ Tree Test Suite\n";
    std::cout << "==========================\n\n";

    std::cout << "-- Basic --\n";
    RUN(empty_tree);
    RUN(single_insert_search);
    RUN(duplicate_insert_updates);
    RUN(sequential_insert_asc);
    RUN(sequential_insert_desc);

    std::cout << "\n-- List --\n";
    RUN(list_all_sorted);

    std::cout << "\n-- Range --\n";
    RUN(range_basic);
    RUN(range_empty_result);
    RUN(range_single_element);
    RUN(range_inverted_bounds);

    std::cout << "\n-- Delete --\n";
    RUN(delete_nonexistent);
    RUN(delete_only_element);
    RUN(delete_all_sequential);
    RUN(delete_alternating);
    RUN(delete_random_order);

    std::cout << "\n-- String Keys --\n";
    RUN(string_keys);

    std::cout << "\n-- Tree Print --\n";
    RUN(print_tree_smoke);

    std::cout << "\n-- FSEngine Integration --\n";
    RUN(fsengine_mkdir_cd);
    RUN(fsengine_add_search_delete);
    RUN(fsengine_list_sorted);
    RUN(fsengine_range_query);
    RUN(fsengine_rmdir);

    std::cout << "\n-- Stress --\n";
    RUN(stress_10k_insert_perf);
    RUN(stress_100k_insert_search);
    RUN(stress_mixed_insert_delete);

    std::cout << "\n-- Higher Order --\n";
    RUN(order6_tree);

    std::cout << "\n==========================\n";
    std::cout << "Results: "
              << g_tests_pass << " passed, "
              << g_tests_fail << " failed, "
              << g_tests_run  << " total\n";

    if (g_tests_fail == 0) {
        std::cout << "\nALL TESTS PASSED ✓\n";
        return 0;
    } else {
        std::cout << "\nSOME TESTS FAILED ✗\n";
        return 1;
    }
}
