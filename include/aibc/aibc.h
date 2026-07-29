#ifndef AIBC_AIBC_H
#define AIBC_AIBC_H

#include <stddef.h>
#include <stdint.h>

#include "aibc_version.h"

#if defined(_WIN32)
#define AIBC_CALL __cdecl
#if defined(AIBC_BUILDING_DLL)
#define AIBC_API __declspec(dllexport)
#else
#define AIBC_API __declspec(dllimport)
#endif
#else
#define AIBC_CALL
#define AIBC_API __attribute__((visibility("default")))
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef int32_t aibc_v1_status;

#define AIBC_STATUS_OK ((aibc_v1_status)0)
#define AIBC_STATUS_NO_SYMBOL ((aibc_v1_status)1)
#define AIBC_STATUS_INVALID_ARGUMENT ((aibc_v1_status) - 1)
#define AIBC_STATUS_UNSUPPORTED_ABI ((aibc_v1_status) - 2)
#define AIBC_STATUS_UNSUPPORTED_FORMAT ((aibc_v1_status) - 3)
#define AIBC_STATUS_LIMIT_EXCEEDED ((aibc_v1_status) - 4)
#define AIBC_STATUS_BUFFER_TOO_SMALL ((aibc_v1_status) - 5)
#define AIBC_STATUS_OUT_OF_MEMORY ((aibc_v1_status) - 6)
#define AIBC_STATUS_IO_ERROR ((aibc_v1_status) - 7)
#define AIBC_STATUS_PLUGIN_UNAVAILABLE ((aibc_v1_status) - 8)
#define AIBC_STATUS_PLUGIN_ERROR ((aibc_v1_status) - 9)
#define AIBC_STATUS_MALFORMED_PLUGIN_RESULT ((aibc_v1_status) - 10)
#define AIBC_STATUS_CANCELLED ((aibc_v1_status) - 11)
#define AIBC_STATUS_DEADLINE_EXCEEDED ((aibc_v1_status) - 12)
#define AIBC_STATUS_INTERNAL_ERROR ((aibc_v1_status) - 13)

typedef uint32_t aibc_v1_pixel_format;
#define AIBC_PIXEL_FORMAT_GRAY8 ((aibc_v1_pixel_format)1u)

#define AIBC_ORIENTATION_0 UINT32_C(0)
#define AIBC_ORIENTATION_90 UINT32_C(90)
#define AIBC_ORIENTATION_180 UINT32_C(180)
#define AIBC_ORIENTATION_270 UINT32_C(270)

typedef uint32_t aibc_v1_trace_level;
#define AIBC_TRACE_NONE ((aibc_v1_trace_level)0u)
#define AIBC_TRACE_BASIC ((aibc_v1_trace_level)1u)

typedef uint32_t aibc_v1_trace_stage;
#define AIBC_TRACE_STAGE_INPUT_VALIDATION ((aibc_v1_trace_stage)1u)
#define AIBC_TRACE_STAGE_REGION_NORMALIZATION ((aibc_v1_trace_stage)2u)
#define AIBC_TRACE_STAGE_PLUGIN_ROUTING ((aibc_v1_trace_stage)3u)
#define AIBC_TRACE_STAGE_PLUGIN_DECODE ((aibc_v1_trace_stage)4u)
#define AIBC_TRACE_STAGE_FINAL_STATUS ((aibc_v1_trace_stage)5u)

#define AIBC_CAPABILITY_FLAG_ORIENTATION_METADATA UINT32_C(1)

typedef uint32_t aibc_v1_thread_model;
#define AIBC_THREAD_MODEL_REENTRANT ((aibc_v1_thread_model)1u)
#define AIBC_THREAD_MODEL_INSTANCE_SERIAL ((aibc_v1_thread_model)2u)
#define AIBC_THREAD_MODEL_GLOBAL_SERIAL ((aibc_v1_thread_model)3u)
#define AIBC_THREAD_MODEL_PROCESS_ISOLATED ((aibc_v1_thread_model)4u)

typedef struct aibc_v1_runtime aibc_v1_runtime;
typedef struct aibc_v1_scanner aibc_v1_scanner;
typedef struct aibc_v1_result_set aibc_v1_result_set;
typedef struct aibc_v1_cancel_token aibc_v1_cancel_token;

typedef struct aibc_v1_string_view {
    const char* data;
    size_t size;
} aibc_v1_string_view;

typedef struct aibc_v1_bytes_view {
    const uint8_t* data;
    size_t size;
} aibc_v1_bytes_view;

