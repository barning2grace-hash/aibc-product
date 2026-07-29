#ifndef AIBC_IMAGE_FOUNDATIONS_HPP
#define AIBC_IMAGE_FOUNDATIONS_HPP

#include <aibc/aibc.h>

#include <cstdint>

namespace aibc::internal {

struct ImageRegion {
    std::uint32_t x = 0;
    std::uint32_t y = 0;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::uint32_t flags = 0;
};

class NormalizedImage final {
  public:
    NormalizedImage() noexcept;

    NormalizedImage(const NormalizedImage&) = delete;
    NormalizedImage& operator=(const NormalizedImage&) = delete;
    NormalizedImage(NormalizedImage&&) = delete;
    NormalizedImage& operator=(NormalizedImage&&) = delete;

    [[nodiscard]] const aibc_v1_image_plane& plane() const noexcept;
    [[nodiscard]] const aibc_v1_image_view& view() const noexcept;

  private:
    friend aibc_v1_status normalize_gray8_image(const aibc_v1_image_view*, const ImageRegion*,
                                                NormalizedImage&) noexcept;

    void reset() noexcept;

    aibc_v1_image_plane plane_{};
    aibc_v1_image_view view_{};
};

aibc_v1_status normalize_gray8_image(const aibc_v1_image_view* image, const ImageRegion* region,
                                     NormalizedImage& out_image) noexcept;

} // namespace aibc::internal

#endif
