#include "../../src/common/fixture.hpp"
#include "../../src/common/json.hpp"
#include "../../src/common/responses.hpp"

#include <aibc/aibc.h>

#include <array>
#include <charconv>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <string>
#include <string_view>

#if defined(_WIN32)
#include <fcntl.h>
#include <io.h>
#endif

namespace {

int exit_code(aibc_v1_status status) noexcept {
    if (status == AIBC_STATUS_OK || status == AIBC_STATUS_NO_SYMBOL) {
        return 0;
    }
    if (status == AIBC_STATUS_INVALID_ARGUMENT) {
        return 2;
    }
    if (status == AIBC_STATUS_IO_ERROR || status == AIBC_STATUS_UNSUPPORTED_FORMAT ||
        status == AIBC_STATUS_LIMIT_EXCEEDED) {
        return 3;
    }
    if (status == AIBC_STATUS_PLUGIN_UNAVAILABLE || status == AIBC_STATUS_PLUGIN_ERROR ||
        status == AIBC_STATUS_UNSUPPORTED_ABI || status == AIBC_STATUS_MALFORMED_PLUGIN_RESULT ||
        status == AIBC_STATUS_CANCELLED || status == AIBC_STATUS_DEADLINE_EXCEEDED) {
        return 4;
    }
    return 5;
}

struct Arguments {
    std::string command;
    std::string input;
    std::string plugin;
    aibc_v1_region region{};
    std::uint32_t orientation_degrees = AIBC_ORIENTATION_0;
    aibc_v1_trace_level trace_level = AIBC_TRACE_NONE;
    bool has_region = false;
    bool orientation_set = false;
    bool trace_set = false;
    bool json = false;
    bool valid = true;
};

bool parse_uint32(std::string_view text, std::uint32_t& output) noexcept {
    if (text.empty()) {
        return false;
    }
    for (const char character : text) {
        if (character < '0' || character > '9') {
            return false;
        }
    }
    const auto result = std::from_chars(text.data(), text.data() + text.size(), output);
    return result.ec == std::errc{} && result.ptr == text.data() + text.size();
}

bool parse_region(std::string_view text, aibc_v1_region& output) noexcept {
    std::array<std::string_view, 4> fields{};
    std::size_t start = 0;
    for (std::size_t index = 0; index < fields.size(); ++index) {
        const auto comma = text.find(',', start);
        if ((index + 1 < fields.size() && comma == std::string_view::npos) ||
            (index + 1 == fields.size() && comma != std::string_view::npos)) {
            return false;
        }
        fields[index] = text.substr(start, comma == std::string_view::npos ? comma : comma - start);
        start = comma == std::string_view::npos ? text.size() : comma + 1;
    }
    aibc_v1_region parsed{};
    parsed.struct_size = sizeof(parsed);
    if (!parse_uint32(fields[0], parsed.x) || !parse_uint32(fields[1], parsed.y) ||
        !parse_uint32(fields[2], parsed.width) || !parse_uint32(fields[3], parsed.height) ||
        parsed.width == 0 || parsed.height == 0) {
        return false;
    }
    output = parsed;
    return true;
}

bool parse_orientation(std::string_view text, std::uint32_t& output) noexcept {
    if (!parse_uint32(text, output)) {
        return false;
    }
    return output == AIBC_ORIENTATION_0 || output == AIBC_ORIENTATION_90 ||
           output == AIBC_ORIENTATION_180 || output == AIBC_ORIENTATION_270;
}

Arguments parse_arguments(int argc, char** argv) {
    Arguments result;
    if (argc < 2) {
        result.valid = false;
        return result;
    }
    result.command = argv[1];
    for (int index = 2; index < argc; ++index) {
        const std::string_view current = argv[index];
        if (current == "--json") {
            if (result.json) {
                result.valid = false;
            }
            result.json = true;
        } else if (current == "--input" && index + 1 < argc && result.input.empty()) {
            result.input = argv[++index];
        } else if (current == "--plugin" && index + 1 < argc && result.plugin.empty()) {
            result.plugin = argv[++index];
        } else if (current == "--roi" && index + 1 < argc && !result.has_region) {
            result.has_region = true;
            if (!parse_region(argv[++index], result.region)) {
                result.valid = false;
            }
        } else if (current == "--orientation" && index + 1 < argc && !result.orientation_set) {
            result.orientation_set = true;
            if (!parse_orientation(argv[++index], result.orientation_degrees)) {
                result.valid = false;
            }
        } else if (current == "--trace" && index + 1 < argc && !result.trace_set) {
            result.trace_set = true;
            const std::string_view value = argv[++index];
            if (value == "none") {
                result.trace_level = AIBC_TRACE_NONE;
            } else if (value == "basic") {
                result.trace_level = AIBC_TRACE_BASIC;
            } else {
                result.valid = false;
            }
        } else {
            result.valid = false;
        }
    }
    if (!result.json ||
        (result.command != "capabilities" && result.command != "decode" &&
         result.command != "self-test") ||
        (result.command == "decode" && result.input.empty()) ||
        (result.command != "decode" && (!result.input.empty() || result.has_region ||
                                        result.orientation_set || result.trace_set))) {
        result.valid = false;
    }
    return result;
}

aibc_v1_status create_runtime(const std::string& plugin, aibc_v1_runtime** output) {
    if (plugin.empty()) {
        return aibc_v1_runtime_create(nullptr, output);
    }
    const aibc_v1_string_view path{plugin.data(), plugin.size()};
    const aibc_v1_runtime_options options{sizeof(options), 0, &path, 1};
    return aibc_v1_runtime_create(&options, output);
}

} // namespace

