#pragma once
// 7. Binary Search Tree (users sorted alphabetically) -- ORIGINAL implementation.
// Change: the in-order traversal appends to an array instead of printing to cout.
#include <string>
#include "DynamicArray.hpp"

class BST {
private:
    struct Node {
        std::string key;
        Node* left;
        Node* right;
    };
    Node* root;

    Node* insertRec(Node* n, const std::string& k) {
        if (!n) return new Node{k, nullptr, nullptr};
        if (k < n->key) n->left = insertRec(n->left, k);
        else if (k > n->key) n->right = insertRec(n->right, k);
        return n;
    }

    void inorderRec(Node* n, DynamicArray<std::string>& out) const {
        if (!n) return;
        inorderRec(n->left, out);
        out.push_back(n->key);
        inorderRec(n->right, out);
    }

    void destroy(Node* n) {
        if (!n) return;
        destroy(n->left);
        destroy(n->right);
        delete n;
    }

public:
    BST() : root(nullptr) {}
    BST(const BST&) = delete;
    BST& operator=(const BST&) = delete;
    ~BST() { destroy(root); }
    void insert(const std::string& k) { root = insertRec(root, k); }
    void collectSorted(DynamicArray<std::string>& out) const { inorderRec(root, out); }
};
