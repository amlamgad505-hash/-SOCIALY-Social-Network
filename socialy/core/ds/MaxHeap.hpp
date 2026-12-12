#pragma once
// 9. Max Heap (array based) -- ORIGINAL implementation.
// Change: score is now `long long` so a (score, tie-breaker) pair can be packed
// into one key (needed for deterministic ordering of equal scores in the web UI).
#include "DynamicArray.hpp"

struct HeapItem {
    long long score = 0;
    int id = 0;
};

class MaxHeap {
private:
    DynamicArray<HeapItem> a;

    void siftUp(int i) {
        while (i > 0) {
            int p = (i - 1) / 2;
            if (a[p].score >= a[i].score) break;
            HeapItem tmp = a[p]; a[p] = a[i]; a[i] = tmp;
            i = p;
        }
    }

    void siftDown(int i) {
        int n = a.size();
        while (true) {
            int l = 2 * i + 1, r = l + 1, m = i;
            if (l < n && a[l].score > a[m].score) m = l;
            if (r < n && a[r].score > a[m].score) m = r;
            if (m == i) break;
            HeapItem tmp = a[m]; a[m] = a[i]; a[i] = tmp;
            i = m;
        }
    }

public:
    void insert(long long score, int id) {
        a.push_back(HeapItem{score, id});
        siftUp(a.size() - 1);
    }

    HeapItem extractMax() {  // caller must check !empty()
        HeapItem top = a[0];
        a[0] = a[a.size() - 1];
        a.pop_back();
        if (!a.empty()) siftDown(0);
        return top;
    }

    bool empty() const { return a.empty(); }
    int size() const { return a.size(); }
};
