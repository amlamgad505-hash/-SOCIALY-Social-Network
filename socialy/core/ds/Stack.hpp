#pragma once
// 3. Stack (built on the linked list, LIFO) -- ORIGINAL implementation.
#include "LinkedList.hpp"

template <typename T>
class Stack {
private:
    LinkedList<T> list;

public:
    void push(const T& v) { list.push_front(v); }
    T pop() { return list.pop_front(); }
    bool empty() const { return list.empty(); }
    int size() const { return list.size(); }
};
