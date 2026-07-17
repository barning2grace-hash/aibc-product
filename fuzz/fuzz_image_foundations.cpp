#include "core/checked_math.hpp"
#include "core/image_foundations.hpp"

#include <aibc/aibc.h>

#include <cstddef>
#include <cstdint>

namespace {

std::uint32_t take_u32(const std::uint8_t* data, std::size_t size, std::size_t& cursor) noexcept {
    std::uint32_t value = 0;
    for (std::size_t byte = 0; byte < sizeof(value) && cursor < size; ++byte, ++cursor) {
        value |= static_cast<std::uint32_t>(data[cursor]) << (byte * 8u);
    }
    return value;
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    std::size_t cursor = 0;
    const auto width_seed = take_u32(data, size, cursor);
    const auto height_seed = take_u32(data, size, cursor);
    const auto stride_seed = take_u32(data, size, cursor);
    const auto orientation = take_u32(data, size, cursor);
    aibc::internal::ImageRegion region{take_u32(data, size, cursor), take_u32(data, size, cursor),
                                       take_u32(data, size, cursor), take_u32(data, size, cursor),
                                       take_u32(data, size, cursor)};
    const auto layout_seed = take_u32(data, size, cursor);

    const bool bounded_image = (width_seed & 1u) != 0;
    const auto width = bounded_image ? 1u + width_seed % 8u : width_seed;
    const auto height = bounded_image ? 1u : height_seed;

    const std::uint8_t fallback = 0;
    const auto* pixels = cursor < size ? data + cursor : &fallback;
    const auto pixel_size = cursor < size ? size - cursor : std::size_t{1};
    const auto row_stride =
        bounded_image ? static_cast<std::size_t>(width) : static_cast<std::size_t>(stride_seed);
    aibc_v1_image_plane plane{sizeof(plane), pixels, pixel_size, row_stride};
    aibc_v1_image_view image{sizeof(image), width,  height, AIBC_PIXEL_FORMAT_GRAY8,
                             orientation,   &plane, 1};
    if ((layout_seed & 0x80000000u) != 0) {
        plane.data = (layout_seed & 1u) != 0 ? nullptr : pixels;
        plane.struct_size = (layout_seed & 2u) != 0 ? 0u : sizeof(plane);
        image.planes = (layout_seed & 4u) != 0 ? nullptr : &plane;
        image.plane_count = (layout_seed >> 3u) % 3u;
    }
    aibc::internal::NormalizedImage normalized;
    (void)aibc::internal::normalize_gray8_image(&image, &region, normalized);

    std::size_t arithmetic_result = 0;
    (void)aibc::internal::checked_add(static_cast<std::size_t>(width),
                                      static_cast<std::size_t>(height), arithmetic_result);
    (void)aibc::internal::checked_mul(static_cast<std::size_t>(width), row_stride,
                                      arithmetic_result);
    return 0;
}
