#pragma once
// bptree.hpp — Fully templated, header-only B+ Tree
// SmartFS v1.0 | C++17 | Zero external dependencies
//
// Template parameters:
//   Key     — comparable key type (requires operator<, operator==)
//   Value   — stored value type (must be copyable)
//   Order   — minimum children per internal node (max = 2*Order-1 keys)
//             Default 4: internal nodes hold 3 keys / 4 children,
//                        leaf nodes hold up to 3 key-value pairs.
//   Compare — key comparator (defaults to std::less<Key>)

#include <algorithm>
#include <cassert>
#include <functional>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

template <
    typename Key,
    typename Value,
    std::size_t Order   = 4,
    typename Compare    = std::less<Key>
>
class BPTree {
public:
    // ------------------------------------------------------------------ //
    //  Public API                                                          //
    // ------------------------------------------------------------------ //
    void insert(const Key& k, const Value& v);
    bool remove(const Key& k);
    Value* search(const Key& k);          // nullptr = not found
    const Value* search(const Key& k) const;
    std::vector<Value> range(const Key& lo, const Key& hi) const;
    std::vector<Value> list_all() const;  // sorted, leaf-chain walk
    void print_tree(std::ostream& out) const; // ASCII art dump
    std::size_t size() const { return _size; }
    bool empty() const { return _size == 0; }
    void clear();

    BPTree()  = default;
    ~BPTree() = default;

    // Non-copyable for simplicity; moveable
    BPTree(const BPTree&)            = delete;
    BPTree& operator=(const BPTree&) = delete;
    BPTree(BPTree&&)                 = default;
    BPTree& operator=(BPTree&&)      = default;

private:
    // ------------------------------------------------------------------ //
    //  Internal constants                                                  //
    // ------------------------------------------------------------------ //
    static constexpr std::size_t MAX_KEYS      = 2 * Order - 1; // e.g. 7 for Order=4
    static constexpr std::size_t MIN_KEYS      = Order - 1;     // e.g. 3
    static constexpr std::size_t MAX_CHILDREN  = 2 * Order;
    static constexpr std::size_t MID_INDEX     = Order - 1;     // split pivot

    // ------------------------------------------------------------------ //
    //  Node types                                                          //
    // ------------------------------------------------------------------ //
    struct Node {
        bool is_leaf;
        std::vector<Key> keys;
        explicit Node(bool leaf) : is_leaf(leaf) {}
        virtual ~Node() = default;
    };

    struct LeafNode : Node {
        std::vector<Value>    values;
        LeafNode*             next = nullptr;  // singly-linked leaf list
        LeafNode() : Node(true) {}
    };

    struct InternalNode : Node {
        std::vector<Node*> children;
        InternalNode() : Node(false) {}
        ~InternalNode() override {
            // Children are owned by InternalNode; leaf chain owned by tree
            // Cleanup handled by BPTree::clear()
        }
    };

    // ------------------------------------------------------------------ //
    //  State                                                               //
    // ------------------------------------------------------------------ //
    Node*       _root      = nullptr;
    LeafNode*   _leftmost  = nullptr;   // head of leaf chain
    std::size_t _size      = 0;
    Compare     _cmp{};

    // ------------------------------------------------------------------ //
    //  Comparator helpers                                                  //
    // ------------------------------------------------------------------ //
    bool key_lt(const Key& a, const Key& b) const { return _cmp(a, b); }
    bool key_eq(const Key& a, const Key& b) const {
        return !_cmp(a, b) && !_cmp(b, a);
    }
    bool key_le(const Key& a, const Key& b) const {
        return !_cmp(b, a); // a <= b  ⟺  !(b < a)
    }

    // ------------------------------------------------------------------ //
    //  Leaf navigation                                                     //
    // ------------------------------------------------------------------ //
    LeafNode* find_leaf(const Key& k) const {
        if (!_root) return nullptr;
        Node* cur = _root;
        while (!cur->is_leaf) {
            auto* nd = static_cast<InternalNode*>(cur);
            std::size_t i = 0;
            while (i < nd->keys.size() && key_le(nd->keys[i], k)) ++i;
            cur = nd->children[i];
        }
        return static_cast<LeafNode*>(cur);
    }

    // ------------------------------------------------------------------ //
    //  Insert helpers                                                      //
    // ------------------------------------------------------------------ //

    // Result of a split: promoted key + new right sibling
    struct SplitResult {
        Key   promoted_key;
        Node* right_child;
    };

