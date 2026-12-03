#pragma once
// ---------------------------------------------------------------------------
// MinHeap<T, Less> — a binary heap priority queue written from scratch.
//
// Stored as an array where the children of index i are 2i+1 and 2i+2.
//   push : append at the end, then "sift up" while smaller than the parent.
//   pop  : move the last element to the root, then "sift down" by swapping
//          with the smaller child until the heap property holds.
// Both are O(log n); top() is O(1).
//
// `Less(a, b)` returns true when a should come out BEFORE b.
// Used by Dijkstra (smallest distance first) and the Greedy matcher
// (highest priority first, by supplying a suitable comparator).
// ---------------------------------------------------------------------------
#include <functional>
#include <stdexcept>
#include <utility>
#include <vector>

namespace sap {

template <typename T, typename Less = std::less<T>>
class MinHeap {
public:
    explicit MinHeap(Less less = Less()) : less_(std::move(less)) {}

    bool empty() const { return data_.empty(); }
    std::size_t size() const { return data_.size(); }

    const T& top() const {
        if (data_.empty()) throw std::out_of_range("MinHeap::top on empty heap");
        return data_.front();
    }

    void push(T value) {
        data_.push_back(std::move(value));
        siftUp(data_.size() - 1);
    }

    T pop() {
        if (data_.empty()) throw std::out_of_range("MinHeap::pop on empty heap");
        T out = std::move(data_.front());
        data_.front() = std::move(data_.back());
        data_.pop_back();
        if (!data_.empty()) siftDown(0);
        return out;
    }

private:
    void siftUp(std::size_t i) {
        while (i > 0) {
            std::size_t parent = (i - 1) / 2;
            if (!less_(data_[i], data_[parent])) break;
            std::swap(data_[i], data_[parent]);
            i = parent;
        }
    }

    void siftDown(std::size_t i) {
        const std::size_t n = data_.size();
        while (true) {
            std::size_t best = i, l = 2 * i + 1, r = 2 * i + 2;
            if (l < n && less_(data_[l], data_[best])) best = l;
            if (r < n && less_(data_[r], data_[best])) best = r;
            if (best == i) break;
            std::swap(data_[i], data_[best]);
            i = best;
        }
    }

    std::vector<T> data_;
    Less less_;
};

}  // namespace sap