int main(int argc, char** argv) {
#if defined(_WIN32)
    (void)_setmode(_fileno(stdout), _O_BINARY);
#endif
    const auto arguments = parse_arguments(argc, argv);
    if (!arguments.valid) {
        if (arguments.command == "capabilities") {
            std::cout << aibc::app::capabilities_error_json(AIBC_STATUS_INVALID_ARGUMENT, "cli",
                                                            aibc::app::NativeSchemaVersion::V1_1)
                      << '\n';
        } else if (arguments.command == "self-test") {
            std::cout << aibc::app::self_test_error_json(AIBC_STATUS_INVALID_ARGUMENT) << '\n';
        } else {
            std::cout << aibc::app::decode_json(AIBC_STATUS_INVALID_ARGUMENT, nullptr, "cli",
                                                aibc::app::NativeSchemaVersion::V1_1)
                      << '\n';
        }
        return 2;
    }

    aibc_v1_runtime* runtime = nullptr;
    auto status = create_runtime(arguments.plugin, &runtime);
    if (status != AIBC_STATUS_OK) {
        if (arguments.command == "capabilities") {
            std::cout << aibc::app::capabilities_error_json(status, "cli",
                                                            aibc::app::NativeSchemaVersion::V1_1)
                      << '\n';
        } else if (arguments.command == "self-test") {
            std::cout << aibc::app::self_test_error_json(status) << '\n';
        } else {
            std::cout << aibc::app::decode_json(status, nullptr, "cli",
                                                aibc::app::NativeSchemaVersion::V1_1)
                      << '\n';
        }
        return exit_code(status);
    }

    if (arguments.command == "capabilities") {
        std::cout << aibc::app::capabilities_json(runtime, "cli",
                                                  aibc::app::NativeSchemaVersion::V1_1)
                  << '\n';
        aibc_v1_runtime_release(runtime);
        return 0;
    }
    if (arguments.command == "self-test") {
        std::size_t count = 0;
        (void)aibc_v1_runtime_get_capability_count(runtime, &count);
        std::cout << aibc::app::self_test_json(count) << '\n';
        aibc_v1_runtime_release(runtime);
        return 0;
    }

    aibc::app::FixtureImage fixture;
    std::string error;
    status = aibc::app::load_gray8_fixture(arguments.input, {}, fixture, error);
    if (status != AIBC_STATUS_OK) {
        std::cout << aibc::app::decode_json(status, nullptr, "cli",
                                            aibc::app::NativeSchemaVersion::V1_1)
                  << '\n';
        aibc_v1_runtime_release(runtime);
        return exit_code(status);
    }

    aibc_v1_scanner* scanner = nullptr;
    status = aibc_v1_scanner_create(runtime, &scanner);
    if (status != AIBC_STATUS_OK) {
        std::cout << aibc::app::decode_json(status, nullptr, "cli",
                                            aibc::app::NativeSchemaVersion::V1_1)
                  << '\n';
        aibc_v1_runtime_release(runtime);
        return exit_code(status);
    }
    aibc_v1_scan_options options{};
    options.struct_size = sizeof(options);
    options.max_results = 1;
    options.trace_level = arguments.trace_level;
    if (arguments.has_region) {
        options.region = arguments.region;
    }
    fixture.view.orientation_degrees = arguments.orientation_degrees;
    aibc_v1_result_set* results = nullptr;
    status = aibc_v1_scanner_decode(scanner, &fixture.view, &options, nullptr, &results);
    std::cout << aibc::app::decode_json(status, results, "cli",
                                        aibc::app::NativeSchemaVersion::V1_1)
              << '\n';
    aibc_v1_result_set_release(results);
    aibc_v1_scanner_release(scanner);
    aibc_v1_runtime_release(runtime);
    return exit_code(status);
}