typedef struct aibc_v1_version {
    uint32_t struct_size;
    uint32_t abi_version;
    uint32_t major;
    uint32_t minor;
    uint32_t patch;
    aibc_v1_string_view build_id;
} aibc_v1_version;

typedef struct aibc_v1_runtime_options {
    uint32_t struct_size;
    uint32_t flags;
    const aibc_v1_string_view* plugin_paths;
    size_t plugin_path_count;
} aibc_v1_runtime_options;

typedef struct aibc_v1_image_plane {
    uint32_t struct_size;
    const uint8_t* data;
    size_t data_size;
    size_t row_stride;
} aibc_v1_image_plane;

typedef struct aibc_v1_image_view {
    uint32_t struct_size;
    uint32_t width;
    uint32_t height;
    aibc_v1_pixel_format pixel_format;
    uint32_t orientation_degrees;
    const aibc_v1_image_plane* planes;
    size_t plane_count;
} aibc_v1_image_view;

typedef struct aibc_v1_region {
    uint32_t struct_size;
    uint32_t x;
    uint32_t y;
    uint32_t width;
    uint32_t height;
    uint32_t flags;
} aibc_v1_region;

typedef struct aibc_v1_scan_options {
    uint32_t struct_size;
    uint32_t flags;
    uint32_t max_results;
    uint32_t timeout_ms;
    aibc_v1_trace_level trace_level;
    uint32_t reserved0;
    aibc_v1_region region;
} aibc_v1_scan_options;

typedef struct aibc_v1_capability {
    uint32_t struct_size;
    aibc_v1_string_view decoder_id;
    aibc_v1_string_view decoder_version;
    aibc_v1_thread_model thread_model;
    const aibc_v1_pixel_format* pixel_formats;
    size_t pixel_format_count;
    const aibc_v1_string_view* symbologies;
    size_t symbology_count;
    uint32_t max_width;
    uint32_t max_height;
    uint32_t max_payload_bytes;
    uint32_t flags;
} aibc_v1_capability;

typedef struct aibc_v1_result_view {
    uint32_t struct_size;
    aibc_v1_string_view symbology;
    aibc_v1_bytes_view raw_bytes;
    aibc_v1_string_view text;
    aibc_v1_string_view text_encoding;
    double confidence;
    uint32_t flags;
} aibc_v1_result_view;

typedef struct aibc_v1_diagnostic_view {
    uint32_t struct_size;
    int32_t code;
    aibc_v1_string_view message;
} aibc_v1_diagnostic_view;

typedef struct aibc_v1_trace_event_view {
    uint32_t struct_size;
    aibc_v1_trace_stage stage;
    aibc_v1_status status;
    uint32_t flags;
    uint64_t duration_ns;
} aibc_v1_trace_event_view;

#define AIBC_V1_VERSION_MIN_SIZE                                                                   \
    ((uint32_t)(offsetof(aibc_v1_version, build_id) + sizeof(((aibc_v1_version*)0)->build_id)))
#define AIBC_V1_RUNTIME_OPTIONS_MIN_SIZE                                                           \
    ((uint32_t)(offsetof(aibc_v1_runtime_options, plugin_path_count) +                             \
                sizeof(((aibc_v1_runtime_options*)0)->plugin_path_count)))
#define AIBC_V1_IMAGE_PLANE_MIN_SIZE                                                               \
    ((uint32_t)(offsetof(aibc_v1_image_plane, row_stride) +                                        \
                sizeof(((aibc_v1_image_plane*)0)->row_stride)))
#define AIBC_V1_IMAGE_VIEW_MIN_SIZE                                                                \
    ((uint32_t)(offsetof(aibc_v1_image_view, plane_count) +                                        \
                sizeof(((aibc_v1_image_view*)0)->plane_count)))
#define AIBC_V1_REGION_MIN_SIZE                                                                    \
    ((uint32_t)(offsetof(aibc_v1_region, flags) + sizeof(((aibc_v1_region*)0)->flags)))
#define AIBC_V1_SCAN_OPTIONS_MIN_SIZE                                                              \
    ((uint32_t)(offsetof(aibc_v1_scan_options, timeout_ms) +                                       \
                sizeof(((aibc_v1_scan_options*)0)->timeout_ms)))
#define AIBC_V1_CAPABILITY_MIN_SIZE                                                                \
    ((uint32_t)(offsetof(aibc_v1_capability, flags) + sizeof(((aibc_v1_capability*)0)->flags)))
