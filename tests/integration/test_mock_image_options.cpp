#include <aibc/aibc.h>

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>

int main(int argc, char** argv) {
    if (argc != 2 || !std::filesystem::path(argv[1]).is_absolute()) {
        return 1;
    }
    const std::string plugin_path = argv[1];
    const aibc_v1_string_view path{plugin_path.data(), plugin_path.size()};
    const aibc_v1_runtime_options runtime_options{sizeof(runtime_options), 0, &path, 1};
    aibc_v1_runtime* runtime = nullptr;
    if (aibc_v1_runtime_create(&runtime_options, &runtime) != AIBC_STATUS_OK ||
        runtime == nullptr) {
        return 2;
    }
    aibc_v1_capability capability{};
    capability.struct_size = sizeof(capability);
    if (aibc_v1_runtime_get_capability(runtime, 0, &capability) != AIBC_STATUS_OK ||
        capability.flags != AIBC_CAPABILITY_FLAG_ORIENTATION_METADATA) {
        aibc_v1_runtime_release(runtime);
        return 3;
    }
    aibc_v1_scanner* scanner = nullptr;
    if (aibc_v1_scanner_create(runtime, &scanner) != AIBC_STATUS_OK || scanner == nullptr) {
        aibc_v1_runtime_release(runtime);
        return 4;
    }
    aibc_v1_runtime_release(runtime);

    const std::array<std::uint8_t, 6> pixels{};
    const aibc_v1_image_plane plane{sizeof(plane), pixels.data(), pixels.size(), 3};
    aibc_v1_image_view image{sizeof(image),      3,      2, AIBC_PIXEL_FORMAT_GRAY8,
                             AIBC_ORIENTATION_0, &plane, 1};
    aibc_v1_scan_options options{};
    options.struct_size = sizeof(options);
    options.region = {sizeof(options.region), 1, 0, 2, 2, 0};
    constexpr std::array<std::uint32_t, 4> orientations = {
        AIBC_ORIENTATION_0, AIBC_ORIENTATION_90, AIBC_ORIENTATION_180, AIBC_ORIENTATION_270};
    for (const auto orientation : orientations) {
        image.orientation_degrees = orientation;
        aibc_v1_result_set* results = nullptr;
        if (aibc_v1_scanner_decode(scanner, &image, &options, nullptr, &results) !=
                AIBC_STATUS_NO_SYMBOL ||
            results == nullptr) {
            aibc_v1_result_set_release(results);
            aibc_v1_scanner_release(scanner);
            return 5;
        }
        std::size_t count = 1;
        const bool empty = aibc_v1_result_set_size(results, &count) == AIBC_STATUS_OK && count == 0;
        aibc_v1_result_set_release(results);
        if (!empty) {
            aibc_v1_scanner_release(scanner);
            return 6;
        }
    }
    aibc_v1_scanner_release(scanner);
    return 0;
}
