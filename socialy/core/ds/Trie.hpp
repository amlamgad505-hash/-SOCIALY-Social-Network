#pragma once
// 8. Trie (autocomplete, case-insensitive, ASCII usernames) -- ORIGINAL implementation.
// Change: matches are appended to an array instead of printed to cout.
#include <string>
#include "DynamicArray.hpp"

class Trie {
private:
    struct Node {
        Node* child[128];
        bool isEnd;
        std::string name;
        Node() : isEnd(false) {
            for (int i = 0; i < 128; i++) child[i] = nullptr;
        }
        ~Node() {
            for (int i = 0; i < 128; i++) delete child[i];
        }
    };
    Node* root;

    static int idx(char c) {
        if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
        return ((unsigned char)c) % 128;
    }

    void collect(Node* nd, DynamicArray<std::string>& out, int limit) const {
        if (!nd || out.size() >= limit) return;
        if (nd->isEnd) out.push_back(nd->name);
        for (int i = 0; i < 128; i++)
            if (nd->child[i]) collect(nd->child[i], out, limit);
    }

public:
    Trie() { root = new Node(); }
    Trie(const Trie&) = delete;
    Trie& operator=(const Trie&) = delete;
    ~Trie() { delete root; }

    void insert(const std::string& word) {
        Node* cur = root;
        for (size_t i = 0; i < word.size(); i++) {
            int k = idx(word[i]);
            if (!cur->child[k]) cur->child[k] = new Node();
            cur = cur->child[k];
        }
        cur->isEnd = true;
        cur->name = word;
    }

    // Returns the number of matches appended to `out`.
    int autocomplete(const std::string& prefix, DynamicArray<std::string>& out, int limit = 10) const {
        Node* cur = root;
        for (size_t i = 0; i < prefix.size(); i++) {
            cur = cur->child[idx(prefix[i])];
            if (!cur) return 0;
        }
        int before = out.size();
        collect(cur, out, before + limit);
        return out.size() - before;
    }
};