#define AIBC_V1_RESULT_VIEW_MIN_SIZE                                                               \
    ((uint32_t)(offsetof(aibc_v1_result_view, flags) + sizeof(((aibc_v1_result_view*)0)->flags)))
#define AIBC_V1_DIAGNOSTIC_VIEW_MIN_SIZE                                                           \
    ((uint32_t)(offsetof(aibc_v1_diagnostic_view, message) +                                       \
                sizeof(((aibc_v1_diagnostic_view*)0)->message)))
#define AIBC_V1_TRACE_EVENT_VIEW_MIN_SIZE                                                          \
    ((uint32_t)(offsetof(aibc_v1_trace_event_view, duration_ns) +                                  \
                sizeof(((aibc_v1_trace_event_view*)0)->duration_ns)))

/* Returned views are borrowed and immutable. Capability views remain valid until the
 * owning Runtime is released; result and diagnostic views remain valid until the owning
 * ResultSet is released. Trace events contain no pointers and are copied into caller storage.
 * Callers must not free view pointers or race release with access. */

AIBC_API aibc_v1_status AIBC_CALL aibc_v1_get_version(aibc_v1_version* out_version);
AIBC_API aibc_v1_status AIBC_CALL aibc_v1_get_last_error(char* buffer, size_t capacity,
                                                         size_t* out_required);

AIBC_API aibc_v1_status AIBC_CALL aibc_v1_runtime_create(const aibc_v1_runtime_options* options,
                                                         aibc_v1_runtime** out_runtime);
AIBC_API void AIBC_CALL aibc_v1_runtime_release(aibc_v1_runtime* runtime);
AIBC_API aibc_v1_status AIBC_CALL
aibc_v1_runtime_get_capability_count(const aibc_v1_runtime* runtime, size_t* out_count);
AIBC_API aibc_v1_status AIBC_CALL aibc_v1_runtime_get_capability(
    const aibc_v1_runtime* runtime, size_t index, aibc_v1_capability* out_capability);

AIBC_API aibc_v1_status AIBC_CALL aibc_v1_scanner_create(aibc_v1_runtime* runtime,
                                                         aibc_v1_scanner** out_scanner);
AIBC_API void AIBC_CALL aibc_v1_scanner_release(aibc_v1_scanner* scanner);
AIBC_API aibc_v1_status AIBC_CALL aibc_v1_scanner_decode(aibc_v1_scanner* scanner,
                                                         const aibc_v1_image_view* image,
                                                         const aibc_v1_scan_options* options,
                                                         const aibc_v1_cancel_token* cancel_token,
                                                         aibc_v1_result_set** out_results);

AIBC_API aibc_v1_status AIBC_CALL aibc_v1_result_set_size(const aibc_v1_result_set* results,
                                                          size_t* out_size);
AIBC_API aibc_v1_status AIBC_CALL aibc_v1_result_set_get(const aibc_v1_result_set* results,
                                                         size_t index,
                                                         aibc_v1_result_view* out_result);
AIBC_API aibc_v1_status AIBC_CALL
aibc_v1_result_set_get_diagnostic_count(const aibc_v1_result_set* results, size_t* out_count);
AIBC_API aibc_v1_status AIBC_CALL aibc_v1_result_set_get_diagnostic(
    const aibc_v1_result_set* results, size_t index, aibc_v1_diagnostic_view* out_diagnostic);
AIBC_API aibc_v1_status AIBC_CALL
aibc_v1_result_set_get_trace_count(const aibc_v1_result_set* results, size_t* out_count);
AIBC_API aibc_v1_status AIBC_CALL aibc_v1_result_set_get_trace_event(
    const aibc_v1_result_set* results, size_t index, aibc_v1_trace_event_view* out_event);
AIBC_API void AIBC_CALL aibc_v1_result_set_release(aibc_v1_result_set* results);

AIBC_API aibc_v1_status AIBC_CALL aibc_v1_cancel_token_create(aibc_v1_cancel_token** out_token);
AIBC_API void AIBC_CALL aibc_v1_cancel_token_release(aibc_v1_cancel_token* token);
AIBC_API aibc_v1_status AIBC_CALL aibc_v1_cancel_token_request(aibc_v1_cancel_token* token);
AIBC_API aibc_v1_status AIBC_CALL aibc_v1_cancel_token_reset(aibc_v1_cancel_token* token);

#ifdef __cplusplus
}
#endif

#endif
