#ifndef AIBC_COMMON_FIXTURE_HPP
#define AIBC_COMMON_FIXTURE_HPP

#include <aibc/aibc.h>

#include <filesystem>
#include <string>
#include <vector>

namespace aibc::app {

struct FixtureImage {
    std::vector<std::uint8_t> pixels;
    aibc_v1_image_plane plane{};
    aibc_v1_image_view view{};

    void refresh(std::uint32_t width, std::uint32_t height, std::size_t stride) noexcept;
};

aibc_v1_status parse_gray8_fixture_bytes(const std::uint8_t* data, std::size_t size,
                                         FixtureImage& output, std::string& error_code) noexcept;

aibc_v1_status load_gray8_fixture(const std::filesystem::path& input,
                                  const std::vector<std::filesystem::path>& allowed_roots,
                                  FixtureImage& output, std::string& error_code) noexcept;

} // namespace aibc::app

#endif
