// The vector<T*> helpers MED instantiated once per element type
// (vector_takeAt_*, vector_removeValue_*, vector_insertAt_*,
// PtrVector::getOrNull, PtrVector::addUnique), for the
// std::vector<std::unique_ptr<T>> / std::vector<T*> members that replace
// MED's owned pointer vectors. Out-of-range indexes do what MED did:
// nothing / null.
#pragma once

#include <algorithm>
#include <cstddef>
#include <memory>
#include <vector>

namespace med {

// 0x43B730 / 0x43B7D0 / 0x43B870 / 0x477930 / 0x4779D0: remove element i
// and hand it over; null (and no change) when i >= size().
template <class T>
std::unique_ptr<T> takeAt(std::vector<std::unique_ptr<T>>& v, size_t i)
{
    if (i >= v.size())
        return nullptr;
    std::unique_ptr<T> p = std::move(v[i]);
    v.erase(v.begin() + std::ptrdiff_t(i));
    return p;
}

// 0x455990: element i, or null when out of range.
template <class T>
T* getOrNull(const std::vector<std::unique_ptr<T>>& v, size_t i)
{
    return i < v.size() ? v[i].get() : nullptr;
}
template <class T>
T* getOrNull(const std::vector<T*>& v, size_t i)
{
    return i < v.size() ? v[i] : nullptr;
}

// 0x43E8D0 / 0x43E970 / 0x43EA10 / 0x43EAB0 / 0x43EB50 / 0x43EBC0:
// insert at index (MED: insert(begin() + index, p); index == size()
// appends). The caller checks index <= size() as MED's callers did.
template <class T>
void insertAt(std::vector<std::unique_ptr<T>>& v, size_t i, std::unique_ptr<T> p)
{
    v.insert(v.begin() + std::ptrdiff_t(i), std::move(p));
}

// 0x43D9C0 / 0x43DAE0 / 0x43DD20: remove the element(s) that are p
// (not deleted: MED's callers had taken ownership before). MED's index
// loop did not step back after an erase, so of two adjacent equal entries
// the second survived; the vectors this is used on hold each pointer once.
template <class T>
void removeValue(std::vector<T*>& v, const T* p)
{
    v.erase(std::remove(v.begin(), v.end(), p), v.end());
}

// 0x460B40: push_back unless already present.
template <class T>
void addUnique(std::vector<T*>& v, T* p)
{
    if (std::find(v.begin(), v.end(), p) == v.end())
        v.push_back(p);
}

} // namespace med