    // Insert into leaf; returns split info if overflow
    std::unique_ptr<SplitResult> leaf_insert(LeafNode* leaf,
                                              const Key& k,
                                              const Value& v)
    {
        // Find insertion position
        auto it = std::lower_bound(leaf->keys.begin(), leaf->keys.end(), k,
                                   [this](const Key& a, const Key& b){ return key_lt(a,b); });
        std::size_t pos = static_cast<std::size_t>(it - leaf->keys.begin());

        // Update if key exists
        if (pos < leaf->keys.size() && key_eq(leaf->keys[pos], k)) {
            leaf->values[pos] = v;
            return nullptr; // no size change, no split
        }

        leaf->keys.insert(leaf->keys.begin() + pos, k);
        leaf->values.insert(leaf->values.begin() + pos, v);
        ++_size;

        if (leaf->keys.size() <= MAX_KEYS) return nullptr; // no split

        // Split leaf at MID_INDEX
        auto* right = new LeafNode();
        std::size_t mid = leaf->keys.size() / 2;

        right->keys.assign(leaf->keys.begin() + mid, leaf->keys.end());
        right->values.assign(leaf->values.begin() + mid, leaf->values.end());

        leaf->keys.resize(mid);
        leaf->values.resize(mid);

        right->next = leaf->next;
        leaf->next  = right;

        auto res           = std::make_unique<SplitResult>();
        res->promoted_key  = right->keys[0]; // copy-up (leaf key stays)
        res->right_child   = right;
        return res;
    }

    // Recursive insert into subtree; returns split if needed
    std::unique_ptr<SplitResult> node_insert(Node* node,
                                              const Key& k,
                                              const Value& v)
    {
        if (node->is_leaf) {
            return leaf_insert(static_cast<LeafNode*>(node), k, v);
        }

        auto* nd = static_cast<InternalNode*>(node);
        // Find child
        std::size_t i = 0;
        while (i < nd->keys.size() && key_le(nd->keys[i], k)) ++i;

        auto split = node_insert(nd->children[i], k, v);
        if (!split) return nullptr;

        // Insert promoted key + right child into this internal node
        nd->keys.insert(nd->keys.begin() + i, split->promoted_key);
        nd->children.insert(nd->children.begin() + i + 1, split->right_child);

        if (nd->keys.size() <= MAX_KEYS) return nullptr;

        // Split internal node
        auto* right_nd = new InternalNode();
        std::size_t mid = nd->keys.size() / 2;

        Key promoted = nd->keys[mid];

        right_nd->keys.assign(nd->keys.begin() + mid + 1, nd->keys.end());
        right_nd->children.assign(nd->children.begin() + mid + 1, nd->children.end());

        nd->keys.resize(mid);
        nd->children.resize(mid + 1);

        auto res           = std::make_unique<SplitResult>();
        res->promoted_key  = promoted;
        res->right_child   = right_nd;
        return res;
    }

    // ------------------------------------------------------------------ //
    //  Delete helpers                                                      //
    // ------------------------------------------------------------------ //

    // Returns true if the subtree underflowed (needs borrow/merge from parent)
    bool node_remove(Node* node, const Key& k, bool is_root_call = false);

    bool leaf_remove(LeafNode* leaf, const Key& k) {
        auto it = std::lower_bound(leaf->keys.begin(), leaf->keys.end(), k,
                                   [this](const Key& a, const Key& b){ return key_lt(a,b); });
        if (it == leaf->keys.end() || !key_eq(*it, k)) return false; // key not found
        std::size_t pos = static_cast<std::size_t>(it - leaf->keys.begin());
        leaf->keys.erase(leaf->keys.begin() + pos);
        leaf->values.erase(leaf->values.begin() + pos);
        --_size;
        return true;
    }

    // Fix underflow in child at index `ci` of parent
    void fix_underflow(InternalNode* parent, std::size_t ci);

    // ------------------------------------------------------------------ //
    //  Memory management                                                   //
    // ------------------------------------------------------------------ //
    void free_node(Node* node) {
        if (!node) return;
        if (!node->is_leaf) {
            auto* nd = static_cast<InternalNode*>(node);
            for (auto* child : nd->children) free_node(child);
        }
        delete node;
    }
};

// ====================================================================== //
//  Implementation — insert                                                //
// ====================================================================== //
template<typename K, typename V, std::size_t O, typename C>
void BPTree<K,V,O,C>::insert(const K& k, const V& v)
{
    if (!_root) {
        auto* leaf   = new LeafNode();
        _root        = leaf;
        _leftmost    = leaf;
    }

    auto split = node_insert(_root, k, v);
    if (split) {
        // Grow tree upward
        auto* new_root       = new InternalNode();
        new_root->keys       = { split->promoted_key };
        new_root->children   = { _root, split->right_child };
        _root                = new_root;
    }
}

