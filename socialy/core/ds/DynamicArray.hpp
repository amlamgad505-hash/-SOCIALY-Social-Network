#pragma once
// 1. Dynamic Array (like vector, grows by doubling)  -- ORIGINAL implementation.
// Web-integration additions: move ctor / move assignment (so query results can be
// returned by value from the core) and clear().
#include <utility>

template <typename T>
class DynamicArray {
private:
    T* data;
    int cap;
    int n;

    void grow() {
        cap *= 2;
        T* bigger = new T[cap];
        for (int i = 0; i < n; i++) bigger[i] = data[i];
        delete[] data;
        data = bigger;
    }

public:
    DynamicArray() : cap(4), n(0) { data = new T[cap]; }
    DynamicArray(const DynamicArray&) = delete;
    DynamicArray& operator=(const DynamicArray&) = delete;
    DynamicArray(DynamicArray&& o) : data(o.data), cap(o.cap), n(o.n) {
        o.cap = 4; o.n = 0; o.data = new T[o.cap];  // moved-from stays valid
    }
    DynamicArray& operator=(DynamicArray&& o) {
        if (this != &o) {
            delete[] data;
            data = o.data; cap = o.cap; n = o.n;
            o.cap = 4; o.n = 0; o.data = new T[o.cap];
        }
        return *this;
    }
    ~DynamicArray() { delete[] data; }

    void push_back(const T& v) {
        if (n == cap) grow();
        data[n++] = v;
    }
    void pop_back() { if (n > 0) n--; }
    void clear() { n = 0; }
    T& operator[](int i) { return data[i]; }
    const T& operator[](int i) const { return data[i]; }
    int size() const { return n; }
    bool empty() const { return n == 0; }
};
