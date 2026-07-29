#include <aibc/aibc.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <iterator>
#include <string>
#include <thread>
#include <vector>

namespace {

struct ScannerOwner {
    aibc_v1_scanner* value = nullptr;
    ScannerOwner() = default;
    ~ScannerOwner() { aibc_v1_scanner_release(value); }
    ScannerOwner(const ScannerOwner&) = delete;
    ScannerOwner& operator=(const ScannerOwner&) = delete;
    ScannerOwner(ScannerOwner&& other) noexcept : value(other.value) { other.value = nullptr; }
    ScannerOwner& operator=(ScannerOwner&& other) noexcept {
        if (this != &other) {
            aibc_v1_scanner_release(value);
            value = other.value;
            other.value = nullptr;
        }
        return *this;
    }
};

bool create_scanners(const std::string& plugin_path, std::size_t count,
                     std::vector<ScannerOwner>& scanners) {
    const aibc_v1_string_view path{plugin_path.data(), plugin_path.size()};
    const aibc_v1_runtime_options options{sizeof(options), 0, &path, 1};
    aibc_v1_runtime* runtime = nullptr;
    if (aibc_v1_runtime_create(&options, &runtime) != AIBC_STATUS_OK) {
        return false;
    }
    scanners.resize(count);
    for (auto& scanner : scanners) {
        if (aibc_v1_scanner_create(runtime, &scanner.value) != AIBC_STATUS_OK) {
            aibc_v1_runtime_release(runtime);
            return false;
        }
    }
    aibc_v1_runtime_release(runtime);
    return true;
}

bool plugin_is_rejected(const std::string& plugin_path, aibc_v1_status expected) {
    const aibc_v1_string_view path{plugin_path.data(), plugin_path.size()};
    const aibc_v1_runtime_options options{sizeof(options), 0, &path, 1};
    aibc_v1_runtime* runtime = reinterpret_cast<aibc_v1_runtime*>(1);
    const auto status = aibc_v1_runtime_create(&options, &runtime);
    if (runtime != nullptr) {
        if (status == AIBC_STATUS_OK) {
            aibc_v1_runtime_release(runtime);
        }
        return false;
    }
    return status == expected && runtime == nullptr;
}

bool run_concurrently(std::vector<ScannerOwner>& scanners) {
    std::array<std::uint8_t, 1> pixels{};
    const aibc_v1_image_plane plane{sizeof(plane), pixels.data(), pixels.size(), 1};
    const aibc_v1_image_view image{sizeof(image), 1, 1, AIBC_PIXEL_FORMAT_GRAY8, 0, &plane, 1};
    aibc_v1_scan_options options{};
    options.struct_size = sizeof(options);
    options.trace_level = AIBC_TRACE_BASIC;
    std::vector<aibc_v1_status> statuses(scanners.size(), AIBC_STATUS_INTERNAL_ERROR);
    std::vector<std::thread> threads;
    for (std::size_t index = 0; index < scanners.size(); ++index) {
        threads.emplace_back([&, index]() {
            aibc_v1_result_set* results = nullptr;
            statuses[index] =
                aibc_v1_scanner_decode(scanners[index].value, &image, &options, nullptr, &results);
            std::size_t trace_count = 0;
            aibc_v1_trace_event_view final_event{};
            final_event.struct_size = sizeof(final_event);
            if (statuses[index] != AIBC_STATUS_NO_SYMBOL || results == nullptr ||
                aibc_v1_result_set_get_trace_count(results, &trace_count) != AIBC_STATUS_OK ||
                trace_count != 5 ||
                aibc_v1_result_set_get_trace_event(results, 4, &final_event) != AIBC_STATUS_OK ||
                final_event.stage != AIBC_TRACE_STAGE_FINAL_STATUS ||
                final_event.status != AIBC_STATUS_NO_SYMBOL) {
                statuses[index] = AIBC_STATUS_INTERNAL_ERROR;
            }
            aibc_v1_result_set_release(results);
        });
    }
    for (auto& thread : threads) {
        thread.join();
    }
    for (std::size_t index = 0; index < statuses.size(); ++index) {
        const auto status = statuses[index];
        if (status != AIBC_STATUS_NO_SYMBOL) {
            std::cerr << "concurrent decode failure: scanner=" << index << " status=" << status
                      << '\n';
            return false;
        }
    }
    return true;
}

bool load_while_decoding(const std::string& plugin_path, std::vector<ScannerOwner>& scanners) {
    std::atomic_bool loads_ok{true};
    std::atomic<aibc_v1_status> load_failure{AIBC_STATUS_OK};
    std::thread loader([&]() {
        const aibc_v1_string_view path{plugin_path.data(), plugin_path.size()};
        const aibc_v1_runtime_options options{sizeof(options), 0, &path, 1};
        for (int iteration = 0; iteration < 12; ++iteration) {
            aibc_v1_runtime* runtime = nullptr;
            const auto status = aibc_v1_runtime_create(&options, &runtime);
            if (status != AIBC_STATUS_OK) {
                load_failure.store(status, std::memory_order_release);
                loads_ok.store(false, std::memory_order_release);
                return;
            }
            aibc_v1_runtime_release(runtime);
        }
    });
    const bool decodes_ok = run_concurrently(scanners);
    loader.join();
    if (!decodes_ok || !loads_ok.load(std::memory_order_acquire)) {
        std::cerr << "global serialization failure: decodes_ok=" << decodes_ok
                  << " load_status=" << load_failure.load(std::memory_order_acquire) << '\n';
    }
    return decodes_ok && loads_ok.load(std::memory_order_acquire);
}

bool malformed_results_are_rejected(const std::string& plugin_path) {
    std::vector<ScannerOwner> scanners;
    if (!create_scanners(plugin_path, 1, scanners)) {
        return false;
    }
    constexpr std::array<std::uint8_t, 11> modes = {1, 2, 3, 4, 5, 7, 8, 9, 11, 13, 15};
    for (const std::uint8_t mode : modes) {
        const aibc_v1_image_plane plane{sizeof(plane), &mode, 1, 1};
        const aibc_v1_image_view image{sizeof(image), 1, 1, AIBC_PIXEL_FORMAT_GRAY8, 0, &plane, 1};
        aibc_v1_result_set* results = reinterpret_cast<aibc_v1_result_set*>(1);
        if (aibc_v1_scanner_decode(scanners[0].value, &image, nullptr, nullptr, &results) !=
                AIBC_STATUS_MALFORMED_PLUGIN_RESULT ||
            results != nullptr) {
            return false;
        }
    }
    return true;
}

bool result_limits_accept_exact_boundaries(const std::string& plugin_path) {
    std::vector<ScannerOwner> scanners;
    if (!create_scanners(plugin_path, 1, scanners)) {
        return false;
    }
    struct Expected {
        std::uint8_t mode;
        aibc_v1_status status;
        std::size_t symbols;
        std::size_t diagnostics;
    };
    constexpr std::array<Expected, 3> cases = {{{10, AIBC_STATUS_OK, 64, 0},
                                                {12, AIBC_STATUS_NO_SYMBOL, 0, 64},
                                                {14, AIBC_STATUS_OK, 256, 0}}};
    for (const auto& expected : cases) {
        const aibc_v1_image_plane plane{sizeof(plane), &expected.mode, 1, 1};
        const aibc_v1_image_view image{sizeof(image), 1, 1, AIBC_PIXEL_FORMAT_GRAY8, 0, &plane, 1};
        aibc_v1_result_set* results = nullptr;
        if (aibc_v1_scanner_decode(scanners[0].value, &image, nullptr, nullptr, &results) !=
                expected.status ||
            results == nullptr) {
            aibc_v1_result_set_release(results);
            return false;
        }
        std::size_t symbols = 0;
        std::size_t diagnostics = 0;
        const bool matches =
            aibc_v1_result_set_size(results, &symbols) == AIBC_STATUS_OK &&
            aibc_v1_result_set_get_diagnostic_count(results, &diagnostics) == AIBC_STATUS_OK &&
            symbols == expected.symbols && diagnostics == expected.diagnostics;
        aibc_v1_result_set_release(results);
        if (!matches) {
            return false;
        }
    }
    return true;
}

bool owned_results_and_global_limit(const std::string& plugin_path) {
    const aibc_v1_string_view paths[] = {{plugin_path.data(), plugin_path.size()},
                                         {plugin_path.data(), plugin_path.size()}};
    const aibc_v1_runtime_options runtime_options{sizeof(runtime_options), 0, paths, 2};
    aibc_v1_runtime* runtime = nullptr;
    if (aibc_v1_runtime_create(&runtime_options, &runtime) != AIBC_STATUS_OK) {
        return false;
    }
    aibc_v1_scanner* scanner = nullptr;
    if (aibc_v1_scanner_create(runtime, &scanner) != AIBC_STATUS_OK) {
        aibc_v1_runtime_release(runtime);
        return false;
    }
    aibc_v1_runtime_release(runtime);
    const std::array<std::uint8_t, 4> pixels = {0, 6, 0, 0};
    const aibc_v1_image_plane plane{sizeof(plane), pixels.data(), pixels.size(), 2};
    const aibc_v1_image_view image{sizeof(image),      2,      2, AIBC_PIXEL_FORMAT_GRAY8,
                                   AIBC_ORIENTATION_0, &plane, 1};
    aibc_v1_scan_options options{};
    options.struct_size = sizeof(options);
    options.max_results = 1;
    options.region = {sizeof(options.region), 1, 0, 1, 1, 0};
    aibc_v1_result_set* results = nullptr;
    const auto status = aibc_v1_scanner_decode(scanner, &image, &options, nullptr, &results);
    aibc_v1_scanner_release(scanner);
    if (status != AIBC_STATUS_OK || results == nullptr) {
        aibc_v1_result_set_release(results);
        return false;
    }
    std::size_t count = 0;
    std::size_t diagnostic_count = 0;
    aibc_v1_result_view first{};
    first.struct_size = sizeof(first);
    if (aibc_v1_result_set_size(results, &count) != AIBC_STATUS_OK || count != 1 ||
        aibc_v1_result_set_get_diagnostic_count(results, &diagnostic_count) != AIBC_STATUS_OK ||
        diagnostic_count != 2 || aibc_v1_result_set_get(results, 0, &first) != AIBC_STATUS_OK ||
        first.raw_bytes.size != 1 || first.raw_bytes.data[0] != 0x2a || first.text.size != 5) {
        aibc_v1_result_set_release(results);
        return false;
    }
    aibc_v1_result_view second{};
    second.struct_size = sizeof(second);
    const bool stable = aibc_v1_result_set_get(results, 0, &second) == AIBC_STATUS_OK &&
                        first.raw_bytes.data == second.raw_bytes.data &&
                        first.text.data == second.text.data;
    aibc_v1_result_set_release(results);
    return stable;
}

} // namespace

