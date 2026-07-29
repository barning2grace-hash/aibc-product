#ifndef AIBC_PLUGIN_HOST_HPP
#define AIBC_PLUGIN_HOST_HPP

#include "../core/internal.hpp"

#include <aibc/aibc_plugin.h>

#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace aibc::internal {

class Plugin final {
  public:
    static aibc_v1_status load(const std::filesystem::path& path,
                               std::shared_ptr<Plugin>& out) noexcept;
    ~Plugin();

    Plugin(const Plugin&) = delete;
    Plugin& operator=(const Plugin&) = delete;

    const std::string& id() const noexcept { return id_; }
    const std::string& version() const noexcept { return version_; }
    aibc_v1_thread_model thread_model() const noexcept { return thread_model_; }
    const std::vector<aibc_v1_pixel_format>& pixel_formats() const noexcept {
        return pixel_formats_;
    }
    const std::vector<std::string>& symbologies() const noexcept { return symbologies_; }
    std::uint32_t max_width() const noexcept { return max_width_; }
    std::uint32_t max_height() const noexcept { return max_height_; }
    std::uint32_t max_payload_bytes() const noexcept { return max_payload_bytes_; }
    std::uint32_t flags() const noexcept { return flags_; }
    bool supports(const aibc_v1_image_view& image) const noexcept;

    aibc_v1_status decode(const aibc_v1_image_view* image, const aibc_v1_scan_options* options,
                          ResultData& out) noexcept;

  private:
    Plugin() = default;
    void unload() noexcept;

    void* module_ = nullptr;
    int module_descriptor_ = -1;
    aibc_decoder_plugin_v1 table_{};
    void* instance_ = nullptr;
    std::string id_;
    std::string version_;
    std::string fingerprint_;
    aibc_v1_thread_model thread_model_ = 0;
    std::vector<aibc_v1_pixel_format> pixel_formats_;
    std::vector<std::string> symbologies_;
    std::uint32_t max_width_ = 0;
    std::uint32_t max_height_ = 0;
    std::uint32_t max_payload_bytes_ = 0;
    std::uint32_t flags_ = 0;
    std::mutex instance_mutex_;
    std::shared_ptr<std::mutex> global_mutex_;
};

} // namespace aibc::internal

#endif
