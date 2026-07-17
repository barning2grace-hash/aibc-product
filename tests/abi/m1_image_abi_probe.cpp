#include <aibc/aibc_plugin.h>

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <iostream>
#include <type_traits>

using GetVersion = aibc_v1_status(AIBC_CALL*)(aibc_v1_version*);
using GetLastError = aibc_v1_status(AIBC_CALL*)(char*, std::size_t, std::size_t*);
using RuntimeCreate = aibc_v1_status(AIBC_CALL*)(const aibc_v1_runtime_options*, aibc_v1_runtime**);
using RuntimeRelease = void(AIBC_CALL*)(aibc_v1_runtime*);
using RuntimeCapabilityCount = aibc_v1_status(AIBC_CALL*)(const aibc_v1_runtime*, std::size_t*);
using RuntimeCapability = aibc_v1_status(AIBC_CALL*)(const aibc_v1_runtime*, std::size_t,
                                                     aibc_v1_capability*);
using ScannerCreate = aibc_v1_status(AIBC_CALL*)(aibc_v1_runtime*, aibc_v1_scanner**);
using ScannerRelease = void(AIBC_CALL*)(aibc_v1_scanner*);
using ScannerDecode = aibc_v1_status(AIBC_CALL*)(aibc_v1_scanner*, const aibc_v1_image_view*,
                                                 const aibc_v1_scan_options*,
                                                 const aibc_v1_cancel_token*, aibc_v1_result_set**);
using ResultSetSize = aibc_v1_status(AIBC_CALL*)(const aibc_v1_result_set*, std::size_t*);
using ResultSetGet = aibc_v1_status(AIBC_CALL*)(const aibc_v1_result_set*, std::size_t,
                                                aibc_v1_result_view*);
using DiagnosticCount = aibc_v1_status(AIBC_CALL*)(const aibc_v1_result_set*, std::size_t*);
using DiagnosticGet = aibc_v1_status(AIBC_CALL*)(const aibc_v1_result_set*, std::size_t,
                                                 aibc_v1_diagnostic_view*);
using TraceCount = aibc_v1_status(AIBC_CALL*)(const aibc_v1_result_set*, std::size_t*);
using TraceGet = aibc_v1_status(AIBC_CALL*)(const aibc_v1_result_set*, std::size_t,
                                            aibc_v1_trace_event_view*);
using ResultSetRelease = void(AIBC_CALL*)(aibc_v1_result_set*);
using CancelCreate = aibc_v1_status(AIBC_CALL*)(aibc_v1_cancel_token**);
using CancelRelease = void(AIBC_CALL*)(aibc_v1_cancel_token*);
using CancelOperation = aibc_v1_status(AIBC_CALL*)(aibc_v1_cancel_token*);
using PluginQuery = const aibc_decoder_plugin_v1*(AIBC_CALL*)(std::uint32_t);

static_assert(std::is_same_v<decltype(&aibc_v1_get_version), GetVersion>);
static_assert(std::is_same_v<decltype(&aibc_v1_get_last_error), GetLastError>);
static_assert(std::is_same_v<decltype(&aibc_v1_runtime_create), RuntimeCreate>);
static_assert(std::is_same_v<decltype(&aibc_v1_runtime_release), RuntimeRelease>);
static_assert(
    std::is_same_v<decltype(&aibc_v1_runtime_get_capability_count), RuntimeCapabilityCount>);