// ====================================================================== //
//  Implementation — remove                                                //
// ====================================================================== //
template<typename K, typename V, std::size_t O, typename C>
bool BPTree<K,V,O,C>::remove(const K& k)
{
    if (!_root) return false;

    // Quick search to check existence
    LeafNode* leaf = find_leaf(k);
    if (!leaf) return false;
    auto it = std::lower_bound(leaf->keys.begin(), leaf->keys.end(), k,
                               [this](const K& a, const K& b){ return key_lt(a,b); });
    if (it == leaf->keys.end() || !key_eq(*it, k)) return false;

    node_remove(_root, k, true);

    // If root is an internal node with no keys, shrink tree
    if (!_root->is_leaf) {
        auto* nd = static_cast<InternalNode*>(_root);
        if (nd->keys.empty()) {
            Node* new_root = nd->children[0];
            nd->children.clear();
            delete nd;
            _root = new_root;
        }
    } else {
        // Root is leaf — could be empty, that's fine
    }

    return true;
}

template<typename K, typename V, std::size_t O, typename C>
bool BPTree<K,V,O,C>::node_remove(Node* node, const K& k, bool /*is_root_call*/)
{
    if (node->is_leaf) {
        return leaf_remove(static_cast<LeafNode*>(node), k);
    }

    auto* nd = static_cast<InternalNode*>(node);
    std::size_t i = 0;
    while (i < nd->keys.size() && key_le(nd->keys[i], k)) ++i;

    bool removed = node_remove(nd->children[i], k, false);
    if (!removed) return false;

    // Check for underflow in child
    Node* child = nd->children[i];

    // Standard: leaves need >= MIN_KEYS keys, internals need >= Order children
    bool underflow;
    if (child->is_leaf) {
        underflow = child->keys.size() < MIN_KEYS;
    } else {
        underflow = static_cast<InternalNode*>(child)->children.size() < MIN_KEYS + 1;
    }

    if (underflow) {
        fix_underflow(nd, i);
    }
    return true;
}

