#include <aibc/aibc.h>

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>

namespace {

bool event_matches(const aibc_v1_result_set* results, std::size_t index, aibc_v1_trace_stage stage,
                   aibc_v1_status status) {
    aibc_v1_trace_event_view event{};
    event.struct_size = sizeof(event);
    return aibc_v1_result_set_get_trace_event(results, index, &event) == AIBC_STATUS_OK &&
           event.struct_size == sizeof(event) && event.stage == stage && event.status == status &&
           event.flags == 0;
}

} // namespace

int main(int argc, char** argv) {
    if (argc != 2 || !std::filesystem::path(argv[1]).is_absolute()) {
        return 1;
    }
    const std::string plugin_path = argv[1];
    const aibc_v1_string_view path{plugin_path.data(), plugin_path.size()};
    const aibc_v1_runtime_options runtime_options{sizeof(runtime_options), 0, &path, 1};
    aibc_v1_runtime* runtime = nullptr;
    aibc_v1_scanner* scanner = nullptr;
    if (aibc_v1_runtime_create(&runtime_options, &runtime) != AIBC_STATUS_OK ||
        runtime == nullptr || aibc_v1_scanner_create(runtime, &scanner) != AIBC_STATUS_OK ||
        scanner == nullptr) {
        aibc_v1_scanner_release(scanner);
        aibc_v1_runtime_release(runtime);
        return 2;
    }

    const std::uint8_t pixel = 0;
    const aibc_v1_image_plane plane{sizeof(plane), &pixel, 1, 1};
    const aibc_v1_image_view image{sizeof(image),      1,      1, AIBC_PIXEL_FORMAT_GRAY8,
                                   AIBC_ORIENTATION_0, &plane, 1};
    aibc_v1_scan_options options{};
    options.struct_size = sizeof(options);

    aibc_v1_result_set* results = nullptr;
    if (aibc_v1_scanner_decode(scanner, &image, &options, nullptr, &results) !=
            AIBC_STATUS_NO_SYMBOL ||
        results == nullptr) {
        aibc_v1_result_set_release(results);
        aibc_v1_scanner_release(scanner);
        aibc_v1_runtime_release(runtime);
        return 3;
    }
    std::size_t count = 1;
    if (aibc_v1_result_set_get_trace_count(results, &count) != AIBC_STATUS_OK || count != 0) {
        aibc_v1_result_set_release(results);
        aibc_v1_scanner_release(scanner);
        aibc_v1_runtime_release(runtime);
        return 4;
    }
    aibc_v1_result_set_release(results);

    options.trace_level = AIBC_TRACE_BASIC;
    results = nullptr;
    if (aibc_v1_scanner_decode(scanner, &image, &options, nullptr, &results) !=
            AIBC_STATUS_NO_SYMBOL ||
        results == nullptr) {
        aibc_v1_result_set_release(results);
        aibc_v1_scanner_release(scanner);
        aibc_v1_runtime_release(runtime);
        return 5;
    }
    aibc_v1_runtime_release(runtime);
    aibc_v1_scanner_release(scanner);

    if (aibc_v1_result_set_get_trace_count(results, &count) != AIBC_STATUS_OK || count != 5 ||
        !event_matches(results, 0, AIBC_TRACE_STAGE_INPUT_VALIDATION, AIBC_STATUS_OK) ||
        !event_matches(results, 1, AIBC_TRACE_STAGE_REGION_NORMALIZATION, AIBC_STATUS_OK) ||
        !event_matches(results, 2, AIBC_TRACE_STAGE_PLUGIN_ROUTING, AIBC_STATUS_OK) ||
        !event_matches(results, 3, AIBC_TRACE_STAGE_PLUGIN_DECODE, AIBC_STATUS_NO_SYMBOL) ||
        !event_matches(results, 4, AIBC_TRACE_STAGE_FINAL_STATUS, AIBC_STATUS_NO_SYMBOL)) {
        aibc_v1_result_set_release(results);
        return 6;
    }

    aibc_v1_trace_event_view short_event{};
    short_event.struct_size = AIBC_V1_TRACE_EVENT_VIEW_MIN_SIZE - 1;
    if (aibc_v1_result_set_get_trace_count(nullptr, &count) != AIBC_STATUS_INVALID_ARGUMENT ||
        aibc_v1_result_set_get_trace_count(results, nullptr) != AIBC_STATUS_INVALID_ARGUMENT ||
        aibc_v1_result_set_get_trace_event(nullptr, 0, &short_event) !=
            AIBC_STATUS_INVALID_ARGUMENT ||
        aibc_v1_result_set_get_trace_event(results, 0, nullptr) != AIBC_STATUS_INVALID_ARGUMENT ||
        aibc_v1_result_set_get_trace_event(results, count, &short_event) !=
            AIBC_STATUS_INVALID_ARGUMENT ||
        aibc_v1_result_set_get_trace_event(results, 0, &short_event) !=
            AIBC_STATUS_INVALID_ARGUMENT) {
        aibc_v1_result_set_release(results);
        return 7;
    }

    struct ExtendedEvent {
        aibc_v1_trace_event_view base;
        std::uint64_t canary;
    } extended{};
    extended.base.struct_size = sizeof(extended);
    extended.canary = UINT64_C(0x1122334455667788);
    if (aibc_v1_result_set_get_trace_event(results, 4, &extended.base) != AIBC_STATUS_OK ||
        extended.base.struct_size != sizeof(aibc_v1_trace_event_view) ||
        extended.base.stage != AIBC_TRACE_STAGE_FINAL_STATUS ||
        extended.canary != UINT64_C(0x1122334455667788)) {
        aibc_v1_result_set_release(results);
        return 8;
    }
    aibc_v1_result_set_release(results);

    aibc_v1_runtime* empty_runtime = nullptr;
    aibc_v1_scanner* empty_scanner = nullptr;
    if (aibc_v1_runtime_create(nullptr, &empty_runtime) != AIBC_STATUS_OK ||
        aibc_v1_scanner_create(empty_runtime, &empty_scanner) != AIBC_STATUS_OK) {
        aibc_v1_scanner_release(empty_scanner);
        aibc_v1_runtime_release(empty_runtime);
        return 9;
    }
    options.trace_level = 2;
    results = reinterpret_cast<aibc_v1_result_set*>(1);
    const auto invalid_status =
        aibc_v1_scanner_decode(empty_scanner, &image, &options, nullptr, &results);
    aibc_v1_scanner_release(empty_scanner);
    aibc_v1_runtime_release(empty_runtime);
    return invalid_status == AIBC_STATUS_INVALID_ARGUMENT && results == nullptr ? 0 : 10;
}
