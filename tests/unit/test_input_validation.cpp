#include <aibc/aibc.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <limits>
#include <string>
#include <thread>

namespace {

bool expect(aibc_v1_status actual, aibc_v1_status expected) {
    return actual == expected;
}

std::string last_error() {
    std::size_t required = 0;
    const auto status = aibc_v1_get_last_error(nullptr, 0, &required);
    if ((status != AIBC_STATUS_OK && status != AIBC_STATUS_BUFFER_TOO_SMALL) || required == 0 ||
        required > 512) {
        return {};
    }
    std::array<char, 512> buffer{};
    if (aibc_v1_get_last_error(buffer.data(), buffer.size(), &required) != AIBC_STATUS_OK) {
        return {};
    }
    return buffer.data();
}

} // namespace

int main() {
    aibc_v1_runtime_release(nullptr);
    aibc_v1_scanner_release(nullptr);
    aibc_v1_result_set_release(nullptr);
    aibc_v1_cancel_token_release(nullptr);

    struct ExtendedVersion {
        aibc_v1_version base;
        std::uint64_t canary = UINT64_C(0x1122334455667788);
    } version{};
    version.base.struct_size = sizeof(version);
    if (!expect(aibc_v1_get_version(&version.base), AIBC_STATUS_OK) ||
        version.base.struct_size != sizeof(aibc_v1_version) ||
        version.canary != UINT64_C(0x1122334455667788)) {
        return 1;
    }

    aibc_v1_runtime* invalid_runtime = reinterpret_cast<aibc_v1_runtime*>(1);
    aibc_v1_runtime_options runtime_options{};
    runtime_options.struct_size = 0;
    if (!expect(aibc_v1_runtime_create(&runtime_options, &invalid_runtime),
                AIBC_STATUS_INVALID_ARGUMENT) ||
        invalid_runtime != nullptr) {
        return 2;
    }
    runtime_options.struct_size = sizeof(runtime_options);
    runtime_options.flags = 1;
    if (!expect(aibc_v1_runtime_create(&runtime_options, &invalid_runtime),
                AIBC_STATUS_INVALID_ARGUMENT)) {
        return 2;
    }
    runtime_options.flags = 0;
    runtime_options.plugin_path_count = 17;
    if (!expect(aibc_v1_runtime_create(&runtime_options, &invalid_runtime),
                AIBC_STATUS_INVALID_ARGUMENT)) {
        return 3;
    }
    runtime_options.plugin_path_count = 1;
    if (!expect(aibc_v1_runtime_create(&runtime_options, &invalid_runtime),
                AIBC_STATUS_INVALID_ARGUMENT)) {
        return 4;
    }
    const std::string relative_plugin = "relative-plugin";
    const aibc_v1_string_view relative_plugin_view{relative_plugin.data(), relative_plugin.size()};
    runtime_options.plugin_paths = &relative_plugin_view;
    if (!expect(aibc_v1_runtime_create(&runtime_options, &invalid_runtime),
                AIBC_STATUS_INVALID_ARGUMENT) ||
        invalid_runtime != nullptr) {
        return 5;
    }
    const std::string nul_plugin{"absolute\0truncated", 18};
    const aibc_v1_string_view nul_plugin_view{nul_plugin.data(), nul_plugin.size()};
    runtime_options.plugin_paths = &nul_plugin_view;
    if (!expect(aibc_v1_runtime_create(&runtime_options, &invalid_runtime),
                AIBC_STATUS_INVALID_ARGUMENT) ||
        invalid_runtime != nullptr) {
        return 6;
    }
    struct ExtendedRuntimeOptions {
        aibc_v1_runtime_options base;
        std::uint64_t future = 0;
    } extended_options{};
    extended_options.base.struct_size = sizeof(extended_options);
    aibc_v1_runtime* extended_runtime = nullptr;
    if (!expect(aibc_v1_runtime_create(&extended_options.base, &extended_runtime),
                AIBC_STATUS_OK) ||
        extended_runtime == nullptr) {
        return 5;
    }
    aibc_v1_runtime_release(extended_runtime);

    aibc_v1_runtime* runtime = nullptr;
    if (!expect(aibc_v1_runtime_create(nullptr, &runtime), AIBC_STATUS_OK)) {
        return 6;
    }
    aibc_v1_scanner* scanner = nullptr;
    if (!expect(aibc_v1_scanner_create(runtime, &scanner), AIBC_STATUS_OK)) {
        return 7;
    }
    aibc_v1_runtime_release(runtime);

    std::array<std::uint8_t, 4> pixels{};
    aibc_v1_image_plane plane{sizeof(plane), pixels.data(), pixels.size(), 2};
    aibc_v1_image_view image{sizeof(image), 2, 2, AIBC_PIXEL_FORMAT_GRAY8, 0, &plane, 1};
    aibc_v1_result_set* results = nullptr;
    if (!expect(aibc_v1_scanner_decode(scanner, &image, nullptr, nullptr, &results),
                AIBC_STATUS_NO_SYMBOL) ||
        results == nullptr) {
        return 8;
    }
    aibc_v1_result_set_release(results);

    image.width = 0;
    results = reinterpret_cast<aibc_v1_result_set*>(1);
    if (!expect(aibc_v1_scanner_decode(scanner, &image, nullptr, nullptr, &results),
                AIBC_STATUS_LIMIT_EXCEEDED) ||
        results != nullptr) {
        return 9;
    }
    image.width = 16385;
    if (!expect(aibc_v1_scanner_decode(scanner, &image, nullptr, nullptr, &results),
                AIBC_STATUS_LIMIT_EXCEEDED)) {
        return 10;
    }
    image.width = 2;
    plane.row_stride = 1;
    if (!expect(aibc_v1_scanner_decode(scanner, &image, nullptr, nullptr, &results),
                AIBC_STATUS_INVALID_ARGUMENT)) {
        return 11;
    }
    plane.row_stride = 2;
    plane.data_size = 3;
    if (!expect(aibc_v1_scanner_decode(scanner, &image, nullptr, nullptr, &results),
                AIBC_STATUS_INVALID_ARGUMENT)) {
        return 12;
    }
    plane.data_size = 64u * 1024u * 1024u + 1u;
    if (!expect(aibc_v1_scanner_decode(scanner, &image, nullptr, nullptr, &results),
                AIBC_STATUS_LIMIT_EXCEEDED)) {
        return 13;
    }
    plane.data_size = 4;
    plane.row_stride = std::numeric_limits<std::size_t>::max();
    if (!expect(aibc_v1_scanner_decode(scanner, &image, nullptr, nullptr, &results),
                AIBC_STATUS_LIMIT_EXCEEDED)) {
        return 14;
    }
    plane.row_stride = 2;
    plane.struct_size = 0;
    if (!expect(aibc_v1_scanner_decode(scanner, &image, nullptr, nullptr, &results),
                AIBC_STATUS_INVALID_ARGUMENT)) {
        return 15;
    }
    plane.struct_size = sizeof(plane);
    image.pixel_format = 99;
    if (!expect(aibc_v1_scanner_decode(scanner, &image, nullptr, nullptr, &results),
                AIBC_STATUS_UNSUPPORTED_FORMAT)) {
        return 16;
    }
    image.pixel_format = AIBC_PIXEL_FORMAT_GRAY8;
    image.orientation_degrees = 90;
    if (!expect(aibc_v1_scanner_decode(scanner, &image, nullptr, nullptr, &results),
                AIBC_STATUS_INVALID_ARGUMENT)) {
        return 17;
    }
    image.orientation_degrees = 0;
    image.struct_size = 0;
    if (!expect(aibc_v1_scanner_decode(scanner, &image, nullptr, nullptr, &results),
                AIBC_STATUS_INVALID_ARGUMENT)) {
        return 18;
    }
    image.struct_size = sizeof(image);

    aibc_v1_scan_options scan_options{sizeof(scan_options), 1, 1, 0};
    if (!expect(aibc_v1_scanner_decode(scanner, &image, &scan_options, nullptr, &results),
                AIBC_STATUS_INVALID_ARGUMENT)) {
        return 19;
    }
    scan_options.flags = 0;
    scan_options.max_results = 257;
    if (!expect(aibc_v1_scanner_decode(scanner, &image, &scan_options, nullptr, &results),
                AIBC_STATUS_LIMIT_EXCEEDED)) {
        return 20;
    }
    scan_options.max_results = 1;
    scan_options.timeout_ms = 1;
    if (!expect(aibc_v1_scanner_decode(scanner, &image, &scan_options, nullptr, &results),
                AIBC_STATUS_INVALID_ARGUMENT)) {
        return 21;
    }
    scan_options.timeout_ms = 120001;
    if (!expect(aibc_v1_scanner_decode(scanner, &image, &scan_options, nullptr, &results),
                AIBC_STATUS_LIMIT_EXCEEDED)) {
        return 22;
    }

    aibc_v1_cancel_token* token = nullptr;
    if (!expect(aibc_v1_cancel_token_create(&token), AIBC_STATUS_OK) ||
        !expect(aibc_v1_cancel_token_request(token), AIBC_STATUS_OK) ||
        !expect(aibc_v1_scanner_decode(scanner, &image, nullptr, token, &results),
                AIBC_STATUS_CANCELLED) ||
        results != nullptr || !expect(aibc_v1_cancel_token_reset(token), AIBC_STATUS_OK)) {
        return 23;
    }
    aibc_v1_cancel_token_release(token);

    if (aibc_v1_runtime_create(nullptr, nullptr) != AIBC_STATUS_INVALID_ARGUMENT ||
        last_error() != "missing runtime output") {
        return 24;
    }
    std::atomic_bool thread_local_ok{false};
    std::thread error_thread([&]() {
        if (last_error().empty() &&
            aibc_v1_cancel_token_request(nullptr) == AIBC_STATUS_INVALID_ARGUMENT &&
            last_error() == "invalid cancellation token") {
            thread_local_ok.store(true, std::memory_order_release);
        }
    });
    error_thread.join();
    if (!thread_local_ok.load(std::memory_order_acquire) ||
        last_error() != "missing runtime output") {
        return 25;
    }

    aibc_v1_scanner_release(scanner);
    return 0;
}
