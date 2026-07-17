#include "../../src/common/fixture.hpp"
#include "../../src/common/json.hpp"
#include "../../src/common/responses.hpp"

#include <aibc/aibc.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <csignal>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

#if defined(_WIN32)
#include <fcntl.h>
#include <io.h>
#endif

namespace {

constexpr std::size_t kMaxLine = 65536;
constexpr std::size_t kMaxResponseLine = 16u * 1024u * 1024u;
bool g_output_healthy = true;

struct Startup {
    std::string plugin;
    std::vector<aibc::app::AuthorizedRoot> roots;
    bool valid = true;
};

bool unsafe_startup_path(const std::filesystem::path& path) {
#if defined(_WIN32)
    const auto value = path.native();
    if (value.rfind(L"\\\\", 0) == 0 || value.find(L"\\\\?\\") != std::wstring::npos ||
        value.find(L"\\\\.\\") != std::wstring::npos) {
        return true;
    }
    return value.find(L':', 2) != std::wstring::npos;
#else
    (void)path;
    return false;
#endif
}

std::string comparable_startup_path(const std::filesystem::path& path) {
    auto value = path.lexically_normal().generic_string();
#if defined(_WIN32)
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char current) { return static_cast<char>(std::tolower(current)); });
#endif
    return value;
}