static_assert(std::is_same_v<decltype(&aibc_v1_runtime_get_capability), RuntimeCapability>);
static_assert(std::is_same_v<decltype(&aibc_v1_scanner_create), ScannerCreate>);
static_assert(std::is_same_v<decltype(&aibc_v1_scanner_release), ScannerRelease>);
static_assert(std::is_same_v<decltype(&aibc_v1_scanner_decode), ScannerDecode>);
static_assert(std::is_same_v<decltype(&aibc_v1_result_set_size), ResultSetSize>);
static_assert(std::is_same_v<decltype(&aibc_v1_result_set_get), ResultSetGet>);
static_assert(std::is_same_v<decltype(&aibc_v1_result_set_get_diagnostic_count), DiagnosticCount>);
static_assert(std::is_same_v<decltype(&aibc_v1_result_set_get_diagnostic), DiagnosticGet>);
static_assert(std::is_same_v<decltype(&aibc_v1_result_set_get_trace_count), TraceCount>);
static_assert(std::is_same_v<decltype(&aibc_v1_result_set_get_trace_event), TraceGet>);
static_assert(std::is_same_v<decltype(&aibc_v1_result_set_release), ResultSetRelease>);
static_assert(std::is_same_v<decltype(&aibc_v1_cancel_token_create), CancelCreate>);
static_assert(std::is_same_v<decltype(&aibc_v1_cancel_token_release), CancelRelease>);
static_assert(std::is_same_v<decltype(&aibc_v1_cancel_token_request), CancelOperation>);
static_assert(std::is_same_v<decltype(&aibc_v1_cancel_token_reset), CancelOperation>);
static_assert(std::is_same_v<decltype(&aibc_plugin_query), PluginQuery>);

