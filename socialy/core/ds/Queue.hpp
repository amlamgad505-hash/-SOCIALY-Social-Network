#pragma once
// 4. Queue (built on the linked list, FIFO) -- ORIGINAL implementation.
#include "LinkedList.hpp"

template <typename T>
class Queue {
private:
    LinkedList<T> list;

public:
    void enqueue(const T& v) { list.push_back(v); }
    T dequeue() { return list.pop_front(); }
    bool empty() const { return list.empty(); }
    int size() const { return list.size(); }
};