template<typename K, typename V, std::size_t O, typename C>
void BPTree<K,V,O,C>::fix_underflow(InternalNode* parent, std::size_t ci)
{
    Node* child = parent->children[ci];

    // Try borrow from left sibling
    if (ci > 0) {
        Node* left_sib = parent->children[ci - 1];

        if (child->is_leaf) {
            auto* lsib = static_cast<LeafNode*>(left_sib);
            auto* cur  = static_cast<LeafNode*>(child);
            if (lsib->keys.size() > MIN_KEYS) {
                // Borrow last from left
                cur->keys.insert(cur->keys.begin(), lsib->keys.back());
                cur->values.insert(cur->values.begin(), lsib->values.back());
                lsib->keys.pop_back();
                lsib->values.pop_back();
                parent->keys[ci - 1] = cur->keys[0];
                return;
            }
        } else {
            auto* lsib = static_cast<InternalNode*>(left_sib);
            auto* cur  = static_cast<InternalNode*>(child);
            if (lsib->keys.size() > MIN_KEYS) {
                cur->keys.insert(cur->keys.begin(), parent->keys[ci - 1]);
                cur->children.insert(cur->children.begin(), lsib->children.back());
                parent->keys[ci - 1] = lsib->keys.back();
                lsib->keys.pop_back();
                lsib->children.pop_back();
                return;
            }
        }
    }

    // Try borrow from right sibling
    if (ci + 1 < parent->children.size()) {
        Node* right_sib = parent->children[ci + 1];

        if (child->is_leaf) {
            auto* rsib = static_cast<LeafNode*>(right_sib);
            auto* cur  = static_cast<LeafNode*>(child);
            if (rsib->keys.size() > MIN_KEYS) {
                cur->keys.push_back(rsib->keys.front());
                cur->values.push_back(rsib->values.front());
                rsib->keys.erase(rsib->keys.begin());
                rsib->values.erase(rsib->values.begin());
                parent->keys[ci] = rsib->keys[0];
                return;
            }
        } else {
            auto* rsib = static_cast<InternalNode*>(right_sib);
            auto* cur  = static_cast<InternalNode*>(child);
            if (rsib->keys.size() > MIN_KEYS) {
                cur->keys.push_back(parent->keys[ci]);
                cur->children.push_back(rsib->children.front());
                parent->keys[ci] = rsib->keys.front();
                rsib->keys.erase(rsib->keys.begin());
                rsib->children.erase(rsib->children.begin());
                return;
            }
        }
    }

    // Must merge
    // Prefer merging with right sibling; fall back to left
    if (ci + 1 < parent->children.size()) {
        // Merge child (ci) with right sibling (ci+1)
        Node* right_sib = parent->children[ci + 1];

        if (child->is_leaf) {
            auto* cur  = static_cast<LeafNode*>(child);
            auto* rsib = static_cast<LeafNode*>(right_sib);
            cur->keys.insert(cur->keys.end(), rsib->keys.begin(), rsib->keys.end());
            cur->values.insert(cur->values.end(), rsib->values.begin(), rsib->values.end());
            cur->next = rsib->next;
            delete rsib;
        } else {
            auto* cur  = static_cast<InternalNode*>(child);
            auto* rsib = static_cast<InternalNode*>(right_sib);
            cur->keys.push_back(parent->keys[ci]);
            cur->keys.insert(cur->keys.end(), rsib->keys.begin(), rsib->keys.end());
            cur->children.insert(cur->children.end(), rsib->children.begin(), rsib->children.end());
            rsib->children.clear();
            delete rsib;
        }
        parent->keys.erase(parent->keys.begin() + ci);
        parent->children.erase(parent->children.begin() + ci + 1);
    } else {
        // Merge left sibling (ci-1) into child (ci)
        assert(ci > 0);
        Node* left_sib = parent->children[ci - 1];

        if (child->is_leaf) {
            auto* lsib = static_cast<LeafNode*>(left_sib);
            auto* cur  = static_cast<LeafNode*>(child);
            lsib->keys.insert(lsib->keys.end(), cur->keys.begin(), cur->keys.end());
            lsib->values.insert(lsib->values.end(), cur->values.begin(), cur->values.end());
            lsib->next = cur->next;
            delete cur;
        } else {
            auto* lsib = static_cast<InternalNode*>(left_sib);
            auto* cur  = static_cast<InternalNode*>(child);
            lsib->keys.push_back(parent->keys[ci - 1]);
            lsib->keys.insert(lsib->keys.end(), cur->keys.begin(), cur->keys.end());
            lsib->children.insert(lsib->children.end(), cur->children.begin(), cur->children.end());
            cur->children.clear();
            delete cur;
        }
        parent->keys.erase(parent->keys.begin() + ci - 1);
        parent->children.erase(parent->children.begin() + ci);

        // Update leftmost if we deleted the old leftmost leaf
        // (handled by the tree's leftmost pointer being rebuilt on clear or recalculated)
    }

    // Rebuild leftmost pointer (cheapest to just walk)
    // We do this lazily; search/range walk the leaf chain from root
}

// ====================================================================== //
//  Implementation — search                                                //
// ====================================================================== //
template<typename K, typename V, std::size_t O, typename C>
V* BPTree<K,V,O,C>::search(const K& k)
{
    LeafNode* leaf = find_leaf(k);
    if (!leaf) return nullptr;
    auto it = std::lower_bound(leaf->keys.begin(), leaf->keys.end(), k,
                               [this](const K& a, const K& b){ return key_lt(a,b); });
    if (it == leaf->keys.end() || !key_eq(*it, k)) return nullptr;
    return &leaf->values[static_cast<std::size_t>(it - leaf->keys.begin())];
}

template<typename K, typename V, std::size_t O, typename C>
const V* BPTree<K,V,O,C>::search(const K& k) const
{
    LeafNode* leaf = find_leaf(k);
    if (!leaf) return nullptr;
    auto it = std::lower_bound(leaf->keys.begin(), leaf->keys.end(), k,
                               [this](const K& a, const K& b){ return key_lt(a,b); });
    if (it == leaf->keys.end() || !key_eq(*it, k)) return nullptr;
    return &leaf->values[static_cast<std::size_t>(it - leaf->keys.begin())];
}

// ====================================================================== //
//  Implementation — range                                                 //
// ====================================================================== //
template<typename K, typename V, std::size_t O, typename C>
std::vector<V> BPTree<K,V,O,C>::range(const K& lo, const K& hi) const
{
    std::vector<V> result;
    if (!_root || key_lt(hi, lo)) return result;

    LeafNode* leaf = find_leaf(lo);
    if (!leaf) return result;

    while (leaf) {
        for (std::size_t i = 0; i < leaf->keys.size(); ++i) {
            if (key_lt(leaf->keys[i], lo)) continue;
            if (key_lt(hi, leaf->keys[i])) return result;
            result.push_back(leaf->values[i]);
        }
        leaf = leaf->next;
    }
    return result;
}