namespace {

struct Field {
    const char* name;
    std::size_t offset;
};

void print_layout(const char* name, std::size_t size, std::size_t alignment,
                  std::initializer_list<Field> fields, bool& first_layout) {
    if (!first_layout) {
        std::cout << ',';
    }
    first_layout = false;
    std::cout << '"' << name << "\":{\"sizeof\":" << size << ",\"alignof\":" << alignment
              << ",\"offsetof\":{";
    bool first_field = true;
    for (const auto& field : fields) {
        if (!first_field) {
            std::cout << ',';
        }
        first_field = false;
        std::cout << '"' << field.name << "\":" << field.offset;
    }
    std::cout << "}}";
}

void print_constant(const char* name, std::int64_t value, bool& first_constant) {
    if (!first_constant) {
        std::cout << ',';
    }
    first_constant = false;
    std::cout << '"' << name << "\":" << value;
}

#define AIBC_FIELD(type, field)                                                                    \
    Field {                                                                                        \
        #field, offsetof(type, field)                                                              \
    }
#define AIBC_LAYOUT(type, ...)                                                                     \
    print_layout(#type, sizeof(type), alignof(type), {__VA_ARGS__}, first_layout)
#define AIBC_CONSTANT(name) print_constant(#name, static_cast<std::int64_t>(name), first_constant)

} // namespace

int main() {
#if defined(_WIN32)
    constexpr const char* kCallingConvention = "cdecl";
    constexpr const char* kDataModel = "LLP64";
#else
    constexpr const char* kCallingConvention = "c-default";
    constexpr const char* kDataModel = "LP64";
#endif
    std::cout << "{\"calling_convention\":\"" << kCallingConvention << "\",\"data_model\":\""
              << kDataModel << "\",\"pointer_size\":" << sizeof(void*)
              << ",\"size_t_size\":" << sizeof(std::size_t) << ",\"long_size\":" << sizeof(long)
              << ",\"constants\":{";
    bool first_constant = true;
    AIBC_CONSTANT(AIBC_VERSION_MAJOR);
    AIBC_CONSTANT(AIBC_VERSION_MINOR);
    AIBC_CONSTANT(AIBC_VERSION_PATCH);
    AIBC_CONSTANT(AIBC_ABI_VERSION_MAJOR);
    AIBC_CONSTANT(AIBC_ABI_VERSION_MINOR);
    AIBC_CONSTANT(AIBC_ABI_VERSION);
    AIBC_CONSTANT(AIBC_DECODER_PLUGIN_ABI_V1);
    AIBC_CONSTANT(AIBC_STATUS_OK);
    AIBC_CONSTANT(AIBC_STATUS_NO_SYMBOL);
    AIBC_CONSTANT(AIBC_STATUS_INVALID_ARGUMENT);
    AIBC_CONSTANT(AIBC_STATUS_UNSUPPORTED_ABI);
    AIBC_CONSTANT(AIBC_STATUS_UNSUPPORTED_FORMAT);
    AIBC_CONSTANT(AIBC_STATUS_LIMIT_EXCEEDED);
    AIBC_CONSTANT(AIBC_STATUS_BUFFER_TOO_SMALL);
    AIBC_CONSTANT(AIBC_STATUS_OUT_OF_MEMORY);
    AIBC_CONSTANT(AIBC_STATUS_IO_ERROR);
    AIBC_CONSTANT(AIBC_STATUS_PLUGIN_UNAVAILABLE);
    AIBC_CONSTANT(AIBC_STATUS_PLUGIN_ERROR);
    AIBC_CONSTANT(AIBC_STATUS_MALFORMED_PLUGIN_RESULT);
    AIBC_CONSTANT(AIBC_STATUS_CANCELLED);
    AIBC_CONSTANT(AIBC_STATUS_DEADLINE_EXCEEDED);
    AIBC_CONSTANT(AIBC_STATUS_INTERNAL_ERROR);
    AIBC_CONSTANT(AIBC_PIXEL_FORMAT_GRAY8);
    AIBC_CONSTANT(AIBC_THREAD_MODEL_REENTRANT);
    AIBC_CONSTANT(AIBC_THREAD_MODEL_INSTANCE_SERIAL);
    AIBC_CONSTANT(AIBC_THREAD_MODEL_GLOBAL_SERIAL);
    AIBC_CONSTANT(AIBC_THREAD_MODEL_PROCESS_ISOLATED);
    AIBC_CONSTANT(AIBC_V1_VERSION_MIN_SIZE);
    AIBC_CONSTANT(AIBC_V1_RUNTIME_OPTIONS_MIN_SIZE);
    AIBC_CONSTANT(AIBC_V1_IMAGE_PLANE_MIN_SIZE);
    AIBC_CONSTANT(AIBC_V1_IMAGE_VIEW_MIN_SIZE);
    AIBC_CONSTANT(AIBC_V1_SCAN_OPTIONS_MIN_SIZE);
    AIBC_CONSTANT(AIBC_V1_CAPABILITY_MIN_SIZE);
    AIBC_CONSTANT(AIBC_V1_RESULT_VIEW_MIN_SIZE);
    AIBC_CONSTANT(AIBC_V1_DIAGNOSTIC_VIEW_MIN_SIZE);
    AIBC_CONSTANT(AIBC_V1_PLUGIN_CAPABILITY_MIN_SIZE);
    AIBC_CONSTANT(AIBC_V1_RESULT_SINK_MIN_SIZE);
    AIBC_CONSTANT(AIBC_DECODER_PLUGIN_V1_MIN_SIZE);
    AIBC_CONSTANT(AIBC_ORIENTATION_0);
    AIBC_CONSTANT(AIBC_ORIENTATION_90);
    AIBC_CONSTANT(AIBC_ORIENTATION_180);
    AIBC_CONSTANT(AIBC_ORIENTATION_270);
    AIBC_CONSTANT(AIBC_TRACE_NONE);
    AIBC_CONSTANT(AIBC_TRACE_BASIC);
    AIBC_CONSTANT(AIBC_TRACE_STAGE_INPUT_VALIDATION);
    AIBC_CONSTANT(AIBC_TRACE_STAGE_REGION_NORMALIZATION);
    AIBC_CONSTANT(AIBC_TRACE_STAGE_PLUGIN_ROUTING);
    AIBC_CONSTANT(AIBC_TRACE_STAGE_PLUGIN_DECODE);
    AIBC_CONSTANT(AIBC_TRACE_STAGE_FINAL_STATUS);
    AIBC_CONSTANT(AIBC_CAPABILITY_FLAG_ORIENTATION_METADATA);
    AIBC_CONSTANT(AIBC_V1_REGION_MIN_SIZE);
    AIBC_CONSTANT(AIBC_V1_TRACE_EVENT_VIEW_MIN_SIZE);

    std::cout << "},\"layouts\":{";
    bool first_layout = true;
    AIBC_LAYOUT(aibc_v1_string_view, AIBC_FIELD(aibc_v1_string_view, data),
                AIBC_FIELD(aibc_v1_string_view, size));
    AIBC_LAYOUT(aibc_v1_bytes_view, AIBC_FIELD(aibc_v1_bytes_view, data),
                AIBC_FIELD(aibc_v1_bytes_view, size));
    AIBC_LAYOUT(aibc_v1_version, AIBC_FIELD(aibc_v1_version, struct_size),
                AIBC_FIELD(aibc_v1_version, abi_version), AIBC_FIELD(aibc_v1_version, major),
                AIBC_FIELD(aibc_v1_version, minor), AIBC_FIELD(aibc_v1_version, patch),
                AIBC_FIELD(aibc_v1_version, build_id));
    AIBC_LAYOUT(aibc_v1_runtime_options, AIBC_FIELD(aibc_v1_runtime_options, struct_size),
                AIBC_FIELD(aibc_v1_runtime_options, flags),
                AIBC_FIELD(aibc_v1_runtime_options, plugin_paths),
                AIBC_FIELD(aibc_v1_runtime_options, plugin_path_count));
    AIBC_LAYOUT(aibc_v1_image_plane, AIBC_FIELD(aibc_v1_image_plane, struct_size),
                AIBC_FIELD(aibc_v1_image_plane, data), AIBC_FIELD(aibc_v1_image_plane, data_size),
                AIBC_FIELD(aibc_v1_image_plane, row_stride));
    AIBC_LAYOUT(aibc_v1_image_view, AIBC_FIELD(aibc_v1_image_view, struct_size),
                AIBC_FIELD(aibc_v1_image_view, width), AIBC_FIELD(aibc_v1_image_view, height),
                AIBC_FIELD(aibc_v1_image_view, pixel_format),
                AIBC_FIELD(aibc_v1_image_view, orientation_degrees),
                AIBC_FIELD(aibc_v1_image_view, planes),
                AIBC_FIELD(aibc_v1_image_view, plane_count));
    AIBC_LAYOUT(
        aibc_v1_scan_options, AIBC_FIELD(aibc_v1_scan_options, struct_size),
        AIBC_FIELD(aibc_v1_scan_options, flags), AIBC_FIELD(aibc_v1_scan_options, max_results),
        AIBC_FIELD(aibc_v1_scan_options, timeout_ms), AIBC_FIELD(aibc_v1_scan_options, trace_level),
        AIBC_FIELD(aibc_v1_scan_options, reserved0), AIBC_FIELD(aibc_v1_scan_options, region));
    AIBC_LAYOUT(
        aibc_v1_capability, AIBC_FIELD(aibc_v1_capability, struct_size),
        AIBC_FIELD(aibc_v1_capability, decoder_id), AIBC_FIELD(aibc_v1_capability, decoder_version),
        AIBC_FIELD(aibc_v1_capability, thread_model), AIBC_FIELD(aibc_v1_capability, pixel_formats),
        AIBC_FIELD(aibc_v1_capability, pixel_format_count),
        AIBC_FIELD(aibc_v1_capability, symbologies),
        AIBC_FIELD(aibc_v1_capability, symbology_count), AIBC_FIELD(aibc_v1_capability, max_width),
        AIBC_FIELD(aibc_v1_capability, max_height),
        AIBC_FIELD(aibc_v1_capability, max_payload_bytes), AIBC_FIELD(aibc_v1_capability, flags));
    AIBC_LAYOUT(
        aibc_v1_result_view, AIBC_FIELD(aibc_v1_result_view, struct_size),
        AIBC_FIELD(aibc_v1_result_view, symbology), AIBC_FIELD(aibc_v1_result_view, raw_bytes),
        AIBC_FIELD(aibc_v1_result_view, text), AIBC_FIELD(aibc_v1_result_view, text_encoding),
        AIBC_FIELD(aibc_v1_result_view, confidence), AIBC_FIELD(aibc_v1_result_view, flags));
    AIBC_LAYOUT(aibc_v1_diagnostic_view, AIBC_FIELD(aibc_v1_diagnostic_view, struct_size),
                AIBC_FIELD(aibc_v1_diagnostic_view, code),
                AIBC_FIELD(aibc_v1_diagnostic_view, message));
    AIBC_LAYOUT(aibc_v1_plugin_capability, AIBC_FIELD(aibc_v1_plugin_capability, struct_size),
                AIBC_FIELD(aibc_v1_plugin_capability, plugin_id),
                AIBC_FIELD(aibc_v1_plugin_capability, plugin_version),
                AIBC_FIELD(aibc_v1_plugin_capability, build_fingerprint),
                AIBC_FIELD(aibc_v1_plugin_capability, thread_model),
                AIBC_FIELD(aibc_v1_plugin_capability, pixel_formats),
                AIBC_FIELD(aibc_v1_plugin_capability, pixel_format_count),
                AIBC_FIELD(aibc_v1_plugin_capability, symbologies),
                AIBC_FIELD(aibc_v1_plugin_capability, symbology_count),
                AIBC_FIELD(aibc_v1_plugin_capability, max_width),
                AIBC_FIELD(aibc_v1_plugin_capability, max_height),
                AIBC_FIELD(aibc_v1_plugin_capability, max_payload_bytes),
                AIBC_FIELD(aibc_v1_plugin_capability, flags));
    AIBC_LAYOUT(
        aibc_v1_result_sink, AIBC_FIELD(aibc_v1_result_sink, struct_size),
        AIBC_FIELD(aibc_v1_result_sink, context), AIBC_FIELD(aibc_v1_result_sink, begin_symbol),
        AIBC_FIELD(aibc_v1_result_sink, set_symbology),
        AIBC_FIELD(aibc_v1_result_sink, set_raw_bytes), AIBC_FIELD(aibc_v1_result_sink, set_text),
        AIBC_FIELD(aibc_v1_result_sink, set_confidence),
        AIBC_FIELD(aibc_v1_result_sink, add_warning),
        AIBC_FIELD(aibc_v1_result_sink, add_diagnostic),
        AIBC_FIELD(aibc_v1_result_sink, end_symbol));
    AIBC_LAYOUT(
        aibc_decoder_plugin_v1, AIBC_FIELD(aibc_decoder_plugin_v1, struct_size),
        AIBC_FIELD(aibc_decoder_plugin_v1, abi_version),
        AIBC_FIELD(aibc_decoder_plugin_v1, get_capability),
        AIBC_FIELD(aibc_decoder_plugin_v1, create), AIBC_FIELD(aibc_decoder_plugin_v1, destroy),
        AIBC_FIELD(aibc_decoder_plugin_v1, configure), AIBC_FIELD(aibc_decoder_plugin_v1, decode),
        AIBC_FIELD(aibc_decoder_plugin_v1, reset), AIBC_FIELD(aibc_decoder_plugin_v1, cancel),
        AIBC_FIELD(aibc_decoder_plugin_v1, self_test));
    AIBC_LAYOUT(aibc_v1_region, AIBC_FIELD(aibc_v1_region, struct_size),
                AIBC_FIELD(aibc_v1_region, x), AIBC_FIELD(aibc_v1_region, y),
                AIBC_FIELD(aibc_v1_region, width), AIBC_FIELD(aibc_v1_region, height),
                AIBC_FIELD(aibc_v1_region, flags));
    AIBC_LAYOUT(aibc_v1_trace_event_view, AIBC_FIELD(aibc_v1_trace_event_view, struct_size),
                AIBC_FIELD(aibc_v1_trace_event_view, stage),
                AIBC_FIELD(aibc_v1_trace_event_view, status),
                AIBC_FIELD(aibc_v1_trace_event_view, flags),
                AIBC_FIELD(aibc_v1_trace_event_view, duration_ns));
    std::cout << "}}\n";
    return 0;
}
