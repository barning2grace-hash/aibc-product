#include "../core/image_foundations.hpp"
#include "../core/internal.hpp"
#include "../core/scan_options.hpp"
#include "../core/trace.hpp"
#include "../core/workspace.hpp"
#include "../plugin_host/plugin_host.hpp"

#include <aibc/aibc.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstring>
#include <filesystem>
#include <memory>
#include <new>
#include <string>
#include <utility>
#include <vector>

namespace {

struct LastErrorBuffer {
    std::array<char, 512> data{};
    std::size_t size = 0;
};

thread_local LastErrorBuffer g_last_error;

aibc_v1_string_view view_of(const std::string& value) noexcept {
    return {value.data(), value.size()};
}

struct CapabilityCache {
    std::string id;
    std::string version;
    aibc_v1_thread_model thread_model = 0;
    std::vector<aibc_v1_pixel_format> formats;
    std::vector<std::string> symbology_storage;
    std::vector<aibc_v1_string_view> symbology_views;
    std::uint32_t max_width = 0;
    std::uint32_t max_height = 0;
    std::uint32_t max_payload_bytes = 0;
    std::uint32_t flags = 0;
};

} // namespace

struct aibc_v1_runtime {
    std::shared_ptr<aibc::internal::RuntimeState> state;
    std::vector<CapabilityCache> capabilities;
};

struct aibc_v1_scanner {
    std::shared_ptr<aibc::internal::RuntimeState> state;
};

struct aibc_v1_result_set {
    aibc::internal::ResultData data;
};

struct aibc_v1_cancel_token {
    std::atomic_bool requested{false};
};

namespace aibc::internal {

void set_last_error(const char* message) noexcept {
    const char* source = message == nullptr ? "internal error" : message;
    std::size_t size = 0;
    while (size < g_last_error.data.size() - 1 && source[size] != '\0') {
        ++size;
    }
    std::memcpy(g_last_error.data.data(), source, size);
    g_last_error.data[size] = '\0';
    g_last_error.size = size;
}

void clear_last_error() noexcept {
    g_last_error.data[0] = '\0';
    g_last_error.size = 0;
}

} // namespace aibc::internal

