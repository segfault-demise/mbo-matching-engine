#pragma once
#include "../../compat/compat.h"
#include <vector>
#include <cassert>

template <typename T, size_t N>
class tiny_fixed_vector {
public:
    using size_type = size_t;

private:
    std::vector<T> m_data;

public:
    tiny_fixed_vector() {
        m_data.reserve(N);
    }

    // basic container ops
    void clear() { m_data.clear(); }

    void push_back(const T& v) {
        if (m_data.size() < N) {
            m_data.push_back(v);
        }
    }

    size_type size() const { return m_data.size(); }

    T& operator[](size_type i) {
        return m_data[i];
    }

    const T& operator[](size_type i) const {
        return m_data[i];
    }

    // ===== REQUIRED BY mbo_v2.cpp =====

    // insert at pos, shift right, drop last if overflow
    void fast_insert(size_type pos, const T& value) {
        assert(pos <= m_data.size());
        m_data.insert(m_data.begin() + pos, value);
        if (m_data.size() > N) {
            m_data.pop_back();
        }
    }

    // erase at pos, keep size <= N
    void fast_erase(size_type pos) {
        assert(pos < m_data.size());
        m_data.erase(m_data.begin() + pos);
        if (m_data.size() < N) {
            m_data.push_back(T{});
        }
    }

    // remove first `count` elements
    void fast_pop_front(size_type count) {
        assert(count <= m_data.size());
        m_data.erase(m_data.begin(), m_data.begin() + count);
        while (m_data.size() < N) {
            m_data.push_back(T{});
        }
    }
};