// ====================================================================== //
//  Implementation — list_all                                              //
// ====================================================================== //
template<typename K, typename V, std::size_t O, typename C>
std::vector<V> BPTree<K,V,O,C>::list_all() const
{
    std::vector<V> result;
    if (!_root) return result;

    // Walk to leftmost leaf
    Node* cur = _root;
    while (!cur->is_leaf) {
        cur = static_cast<InternalNode*>(cur)->children[0];
    }
    auto* leaf = static_cast<LeafNode*>(cur);
    while (leaf) {
        for (auto& v : leaf->values) result.push_back(v);
        leaf = leaf->next;
    }
    return result;
}

// ====================================================================== //
//  Implementation — print_tree (ASCII art)                               //
// ====================================================================== //
template<typename K, typename V, std::size_t O, typename C>
void BPTree<K,V,O,C>::print_tree(std::ostream& out) const
{
    if (!_root) {
        out << "(empty tree)\n";
        return;
    }

    // BFS level-by-level
    struct QEntry { Node* node; int level; };
    std::vector<QEntry> queue;
    queue.push_back({_root, 0});

    int cur_level = 0;
    std::string line;

    auto flush_line = [&]() {
        if (!line.empty()) {
            out << "Level " << cur_level << " (internal): " << line << "\n";
            line.clear();
        }
    };

    while (!queue.empty()) {
        auto [node, level] = queue.front();
        queue.erase(queue.begin());

        if (level != cur_level) {
            flush_line();
            cur_level = level;
        }

        if (node->is_leaf) {
            // Print leaf chain at this level
            auto* leaf = static_cast<LeafNode*>(node);
            std::string chain;
            // Only print from this leaf; chain already shown
            chain += "[ ";
            for (std::size_t i = 0; i < leaf->keys.size(); ++i) {
                if (i) chain += ", ";
                std::ostringstream ss;
                ss << leaf->keys[i];
                chain += ss.str();
            }
            chain += " ]";
            line += chain + (leaf->next ? " --> " : " --> NULL");
            // Don't enqueue next; we print the whole chain separately
            break; // leaf level done — print the full chain
        } else {
            auto* nd = static_cast<InternalNode*>(node);
            std::string part = "[ ";
            for (std::size_t i = 0; i < nd->keys.size(); ++i) {
                if (i) part += " | ";
                std::ostringstream ss;
                ss << nd->keys[i];
                part += ss.str();
            }
            part += " ]  ";
            line += part;
            for (auto* child : nd->children) {
                queue.push_back({child, level + 1});
            }
        }
    }
    flush_line();

    // Now print leaf chain
    out << "Leaves: ";
    Node* cur = _root;
    while (!cur->is_leaf) cur = static_cast<InternalNode*>(cur)->children[0];
    auto* leaf = static_cast<LeafNode*>(cur);
    while (leaf) {
        out << "[ ";
        for (std::size_t i = 0; i < leaf->keys.size(); ++i) {
            if (i) out << ", ";
            out << leaf->keys[i];
        }
        out << " ]";
        if (leaf->next) out << " --> ";
        leaf = leaf->next;
    }
    out << " --> NULL\n";
}

// ====================================================================== //
//  Implementation — clear                                                 //
// ====================================================================== //
template<typename K, typename V, std::size_t O, typename C>
void BPTree<K,V,O,C>::clear()
{
    // Free leaf chain first (they are the actual storage)
    if (_root) {
        Node* cur = _root;
        while (!cur->is_leaf)
            cur = static_cast<InternalNode*>(cur)->children[0];
        auto* leaf = static_cast<LeafNode*>(cur);
        while (leaf) {
            auto* next = leaf->next;
            // Don't delete here — free_node will handle via the tree traversal
            // BUT free_node on internal nodes doesn't reach leaves properly
            // So: collect leaves, free_node the internal skeleton, then delete leaves
            leaf = next;
        }
    }

    // Simpler: recursive free
    std::function<void(Node*)> rec_free = [&](Node* n) {
        if (!n) return;
        if (!n->is_leaf) {
            for (auto* c : static_cast<InternalNode*>(n)->children)
                rec_free(c);
        }
        delete n;
    };
    rec_free(_root);

    _root     = nullptr;
    _leftmost = nullptr;
    _size     = 0;
}
