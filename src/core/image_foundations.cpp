#include "image_foundations.hpp"

#include "checked_math.hpp"
#include "internal.hpp"

#include <cstddef>
#include <cstdint>
#include <limits>

namespace aibc::internal {

namespace {

bool is_valid_orientation(std::uint32_t orientation_degrees) noexcept {
    return orientation_degrees == 0 || orientation_degrees == 90 || orientation_degrees == 180 ||
           orientation_degrees == 270;
}

aibc_v1_status checked_image_span(std::uint32_t width, std::uint32_t height, std::size_t row_stride,
                                  std::size_t& out_span) noexcept {
    std::size_t row_offset = 0;
    if (!checked_mul(static_cast<std::size_t>(height - 1), row_stride, row_offset) ||
        !checked_add(row_offset, static_cast<std::size_t>(width), out_span) ||
        out_span > kMaxImageBytes) {
        return AIBC_STATUS_LIMIT_EXCEEDED;
    }
    return AIBC_STATUS_OK;
}

} // namespace

NormalizedImage::NormalizedImage() noexcept {
    reset();
}

const aibc_v1_image_plane& NormalizedImage::plane() const noexcept {
    return plane_;
}

const aibc_v1_image_view& NormalizedImage::view() const noexcept {
    return view_;
}

void NormalizedImage::reset() noexcept {
    plane_ = {};
    view_ = {};
    view_.planes = &plane_;
}

aibc_v1_status normalize_gray8_image(const aibc_v1_image_view* image, const ImageRegion* region,
                                     NormalizedImage& out_image) noexcept {
    out_image.reset();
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
    if (!is_valid_orientation(image->orientation_degrees) || image->plane_count != 1 ||
        image->planes == nullptr) {
        return AIBC_STATUS_INVALID_ARGUMENT;
    }

    const auto& source_plane = image->planes[0];
    if (source_plane.struct_size < AIBC_V1_IMAGE_PLANE_MIN_SIZE || source_plane.data == nullptr ||
        source_plane.row_stride < image->width) {
        return AIBC_STATUS_INVALID_ARGUMENT;
    }
    if (source_plane.data_size > kMaxImageBytes) {
        return AIBC_STATUS_LIMIT_EXCEEDED;
    }

    std::size_t source_span = 0;
    const auto source_status =
        checked_image_span(image->width, image->height, source_plane.row_stride, source_span);
    if (source_status != AIBC_STATUS_OK) {
        return source_status;
    }
    if (source_span > source_plane.data_size) {
        return AIBC_STATUS_INVALID_ARGUMENT;
    }

    std::uint32_t x = 0;
    std::uint32_t y = 0;
    std::uint32_t width = image->width;
    std::uint32_t height = image->height;
    if (region != nullptr) {
        if (region->width == 0 || region->height == 0 || region->flags != 0) {
            return AIBC_STATUS_INVALID_ARGUMENT;
        }
        if (region->width > std::numeric_limits<std::uint32_t>::max() - region->x ||
            region->height > std::numeric_limits<std::uint32_t>::max() - region->y) {
            return AIBC_STATUS_LIMIT_EXCEEDED;
        }

        const auto x_end = static_cast<std::uint32_t>(region->x + region->width);
        const auto y_end = static_cast<std::uint32_t>(region->y + region->height);
        if (region->x >= image->width || region->y >= image->height || x_end > image->width ||
            y_end > image->height) {
            return AIBC_STATUS_INVALID_ARGUMENT;
        }
        x = region->x;
        y = region->y;
        width = region->width;
        height = region->height;
    }

    std::size_t row_offset = 0;
    std::size_t offset = 0;
    if (!checked_mul(static_cast<std::size_t>(y), source_plane.row_stride, row_offset) ||
        !checked_add(row_offset, static_cast<std::size_t>(x), offset)) {
        return AIBC_STATUS_LIMIT_EXCEEDED;
    }

    std::size_t normalized_span = 0;
    const auto normalized_status =
        checked_image_span(width, height, source_plane.row_stride, normalized_span);
    if (normalized_status != AIBC_STATUS_OK) {
        return normalized_status;
    }
    if (offset > source_plane.data_size || normalized_span > source_plane.data_size - offset) {
        return AIBC_STATUS_INVALID_ARGUMENT;
    }

    out_image.plane_.struct_size = sizeof(out_image.plane_);
    out_image.plane_.data = source_plane.data + offset;
    out_image.plane_.data_size = normalized_span;
    out_image.plane_.row_stride = source_plane.row_stride;
    out_image.view_.struct_size = sizeof(out_image.view_);
    out_image.view_.width = width;
    out_image.view_.height = height;
    out_image.view_.pixel_format = image->pixel_format;
    out_image.view_.orientation_degrees = image->orientation_degrees;
    out_image.view_.planes = &out_image.plane_;
    out_image.view_.plane_count = 1;
    return AIBC_STATUS_OK;
}

} // namespace aibc::internal
