#pragma once
// 2. Singly Linked List -- ORIGINAL implementation (+ clear()).
template <typename T>
class LinkedList {
public:
    struct Node {
        T val;
        Node* next;
        Node(const T& v) : val(v), next(nullptr) {}
    };

    Node* head;
    Node* tail;
    int count;

    LinkedList() : head(nullptr), tail(nullptr), count(0) {}
    LinkedList(const LinkedList&) = delete;
    LinkedList& operator=(const LinkedList&) = delete;
    ~LinkedList() { clear(); }

    void clear() {
        Node* cur = head;
        while (cur) {
            Node* nx = cur->next;
            delete cur;
            cur = nx;
        }
        head = tail = nullptr;
        count = 0;
    }

    void push_front(const T& v) {
        Node* nd = new Node(v);
        nd->next = head;
        head = nd;
        if (!tail) tail = nd;
        count++;
    }

    void push_back(const T& v) {
        Node* nd = new Node(v);
        if (tail) tail->next = nd;
        else head = nd;
        tail = nd;
        count++;
    }

    T pop_front() {  // caller must check !empty()
        Node* nd = head;
        T v = nd->val;
        head = nd->next;
        if (!head) tail = nullptr;
        delete nd;
        count--;
        return v;
    }

    bool contains(const T& v) const {
        for (Node* c = head; c; c = c->next)
            if (c->val == v) return true;
        return false;
    }

    bool remove(const T& v) {
        Node* prev = nullptr;
        Node* cur = head;
        while (cur) {
            if (cur->val == v) {
                if (prev) prev->next = cur->next;
                else head = cur->next;
                if (cur == tail) tail = prev;
                delete cur;
                count--;
                return true;
            }
            prev = cur;
            cur = cur->next;
        }
        return false;
    }

    int size() const { return count; }
    bool empty() const { return count == 0; }
};