Startup parse_startup(int argc, char** argv) {
    Startup result;
    for (int index = 1; index < argc; ++index) {
        const std::string_view current = argv[index];
        if (current == "--plugin" && index + 1 < argc && result.plugin.empty()) {
            result.plugin = argv[++index];
        } else if (current == "--allow-root" && index + 1 < argc) {
            try {
                std::filesystem::path root = argv[++index];
                const auto root_status = std::filesystem::symlink_status(root);
                if (!root.is_absolute() || unsafe_startup_path(root) ||
                    std::filesystem::is_symlink(root_status) ||
                    !std::filesystem::is_directory(root_status) || result.roots.size() >= 16) {
                    result.valid = false;
                    continue;
                }
                const auto canonical = std::filesystem::canonical(root);
                if (comparable_startup_path(root) != comparable_startup_path(canonical)) {
                    result.valid = false;
                    continue;
                }
                const auto duplicate = std::find_if(
                    result.roots.begin(), result.roots.end(),
                    [&](const auto& existing) { return existing.path() == canonical; });
                if (duplicate == result.roots.end()) {
                    aibc::app::AuthorizedRoot frozen_root;
                    if (!aibc::app::freeze_authorized_root(canonical, frozen_root)) {
                        result.valid = false;
                        continue;
                    }
                    result.roots.push_back(std::move(frozen_root));
                }
            } catch (...) {
                result.valid = false;
            }
        } else {
            result.valid = false;
        }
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

std::string_view protocol_version_name(aibc::app::NativeSchemaVersion version) noexcept {
    return version == aibc::app::NativeSchemaVersion::V1_1 ? "1.1" : "1.0";
}

std::string error_response(aibc::app::NativeSchemaVersion version,
                           const std::optional<std::string>& request_id, std::string_view code) {
    return "{\"protocol_version\":" + aibc::app::json_string(protocol_version_name(version)) +
           ",\"request_id\":" +
           (request_id ? aibc::app::json_string(*request_id) : std::string("null")) +
           ",\"type\":\"error\",\"error\":{\"code\":" + aibc::app::json_string(code) +
           ",\"message\":\"request rejected\",\"retryable\":false}}";
}

std::string result_response(aibc::app::NativeSchemaVersion version, std::string_view request_id,
                            std::string result) {
    return "{\"protocol_version\":" + aibc::app::json_string(protocol_version_name(version)) +
           ",\"request_id\":" + aibc::app::json_string(request_id) +
           ",\"type\":\"result\",\"result\":" + result + '}';
}

void emit_response(std::string response, aibc::app::NativeSchemaVersion version,
                   const std::optional<std::string>& request_id = std::nullopt) {
    if (response.size() > kMaxResponseLine) {
        response = error_response(version, request_id, "response_too_large");
    }
    std::cout << response << '\n' << std::flush;
    g_output_healthy = std::cout.good();
}

bool valid_request_id(std::string_view value) {
    if (value.empty() || value.size() > 128) {
        return false;
    }
    for (const char character : value) {
        const auto current = static_cast<unsigned char>(character);
        if (!(std::isalnum(current) || current == '.' || current == '_' || current == ':' ||
              current == '-')) {
            return false;
        }
    }
    return true;
}

const aibc::app::JsonScalar* find(const aibc::app::FlatJsonObject& object, std::string_view key) {
    const auto iterator = object.find(std::string(key));
    return iterator == object.end() ? nullptr : &iterator->second;
}

bool only_fields(const aibc::app::FlatJsonObject& object,
                 const std::unordered_set<std::string>& allowed) {
    for (const auto& [key, value] : object) {
        (void)value;
        if (!allowed.contains(key)) {
            return false;
        }
    }
    return true;
}

bool read_bounded_line(std::string& line, bool& oversized) {
    line.clear();
    oversized = false;
    bool saw_input = false;
    char current = 0;
    while (std::cin.get(current)) {
        saw_input = true;
        if (current == '\n') {
            break;
        }
        if (line.size() < kMaxLine) {
            line.push_back(current);
        } else {
            oversized = true;
        }
    }
    if (!saw_input) {
        return false;
    }
    if (!line.empty() && line.back() == '\r') {
        line.pop_back();
    }
    return true;
}

} // namespace

int main(int argc, char** argv) {
#if defined(_WIN32)
    (void)_setmode(_fileno(stdin), _O_BINARY);
    (void)_setmode(_fileno(stdout), _O_BINARY);
#else
    (void)std::signal(SIGPIPE, SIG_IGN);
#endif
    const auto startup = parse_startup(argc, argv);
    if (!startup.valid) {
        std::cerr << "worker_startup_invalid\n";
        return 2;
    }
    aibc_v1_runtime* runtime = nullptr;
    if (create_runtime(startup.plugin, &runtime) != AIBC_STATUS_OK) {
        std::cerr << "worker_runtime_failed\n";
        return 4;
    }
    aibc_v1_scanner* scanner = nullptr;
    if (aibc_v1_scanner_create(runtime, &scanner) != AIBC_STATUS_OK) {
        aibc_v1_runtime_release(runtime);
        std::cerr << "worker_scanner_failed\n";
        return 5;
    }

    bool running = true;
    while (running && g_output_healthy) {
        std::string line;
        bool oversized = false;
        if (!read_bounded_line(line, oversized)) {
            break;
        }
        if (oversized) {
            emit_response(error_response(aibc::app::NativeSchemaVersion::V1_0, std::nullopt,
                                         "line_too_large"),
                          aibc::app::NativeSchemaVersion::V1_0);
            continue;
        }

        aibc::app::FlatJsonObject request;
        std::string parse_error;
        if (!aibc::app::parse_flat_json_object(line, request, parse_error)) {
            emit_response(
                error_response(aibc::app::NativeSchemaVersion::V1_0, std::nullopt, parse_error),
                aibc::app::NativeSchemaVersion::V1_0);
            continue;
        }
        const auto* protocol = find(request, "protocol_version");
        const auto* request_id_value = find(request, "request_id");
        const auto* method_value = find(request, "method");
        auto version = aibc::app::NativeSchemaVersion::V1_0;
        bool recognized_version = false;
        if (protocol != nullptr && protocol->kind == aibc::app::JsonScalar::Kind::String) {
            if (protocol->string_value == "1.0") {
                recognized_version = true;
            } else if (protocol->string_value == "1.1") {
                version = aibc::app::NativeSchemaVersion::V1_1;
                recognized_version = true;
            }
        }
        if (!recognized_version || request_id_value == nullptr ||
            request_id_value->kind != aibc::app::JsonScalar::Kind::String ||
            !valid_request_id(request_id_value->string_value) || method_value == nullptr ||
            method_value->kind != aibc::app::JsonScalar::Kind::String) {
            const auto error_version =
                recognized_version ? version : aibc::app::NativeSchemaVersion::V1_0;
            emit_response(error_response(error_version, std::nullopt, "invalid_envelope"),
                          error_version);
            continue;
        }
        const auto request_id = request_id_value->string_value;
        const auto method = method_value->string_value;

        if (method == "capabilities") {
            if (!only_fields(request, {"protocol_version", "request_id", "method"})) {
                emit_response(error_response(version, request_id, "unknown_field"), version,
                              request_id);
                continue;
            }
            emit_response(
                result_response(version, request_id,
                                aibc::app::capabilities_json(runtime, request_id, version)),
                version, request_id);
            continue;
        }
        if (method == "shutdown") {
            if (!only_fields(request, {"protocol_version", "request_id", "method"})) {
                emit_response(error_response(version, request_id, "unknown_field"), version,
                              request_id);
                continue;
            }
            emit_response(result_response(version, request_id, "{\"status\":\"ok\"}"), version,
                          request_id);
            running = false;
            continue;
        }
        if (method != "decode") {
            emit_response(error_response(version, request_id, "unknown_method"), version,
                          request_id);
            continue;
        }
        const bool fields_valid =
            version == aibc::app::NativeSchemaVersion::V1_0
                ? only_fields(request, {"protocol_version", "request_id", "method", "input_path",
                                        "max_symbols", "deadline_ms"})
                : only_fields(request, {"protocol_version", "request_id", "method", "input_path",
                                        "max_symbols", "deadline_ms", "roi_x", "roi_y", "roi_width",
                                        "roi_height", "orientation_degrees", "trace"});
        if (!fields_valid) {
            emit_response(error_response(version, request_id, "unknown_field"), version,
                          request_id);
            continue;
        }
        const auto* input_path = find(request, "input_path");
        if (input_path == nullptr || input_path->kind != aibc::app::JsonScalar::Kind::String ||
            input_path->string_value.empty() || input_path->string_value.size() > 4096 ||
            input_path->string_value.find('\0') != std::string::npos) {
            emit_response(error_response(version, request_id, "invalid_input_path"), version,
                          request_id);
            continue;
        }
        std::int64_t max_symbols = 1;
        if (const auto* value = find(request, "max_symbols"); value != nullptr) {
            if (value->kind != aibc::app::JsonScalar::Kind::Integer || value->integer_value < 1 ||
                value->integer_value > 256) {
                emit_response(error_response(version, request_id, "invalid_max_symbols"), version,
                              request_id);
                continue;
            }
            max_symbols = value->integer_value;
        }
        if (const auto* value = find(request, "deadline_ms"); value != nullptr) {
            if (value->kind != aibc::app::JsonScalar::Kind::Integer || value->integer_value < 0 ||
                value->integer_value > 120000) {
                emit_response(error_response(version, request_id, "invalid_deadline"), version,
                              request_id);
                continue;
            }
        }
        aibc_v1_scan_options options{};
        options.struct_size = sizeof(options);
        options.max_results = static_cast<std::uint32_t>(max_symbols);
        std::uint32_t orientation_degrees = AIBC_ORIENTATION_0;
        if (version == aibc::app::NativeSchemaVersion::V1_1) {
            constexpr std::array<std::string_view, 4> kRoiFields = {"roi_x", "roi_y", "roi_width",
                                                                    "roi_height"};
            std::size_t roi_fields_present = 0;
            for (const auto field : kRoiFields) {
                roi_fields_present += find(request, field) != nullptr ? 1u : 0u;
            }
            if (roi_fields_present != 0 && roi_fields_present != kRoiFields.size()) {
                emit_response(error_response(version, request_id, "invalid_roi"), version,
                              request_id);
                continue;
            }
            if (roi_fields_present == kRoiFields.size()) {
                std::array<std::uint32_t*, 4> destinations = {&options.region.x, &options.region.y,
                                                              &options.region.width,
                                                              &options.region.height};
                bool valid_roi = true;
                for (std::size_t index = 0; index < kRoiFields.size(); ++index) {
                    const auto* value = find(request, kRoiFields[index]);
                    const auto minimum = index < 2 ? INT64_C(0) : INT64_C(1);
                    if (value == nullptr || value->kind != aibc::app::JsonScalar::Kind::Integer ||
                        value->integer_value < minimum ||
                        static_cast<std::uint64_t>(value->integer_value) >
                            std::numeric_limits<std::uint32_t>::max()) {
                        valid_roi = false;
                        break;
                    }
                    *destinations[index] = static_cast<std::uint32_t>(value->integer_value);
                }
                if (!valid_roi) {
                    emit_response(error_response(version, request_id, "invalid_roi"), version,
                                  request_id);
                    continue;
                }
                options.region.struct_size = sizeof(options.region);
            }
            if (const auto* value = find(request, "orientation_degrees"); value != nullptr) {
                if (value->kind != aibc::app::JsonScalar::Kind::Integer ||
                    (value->integer_value != AIBC_ORIENTATION_0 &&
                     value->integer_value != AIBC_ORIENTATION_90 &&
                     value->integer_value != AIBC_ORIENTATION_180 &&
                     value->integer_value != AIBC_ORIENTATION_270)) {
                    emit_response(error_response(version, request_id, "invalid_orientation"),
                                  version, request_id);
                    continue;
                }
                orientation_degrees = static_cast<std::uint32_t>(value->integer_value);
            }
            if (const auto* value = find(request, "trace"); value != nullptr) {
                if (value->kind != aibc::app::JsonScalar::Kind::String ||
                    (value->string_value != "none" && value->string_value != "basic")) {
                    emit_response(error_response(version, request_id, "invalid_trace"), version,
                                  request_id);
                    continue;
                }
                options.trace_level =
                    value->string_value == "basic" ? AIBC_TRACE_BASIC : AIBC_TRACE_NONE;
            }
        }
        if (startup.roots.empty()) {
            emit_response(result_response(version, request_id,
                                          aibc::app::decode_json(AIBC_STATUS_IO_ERROR, nullptr,
                                                                 request_id, version)),
                          version, request_id);
            continue;
        }

        aibc::app::FixtureImage fixture;
        std::string fixture_error;
        auto status = aibc::app::load_gray8_fixture(input_path->string_value, startup.roots,
                                                    fixture, fixture_error);
        if (status != AIBC_STATUS_OK) {
            emit_response(
                result_response(version, request_id,
                                aibc::app::decode_json(status, nullptr, request_id, version)),
                version, request_id);
            continue;
        }
        fixture.view.orientation_degrees = orientation_degrees;
        aibc_v1_result_set* results = nullptr;
        status = aibc_v1_scanner_decode(scanner, &fixture.view, &options, nullptr, &results);
        emit_response(result_response(version, request_id,
                                      aibc::app::decode_json(status, results, request_id, version)),
                      version, request_id);
        aibc_v1_result_set_release(results);
    }

    aibc_v1_scanner_release(scanner);
    aibc_v1_runtime_release(runtime);
    return 0;
}
