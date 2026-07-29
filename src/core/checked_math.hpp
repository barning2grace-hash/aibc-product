#ifndef AIBC_CHECKED_MATH_HPP
#define AIBC_CHECKED_MATH_HPP

#include <cstddef>
#include <limits>

namespace aibc::internal {

inline bool checked_add(std::size_t left, std::size_t right, std::size_t& out) noexcept {
    if (right > std::numeric_limits<std::size_t>::max() - left) {
        return false;
    }
    out = left + right;
    return true;
}

inline bool checked_mul(std::size_t left, std::size_t right, std::size_t& out) noexcept {
    if (left != 0 && right > std::numeric_limits<std::size_t>::max() / left) {
        return false;
    }
    out = left * right;
    return true;
}

inline bool checked_align_up(std::size_t value, std::size_t alignment, std::size_t& out) noexcept {
    if (alignment == 0 || (alignment & (alignment - 1)) != 0) {
        return false;
    }

    std::size_t with_padding = 0;
    if (!checked_add(value, alignment - 1, with_padding)) {
        return false;
    }
    out = with_padding & ~(alignment - 1);
    return true;
}

} // namespace aibc::internal

#endif
