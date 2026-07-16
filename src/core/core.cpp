#include "internal.hpp"

#include <limits>

namespace aibc::internal {

namespace {

bool checked_mul(std::size_t left, std::size_t right, std::size_t& out) noexcept {
    if (left != 0 && right > std::numeric_limits<std::size_t>::max() / left) {
        return false;
    }
    out = left * right;
    return true;
}

bool checked_add(std::size_t left, std::size_t right, std::size_t& out) noexcept {
    if (right > std::numeric_limits<std::size_t>::max() - left) {
        return false;
    }
    out = left + right;
    return true;
}

} // namespace

aibc_v1_status validate_image(const aibc_v1_image_view* image) noexcept {
    if (image == nullptr || image->struct_size < AIBC_V1_IMAGE_VIEW_MIN_SIZE) {
        return AIBC_STATUS_INVALID_ARGUMENT;
    }
    if (image->width == 0 || image->height == 0 || image->width > kMaxDimension ||
        image->height > kMaxDimension) {
        return AIBC_STATUS_LIMIT_EXCEEDED;
    }
    if (image->pixel_format != AIBC_PIXEL_FORMAT_GRAY8) {
        return AIBC_STATUS_UNSUPPORTED_FORMAT;
    }
    if (image->orientation_degrees != 0 || image->plane_count != 1 || image->planes == nullptr) {
        return AIBC_STATUS_INVALID_ARGUMENT;
    }

    const auto& plane = image->planes[0];
    if (plane.struct_size < AIBC_V1_IMAGE_PLANE_MIN_SIZE || plane.data == nullptr ||
        plane.row_stride < image->width) {
        return AIBC_STATUS_INVALID_ARGUMENT;
    }
    if (plane.data_size > kMaxImageBytes) {
        return AIBC_STATUS_LIMIT_EXCEEDED;
    }

    std::size_t row_offset = 0;
    std::size_t required = 0;
    if (!checked_mul(static_cast<std::size_t>(image->height - 1), plane.row_stride, row_offset) ||
        !checked_add(row_offset, static_cast<std::size_t>(image->width), required)) {
        return AIBC_STATUS_LIMIT_EXCEEDED;
    }
    if (required > kMaxImageBytes) {
        return AIBC_STATUS_LIMIT_EXCEEDED;
    }
    if (required > plane.data_size) {
        return AIBC_STATUS_INVALID_ARGUMENT;
    }
    return AIBC_STATUS_OK;
}

aibc_v1_status validate_scan_options(const aibc_v1_scan_options* options) noexcept {
    if (options == nullptr) {
        return AIBC_STATUS_OK;
    }
    if (options->struct_size < AIBC_V1_SCAN_OPTIONS_MIN_SIZE || options->flags != 0) {
        return AIBC_STATUS_INVALID_ARGUMENT;
    }
    if (options->max_results > kMaxResults || options->timeout_ms > kMaxTimeoutMs) {
        return AIBC_STATUS_LIMIT_EXCEEDED;
    }
    if (options->timeout_ms != 0) {
        return AIBC_STATUS_INVALID_ARGUMENT;
    }
    return AIBC_STATUS_OK;
}

} // namespace aibc::internal
