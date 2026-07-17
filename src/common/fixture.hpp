#ifndef AIBC_COMMON_FIXTURE_HPP
#define AIBC_COMMON_FIXTURE_HPP

#include <aibc/aibc.h>

#include <cstdint>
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

class AuthorizedRoot final {
  public:
    AuthorizedRoot() noexcept = default;
    ~AuthorizedRoot();
    AuthorizedRoot(const AuthorizedRoot&) = delete;
    AuthorizedRoot& operator=(const AuthorizedRoot&) = delete;
    AuthorizedRoot(AuthorizedRoot&& other) noexcept;
    AuthorizedRoot& operator=(AuthorizedRoot&& other) noexcept;

    const std::filesystem::path& path() const noexcept { return path_; }
    std::intptr_t native_handle() const noexcept { return native_handle_; }

  private:
    friend bool freeze_authorized_root(const std::filesystem::path&, AuthorizedRoot&) noexcept;

    std::filesystem::path path_;
    std::intptr_t native_handle_ = -1;
};

bool freeze_authorized_root(const std::filesystem::path& input, AuthorizedRoot& output) noexcept;

aibc_v1_status parse_gray8_fixture_bytes(const std::uint8_t* data, std::size_t size,
                                         FixtureImage& output, std::string& error_code) noexcept;

aibc_v1_status load_gray8_fixture(const std::filesystem::path& input,
                                  const std::vector<AuthorizedRoot>& allowed_roots,
                                  FixtureImage& output, std::string& error_code) noexcept;

} // namespace aibc::app

#endif
