#pragma once
// 5. Hash Table (separate chaining): string key -> int value -- ORIGINAL implementation.
#include <string>
#include "LinkedList.hpp"

class HashTable {
private:
    struct Entry {
        std::string key;
        int value;
    };
    static const int SIZE = 211;
    LinkedList<Entry> buckets[SIZE];

    int hashOf(const std::string& s) const {
        unsigned long h = 5381;
        for (size_t i = 0; i < s.size(); i++)
            h = h * 33 + (unsigned char)s[i];
        return (int)(h % SIZE);
    }

public:
    bool put(const std::string& key, int value) {
        int h = hashOf(key);
        for (auto* p = buckets[h].head; p; p = p->next) {
            if (p->val.key == key) {
                p->val.value = value;
                return false;  // updated existing
            }
        }
        buckets[h].push_back(Entry{key, value});
        return true;  // inserted new
    }

    int get(const std::string& key) const {  // -1 if not found
        int h = hashOf(key);
        for (auto* p = buckets[h].head; p; p = p->next)
            if (p->val.key == key) return p->val.value;
        return -1;
    }
};