int main(int argc, char** argv) {
    if (argc != 9) {
        return 1;
    }
    for (int index = 1; index < argc; ++index) {
        if (!std::filesystem::path(argv[index]).is_absolute()) {
            return 2;
        }
    }
    if (!malformed_results_are_rejected(argv[1])) {
        return 3;
    }
    if (!plugin_is_rejected(argv[4], AIBC_STATUS_UNSUPPORTED_ABI) ||
        !plugin_is_rejected(argv[5], AIBC_STATUS_UNSUPPORTED_ABI) ||
        !plugin_is_rejected(argv[6], AIBC_STATUS_PLUGIN_ERROR) ||
        !plugin_is_rejected(argv[7], AIBC_STATUS_PLUGIN_ERROR) ||
        !plugin_is_rejected(argv[8], AIBC_STATUS_PLUGIN_ERROR)) {
        return 4;
    }
    if (!owned_results_and_global_limit(argv[1]) ||
        !result_limits_accept_exact_boundaries(argv[1])) {
        return 5;
    }
    std::vector<ScannerOwner> reentrant_scanners;
    if (!create_scanners(argv[1], 8, reentrant_scanners) || !run_concurrently(reentrant_scanners)) {
        return 6;
    }
    std::vector<ScannerOwner> instance_scanners;
    if (!create_scanners(argv[2], 8, instance_scanners) || !run_concurrently(instance_scanners)) {
        return 7;
    }
    std::vector<ScannerOwner> global_scanners_a;
    std::vector<ScannerOwner> global_scanners_b;
    if (!create_scanners(argv[3], 4, global_scanners_a) ||
        !create_scanners(argv[3], 4, global_scanners_b)) {
        return 8;
    }
    global_scanners_a.insert(global_scanners_a.end(),
                             std::make_move_iterator(global_scanners_b.begin()),
                             std::make_move_iterator(global_scanners_b.end()));
    if (!load_while_decoding(argv[3], global_scanners_a)) {
        return 9;
    }
    return 0;
}