extern "C" {

aibc_v1_status AIBC_CALL aibc_v1_get_version(aibc_v1_version* out_version) {
    if (out_version == nullptr || out_version->struct_size < AIBC_V1_VERSION_MIN_SIZE) {
        aibc::internal::set_last_error("invalid version output");
        return AIBC_STATUS_INVALID_ARGUMENT;
    }
    static constexpr char kBuildId[] = "aibc-0.1.0-abi1";
    const auto caller_size = out_version->struct_size;
    std::memset(out_version, 0, std::min<std::size_t>(caller_size, sizeof(*out_version)));
    out_version->struct_size = sizeof(*out_version);
    out_version->abi_version = AIBC_ABI_VERSION;
    out_version->major = AIBC_VERSION_MAJOR;
    out_version->minor = AIBC_VERSION_MINOR;
    out_version->patch = AIBC_VERSION_PATCH;
    out_version->build_id = {kBuildId, sizeof(kBuildId) - 1};
    aibc::internal::clear_last_error();
    return AIBC_STATUS_OK;
}

aibc_v1_status AIBC_CALL aibc_v1_get_last_error(char* buffer, size_t capacity,
                                                size_t* out_required) {
    if (out_required == nullptr || (capacity != 0 && buffer == nullptr)) {
        return AIBC_STATUS_INVALID_ARGUMENT;
    }
    const auto required = g_last_error.size + 1;
    *out_required = required;
    if (capacity == 0) {
        return required == 1 ? AIBC_STATUS_OK : AIBC_STATUS_BUFFER_TOO_SMALL;
    }
    const auto copied = std::min(capacity - 1, g_last_error.size);
    if (copied != 0) {
        std::memcpy(buffer, g_last_error.data.data(), copied);
    }
    buffer[copied] = '\0';
    return capacity < required ? AIBC_STATUS_BUFFER_TOO_SMALL : AIBC_STATUS_OK;
}

aibc_v1_status AIBC_CALL aibc_v1_runtime_create(const aibc_v1_runtime_options* options,
                                                aibc_v1_runtime** out_runtime) {
    if (out_runtime == nullptr) {
        aibc::internal::set_last_error("missing runtime output");
        return AIBC_STATUS_INVALID_ARGUMENT;
    }
    *out_runtime = nullptr;
    try {
        if (options != nullptr &&
            (options->struct_size < AIBC_V1_RUNTIME_OPTIONS_MIN_SIZE || options->flags != 0 ||
             options->plugin_path_count > aibc::internal::kMaxPlugins ||
             (options->plugin_path_count != 0 && options->plugin_paths == nullptr))) {
            aibc::internal::set_last_error("invalid runtime options");
            return AIBC_STATUS_INVALID_ARGUMENT;
        }

        auto runtime = std::make_unique<aibc_v1_runtime>();
        runtime->state = std::make_shared<aibc::internal::RuntimeState>();
        const auto count = options == nullptr ? 0 : options->plugin_path_count;
        for (std::size_t index = 0; index < count; ++index) {
            const auto input = options->plugin_paths[index];
            if ((input.size != 0 && input.data == nullptr) || input.size == 0 ||
                input.size > 4096 ||
                std::find(input.data, input.data + input.size, '\0') != input.data + input.size) {
                aibc::internal::set_last_error("invalid plugin path");
                return AIBC_STATUS_INVALID_ARGUMENT;
            }
            const std::string path_text(input.data, input.size);
#if defined(_WIN32)
            std::u8string utf8_path;
            utf8_path.reserve(path_text.size());
            for (const char character : path_text) {
                utf8_path.push_back(static_cast<char8_t>(static_cast<unsigned char>(character)));
            }
            const std::filesystem::path plugin_path(utf8_path);
#else
            const std::filesystem::path plugin_path(path_text);
#endif
            std::shared_ptr<aibc::internal::Plugin> plugin;
            const auto status = aibc::internal::Plugin::load(plugin_path, plugin);
            if (status != AIBC_STATUS_OK) {
                aibc::internal::set_last_error("plugin load failed");
                return status;
            }

            CapabilityCache cache;
            cache.id = plugin->id();
            cache.version = plugin->version();
            cache.thread_model = plugin->thread_model();
            cache.formats = plugin->pixel_formats();
            cache.symbology_storage = plugin->symbologies();
            cache.max_width = plugin->max_width();
            cache.max_height = plugin->max_height();
            cache.max_payload_bytes = plugin->max_payload_bytes();
            cache.flags = plugin->flags();
            runtime->state->plugins.push_back(std::move(plugin));
            runtime->capabilities.push_back(std::move(cache));
            auto& stored = runtime->capabilities.back();
            for (const auto& symbology : stored.symbology_storage) {
                stored.symbology_views.push_back(view_of(symbology));
            }
        }
        *out_runtime = runtime.release();
        aibc::internal::clear_last_error();
        return AIBC_STATUS_OK;
    } catch (const std::bad_alloc&) {
        aibc::internal::set_last_error("out of memory");
        return AIBC_STATUS_OUT_OF_MEMORY;
    } catch (...) {
        aibc::internal::set_last_error("runtime creation failed");
        return AIBC_STATUS_INTERNAL_ERROR;
    }
}

void AIBC_CALL aibc_v1_runtime_release(aibc_v1_runtime* runtime) {
    delete runtime;
}

aibc_v1_status AIBC_CALL aibc_v1_runtime_get_capability_count(const aibc_v1_runtime* runtime,
                                                              size_t* out_count) {
    if (runtime == nullptr || out_count == nullptr) {
        aibc::internal::set_last_error("invalid capability count request");
        return AIBC_STATUS_INVALID_ARGUMENT;
    }
    *out_count = runtime->capabilities.size();
    aibc::internal::clear_last_error();
    return AIBC_STATUS_OK;
}

aibc_v1_status AIBC_CALL aibc_v1_runtime_get_capability(const aibc_v1_runtime* runtime,
                                                        size_t index,
                                                        aibc_v1_capability* out_capability) {
    if (runtime == nullptr || out_capability == nullptr ||
        out_capability->struct_size < AIBC_V1_CAPABILITY_MIN_SIZE ||
        index >= runtime->capabilities.size()) {
        aibc::internal::set_last_error("invalid capability request");
        return AIBC_STATUS_INVALID_ARGUMENT;
    }
    const auto caller_size = out_capability->struct_size;
    const auto& source = runtime->capabilities[index];
    std::memset(out_capability, 0, std::min<std::size_t>(caller_size, sizeof(*out_capability)));
    out_capability->struct_size = sizeof(*out_capability);
    out_capability->decoder_id = view_of(source.id);
    out_capability->decoder_version = view_of(source.version);
    out_capability->thread_model = source.thread_model;
    out_capability->pixel_formats = source.formats.data();
    out_capability->pixel_format_count = source.formats.size();
    out_capability->symbologies = source.symbology_views.data();
    out_capability->symbology_count = source.symbology_views.size();
    out_capability->max_width = source.max_width;
    out_capability->max_height = source.max_height;
    out_capability->max_payload_bytes = source.max_payload_bytes;
    out_capability->flags = source.flags;
    aibc::internal::clear_last_error();
    return AIBC_STATUS_OK;
}

aibc_v1_status AIBC_CALL aibc_v1_scanner_create(aibc_v1_runtime* runtime,
                                                aibc_v1_scanner** out_scanner) {
    if (out_scanner == nullptr) {
        aibc::internal::set_last_error("missing scanner output");
        return AIBC_STATUS_INVALID_ARGUMENT;
    }
    *out_scanner = nullptr;
    try {
        if (runtime == nullptr || !runtime->state) {
            aibc::internal::set_last_error("invalid runtime");
            return AIBC_STATUS_INVALID_ARGUMENT;
        }
        auto scanner = std::make_unique<aibc_v1_scanner>();
        scanner->state = runtime->state;
        *out_scanner = scanner.release();
        aibc::internal::clear_last_error();
        return AIBC_STATUS_OK;
    } catch (const std::bad_alloc&) {
        aibc::internal::set_last_error("out of memory");
        return AIBC_STATUS_OUT_OF_MEMORY;
    } catch (...) {
        aibc::internal::set_last_error("scanner creation failed");
        return AIBC_STATUS_INTERNAL_ERROR;
    }
}

void AIBC_CALL aibc_v1_scanner_release(aibc_v1_scanner* scanner) {
    delete scanner;
}

aibc_v1_status AIBC_CALL aibc_v1_scanner_decode(aibc_v1_scanner* scanner,
                                                const aibc_v1_image_view* image,
                                                const aibc_v1_scan_options* options,
                                                const aibc_v1_cancel_token* cancel_token,
                                                aibc_v1_result_set** out_results) {
    if (out_results == nullptr) {
        aibc::internal::set_last_error("missing result output");
        return AIBC_STATUS_INVALID_ARGUMENT;
    }
    *out_results = nullptr;
    try {
        if (scanner == nullptr || !scanner->state) {
            aibc::internal::set_last_error("invalid scanner");
            return AIBC_STATUS_INVALID_ARGUMENT;
        }
        aibc::internal::ParsedScanOptions parsed_options;
        auto status = aibc::internal::parse_scan_options(options, parsed_options);
        if (status != AIBC_STATUS_OK) {
            aibc::internal::set_last_error("invalid scan options");
            return status;
        }
        if (cancel_token != nullptr && cancel_token->requested.load(std::memory_order_acquire)) {
            aibc::internal::set_last_error("scan cancelled");
            return AIBC_STATUS_CANCELLED;
        }

        auto results = std::make_unique<aibc_v1_result_set>();
        aibc::internal::TraceRecorder trace(parsed_options.trace_level, results->data);
        const auto input_span = trace.begin();
        trace.end(input_span, AIBC_TRACE_STAGE_INPUT_VALIDATION, AIBC_STATUS_OK);

        const auto normalization_span = trace.begin();
        aibc::internal::BoundedWorkspace workspace;
        status = aibc::internal::BoundedWorkspace::create(workspace);
        if (status != AIBC_STATUS_OK) {
            aibc::internal::set_last_error("workspace creation failed");
            return status;
        }
        void* normalized_storage = nullptr;
        status = workspace.allocate(sizeof(aibc::internal::NormalizedImage),
                                    alignof(aibc::internal::NormalizedImage), &normalized_storage);
        if (status != AIBC_STATUS_OK) {
            aibc::internal::set_last_error("workspace exhausted");
            return status;
        }
        auto* normalized = ::new (normalized_storage) aibc::internal::NormalizedImage();
        struct NormalizedImageGuard {
            aibc::internal::NormalizedImage* value;
            ~NormalizedImageGuard() { value->~NormalizedImage(); }
        } normalized_guard{normalized};
        status = aibc::internal::normalize_gray8_image(
            image, parsed_options.has_region ? &parsed_options.region : nullptr, *normalized);
        if (status != AIBC_STATUS_OK) {
            aibc::internal::set_last_error("invalid image view");
            return status;
        }
        trace.end(normalization_span, AIBC_TRACE_STAGE_REGION_NORMALIZATION, AIBC_STATUS_OK);

        const auto routing_span = trace.begin();
        aibc::internal::Plugin** compatible_plugins = nullptr;
        if (!scanner->state->plugins.empty()) {
            void* compatible_storage = nullptr;
            status = workspace.allocate(aibc::internal::kMaxPlugins * sizeof(*compatible_plugins),
                                        alignof(aibc::internal::Plugin*), &compatible_storage);
            if (status != AIBC_STATUS_OK) {
                aibc::internal::set_last_error("workspace exhausted");
                return status;
            }
            compatible_plugins = static_cast<aibc::internal::Plugin**>(compatible_storage);
        }
        std::size_t compatible_count = 0;
        for (const auto& plugin : scanner->state->plugins) {
            if (plugin->supports(normalized->view())) {
                compatible_plugins[compatible_count++] = plugin.get();
            }
        }
        trace.end(routing_span, AIBC_TRACE_STAGE_PLUGIN_ROUTING, AIBC_STATUS_OK);

        const auto result_limit = parsed_options.max_results;
        for (std::size_t index = 0; index < compatible_count; ++index) {
            if (results->data.symbols.size() >= result_limit) {
                break;
            }
            const auto plugin_span = trace.begin();
            status = compatible_plugins[index]->decode(&normalized->view(), options, results->data);
            trace.end(plugin_span, AIBC_TRACE_STAGE_PLUGIN_DECODE, status);
            if (status != AIBC_STATUS_OK && status != AIBC_STATUS_NO_SYMBOL) {
                aibc::internal::set_last_error("plugin decode failed");
                return status;
            }
        }
        const auto final_status =
            results->data.symbols.empty() ? AIBC_STATUS_NO_SYMBOL : AIBC_STATUS_OK;
        const auto final_span = trace.begin();
        trace.end(final_span, AIBC_TRACE_STAGE_FINAL_STATUS, final_status);
        if (trace.truncated()) {
            results->data.diagnostics.push_back(
                {AIBC_STATUS_LIMIT_EXCEEDED, "trace event limit reached"});
        }
        *out_results = results.release();
        aibc::internal::clear_last_error();
        return final_status;
    } catch (const std::bad_alloc&) {
        aibc::internal::set_last_error("out of memory");
        return AIBC_STATUS_OUT_OF_MEMORY;
    } catch (...) {
        aibc::internal::set_last_error("decode failed");
        return AIBC_STATUS_INTERNAL_ERROR;
    }
}

aibc_v1_status AIBC_CALL aibc_v1_result_set_size(const aibc_v1_result_set* results,
                                                 size_t* out_size) {
    if (results == nullptr || out_size == nullptr) {
        aibc::internal::set_last_error("invalid result size request");
        return AIBC_STATUS_INVALID_ARGUMENT;
    }
    *out_size = results->data.symbols.size();
    aibc::internal::clear_last_error();
    return AIBC_STATUS_OK;
}

aibc_v1_status AIBC_CALL aibc_v1_result_set_get(const aibc_v1_result_set* results, size_t index,
                                                aibc_v1_result_view* out_result) {
    if (results == nullptr || out_result == nullptr ||
        out_result->struct_size < AIBC_V1_RESULT_VIEW_MIN_SIZE ||
        index >= results->data.symbols.size()) {
        aibc::internal::set_last_error("invalid result request");
        return AIBC_STATUS_INVALID_ARGUMENT;
    }
    const auto caller_size = out_result->struct_size;
    const auto& source = results->data.symbols[index];
    std::memset(out_result, 0, std::min<std::size_t>(caller_size, sizeof(*out_result)));
    out_result->struct_size = sizeof(*out_result);
    out_result->symbology = view_of(source.symbology);
    out_result->raw_bytes = {source.raw_bytes.data(), source.raw_bytes.size()};
    out_result->text = view_of(source.text);
    out_result->text_encoding = view_of(source.text_encoding);
    out_result->confidence = source.confidence;
    aibc::internal::clear_last_error();
    return AIBC_STATUS_OK;
}

aibc_v1_status AIBC_CALL aibc_v1_result_set_get_diagnostic_count(const aibc_v1_result_set* results,
                                                                 size_t* out_count) {
    if (results == nullptr || out_count == nullptr) {
        aibc::internal::set_last_error("invalid diagnostic count request");
        return AIBC_STATUS_INVALID_ARGUMENT;
    }
    *out_count = results->data.diagnostics.size();
    aibc::internal::clear_last_error();
    return AIBC_STATUS_OK;
}

aibc_v1_status AIBC_CALL aibc_v1_result_set_get_diagnostic(
    const aibc_v1_result_set* results, size_t index, aibc_v1_diagnostic_view* out_diagnostic) {
    if (results == nullptr || out_diagnostic == nullptr ||
        out_diagnostic->struct_size < AIBC_V1_DIAGNOSTIC_VIEW_MIN_SIZE ||
        index >= results->data.diagnostics.size()) {
        aibc::internal::set_last_error("invalid diagnostic request");
        return AIBC_STATUS_INVALID_ARGUMENT;
    }
    const auto caller_size = out_diagnostic->struct_size;
    const auto& source = results->data.diagnostics[index];
    std::memset(out_diagnostic, 0, std::min<std::size_t>(caller_size, sizeof(*out_diagnostic)));
    out_diagnostic->struct_size = sizeof(*out_diagnostic);
    out_diagnostic->code = source.code;
    out_diagnostic->message = view_of(source.message);
    aibc::internal::clear_last_error();
    return AIBC_STATUS_OK;
}

aibc_v1_status AIBC_CALL aibc_v1_result_set_get_trace_count(const aibc_v1_result_set* results,
                                                            size_t* out_count) {
    if (results == nullptr || out_count == nullptr) {
        aibc::internal::set_last_error("invalid trace count request");
        return AIBC_STATUS_INVALID_ARGUMENT;
    }
    *out_count = results->data.trace_events.size();
    aibc::internal::clear_last_error();
    return AIBC_STATUS_OK;
}

aibc_v1_status AIBC_CALL aibc_v1_result_set_get_trace_event(const aibc_v1_result_set* results,
                                                            size_t index,
                                                            aibc_v1_trace_event_view* out_event) {
    if (results == nullptr || out_event == nullptr ||
        out_event->struct_size < AIBC_V1_TRACE_EVENT_VIEW_MIN_SIZE ||
        index >= results->data.trace_events.size()) {
        aibc::internal::set_last_error("invalid trace event request");
        return AIBC_STATUS_INVALID_ARGUMENT;
    }
    const auto caller_size = out_event->struct_size;
    const auto& source = results->data.trace_events[index];
    std::memset(out_event, 0, std::min<std::size_t>(caller_size, sizeof(*out_event)));
    out_event->struct_size = sizeof(*out_event);
    out_event->stage = source.stage;
    out_event->status = source.status;
    out_event->flags = source.flags;
    out_event->duration_ns = source.duration_ns;
    aibc::internal::clear_last_error();
    return AIBC_STATUS_OK;
}

void AIBC_CALL aibc_v1_result_set_release(aibc_v1_result_set* results) {
    delete results;
}

aibc_v1_status AIBC_CALL aibc_v1_cancel_token_create(aibc_v1_cancel_token** out_token) {
    if (out_token == nullptr) {
        aibc::internal::set_last_error("missing cancellation output");
        return AIBC_STATUS_INVALID_ARGUMENT;
    }
    *out_token = nullptr;
    try {
        *out_token = new aibc_v1_cancel_token();
        aibc::internal::clear_last_error();
        return AIBC_STATUS_OK;
    } catch (const std::bad_alloc&) {
        aibc::internal::set_last_error("out of memory");
        return AIBC_STATUS_OUT_OF_MEMORY;
    } catch (...) {
        aibc::internal::set_last_error("cancellation creation failed");
        return AIBC_STATUS_INTERNAL_ERROR;
    }
}

void AIBC_CALL aibc_v1_cancel_token_release(aibc_v1_cancel_token* token) {
    delete token;
}

aibc_v1_status AIBC_CALL aibc_v1_cancel_token_request(aibc_v1_cancel_token* token) {
    if (token == nullptr) {
        aibc::internal::set_last_error("invalid cancellation token");
        return AIBC_STATUS_INVALID_ARGUMENT;
    }
    token->requested.store(true, std::memory_order_release);
    aibc::internal::clear_last_error();
    return AIBC_STATUS_OK;
}

aibc_v1_status AIBC_CALL aibc_v1_cancel_token_reset(aibc_v1_cancel_token* token) {
    if (token == nullptr) {
        aibc::internal::set_last_error("invalid cancellation token");
        return AIBC_STATUS_INVALID_ARGUMENT;
    }
    token->requested.store(false, std::memory_order_release);
    aibc::internal::clear_last_error();
    return AIBC_STATUS_OK;
}

} // extern "C"
