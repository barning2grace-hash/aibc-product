#include "../../src/common/fixture.hpp"
#include "../../src/common/json.hpp"
#include "../../src/common/responses.hpp"

#include <aibc/aibc.h>

#include <algorithm>
#include <cctype>
#include <csignal>
#include <filesystem>
#include <iostream>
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
    std::vector<std::filesystem::path> roots;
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
                root = canonical;
                if (std::find(result.roots.begin(), result.roots.end(), root) ==
                    result.roots.end()) {
                    result.roots.push_back(std::move(root));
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

std::string error_response(const std::optional<std::string>& request_id, std::string_view code) {
    return "{\"protocol_version\":\"1.0\",\"request_id\":" +
           (request_id ? aibc::app::json_string(*request_id) : std::string("null")) +
           ",\"type\":\"error\",\"error\":{\"code\":" + aibc::app::json_string(code) +
           ",\"message\":\"request rejected\",\"retryable\":false}}";
}

std::string result_response(std::string_view request_id, std::string result) {
    return "{\"protocol_version\":\"1.0\",\"request_id\":" + aibc::app::json_string(request_id) +
           ",\"type\":\"result\",\"result\":" + result + '}';
}

void emit_response(std::string response,
                   const std::optional<std::string>& request_id = std::nullopt) {
    if (response.size() > kMaxResponseLine) {
        response = error_response(request_id, "response_too_large");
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
            emit_response(error_response(std::nullopt, "line_too_large"));
            continue;
        }

        aibc::app::FlatJsonObject request;
        std::string parse_error;
        if (!aibc::app::parse_flat_json_object(line, request, parse_error)) {
            emit_response(error_response(std::nullopt, parse_error));
            continue;
        }
        const auto* protocol = find(request, "protocol_version");
        const auto* request_id_value = find(request, "request_id");
        const auto* method_value = find(request, "method");
        if (protocol == nullptr || protocol->kind != aibc::app::JsonScalar::Kind::String ||
            protocol->string_value != "1.0" || request_id_value == nullptr ||
            request_id_value->kind != aibc::app::JsonScalar::Kind::String ||
            !valid_request_id(request_id_value->string_value) || method_value == nullptr ||
            method_value->kind != aibc::app::JsonScalar::Kind::String) {
            emit_response(error_response(std::nullopt, "invalid_envelope"));
            continue;
        }
        const auto request_id = request_id_value->string_value;
        const auto method = method_value->string_value;

        if (method == "capabilities") {
            if (!only_fields(request, {"protocol_version", "request_id", "method"})) {
                emit_response(error_response(request_id, "unknown_field"), request_id);
                continue;
            }
            emit_response(
                result_response(request_id, aibc::app::capabilities_json(runtime, request_id)),
                request_id);
            continue;
        }
        if (method == "shutdown") {
            if (!only_fields(request, {"protocol_version", "request_id", "method"})) {
                emit_response(error_response(request_id, "unknown_field"), request_id);
                continue;
            }
            emit_response(result_response(request_id, "{\"status\":\"ok\"}"), request_id);
            running = false;
            continue;
        }
        if (method != "decode") {
            emit_response(error_response(request_id, "unknown_method"), request_id);
            continue;
        }
        if (!only_fields(request, {"protocol_version", "request_id", "method", "input_path",
                                   "max_symbols", "deadline_ms"})) {
            emit_response(error_response(request_id, "unknown_field"), request_id);
            continue;
        }
        const auto* input_path = find(request, "input_path");
        if (input_path == nullptr || input_path->kind != aibc::app::JsonScalar::Kind::String ||
            input_path->string_value.empty() || input_path->string_value.size() > 4096 ||
            input_path->string_value.find('\0') != std::string::npos) {
            emit_response(error_response(request_id, "invalid_input_path"), request_id);
            continue;
        }
        std::int64_t max_symbols = 1;
        if (const auto* value = find(request, "max_symbols"); value != nullptr) {
            if (value->kind != aibc::app::JsonScalar::Kind::Integer || value->integer_value < 1 ||
                value->integer_value > 256) {
                emit_response(error_response(request_id, "invalid_max_symbols"), request_id);
                continue;
            }
            max_symbols = value->integer_value;
        }
        if (const auto* value = find(request, "deadline_ms"); value != nullptr) {
            if (value->kind != aibc::app::JsonScalar::Kind::Integer || value->integer_value < 0 ||
                value->integer_value > 120000) {
                emit_response(error_response(request_id, "invalid_deadline"), request_id);
                continue;
            }
        }
        if (startup.roots.empty()) {
            emit_response(result_response(request_id, aibc::app::decode_json(AIBC_STATUS_IO_ERROR,
                                                                             nullptr, request_id)),
                          request_id);
            continue;
        }

        aibc::app::FixtureImage fixture;
        std::string fixture_error;
        auto status = aibc::app::load_gray8_fixture(input_path->string_value, startup.roots,
                                                    fixture, fixture_error);
        if (status != AIBC_STATUS_OK) {
            emit_response(
                result_response(request_id, aibc::app::decode_json(status, nullptr, request_id)),
                request_id);
            continue;
        }
        aibc_v1_scan_options options{};
        options.struct_size = sizeof(options);
        options.max_results = static_cast<std::uint32_t>(max_symbols);
        aibc_v1_result_set* results = nullptr;
        status = aibc_v1_scanner_decode(scanner, &fixture.view, &options, nullptr, &results);
        emit_response(
            result_response(request_id, aibc::app::decode_json(status, results, request_id)),
            request_id);
        aibc_v1_result_set_release(results);
    }

    aibc_v1_scanner_release(scanner);
    aibc_v1_runtime_release(runtime);
    return 0;
}
